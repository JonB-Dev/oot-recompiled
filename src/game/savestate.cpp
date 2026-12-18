#include "game/savestate.h"

#include "game/camera_cuts.h"
#include "game/game_state.h"
#include "game/moments.h"
#include "game/savestate_file.h"
#include "main/boot.h"
#include "main/shots.h"

#include "ultramodern/ultra64.h"
#include "ultramodern/ultramodern.hpp"

#include <miniz/miniz.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <random>
#include <thread>

namespace oot::savestate {

    namespace {

        constexpr int NO_SLOT = oot::moments::NO_SLOT;
        // How many state points a capture or a restore waits for a quiet frame before it gives up:
        // the point runs once per game update, so about five seconds.
        constexpr int WAIT_POINTS = 100;

        struct ThreadRecord {
            uint32_t os_thread = 0;
            recomp_context* ctx = nullptr;
        };

        std::mutex g_threads_mutex;
        std::vector<ThreadRecord> g_threads;

        std::atomic<int> g_capture_slot{ NO_SLOT };
        std::atomic<int> g_capture_waited{ 0 };
        std::atomic<int> g_writes{ 0 };

        std::mutex g_staged_mutex;
        std::unique_ptr<State> g_staged;
        int g_staged_slot = NO_SLOT;
        int g_restore_waited = 0;

        std::atomic<bool> g_rebuild{ false };

        // The CRC32 of a slot's moment file, 0 when it cannot be read. A state carries the one of the
        // moment it was taken with, and is used only while that moment is still the slot's: a program
        // without save states (an older version) writes a new moment and leaves the old state beside it.
        uint32_t moment_crc(int slot) {
            std::ifstream in(oot::moments::slot_file(slot, ".moment"), std::ios::binary);
            if (!in) {
                return 0;
            }
            const std::vector<char> bytes{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
            return static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size()));
        }

        OSThread* thread_at(uint8_t* rdram, uint32_t address) {
            return reinterpret_cast<OSThread*>(rdram + (address - LOW_START));
        }

        uint32_t to_address(PTR(void) pointer) {
            return static_cast<uint32_t>(pointer);
        }

        // The idle thread is the one that is always ready to run and never waits: in the run queue at
        // the lowest priority. Its registers never matter, so they are neither kept nor put back.
        bool is_idle(const ThreadPlace& place, int32_t priority) {
            return place.queue == to_address(ultramodern::running_queue) && priority == 0;
        }

        // Where every thread is now. False when the frame is not quiet: a thread other than the caller
        // and idle is runnable rather than parked on a message queue.
        bool read_places(uint8_t* rdram, uint32_t caller, std::vector<ThreadPlace>& places,
                         std::vector<recomp_context*>& contexts) {
            std::lock_guard<std::mutex> lock(g_threads_mutex);
            places.clear();
            contexts.clear();
            for (const ThreadRecord& record : g_threads) {
                OSThread* thread = thread_at(rdram, record.os_thread);
                ThreadPlace place;
                place.os_thread = record.os_thread;
                place.id = thread->id;
                place.queue = to_address(thread->queue);
                place.ra = static_cast<uint32_t>(record.ctx->r31);
                if (record.os_thread != caller && !is_idle(place, thread->priority) &&
                    (place.queue == 0 || place.queue == to_address(ultramodern::running_queue))) {
                    return false;
                }
                places.push_back(place);
                contexts.push_back(record.ctx);
            }
            return !places.empty();
        }

        // The patch functions the graphics thread is inside at the state point, outermost last
        // (patches/savestate.c, the patched Graph_TaskSet00 in fixes/rcp_watchdog.c, the patched
        // Graph_Update in frame_setup.c). A restored thread carries on in them with the registers the
        // saving build's instructions left, so a state of another build is restored only while each is
        // the same code in both.
        struct ChainFunction {
            const char* name;
            uint64_t id;
        };
        constexpr ChainFunction STATE_POINT_CHAIN[] = {
            { "SaveState_Point", oot::patch_layout::id_of("SaveState_Point") },
            { "Graph_TaskSet00", oot::patch_layout::id_of("Graph_TaskSet00") },
            { "Graph_Update", oot::patch_layout::id_of("Graph_Update") },
        };

