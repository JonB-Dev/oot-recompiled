#pragma once

#include "main/input_bindings.h"

#include <string>
#include <vector>

// THE CONTROLS PAGE'S TABS (the owner, 2026-12-16: split the page into tabs at the top so a person
// does not scroll through every control; built from the design decision's A, a strip of words,
// design-canvas://c9ead43b-181b-4e8d-b2e3-551c4a72de27). Which tab each control is on, which tabs a
// device has, and how the tabs and the focus move, as pure functions so the interface's headless
// tests hold them (ui/tests/ui_tests_main.cpp). The page's model (ui_controls.h) keeps the tab shown.
namespace oot::ui::controls::tabs {

    enum class Group { Game, Program, Photo, Controller };

    // Photo mode: its switch and its camera. Program: the controls read in play and in photo mode
    // alike (the menu, the quick save and load, the pictures, the video), which is how the program
    // already tells its own from the game's (input_bindings.h, read_in). In game: the rest, the game's
    // buttons with the HUD's fading and Fire while aiming.
    Group group_of(oot::input::GameInput input);

    // The tabs a device shows, in order. The Controller tab only while a pad is the device: its rows
    // (the stick deadzone, gyro aiming, rumble) are a pad's own.
    std::vector<Group> groups(bool pad);

    // The tab a group stands on for this device: the Controller tab, left by a switch to the
    // keyboard, goes back to In game.
    Group shown(Group group, bool pad);

    // L2 and R2, or Page Up and Page Down: the tab before or after, round the ends.
    Group step(Group group, int direction, bool pad);

    const char* name(Group group);

    // The heading over the column of control names: the game's buttons are the N64's.
    const char* column_name(Group group);

    // The strip's markup (controls.rcss): the previous tab's key on its plate, the tabs as words, the
    // next tab's key, with the ids the shell's clicks read (ctab-prev, ctab-<n>, ctab-next). The keys
    // are the prompts' own names for the device in use (prompts.h, TabPrev and TabNext).
    std::string strip_rml(const std::vector<Group>& groups, const std::string& prev_key, const std::string& next_key);

    // THE FOCUS'S ORDER DOWN THE PAGE, as it is drawn: the Device row (row 0), the strip (STRIP),
    // then the other rows in order, round the ends. Up from the first row under the strip reaches it.
    constexpr int STRIP = -1;
    int next_focus(int focus, int direction, int row_count);

    bool selftest(int& passed);

} // namespace oot::ui::controls::tabs
