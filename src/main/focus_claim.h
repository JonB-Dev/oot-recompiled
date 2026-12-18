#pragma once

// THE GAME'S WINDOW TAKES THE FOCUS AFTER THE PERSON'S OWN PLAY OR RESET (the owner, 2026-12-17:
// "upon clicking play from launcher or ... reset in menu, it loads the game but not focused so i then
// have to click it before i can use my controller again"). SDL drops a pad's input while its window
// lacks the keyboard's focus, and two hand-overs left the window without it: the renderer switches the
// window to fullscreen from its own thread, and Reset's new copy opens its window seconds after the
// copy that was clicked has gone, when Windows no longer lets it come forward on its own.
//
// So after Play, or as a copy started by Reset shows its window, the claim waits for the window to
// settle into the mode its settings give it, then watches it briefly: if the focus is missing, or goes
// in that time, the window takes it, once. It is never armed by anything but the person's own press,
// and it lapses on its own, so it cannot pull the window over something they switched to later. The
// decision is here, without the OS, so it is tested headless; boot.cpp feeds it and caption.h acts.
namespace oot::launch {

    class FocusClaim {
    public:
        // Seconds after the press with the window still unsettled before the claim lapses unused.
        static constexpr double LIMIT = 10.0;
        // Seconds after the window settles that a missing focus is still taken.
        static constexpr double WATCH = 1.0;

        // The person's own Play, or this copy's window shown after their Reset.
        void arm(double now);

        // Once per pass of the main loop: true when the window should take the focus now, which
        // ends the claim. `settled`: the window is shown and in its settings' mode. `focused`: it
        // has the keyboard's focus.
        bool step(double now, bool settled, bool focused);

        bool armed() const;

    private:
        enum class State { Off, Waiting, Watching };
        State state_ = State::Off;
        double armed_at_ = 0.0;
        double settled_at_ = 0.0;
    };

    // The claim's rules on made-up passes. FOCUS_CLAIM_SELFTEST_OK, or the failures and 1.
    int focus_claim_selftest();

} // namespace oot::launch
