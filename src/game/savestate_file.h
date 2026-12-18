// A save state's file, `<slot>.state` beside the slot's Moment (savestates-design.md section 4).
//
// A STATE FILE IS RESTRICTED (security/pre-app.md of the save states plan): it holds the game's whole
// memory, which is mostly the game's own code and data loaded from the player's ROM. It is written to
// the player's own Moments folder and nowhere else, and it is read as hostile input: every size is
// checked against fixed limits before anything is allocated, the inflated body must be exactly the
// size the header and the fixed memory ranges say, a CRC32 covers the whole, and the ROM and the save
// state compatibility number must be this program's before a byte reaches the game.
#pragma once

#include "game/savestate.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace oot::savestate::file {

    // WHAT A STATE DEPENDS ON, AND NOTHING MORE (the true save states plan, phase 222): the ROM's hash
    // and COMPAT, which changes only when what a state holds or how it is put back changes. A state of
    // another build is carried across by its patch layout (patch_layout.h); the program file's size and
    // CRC32 are written for the log and never compared, since until 2026-12-17 every new build retired
    // every state (the owner: "save states are NOT being retained as save states the whole time").
    constexpr uint32_t COMPAT = 1;

    struct Identity {
        uint64_t program_size = 0;
        uint32_t program_crc = 0;
        uint64_t rom_hash = 0;
        uint32_t compat = COMPAT;

        bool operator==(const Identity&) const = default;
    };

    // This program's identity, read once (the first call reads the program file).
    const Identity& current();

    bool write(const std::filesystem::path& path, const State& state, std::string& why);

    // With `body` false only the header and the thread table are read and checked, for a slot list.
    bool read(const std::filesystem::path& path, State& state, std::string& why, bool body = true);

    // The same against a given identity, for the self-test.
    bool write_as(const std::filesystem::path& path, const State& state, const Identity& identity, std::string& why);
    bool read_as(const std::filesystem::path& path, State& state, const Identity& identity, std::string& why, bool body);

} // namespace oot::savestate::file
