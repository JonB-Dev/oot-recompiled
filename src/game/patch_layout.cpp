#include "game/patch_layout.h"

#include "game/savestate.h"

#include "patch_layout_generated.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include <unordered_map>

namespace oot::patch_layout {

    namespace {

        constexpr char MAGIC[4] = { 'P', 'L', 'A', 'Y' };
        constexpr uint32_t VERSION = 1;
        constexpr uint32_t MAX_ENTRIES = 65536;

        using savestate::HIGH_SIZE;
        using savestate::HIGH_START;
        using savestate::LOW_SIZE;
        using savestate::LOW_START;

        // Every general register but r0, which is always zero.
        constexpr gpr recomp_context::* REGISTERS[] = {
            &recomp_context::r1,  &recomp_context::r2,  &recomp_context::r3,  &recomp_context::r4,
            &recomp_context::r5,  &recomp_context::r6,  &recomp_context::r7,  &recomp_context::r8,
            &recomp_context::r9,  &recomp_context::r10, &recomp_context::r11, &recomp_context::r12,
            &recomp_context::r13, &recomp_context::r14, &recomp_context::r15, &recomp_context::r16,
            &recomp_context::r17, &recomp_context::r18, &recomp_context::r19, &recomp_context::r20,
            &recomp_context::r21, &recomp_context::r22, &recomp_context::r23, &recomp_context::r24,
            &recomp_context::r25, &recomp_context::r26, &recomp_context::r27, &recomp_context::r28,
            &recomp_context::r29, &recomp_context::r30, &recomp_context::r31,
        };

        template <typename T>
        void put(std::vector<uint8_t>& out, const T& value) {
            const uint8_t* p = reinterpret_cast<const uint8_t*>(&value);
            out.insert(out.end(), p, p + sizeof(T));
        }

        template <typename T>
        bool take(const uint8_t*& p, const uint8_t* end, T& value) {
            if (static_cast<size_t>(end - p) < sizeof(T)) {
                return false;
            }
            std::memcpy(&value, p, sizeof(T));
            p += sizeof(T);
            return true;
        }

        uint32_t word(const std::vector<uint8_t>& memory, size_t offset) {
            uint32_t value = 0;
            std::memcpy(&value, memory.data() + offset, sizeof(value));
            return value;
        }

        void set_word(std::vector<uint8_t>& memory, size_t offset, uint32_t value) {
            std::memcpy(memory.data() + offset, &value, sizeof(value));
        }

        bool in_high(uint32_t address, uint32_t size) {
            return address >= HIGH_START && size <= HIGH_SIZE && address - HIGH_START <= HIGH_SIZE - size;
        }

        // A value copied byte by byte from its place in one image to its place in another: the bytes
        // of a word sit reversed in the runtime's memory, so a value that moves by other than a
        // multiple of four cannot be copied as a block.
        void copy_value(const std::vector<uint8_t>& from, uint32_t from_address, std::vector<uint8_t>& to,
                        uint32_t to_address, uint32_t size) {
            for (uint32_t i = 0; i < size; ++i) {
                to[(to_address + i - HIGH_START) ^ 3u] = from[(from_address + i - HIGH_START) ^ 3u];
            }
        }

        // Where each moved function or value now is: its start, and for a constant or a value, any
        // address inside it.
        struct Moves {
            struct Range {
                uint32_t from_start;
                uint32_t from_end;
                uint32_t to_start;
                uint32_t to_size;
            };
            std::unordered_map<uint32_t, uint32_t> starts;
            std::vector<Range> ranges;   // by from_start

            bool empty() const { return starts.empty(); }

            // An address at the start of something that moved; with `inside`, also one inside or one
            // past the end of a constant or a value that moved.
            uint32_t move(uint32_t address, bool inside) const {
                if (const auto it = starts.find(address); it != starts.end()) {
                    return it->second;
                }
                if (!inside) {
                    return address;
                }
                auto it = std::upper_bound(ranges.begin(), ranges.end(), address,
                                           [](uint32_t a, const Range& r) { return a < r.from_start; });
                if (it == ranges.begin()) {
                    return address;
                }
                --it;
                const uint32_t offset = address - it->from_start;
                if (address > it->from_end || offset > it->to_size) {
                    return address;
                }
                return it->to_start + offset;
            }
        };

