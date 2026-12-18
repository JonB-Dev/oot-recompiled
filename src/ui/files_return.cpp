#include "ui/files_return.h"

#include <cstdio>

namespace oot::ui::shell {

    void return_to_files(bool& remove_armed, int& focus, bool& change, bool from_saves_confirm) {
        remove_armed = false;
        if (!from_saves_confirm) {
            focus = 0;
            change = false;
        }
    }

    int files_return_selftest() {
        int failures = 0;
        const auto expect = [&failures](const char* what, bool armed, int focus, bool change, bool want_armed,
                                        int want_focus, bool want_change) {
            if (armed != want_armed || focus != want_focus || change != want_change) {
                std::fprintf(stderr,
                             "FILES_RETURN_SELFTEST: %s left armed %d, focus %d, change %d; expected %d, %d, %d\n",
                             what, static_cast<int>(armed), focus, static_cast<int>(change),
                             static_cast<int>(want_armed), want_focus, static_cast<int>(want_change));
                ++failures;
            }
        };

        // Uninstall armed with the focus on "Yes, uninstall", then the close question, answered No.
        bool armed = true;
        int focus = 7;
        bool change = false;
        return_to_files(armed, focus, change, false);
        expect("another question", armed, focus, change, false, 0, false);

        // Armed, then Change clicked with the mouse: the confirm step returns to Change, disarmed.
        armed = true;
        focus = 3;
        change = true;
        return_to_files(armed, focus, change, true);
        expect("the saves confirm step, armed", armed, focus, change, false, 3, true);

        armed = false;
        focus = 3;
        change = true;
        return_to_files(armed, focus, change, true);
        expect("the saves confirm step", armed, focus, change, false, 3, true);

        // Opened again from its section.
        armed = false;
        focus = 5;
        change = true;
        return_to_files(armed, focus, change, false);
        expect("a fresh visit", armed, focus, change, false, 0, false);

        if (failures == 0) {
            std::printf("FILES_RETURN_SELFTEST_OK\n");
        }
        return failures == 0 ? 0 : 1;
    }

}
