#pragma once

#include "ui/ui_shell.h"

// WHAT THE SPLASH OPENS WHEN IT ENDS (the owner, 2026-11-30: "uninstall actually doesn't work. it
// shows the uninstall ui on the launcher splash screen and then just takes me to main launcher").
// Windows' Uninstall starts the program with --uninstall, which asks for the Your files page before
// the splash has gone. The page opened over the splash, and the splash's end then opened the
// launcher in its place, so the Uninstall button was gone within seconds. A page asked for while
// the splash is up now waits here, and the splash's end opens it instead of the launcher.
namespace oot::ui::shell {

    class SplashHold {
    public:
        void open(Screen screen) { asked_ = screen; }
        void close() { asked_ = Screen::None; }
        void toggle(Screen screen) { asked_ = (asked_ == screen) ? Screen::None : screen; }

        // The page the splash's end opens, once; None is the launcher.
        Screen take();

    private:
        Screen asked_ = Screen::None;
    };

    // The hold's answers for the asks that reach it, no window (--splash-hold-selftest).
    int splash_hold_selftest();

}