        // Where a thread waits, through each build's layout: two patch addresses are the same place
        // when they lie in the same function; anything else (the game's own code, which never moves)
        // only when it is the same address. `from` is null when the layouts are the same.
        bool same_place(uint32_t saved, uint32_t live, const oot::patch_layout::Layout* from) {
            if (from == nullptr) {
                return saved == live;
            }
            const oot::patch_layout::Entry* was = oot::patch_layout::function_at(*from, saved);
            const oot::patch_layout::Entry* is = oot::patch_layout::function_at(oot::patch_layout::current(), live);
            if (was != nullptr || is != nullptr) {
                return was != nullptr && is != nullptr && was->id == is->id;
            }
            return saved == live;
        }

        // A state of another build carries on only where this build's code is the code it was taken
        // in: the state point's own functions, and the patch function each parked thread waits in.
        bool code_matches(const State& state, std::string& why) {
            const oot::patch_layout::Layout& now = oot::patch_layout::current();
            if (state.layout == now) {
                return true;
            }
            std::vector<uint64_t> ids;
            for (const ChainFunction& f : STATE_POINT_CHAIN) {
                ids.push_back(f.id);
            }
            for (const ThreadPlace& place : state.places) {
                if (const oot::patch_layout::Entry* f = oot::patch_layout::function_at(state.layout, place.ra)) {
                    ids.push_back(f->id);
                }
            }
            for (const uint64_t id : ids) {
                const oot::patch_layout::Entry* was = state.layout.find(id);
                const oot::patch_layout::Entry* is = now.find(id);
                if (was == nullptr && is == nullptr) {
                    continue;   // the game's own code in both
                }
                if (was == nullptr || is == nullptr || was->kind != oot::patch_layout::Kind::Code ||
                    is->kind != oot::patch_layout::Kind::Code || was->code != is->code) {
                    char which[40];
                    std::snprintf(which, sizeof(which), "function %016llX", static_cast<unsigned long long>(id));
                    for (const ChainFunction& f : STATE_POINT_CHAIN) {
                        if (f.id == id) {
                            std::snprintf(which, sizeof(which), "%s", f.name);
                        }
                    }
                    why = std::string("the code a thread carries on in changed in this version (") + which + ")";
                    return false;
                }
            }
            return true;
        }

        // A restore may happen when every thread is the one the state holds and each is parked where it
        // was: the same queue, waited on from the same place.
        bool places_match(const std::vector<ThreadPlace>& saved, const std::vector<ThreadPlace>& live, uint32_t caller,
                          const oot::patch_layout::Layout* from = nullptr) {
            if (saved.size() != live.size()) {
                return false;
            }
            for (size_t i = 0; i < saved.size(); ++i) {
                const ThreadPlace& s = saved[i];
                const ThreadPlace& l = live[i];
                if (s.os_thread != l.os_thread || s.id != l.id || s.queue != l.queue) {
                    return false;
                }
                const bool idle = s.queue == to_address(ultramodern::running_queue);
                if (s.os_thread != caller && !idle && !same_place(s.ra, l.ra, from)) {
                    return false;
                }
            }
            return true;
        }

        // A thread's registers put back, all but f_odd, which points into the record itself.
        void put_registers(recomp_context& live, const recomp_context& saved) {
            uint32_t* const f_odd = live.f_odd;
            live = saved;
            live.f_odd = f_odd;
        }

