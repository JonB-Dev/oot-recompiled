#include "ui/splash_hold.h"

#include <cstdio>
#include <utility>

namespace oot::ui::shell {

    Screen SplashHold::take() {
        return std::exchange(asked_, Screen::None);
    }

    int splash_hold_selftest() {
        int failures = 0;
        const auto expect = [&failures](const char* what, Screen got, Screen want) {
            if (got != want) {
                std::fprintf(stderr, "SPLASH_HOLD_SELFTEST: %s opened screen %d, expected %d\n", what,
                             static_cast<int>(got), static_cast<int>(want));
                ++failures;
            }
        };

        SplashHold nothing;
        expect("no ask", nothing.take(), Screen::None);

        SplashHold uninstall;
        uninstall.open(Screen::Files);
        expect("--uninstall", uninstall.take(), Screen::Files);
        expect("a second end", uninstall.take(), Screen::None);

        SplashHold closed;
        closed.open(Screen::Files);
        closed.close();
        expect("an open then a close", closed.take(), Screen::None);

        SplashHold toggled;
        toggled.toggle(Screen::Settings);
        expect("a menu key", toggled.take(), Screen::Settings);
        toggled.toggle(Screen::Settings);
        toggled.toggle(Screen::Settings);
        expect("the menu key twice", toggled.take(), Screen::None);
        toggled.open(Screen::Files);
        toggled.toggle(Screen::About);
        expect("another section's key", toggled.take(), Screen::About);

        if (failures == 0) {
            std::printf("SPLASH_HOLD_SELFTEST_OK\n");
        }
        return failures == 0 ? 0 : 1;
    }

}