        Moves moves_between(const Layout& from, const Layout& to) {
            Moves moves;
            for (const Entry& e : from.entries) {
                const Entry* now = to.find(e.id);
                if (now == nullptr || now->kind != e.kind || now->address == e.address) {
                    continue;
                }
                moves.starts.emplace(e.address, now->address);
                if (e.kind != Kind::Code) {
                    moves.ranges.push_back({ e.address, e.address + e.size, now->address, now->size });
                }
            }
            std::sort(moves.ranges.begin(), moves.ranges.end(),
                      [](const Moves::Range& a, const Moves::Range& b) { return a.from_start < b.from_start; });
            return moves;
        }

        bool same_data(const Layout& from, const Layout& to) {
            const auto data = [](const Layout& layout) {
                std::vector<const Entry*> out;
                for (const Entry& e : layout.entries) {
                    if (e.kind == Kind::Data) {
                        out.push_back(&e);
                    }
                }
                return out;
            };
            const std::vector<const Entry*> a = data(from);
            const std::vector<const Entry*> b = data(to);
            return from.bounds.data_start == to.bounds.data_start && a.size() == b.size() &&
                   std::equal(a.begin(), a.end(), b.begin(), [](const Entry* x, const Entry* y) { return *x == *y; });
        }

    } // namespace

    const Entry* Layout::find(uint64_t id) const {
        for (const Entry& e : entries) {
            if (e.id == id) {
                return &e;
            }
        }
        return nullptr;
    }

    const Layout& current() {
        static const Layout layout = [] {
            Layout out;
            out.bounds = generated::BOUNDS;
            out.entries.assign(std::begin(generated::ENTRIES), std::end(generated::ENTRIES));
            return out;
        }();
        return layout;
    }

    std::vector<uint8_t> serialize(const Layout& layout) {
        std::vector<uint8_t> out;
        out.insert(out.end(), std::begin(MAGIC), std::end(MAGIC));
        put(out, VERSION);
        put(out, layout.bounds.code_start);
        put(out, layout.bounds.data_start);
        put(out, layout.bounds.data_end);
        put(out, layout.bounds.pools_end);
        put(out, static_cast<uint32_t>(layout.entries.size()));
        for (const Entry& e : layout.entries) {
            put(out, static_cast<uint8_t>(e.kind));
            put(out, e.id);
            put(out, e.address);
            put(out, e.size);
            put(out, e.code);
        }
        return out;
    }

