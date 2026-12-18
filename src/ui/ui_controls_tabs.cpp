// The Controls page's tabs. See ui_controls_tabs.h.

#include "ui/ui_controls_tabs.h"

#include "ui/ui_markup.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace oot::ui::controls::tabs {

    using oot::input::GameInput;

    Group group_of(GameInput input) {
        if (oot::input::is_photo_input(input)) {
            return Group::Photo;
        }
        const unsigned both = oot::input::READ_IN_PLAY | oot::input::READ_IN_PHOTO;
        return oot::input::read_in(input) == both ? Group::Program : Group::Game;
    }

    std::vector<Group> groups(bool pad) {
        std::vector<Group> out{ Group::Game, Group::Program, Group::Photo };
        if (pad) {
            out.push_back(Group::Controller);
        }
        return out;
    }

    Group shown(Group group, bool pad) {
        return (group == Group::Controller && !pad) ? Group::Game : group;
    }

    Group step(Group group, int direction, bool pad) {
        const std::vector<Group> all = groups(pad);
        const int count = static_cast<int>(all.size());
        const auto at = std::find(all.begin(), all.end(), shown(group, pad));
        const int i = static_cast<int>(at - all.begin());
        return all[static_cast<size_t>((i + (direction > 0 ? 1 : count - 1)) % count)];
    }

    const char* name(Group group) {
        switch (group) {
            case Group::Game:       return "In game";
            case Group::Program:    return "Program";
            case Group::Photo:      return "Photo mode";
            case Group::Controller: return "Controller";
        }
        return "";
    }

    const char* column_name(Group group) {
        return group == Group::Game ? "N64 control" : "Control";
    }

    std::string strip_rml(const std::vector<Group>& groups, const std::string& prev_key, const std::string& next_key) {
        const auto key = [](const char* id, const std::string& name) {
            return std::string("<div class=\"tab-key\" id=\"") + id + "\"><div class=\"pr-plate\"><span class=\"pl-l\"></span>"
                   "<span class=\"pl-m\"><span class=\"pr-word\">" + oot::ui::markup::escape(name) +
                   "</span></span><span class=\"pl-r\"></span></div></div>";
        };
        std::string rml = key("ctab-prev", prev_key) + "<div class=\"tab-words\">";
        for (size_t i = 0; i < groups.size(); ++i) {
            rml += "<div class=\"tab\" id=\"ctab-" + std::to_string(i) + "\"><span class=\"tab-word\">" +
                   oot::ui::markup::escape(name(groups[i])) + "</span><div class=\"tab-bar\"></div></div>";
        }
        return rml + "</div>" + key("ctab-next", next_key);
    }

    int next_focus(int focus, int direction, int row_count) {
        std::vector<int> order{ 0, STRIP };
        for (int i = 1; i < row_count; ++i) {
            order.push_back(i);
        }
        const int count = static_cast<int>(order.size());
        const auto here = std::find(order.begin(), order.end(), focus);
        const int at = here == order.end() ? 0 : static_cast<int>(here - order.begin());
        return order[static_cast<size_t>((at + (direction > 0 ? 1 : count - 1)) % count)];
    }

    bool selftest(int& passed) {
        bool ok = true;
        const auto check = [&](bool cond, const char* what) {
            if (cond) ++passed;
            else { std::printf("  controls tabs: %s\n", what); ok = false; }
        };

        check(group_of(GameInput::A) == Group::Game && group_of(GameInput::StickRight) == Group::Game,
              "the game's buttons are on In game");
        check(group_of(GameInput::HudToggle) == Group::Game && group_of(GameInput::FireAim) == Group::Game,
              "the HUD's fading and Fire while aiming are on In game");
        check(group_of(GameInput::Menu) == Group::Program && group_of(GameInput::QuickLoad) == Group::Program &&
              group_of(GameInput::PauseVideo) == Group::Program, "the menu, the quick keys and the video are on Program");
        check(group_of(GameInput::PhotoMode) == Group::Photo && group_of(GameInput::PhotoShot) == Group::Photo,
              "photo mode's switch and camera are on Photo mode");
        bool every_tab_holds_one = true;
        for (const Group g : { Group::Game, Group::Program, Group::Photo }) {
            bool any = false;
            for (int i = 0; i < oot::input::INPUT_COUNT; ++i) {
                any = any || group_of(static_cast<GameInput>(i)) == g;
            }
            every_tab_holds_one = every_tab_holds_one && any;
        }
        check(every_tab_holds_one, "every tab of bindings holds a control");

        check(groups(false) == std::vector<Group>{ Group::Game, Group::Program, Group::Photo },
              "the keyboard has In game, Program and Photo mode");
        check(groups(true).size() == 4 && groups(true).back() == Group::Controller, "a pad adds Controller last");
        check(shown(Group::Controller, false) == Group::Game && shown(Group::Controller, true) == Group::Controller,
              "Controller goes back to In game on the keyboard only");

        check(step(Group::Game, 1, false) == Group::Program && step(Group::Game, -1, false) == Group::Photo,
              "the keyboard's tabs step and wrap at the start");
        check(step(Group::Photo, 1, false) == Group::Game, "the keyboard's last tab wraps to the first");
        check(step(Group::Photo, 1, true) == Group::Controller && step(Group::Controller, 1, true) == Group::Game,
              "a pad's tabs reach Controller and wrap from it");
        check(step(Group::Controller, 1, false) == Group::Program, "a step from a Controller tab the keyboard lacks starts at In game");

        check(std::strcmp(column_name(Group::Game), "N64 control") == 0 && std::strcmp(column_name(Group::Photo), "Control") == 0,
              "the column of names is headed for its tab");
        check(std::strcmp(name(Group::Photo), "Photo mode") == 0 && std::strcmp(name(Group::Controller), "Controller") == 0,
              "the tabs are named");

        const std::string strip = strip_rml(groups(true), "L2", "R2");
        check(strip.find("id=\"ctab-prev\"") < strip.find("id=\"ctab-0\"") && strip.find("id=\"ctab-3\"") < strip.find("id=\"ctab-next\"") &&
              strip.find(">Controller<") != std::string::npos && strip.find(">L2<") != std::string::npos,
              "the strip holds the previous key, the tabs in order, then the next key");
        check(strip_rml({ Group::Game }, "<", "&").find(">&lt;<") != std::string::npos, "a key's name is escaped");

        check(next_focus(0, 1, 5) == STRIP && next_focus(STRIP, 1, 5) == 1, "down from the Device row reaches the strip, then the rows");
        check(next_focus(1, -1, 5) == STRIP && next_focus(STRIP, -1, 5) == 0, "up from the first row reaches the strip, then the Device row");
        check(next_focus(0, -1, 5) == 4 && next_focus(4, 1, 5) == 0, "the order wraps at both ends");
        check(next_focus(0, 1, 1) == STRIP && next_focus(STRIP, 1, 1) == 0, "a page of one row still reaches the strip");
        check(next_focus(9, 1, 5) == STRIP, "a focus no longer on the page starts again from the Device row");
        return ok;
    }

} // namespace oot::ui::controls::tabs
