// SAVE STATES (the true save states plan, .scaffold/savestates/; the owner, 2026-12-16: "the game
// loading it loads it as if it never stopped. everything is EXACTLY as it was upon the save").
//
// A state is the game's whole memory and every game thread's registers, taken and put back at ONE
// call site in the frame loop (patches/savestate.c, SaveState_Point, from the patched
// Graph_TaskSet00) on a frame where every other game thread is parked on a message queue. The
// runtime runs the game's threads one at a time and keeps each thread's registers in one record
// (recomp_context) for the thread's life, so a thread parked at the same call with its registers and
// the memory put back continues exactly as it would have. savestates-design.md has the whole design.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "game/patch_layout.h"
#include "recomp.h"

namespace oot::savestate {

    // The memory a state holds: the game's 8 MB, and the patch memory from librecomp's
    // patch_rdram_start to its mod_rdram_start (every patch's statics and the display list pools).
    // 0x80800000 to 0x80801000 is the runtime's PI handles, written once at boot, left out.
    constexpr uint32_t LOW_START = 0x80000000u;
    constexpr uint32_t LOW_SIZE = 0x00800000u;
    constexpr uint32_t HIGH_START = 0x80801000u;
    constexpr uint32_t HIGH_SIZE = 0x81000000u - HIGH_START;

    // Where one game thread was parked when the state was taken.
    struct ThreadPlace {
        uint32_t os_thread = 0;   // its OSThread, in game memory
        int32_t id = 0;
        uint32_t queue = 0;       // the queue it waits in (OSThread.queue)
        uint32_t ra = 0;          // where the wait was called from
    };

    // One state, as held in memory between capture and restore or between the file and a restore.
    struct State {
        std::vector<uint8_t> low;
        std::vector<uint8_t> high;
        std::vector<ThreadPlace> places;
        std::vector<recomp_context> contexts;   // in the order of places
        uint64_t time = 0;                      // osGetTime at capture
        uint32_t framebuffer = 0;               // the framebuffer the VI showed
        uint32_t moment_crc = 0;                // CRC32 of the slot's moment it was taken with
        oot::patch_layout::Layout layout;       // the patch layout it was taken with
        uint64_t program_size = 0;              // the program that wrote it, for the log only
        uint32_t program_crc = 0;
    };

    // The runtime's thread start hook (game_init.cpp): records the thread and its register record.
    void on_thread_start(uint8_t* rdram, recomp_context* ctx);

    // The patch's one call each frame, from the graphics thread (recomp_api.cpp). `game_quiet` is the
    // patch's half of the test: the scheduler holds no task and the DMA manager no request. Returns
    // 0 when nothing happened, 1 when a state was taken, 2 when one was put back (the caller's own
    // registers are the state's then, its return value 2).
    int point(uint8_t* rdram, recomp_context* ctx, bool game_quiet);

    // A state of the game wanted into `slot`'s file, at the next quiet frame; written off the game
    // thread. A slot's old state file is removed when a new moment is written to it (moments.cpp).
    void request_capture(int slot);

    // Read and check `file`; when it is a state of this build, it is put back at the next quiet frame
    // and this returns true. False with `why` otherwise, the game untouched.
    bool stage_restore(const std::filesystem::path& file, int slot, std::string& why);

    // Whether a state file of this build sits at `file` (read and checked to the header).
    bool matches(const std::filesystem::path& file);

    // A state staged to be put back and not put back yet (the launcher says when a load will happen).
    bool restore_pending();

    // A capture or a write not finished yet (save on quit waits on it).
    bool busy();

    // Once after a restore, for the patched Play_Main: rebuild what follows the game's actors.
    bool take_rebuild();

    // `--savestate-selftest`: the quiet test, capture and restore on fake records, the file's round
    // trip and its refusals, in a scratch folder under the system's temporary folder. 0 when all hold.
    int selftest();

    // --savestate-check: reads one state file as a load would, says whether this build can carry it
    // and what the carry would move, and returns 0 when it can. Touches no game and no file.
    int check_file(const std::filesystem::path& file);

} // namespace oot::savestate