        void capture(uint8_t* rdram, const std::vector<ThreadPlace>& places, const std::vector<recomp_context*>& contexts,
                     recomp_context* caller_ctx, uint32_t caller, int slot) {
            auto state = std::make_unique<State>();
            state->low.assign(rdram, rdram + LOW_SIZE);
            state->high.assign(rdram + (HIGH_START - LOW_START), rdram + (HIGH_START - LOW_START) + HIGH_SIZE);
            state->places = places;
            state->contexts.reserve(contexts.size());
            for (size_t i = 0; i < contexts.size(); ++i) {
                state->contexts.push_back(places[i].os_thread == caller ? *caller_ctx : *contexts[i]);
            }
            state->time = osGetTime();
            state->framebuffer = to_address(osViGetCurrentFramebuffer());
            state->layout = oot::patch_layout::current();
            std::fprintf(stderr, "SAVESTATE_CAPTURED %d (%zu threads)\n", slot, places.size());

            // Written off the game thread: deflating and writing take longer than a frame.
            const std::filesystem::path path = oot::moments::slot_file(slot, ".state");
            g_writes.fetch_add(1, std::memory_order_acq_rel);
            std::thread([state = std::move(state), path, slot] {
                state->moment_crc = moment_crc(slot);
                std::string why;
                if (oot::savestate::file::write(path, *state, why)) {
                    std::error_code ec;
                    std::fprintf(stderr, "SAVESTATE_WRITTEN %d %llu\n", slot,
                                 static_cast<unsigned long long>(std::filesystem::file_size(path, ec)));
                }
                else {
                    std::fprintf(stderr, "SAVESTATE_REFUSED slot %d: %s\n", slot, why.c_str());
                }
                g_writes.fetch_sub(1, std::memory_order_acq_rel);
            }).detach();
        }

        // THE GAME'S MEMORY THAT HOLDS ADDRESSES INTO PATCH MEMORY, where the carry moves an address inside
        // a value as well as a start (patch_layout.cpp, THE ADDRESSES). Elsewhere a word can be an overlay's
        // link address, a texel or a color with the same number. Found on 14 states of three builds
        // (2026-12-17) as every place an address inside a value or the pools is live at the state point;
        // the rest of the game's addresses into the pools (a view's matrices, the skybox's) are made again
        // each frame before they are read. Addresses from OoTRecompSyms/oot.ntsc-1.0.datasyms.toml, offsets
        // and sizes from the decompilation (main.c, sched.h).
        constexpr uint32_t G_GRAPH_STACK = 0x8011DD98;   // sGraphStack, 0x1800 bytes
        constexpr uint32_t G_SCHEDULER = 0x8011D2A8;     // gScheduler
        constexpr oot::patch_layout::GameRegion KNOWN_ADDRESSES[] = {
            // The graphics thread's stack, which holds the graphics context (Graph_ThreadEntry's own) and
            // with it the frame being built: its display lists' places in the pools and its task.
            { G_GRAPH_STACK, G_GRAPH_STACK + 0x1800 },
            // The scheduler's frame records, curBuf, pendingSwapBuf1 and pendingSwapBuf2 (0x240 to 0x24B):
            // the patched Graph_TaskSet00's own three, in patch memory. Left naming the old build's, they
            // held every new frame for a swap that never came (the owner's black screen of 2026-12-17).
            { G_SCHEDULER + 0x240, G_SCHEDULER + 0x24C },
        };

        // Each word of the game's memory the carry moved: where it is and what it pointed at before and
        // after, so a word that was not an address can be found.
        void print_game_moves(std::FILE* out, const oot::patch_layout::Carried& carried) {
            for (const oot::patch_layout::GameMove& m : carried.game) {
                std::fprintf(out, "[savestate] game memory %08X: %08X -> %08X\n", m.at, m.was, m.now);
            }
        }