    bool parse(const uint8_t* data, size_t size, Layout& layout) {
        const uint8_t* p = data;
        const uint8_t* const end = data + size;
        char magic[4] = {};
        uint32_t version = 0;
        uint32_t count = 0;
        Layout out;
        if (!take(p, end, magic) || std::memcmp(magic, MAGIC, sizeof(MAGIC)) != 0 || !take(p, end, version) ||
            version != VERSION || !take(p, end, out.bounds.code_start) || !take(p, end, out.bounds.data_start) ||
            !take(p, end, out.bounds.data_end) || !take(p, end, out.bounds.pools_end) || !take(p, end, count) ||
            count > MAX_ENTRIES) {
            return false;
        }
        out.entries.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            Entry e;
            uint8_t kind = 0;
            if (!take(p, end, kind) || kind > static_cast<uint8_t>(Kind::Data) || !take(p, end, e.id) ||
                !take(p, end, e.address) || !take(p, end, e.size) || !take(p, end, e.code) || !in_high(e.address, e.size)) {
                return false;
            }
            e.kind = static_cast<Kind>(kind);
            out.entries.push_back(std::move(e));
        }
        if (p != end || !in_high(out.bounds.code_start, 0) || out.bounds.data_start < out.bounds.code_start ||
            out.bounds.data_end < out.bounds.data_start || !in_high(out.bounds.data_start, out.bounds.pools_end - out.bounds.data_start) ||
            out.bounds.pools_end < out.bounds.data_end) {
            return false;
        }
        layout = std::move(out);
        return true;
    }

    const Entry* function_at(const Layout& layout, uint32_t address) {
        if (address < layout.bounds.code_start || address >= layout.bounds.data_start) {
            return nullptr;
        }
        for (const Entry& e : layout.entries) {
            if (e.kind == Kind::Code && address >= e.address && address - e.address < std::max<uint32_t>(e.size, 4)) {
                return &e;
            }
        }
        return nullptr;
    }

    Carried carry(const Layout& from, const Layout& to, const std::vector<uint8_t>& old_high, std::vector<uint8_t>& high,
                  std::vector<uint8_t>& low, std::vector<recomp_context>& contexts, std::span<const GameRegion> addresses) {
        Carried carried;
        if (old_high.size() != HIGH_SIZE || high.size() != HIGH_SIZE || low.size() != LOW_SIZE) {
            return carried;
        }

        // THE VALUES. The code room is never taken from the state: this build's code and constants stay.
        // With the same data layout, the data and the pools come back whole, the bytes between the
        // named values included; otherwise each value goes to its new place by name.
        std::vector<std::pair<uint32_t, uint32_t>> from_state;   // this build's addresses the state filled
        if (same_data(from, to)) {
            const size_t at = to.bounds.data_start - HIGH_START;
            std::copy(old_high.begin() + static_cast<std::ptrdiff_t>(at), old_high.end(),
                      high.begin() + static_cast<std::ptrdiff_t>(at));
            from_state.emplace_back(to.bounds.data_start, to.bounds.pools_end);
            for (const Entry& e : to.entries) {
                carried.values += e.kind == Kind::Data ? 1 : 0;
            }
        }
        else {
            for (const Entry& e : to.entries) {
                if (e.kind != Kind::Data) {
                    continue;
                }
                const Entry* was = from.find(e.id);
                if (was == nullptr || was->kind != Kind::Data) {
                    ++carried.kept;
                    continue;
                }
                const uint32_t shared = std::min(was->size, e.size);
                copy_value(old_high, was->address, high, e.address, shared);
                from_state.emplace_back(e.address, e.address + shared);
                ++carried.values;
                if (was->size != e.size) {
                    carried.resized.push_back(e.id);
                }
            }
        }

        // THE ADDRESSES. What points at something that moved is moved with it: a function by its start,
        // a constant or a value (the pools included) by any address within it, in patch memory and in the
        // registers. In the game's memory only `addresses` are read that way, and everywhere else only an
        // exact start moves. The game's overlay tables and buffers hold numbers that cannot be told from
        // addresses into patch memory: each overlay's link addresses span 0x80800000 to 0x80B87280, and
        // textures, colors and depths fall in that range too. Measured 2026-12-17 on 14 states of the
        // builds before phase 222, whose pools sat at 0x8081C7A0 to 0x809707A0: moving every address
        // inside the pools changed 415 words of the actor overlay table in each, and moving every
        // address inside a value would have changed 42 more. Each word of the game's memory moved is
        // listed for the log.
        const Moves moves = moves_between(from, to);
        if (moves.empty()) {
            return carried;
        }
        const auto patch_address = [&](uint32_t value) {
            return value >= from.bounds.code_start && value <= from.bounds.pools_end;
        };
        const auto known_address = [&](uint32_t at) {
            return std::ranges::any_of(addresses, [at](const GameRegion& r) { return at >= r.start && at < r.end; });
        };
        // Only what came from the state is read as the state's addresses: a value this build kept holds
        // this build's, which can fall inside something of the old layout.
        for (const auto& [start, end] : from_state) {
            for (uint32_t address = (start + 3u) & ~3u; address + 4 <= end; address += 4) {
                const size_t at = address - HIGH_START;
                const uint32_t value = word(high, at);
                if (patch_address(value)) {
                    if (const uint32_t moved = moves.move(value, true); moved != value) {
                        set_word(high, at, moved);
                        ++carried.pointers;
                    }
                }
            }
        }
        for (recomp_context& ctx : contexts) {
            for (gpr recomp_context::* r : REGISTERS) {
                const uint64_t value = ctx.*r;
                const uint32_t address = static_cast<uint32_t>(value);
                if ((value >> 32) == 0xFFFFFFFFull && patch_address(address)) {
                    if (const uint32_t moved = moves.move(address, true); moved != address) {
                        ctx.*r = static_cast<gpr>(static_cast<int64_t>(static_cast<int32_t>(moved)));
                        ++carried.pointers;
                    }
                }
            }
        }
        for (size_t at = 0; at + 4 <= LOW_SIZE; at += 4) {
            const uint32_t value = word(low, at);
            if (patch_address(value)) {
                const uint32_t address = static_cast<uint32_t>(LOW_START + at);
                if (const uint32_t moved = moves.move(value, known_address(address)); moved != value) {
                    set_word(low, at, moved);
                    ++carried.pointers;
                    carried.game.push_back({ address, value, moved });
                }
            }
        }
        return carried;
    }

    int selftest() {
        int failures = 0;
        const auto expect = [&failures](bool ok, const char* what) {
            if (!ok) {
                ++failures;
                std::fprintf(stderr, "PATCH_LAYOUT_SELFTEST_FAILED: %s\n", what);
            }
        };

        // This build's layout, as the tool wrote it: sorted, every identity once, every value in the data
        // room or the pools, every function in the code room.
        const Layout& mine = current();
        std::set<uint64_t> ids;
        bool sorted = true;
        bool placed = true;
        for (size_t i = 0; i < mine.entries.size(); ++i) {
            const Entry& e = mine.entries[i];
            ids.insert(e.id);
            sorted = sorted && (i == 0 || mine.entries[i - 1].address <= e.address);
            const bool in_code = e.address >= mine.bounds.code_start && e.address < mine.bounds.data_start;
            placed = placed && (e.kind == Kind::Data ? !in_code && e.address + e.size <= mine.bounds.pools_end : in_code);
        }
        expect(!mine.entries.empty() && ids.size() == mine.entries.size(), "the layout's identities are not unique");
        expect(sorted, "the layout is not sorted by address");
        expect(placed, "a function or value lies outside its room");
        const Entry* pools = mine.find(id_of("gBiggerGfxPools"));
        expect(pools != nullptr && pools->address >= mine.bounds.data_end, "the pools are not above the data");
        const Entry* point = mine.find(id_of("SaveState_Point"));
        expect(point != nullptr && point->code != 0 && function_at(mine, point->address + 4) == point,
               "the state point is not found by an address inside it");

        // A round trip through bytes, and a short copy refused.
        Layout back;
        const std::vector<uint8_t> bytes = serialize(mine);
        expect(parse(bytes.data(), bytes.size(), back) && back == mine, "the layout did not come back from bytes");
        expect(!parse(bytes.data(), bytes.size() - 1, back), "a cut layout was read");

        // Two synthetic layouts: code and constants moved, data moved, one value grown, one shrunk,
        // one gone, one new.
        // The old pools sit among the data, as in the layout before phase 222; the new ones in the room above.
        Layout from;
        from.bounds = { 0x80801000u, 0x80802000u, 0x80802040u, 0x80802040u };
        from.entries = {
            { id_of("f"), 0x80801000u, 0x40, Kind::Code, 1 },      { id_of("g"), 0x80801040u, 0x40, Kind::Code, 2 },
            { id_of("k"), 0x80801100u, 0x10, Kind::Constant, 0 },  { id_of("a"), 0x80802000u, 8, Kind::Data, 0 },
            { id_of("b"), 0x80802008u, 4, Kind::Data, 0 },         { id_of("grow"), 0x8080200Cu, 4, Kind::Data, 0 },
            { id_of("shrink"), 0x80802010u, 8, Kind::Data, 0 },    { id_of("gone"), 0x80802018u, 4, Kind::Data, 0 },
            { id_of("pool"), 0x80802020u, 0x20, Kind::Data, 0 },
        };
        Layout to;
        to.bounds = { 0x80801000u, 0x80803000u, 0x8080301Cu, 0x80804020u };
        to.entries = {
            { id_of("f"), 0x80801000u, 0x40, Kind::Code, 1 },      { id_of("g"), 0x80801080u, 0x40, Kind::Code, 2 },
            { id_of("k"), 0x80801200u, 0x10, Kind::Constant, 0 },  { id_of("a"), 0x80803000u, 8, Kind::Data, 0 },
            { id_of("b"), 0x80803008u, 4, Kind::Data, 0 },         { id_of("grow"), 0x8080300Cu, 8, Kind::Data, 0 },
            { id_of("shrink"), 0x80803014u, 4, Kind::Data, 0 },    { id_of("new"), 0x80803018u, 4, Kind::Data, 0 },
            { id_of("pool"), 0x80804000u, 0x20, Kind::Data, 0 },
        };
        const auto at = [](uint32_t address) { return static_cast<size_t>(address - HIGH_START); };
        const auto low_at = [](uint32_t address) { return static_cast<size_t>(address - LOW_START); };
        const auto byte_of = [](const std::vector<uint8_t>& m, uint32_t address) { return m[(address - HIGH_START) ^ 3u]; };

        std::vector<uint8_t> old_high(HIGH_SIZE, 0);
        std::vector<uint8_t> high(HIGH_SIZE, 0);
        std::vector<uint8_t> low(LOW_SIZE, 0);
        const char text[] = "ABCDEFGH";
        for (uint32_t i = 0; i < 8; ++i) {
            old_high[(0x80802000u + i - HIGH_START) ^ 3u] = static_cast<uint8_t>(text[i]);
        }
        set_word(old_high, at(0x80802008u), 0x80801040u);   // b: the address of g
        set_word(old_high, at(0x8080200Cu), 0x11223344u);   // grow
        set_word(old_high, at(0x80802010u), 0x55667788u);   // shrink, its first word
        set_word(old_high, at(0x80802014u), 0x99AABBCCu);   // shrink, its second
        set_word(high, at(0x80801000u), 0xC0DEC0DEu);       // this build's code
        set_word(high, at(0x80803010u), 0xEEEEEEEEu);       // this build's grown tail
        set_word(high, at(0x80803018u), 0x77777777u);       // new, this build's own
        // The game's memory: starts move anywhere, an address inside something only in a known region.
        set_word(low, low_at(0x80000100u), 0x80801040u);    // the start of g: moves
        set_word(low, low_at(0x80000104u), 0x80801044u);    // inside g: stays
        set_word(low, low_at(0x80000108u), 0x80808080u);    // a gray color: stays
        set_word(low, low_at(0x8000010Cu), 0x80802000u);    // the start of a: moves
        set_word(low, low_at(0x80000110u), 0x80802024u);    // inside the pools: could be an overlay's link address, stays
        set_word(low, low_at(0x80000114u), 0x80802004u);    // inside a: stays
        const GameRegion known[] = { { 0x80000200u, 0x80000210u } };
        set_word(low, low_at(0x80000200u), 0x80802004u);    // known, inside a, as the scheduler's frame records: moves
        set_word(low, low_at(0x80000204u), 0x80802024u);    // known, inside the pools, as the graphics context: moves
        set_word(low, low_at(0x80000208u), 0x80801044u);    // known, inside g: a function moves by its start only
        set_word(low, low_at(0x8000020Cu), 0x80801108u);    // known, inside k: moves
        set_word(low, low_at(0x80000210u), 0x80802004u);    // just past the region, inside a: stays
        set_word(old_high, at(0x80802020u), 0x80802028u);   // the pools pointing into themselves
        set_word(high, at(0x80803020u), 0x80802004u);       // this build's own word that looks like an old address
        std::vector<recomp_context> contexts(1);
        contexts[0].r16 = 0xFFFFFFFF80801104ull;            // inside k
        contexts[0].r17 = 0xFFFFFFFF80802004ull;            // inside a
        contexts[0].r18 = 0x12345678ull;                    // not an address

        const Carried carried = carry(from, to, old_high, high, low, contexts, known);
        bool a_whole = true;
        for (uint32_t i = 0; i < 8; ++i) {
            a_whole = a_whole && byte_of(high, 0x80803000u + i) == static_cast<uint8_t>(text[i]);
        }
        expect(a_whole, "a value that moved did not come with its bytes");
        expect(word(high, at(0x80803008u)) == 0x80801080u, "an address of a moved function in patch memory was not moved");
        expect(word(high, at(0x8080300Cu)) == 0x11223344u && word(high, at(0x80803010u)) == 0xEEEEEEEEu,
               "a grown value did not keep its old bytes and this build's tail");
        expect(word(high, at(0x80803014u)) == 0x55667788u, "a shrunk value did not keep its first bytes");
        expect(word(high, at(0x80803018u)) == 0x77777777u, "a value new to this build lost its own");
        expect(word(high, at(0x80801000u)) == 0xC0DEC0DEu, "the code room was taken from the state");
        expect(carried.resized.size() == 2 && carried.kept == 1 && carried.values == 5, "the carry's count is wrong");
        expect(word(low, low_at(0x80000100u)) == 0x80801080u && word(low, low_at(0x8000010Cu)) == 0x80803000u,
               "a start in the game's memory was not moved");
        expect(word(low, low_at(0x80000110u)) == 0x80802024u && word(low, low_at(0x80000114u)) == 0x80802004u &&
                   word(low, low_at(0x80000210u)) == 0x80802004u,
               "an address inside something in the game's memory was moved outside a known region");
        expect(word(low, low_at(0x80000200u)) == 0x80803004u && word(low, low_at(0x80000204u)) == 0x80804004u &&
                   word(low, low_at(0x8000020Cu)) == 0x80801208u,
               "an address inside a value, the pools or a constant in a known region was not moved");
        expect(word(low, low_at(0x80000208u)) == 0x80801044u, "an address inside a function in a known region was moved");
        expect(carried.game.size() == 5 && carried.game[0].at == 0x80000100u && carried.game[1].at == 0x8000010Cu &&
                   carried.game[2].at == 0x80000200u && carried.game[2].now == 0x80803004u &&
                   carried.game[3].at == 0x80000204u && carried.game[4].at == 0x8000020Cu,
               "the game's memory's moves were not listed as they were made");
        expect(word(high, at(0x80804000u)) == 0x80804008u, "the pools' own addresses were not moved with them");
        expect(word(high, at(0x80803020u)) == 0x80802004u, "a word this build kept was read as the state's");
        expect(word(low, low_at(0x80000104u)) == 0x80801044u, "an inside address in the game's memory was moved");
        expect(word(low, low_at(0x80000108u)) == 0x80808080u, "a gray color in the game's memory was moved");
        expect(contexts[0].r16 == 0xFFFFFFFF80801204ull && contexts[0].r17 == 0xFFFFFFFF80803004ull &&
                   contexts[0].r18 == 0x12345678ull,
               "the registers were not carried");

        // The same layout: the data comes back whole and nothing else moves.
        std::vector<uint8_t> same(HIGH_SIZE, 0);
        set_word(same, at(0x80801000u), 0xC0DEC0DEu);
        set_word(old_high, at(0x8080201Cu), 0x0BADF00Du);   // past every named value
        std::vector<uint8_t> low_same(LOW_SIZE, 0);
        set_word(low_same, low_at(0x80000100u), 0x80801040u);
        std::vector<recomp_context> none;
        const Carried whole = carry(from, from, old_high, same, low_same, none, known);
        expect(word(same, at(0x80802000u)) == word(old_high, at(0x80802000u)) && word(same, at(0x8080201Cu)) == 0x0BADF00Du,
               "the same layout did not bring the data back whole");
        expect(word(same, at(0x80801000u)) == 0xC0DEC0DEu && whole.pointers == 0 &&
                   word(low_same, low_at(0x80000100u)) == 0x80801040u,
               "the same layout moved something");

        return failures == 0 ? 0 : 1;
    }

} // namespace oot::patch_layout
