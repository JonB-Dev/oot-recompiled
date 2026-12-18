#pragma once

// THE PATCH LAYOUT (the true save states plan, phase 222; the owner, 2026-12-17: "save states are NOT
// being retained as save states the whole time", then "Across every build").
//
// A save state holds patch memory, and the game's memory and the threads' registers point into it, so
// a state is only as good as the layout it was taken with. Every state carries that layout: each patch
// function's and value's identity, kind, address and size, as tools/patch_layout.py reads them out of
// patches.elf at build time. A state of another layout is carried into this one by identity: each
// value to its new place, each address to what it named, and a value whose size changed keeps the
// bytes both sizes share (the owner: "i dont ever want size of a save state to cause a failuer").
//
// AN IDENTITY IS A HASH OF THE NAME, NEVER THE NAME. Patched game functions keep the decompilation's
// names, and some of those are names this program never carries (CLAUDE.md, "A SHAPE is not a NAME"),
// so neither the program nor a state file holds one: both sides hash the name the same way.

#include "recomp.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace oot::patch_layout {

    enum class Kind : uint8_t { Code, Constant, Data };

    // FNV-1a over the name's bytes, as tools/patch_layout.py computes it. A file's private names are
    // qualified with the file ("gfx_pools.c/sCount") before hashing, so two files' values stay apart.
    constexpr uint64_t id_of(std::string_view name) {
        uint64_t value = 0xCBF29CE484222325ull;
        for (const char c : name) {
            value = (value ^ static_cast<uint8_t>(c)) * 0x100000001B3ull;
        }
        return value;
    }

    // One patch function or value. A function carries a fingerprint of its instructions with every
    // relocated word blanked: equal in two builds when its own code is.
    struct Entry {
        uint64_t id = 0;
        uint32_t address = 0;
        uint32_t size = 0;
        Kind kind = Kind::Data;
        uint64_t code = 0;

        bool operator==(const Entry&) const = default;
    };

    // The code room's start, the data's start and end, and the end of the pools (patches.ld).
    struct Bounds {
        uint32_t code_start = 0;
        uint32_t data_start = 0;
        uint32_t data_end = 0;
        uint32_t pools_end = 0;

        bool operator==(const Bounds&) const = default;
    };

    struct Layout {
        Bounds bounds;
        std::vector<Entry> entries;   // sorted by address

        bool operator==(const Layout&) const = default;
        const Entry* find(uint64_t id) const;
    };

    // This build's layout, from the generated header.
    const Layout& current();

    // The layout as bytes in a state file, and back. parse refuses anything malformed.
    std::vector<uint8_t> serialize(const Layout& layout);
    bool parse(const uint8_t* data, size_t size, Layout& layout);

    // The function a code address lies in, or null when the address is outside the layout's code.
    const Entry* function_at(const Layout& layout, uint32_t address);

    // A word of the game's memory the carry moved.
    struct GameMove {
        uint32_t at = 0;
        uint32_t was = 0;
        uint32_t now = 0;
    };

    // A stretch of the game's memory, [start, end), whose words are known to be addresses.
    struct GameRegion {
        uint32_t start = 0;
        uint32_t end = 0;
    };

    // What a carry did, for the log.
    struct Carried {
        int values = 0;                  // patch values carried to their place
        std::vector<uint64_t> resized;   // carried as far as their two sizes share
        int kept = 0;                    // new to this build: its own value kept
        int pointers = 0;                // addresses moved to where what they named now is
        std::vector<GameMove> game;      // of those, each one in the game's memory
    };

    // Carries a state of layout `from` into layout `to`. `high` holds this build's patch memory on the
    // way in (the code room and any value new to it stay so) and the state's carried into it on the way
    // out; `old_high` is the state's patch memory; `low` (the game's memory) and `contexts` are the
    // state's, their addresses moved in place. In the game's memory an address inside a value moves only
    // within `addresses`; elsewhere only an exact start does. Memory is the runtime's: a word at an
    // aligned address reads as a native 32 bit value, a byte at address A sits at offset A ^ 3.
    Carried carry(const Layout& from, const Layout& to, const std::vector<uint8_t>& old_high, std::vector<uint8_t>& high,
                  std::vector<uint8_t>& low, std::vector<recomp_context>& contexts, std::span<const GameRegion> addresses);

    // The unit test (--savestate-selftest runs it): the generated layout's own shape, a round trip
    // through bytes, and each kind of carry on synthetic layouts.
    int selftest();

} // namespace oot::patch_layout