        // A state of another build, carried into this one's patch layout (patch_layout.h): this build's
        // code and constants stay, every patch value goes to its place, every address to what it named.
        void carry_across(uint8_t* rdram, State& state) {
            uint8_t* const high = rdram + (HIGH_START - LOW_START);
            std::vector<uint8_t> carried_high(high, high + HIGH_SIZE);
            const oot::patch_layout::Carried carried =
                oot::patch_layout::carry(state.layout, oot::patch_layout::current(), state.high, carried_high, state.low,
                                         state.contexts, KNOWN_ADDRESSES);
            state.high = std::move(carried_high);
            std::fprintf(stderr, "[savestate] carried from the build of %llu bytes, CRC %08X: %d values, %d new to this build, %d addresses moved\n",
                         static_cast<unsigned long long>(state.program_size), state.program_crc, carried.values, carried.kept,
                         carried.pointers);
            for (const uint64_t id : carried.resized) {
                std::fprintf(stderr, "[savestate] value %016llX changed size: the bytes both versions share were carried\n",
                             static_cast<unsigned long long>(id));
            }
            print_game_moves(stderr, carried);
        }

        void restore(uint8_t* rdram, State& state, const std::vector<recomp_context*>& contexts,
                     recomp_context* caller_ctx, uint32_t caller) {
            // The runtime's own pointer to each thread's native context lives inside the thread's record
            // in game memory. Read the live ones first: in a fresh session the state's are stale.
            std::vector<UltraThreadContext*> live_contexts;
            live_contexts.reserve(state.places.size());
            for (const ThreadPlace& place : state.places) {
                live_contexts.push_back(thread_at(rdram, place.os_thread)->context);
            }

            // The code room is always this build's, even from a state of the same layout: a constant can
            // change its value and keep its place.
            if (state.layout == oot::patch_layout::current()) {
                const size_t code = state.layout.bounds.data_start - HIGH_START;
                std::memcpy(state.high.data(), rdram + (HIGH_START - LOW_START), code);
            }
            else {
                carry_across(rdram, state);
            }

            std::memcpy(rdram, state.low.data(), LOW_SIZE);
            std::memcpy(rdram + (HIGH_START - LOW_START), state.high.data(), HIGH_SIZE);

            for (size_t i = 0; i < state.places.size(); ++i) {
                const ThreadPlace& place = state.places[i];
                thread_at(rdram, place.os_thread)->context = live_contexts[i];
                if (place.queue == to_address(ultramodern::running_queue) && place.os_thread != caller) {
                    continue;   // idle
                }
                put_registers(place.os_thread == caller ? *caller_ctx : *contexts[i], state.contexts[i]);
            }

            osSetTime(state.time);
            osViSwapBuffer(rdram, static_cast<PTR(void)>(state.framebuffer));

            // What follows the game outside its memory starts over from the restored frame.
            oot::camera_cuts::forget();
            oot::game_state::take_pending_day_time();
            oot::boot::clear_queued_sound();
            g_rebuild.store(true, std::memory_order_release);
            std::fprintf(stderr, "SAVESTATE_RESTORED\n");
            oot::moments::notice("State restored");
        }

    } // namespace

    void on_thread_start(uint8_t* rdram, recomp_context* ctx) {
        (void)rdram;
        const uint32_t os_thread = to_address(ultramodern::this_thread());
        std::lock_guard<std::mutex> lock(g_threads_mutex);
        for (const ThreadRecord& record : g_threads) {
            if (record.os_thread == os_thread) {
                std::fprintf(stderr, "[savestate] thread 0x%08X started twice; its first record is kept\n", os_thread);
                return;
            }
        }
        g_threads.push_back({ os_thread, ctx });
        std::fprintf(stderr, "[savestate] game thread %d at 0x%08X\n", thread_at(rdram, os_thread)->id, os_thread);
    }

    int point(uint8_t* rdram, recomp_context* ctx, bool game_quiet) {
        const int capture_slot = g_capture_slot.load(std::memory_order_acquire);
        bool restore_wanted = false;
        {
            std::lock_guard<std::mutex> lock(g_staged_mutex);
            restore_wanted = (g_staged != nullptr);
        }
        if (capture_slot == NO_SLOT && !restore_wanted) {
            return 0;
        }

        const uint32_t caller = to_address(ultramodern::this_thread());
        std::vector<ThreadPlace> places;
        std::vector<recomp_context*> contexts;
        const bool quiet = game_quiet && !oot::shots::photo() && read_places(rdram, caller, places, contexts);

        if (restore_wanted) {
            std::unique_ptr<State> staged;
            {
                std::lock_guard<std::mutex> lock(g_staged_mutex);
                if (g_staged == nullptr) {
                    return 0;
                }
                const oot::patch_layout::Layout* from =
                    g_staged->layout == oot::patch_layout::current() ? nullptr : &g_staged->layout;
                if (quiet && places_match(g_staged->places, places, caller, from)) {
                    staged = std::move(g_staged);
                    g_staged_slot = NO_SLOT;
                }
                else if (++g_restore_waited > WAIT_POINTS) {
                    std::fprintf(stderr, "SAVESTATE_REFUSED slot %d: no frame came where every thread was where the state has it\n",
                                 g_staged_slot);
                    g_staged.reset();
                    g_staged_slot = NO_SLOT;
                    oot::moments::notice("The state could not be restored here");
                }
            }
            if (staged != nullptr) {
                restore(rdram, *staged, contexts, ctx, caller);
                ctx->r2 = 2;
                return 2;
            }
            return 0;
        }

        if (quiet) {
            g_capture_slot.store(NO_SLOT, std::memory_order_release);
            capture(rdram, places, contexts, ctx, caller, capture_slot);
            return 1;
        }
        if (g_capture_waited.fetch_add(1, std::memory_order_relaxed) + 1 > WAIT_POINTS) {
            g_capture_slot.store(NO_SLOT, std::memory_order_release);
            std::fprintf(stderr, "SAVESTATE_REFUSED slot %d: no quiet frame came; the slot keeps its moment alone\n", capture_slot);
        }
        return 0;
    }

    void request_capture(int slot) {
        g_capture_waited.store(0, std::memory_order_relaxed);
        g_capture_slot.store(slot, std::memory_order_release);
    }

    bool stage_restore(const std::filesystem::path& file, int slot, std::string& why) {
        auto state = std::make_unique<State>();
        if (!oot::savestate::file::read(file, *state, why)) {
            return false;
        }
        if (state->moment_crc == 0 || state->moment_crc != moment_crc(slot)) {
            why = "the state belongs to an earlier save in this slot";
            return false;
        }
        if (!code_matches(*state, why)) {
            return false;
        }
        std::lock_guard<std::mutex> lock(g_staged_mutex);
        g_staged = std::move(state);
        g_staged_slot = slot;
        g_restore_waited = 0;
        std::fprintf(stderr, "[savestate] restore staged from slot %d\n", slot);
        return true;
    }

    bool matches(const std::filesystem::path& file) {
        State header_only;
        std::string why;
        return oot::savestate::file::read(file, header_only, why, false) && code_matches(header_only, why);
    }

    bool restore_pending() {
        std::lock_guard<std::mutex> lock(g_staged_mutex);
        return g_staged != nullptr;
    }

    bool busy() {
        return g_capture_slot.load(std::memory_order_acquire) != NO_SLOT || g_writes.load(std::memory_order_acquire) > 0;
    }

    bool take_rebuild() {
        return g_rebuild.exchange(false, std::memory_order_acq_rel);
    }
    int check_file(const std::filesystem::path& file) {
        State state;
        std::string why;
        if (!oot::savestate::file::read(file, state, why, true) || !code_matches(state, why)) {
            std::printf("SAVESTATE_CHECK_REFUSED %s\n", why.c_str());
            return 1;
        }
        if (state.layout == oot::patch_layout::current()) {
            std::printf("SAVESTATE_CHECK_OK this build's own layout\n");
            return 0;
        }
        std::vector<uint8_t> high(HIGH_SIZE, 0);
        const oot::patch_layout::Carried carried =
            oot::patch_layout::carry(state.layout, oot::patch_layout::current(), state.high, high, state.low, state.contexts,
                                     KNOWN_ADDRESSES);
        std::printf("SAVESTATE_CHECK_OK carried from the build of CRC %08X: %d values, %d new to this build, %zu resized, %d addresses moved, %zu of them in the game's memory\n",
                    state.program_crc, carried.values, carried.kept, carried.resized.size(), carried.pointers,
                    carried.game.size());
        print_game_moves(stdout, carried);
        return 0;
    }

    int selftest() {
        int checks = 0;
        int failures = 0;
        const auto expect = [&](bool ok, const char* what) {
            ++checks;
            if (!ok) {
                ++failures;
                std::fprintf(stderr, "SAVESTATE_SELFTEST_FAILED: %s\n", what);
            }
        };
        const uint32_t run = to_address(ultramodern::running_queue);

        // The match test.
        const std::vector<ThreadPlace> saved = {
            { 0x80001000u, 4, 0, 0x80002000u },            // the caller, running
            { 0x80001100u, 5, 0x80003000u, 0x80004000u },  // parked
            { 0x80001200u, 1, run, 0x80005000u },          // idle
        };
        std::vector<ThreadPlace> live = saved;
        expect(places_match(saved, live, 0x80001000u), "the same places do not match");
        live[0].ra = 0x80009999u;
        live[2].ra = 0x80009999u;
        expect(places_match(saved, live, 0x80001000u), "the caller's or idle's return address refused a match");
        live = saved;
        live[1].ra = 0x80009999u;
        expect(!places_match(saved, live, 0x80001000u), "a thread parked from another place matched");
        live = saved;
        live[1].queue = 0x80003100u;
        expect(!places_match(saved, live, 0x80001000u), "a thread parked on another queue matched");
        live = saved;
        live.pop_back();
        expect(!places_match(saved, live, 0x80001000u), "a missing thread matched");

        // Registers put back keep f_odd.
        recomp_context a{};
        a.f_odd = &a.f0.u32h;
        recomp_context b{};
        b.r29 = 0x12345678u;
        b.r31 = 0x80001234u;
        b.f_odd = nullptr;
        put_registers(a, b);
        expect(a.r29 == 0x12345678u && a.r31 == 0x80001234u, "registers were not put back");
        expect(a.f_odd == &a.f0.u32h, "f_odd was overwritten");

        // The file: a round trip, then each refusal.
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "oot-recompiled-savestate-selftest";
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::filesystem::path path = dir / "1.state";

        State state;
        state.low.resize(LOW_SIZE);
        state.high.resize(HIGH_SIZE);
        std::mt19937 random(1234);
        for (size_t i = 0; i < 65536; ++i) {
            state.low[random() % LOW_SIZE] = static_cast<uint8_t>(random());
            state.high[random() % HIGH_SIZE] = static_cast<uint8_t>(random());
        }
        state.places = saved;
        state.contexts.resize(saved.size());
        state.contexts[1].r31 = 0x80004000u;
        state.time = 0x0123456789ull;
        state.framebuffer = 0x80400000u;
        state.moment_crc = 0x13572468u;
        state.layout = oot::patch_layout::current();
        const oot::savestate::file::Identity me{ 1000, 0xABCDEF01u, 0x9C427099CC30D135ull };
        std::string why;
        expect(oot::savestate::file::write_as(path, state, me, why), "a state could not be written");

        State back;
        expect(oot::savestate::file::read_as(path, back, me, why, true), "a state could not be read back");
        expect(back.low == state.low && back.high == state.high, "the memory did not come back byte for byte");
        expect(back.places.size() == 3 && back.places[1].queue == saved[1].queue && back.places[1].ra == saved[1].ra,
               "the thread places did not come back");
        expect(back.contexts.size() == 3 && back.contexts[1].r31 == 0x80004000u, "the registers did not come back");
        expect(back.time == state.time && back.framebuffer == state.framebuffer, "the clock or the picture did not come back");
        expect(back.moment_crc == state.moment_crc, "the moment the state was taken with did not come back");
        expect(back.layout == state.layout, "the patch layout did not come back");

        // ANOTHER BUILD IS READ (phase 222): only the ROM and the compatibility number refuse a state.
        oot::savestate::file::Identity other = me;
        other.program_crc ^= 1u;
        other.program_size += 4;
        expect(oot::savestate::file::read_as(path, back, other, why, false), "a state of another program file was refused");
        other = me;
        other.rom_hash ^= 1u;
        expect(!oot::savestate::file::read_as(path, back, other, why, false), "a state of another ROM was read");
        other = me;
        other.compat += 1;
        expect(!oot::savestate::file::read_as(path, back, other, why, false), "a state of another compatibility was read");

        // Where a thread waits, across layouts: by the name of the patch function, or the same game address.
        expect(code_matches(state, why), "a state of this very layout was refused");
        oot::patch_layout::Layout moved = oot::patch_layout::current();
        for (oot::patch_layout::Entry& e : moved.entries) {
            if (e.kind == oot::patch_layout::Kind::Code) {
                e.address += 0x10;   // the code room shifted, the same code
            }
        }
        const oot::patch_layout::Entry* point_was = moved.find(oot::patch_layout::id_of("SaveState_Point"));
        const oot::patch_layout::Entry* point_now = oot::patch_layout::current().find(oot::patch_layout::id_of("SaveState_Point"));
        const oot::patch_layout::Entry* submit_now = oot::patch_layout::current().find(oot::patch_layout::id_of("Graph_TaskSet00"));
        expect(point_was != nullptr && point_now != nullptr && submit_now != nullptr &&
                   same_place(point_was->address + 8, point_now->address + 8, &moved) &&
                   !same_place(point_was->address + 8, submit_now->address + 8, &moved) &&
                   same_place(0x80001234u, 0x80001234u, &moved) && !same_place(0x80001234u, 0x80001238u, &moved),
               "a waiting place was not followed across layouts");
        State across = state;
        across.layout = moved;
        expect(code_matches(across, why), "a state whose code only moved was refused");
        for (oot::patch_layout::Entry& e : across.layout.entries) {
            if (e.id == oot::patch_layout::id_of("Graph_TaskSet00")) {
                e.code ^= 1u;
            }
        }
        expect(!code_matches(across, why) && why.find("Graph_TaskSet00") != std::string::npos,
               "a state whose state point code changed was accepted");

        expect(oot::patch_layout::selftest() == 0, "the patch layout's own test failed");

        std::vector<char> bytes;
        {
            std::ifstream in(path, std::ios::binary);
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        const auto rewrite = [&](const std::vector<char>& data) {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(data.data(), static_cast<std::streamsize>(data.size()));
        };
        std::vector<char> damaged = bytes;
        damaged[damaged.size() / 2] ^= 0x55;
        rewrite(damaged);
        expect(!oot::savestate::file::read_as(path, back, me, why, true), "a damaged state was read");
        std::vector<char> short_file(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(bytes.size() / 3));
        rewrite(short_file);
        expect(!oot::savestate::file::read_as(path, back, me, why, true), "a truncated state was read");
        std::vector<char> wrong = bytes;
        wrong[0] = 'X';
        rewrite(wrong);
        expect(!oot::savestate::file::read_as(path, back, me, why, true), "a file with the wrong magic was read");

        std::filesystem::remove_all(dir, ec);
        if (failures != 0) {
            return 1;
        }
        std::printf("SAVESTATE_SELFTEST_OK %d checks\n", checks);
        return 0;
    }

} // namespace oot::savestate
