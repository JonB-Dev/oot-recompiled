#pragma once

// ONE INPUT STREAM FOR THE INTERFACE (the menus plan, phase 90): the pure part, no SDL, no RmlUi,
// so it is tested headless (ui_tests). The SDL glue (ui_input.cpp) feeds it what every device
// holds, every pump; it hands back interface actions, repeating a held direction on the tokens'
// schedule, and it remembers which device spoke last, BY FAMILY, so the prompts can redraw the
// moment a different device is used (the user, 2026-10-12: "must detect in real time so if I
// switch mid menu navigation, it switched the UI to show the proper controls").

#include <cstdint>
#include <functional>
#include <map>

namespace oot::ui::input {

    // Who spoke last. The pad families are SDL's controller types grouped by what is printed on
    // the buttons: a DualShock 4 (and a DualShock 3) and a DualSense name some buttons
    // differently (Share and Options, Create and Options), so they are told apart.
    enum class Device { Keyboard, Mouse, Xbox, DualShock, DualSense, Nintendo, OtherPad };

    // What the interface hears. Directions repeat while held; the rest fire once per press.
    // SectionPrev and SectionNext turn the dial; TabPrev and TabNext step a page's tabs (the Controls
    // page's, 2026-12-17), from a pad's L2 and R2 or Page Up and Page Down.
    enum class Action { Up, Down, Left, Right, Accept, Back, Clear, Default, SectionPrev, SectionNext, TabPrev, TabNext };
    constexpr Action LAST_ACTION = Action::TabNext;

    // A device's held state as a bit per action (1 << Action).
    using Held = uint32_t;
    constexpr Held bit(Action a) { return Held{ 1 } << static_cast<int>(a); }
    constexpr bool is_direction(Action a) { return static_cast<int>(a) <= static_cast<int>(Action::Right); }

    // The repeat schedule: the first repeat after `delay`, then every `start`, shortening
    // steadily to `fastest` over `ramp` seconds. Seconds throughout.
    struct Schedule {
        double delay;
        double start;
        double fastest;
        double ramp = 1.0;
    };
    Schedule token_schedule();   // the tokens' (tokens.rcss, through the generated header)

    // THE SAME PRESS FROM TWO SOURCES IS ONE PRESS (2026-10-21, found in the sweep before 0.6.1; the
    // user: "fix"). One controller can arrive twice: DS4Windows without HidHide, or Steam's virtual
    // pad beside the real one. Every pad is read, so each press came in twice, a few milliseconds
    // apart: the menu button opened the menu and closed it again, and every move went two rows. A
    // press of something that a DIFFERENT source pressed within ECHO_WINDOW is its echo, not a press
    // of its own. A second person on another pad is never that close, and a quick double press on
    // one pad is the same source, so both still count. Used by the stream below and by the program's
    // shortcuts (main/boot.cpp, handle_pad_edges), so the two cannot disagree.
    constexpr double ECHO_WINDOW = 0.06;   // seconds

    class Echoes {
    public:
        // Whether `source` pressing `what` at `now` is the echo of another source's press. A press
        // that is not an echo becomes the one later presses are measured against.
        bool echo(int what, int source, double now);

    private:
        struct Last {
            int source = 0;
            double at = 0.0;
        };
        std::map<int, Last> last_;
    };

    class Stream {
    public:
        using Sink = std::function<void(Action, Device)>;
        // A held direction let go (not an echo's): the About page sounds once here rather than on
        // every repeat (the owner, 2026-11-22).
        using Release = std::function<void(Action)>;

        Stream(Schedule schedule, Sink sink, Release release = {})
            : schedule_(schedule), sink_(std::move(sink)), release_(std::move(release)) {}

        // A source's whole held state at time `now`. A source is one device instance: the
        // keyboard, or a pad by SDL's instance id. A newly held action fires at once; a held
        // direction repeats; anything newly held makes this source's device the last one.
        void update(int source, Device device, Held held, double now);

        // A source gone (a pad pulled out): forget what it held, so nothing repeats from it.
        void forget(int source);

        // The mouse moved or clicked: it becomes the last device, nothing fires.
        void note(Device device) { last_ = device; }

        Device last() const { return last_; }
        // The source that pressed something last (a pad's instance id, or the keyboard's), for the
        // Controls page, which opens on the very pad in use (2026-10-13).
        int last_source() const { return last_source_; }

    private:
        struct Repeat {
            double first_at = 0.0;   // when the direction was pressed
            double next_at = 0.0;    // when it fires again
        };
        struct Source {
            Held held = 0;
            Held echoed = 0;                 // held, but pressed as another source's echo: silent until let go
            std::map<int, Repeat> repeats;   // by Action, directions only
        };

        Schedule schedule_;
        Sink sink_;
        Release release_;
        Echoes echoes_;
        std::map<int, Source> sources_;
        Device last_ = Device::Keyboard;
        int last_source_ = 0;
    };

    // THE POINTER HIDES WHILE A PAD IS IN USE (the owner, 2026-12-17: "when the controller takes over
    // focus, can we hide the cursor until keyboard or mouse action?"): shown while the keyboard or the
    // mouse spoke last, hidden from a pad's press until either speaks again.
    constexpr bool pointer_shown(Device last) {
        return last == Device::Keyboard || last == Device::Mouse;
    }

    // A MOVE OF THE MOUSE, NOT OF THE WINDOW. Windows reports the pointer moving whenever the window
    // moves or appears under it (the switch to fullscreen after Play does), with the mouse untouched,
    // which would bring the pointer back over a game played on a pad. A report counts as the mouse
    // only when the pointer's place on the screen has changed since the last one.
    class PointerMoves {
    public:
        bool moved(int screen_x, int screen_y);

    private:
        bool known_ = false;
        int x_ = 0;
        int y_ = 0;
    };

    // The headless tests of this file's logic (ui_tests). Prints a line per failure; the count of
    // checks passed through `passed`. Returns true when all pass.
    bool selftest(int& passed);

}
