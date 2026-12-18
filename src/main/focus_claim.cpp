// The game's window taking the focus after Play or Reset. See focus_claim.h.

#include "main/focus_claim.h"

#include <cstdio>

namespace oot::launch {

    void FocusClaim::arm(double now) {
        state_ = State::Waiting;
        armed_at_ = now;
    }

    bool FocusClaim::armed() const {
        return state_ != State::Off;
    }

    bool FocusClaim::step(double now, bool settled, bool focused) {
        if (state_ == State::Waiting) {
            if (!settled) {
                if (now - armed_at_ > LIMIT) {
                    state_ = State::Off;
                }
                return false;
            }
            state_ = State::Watching;
            settled_at_ = now;
        }
        if (state_ != State::Watching) {
            return false;
        }
        if (!focused) {
            state_ = State::Off;
            return true;
        }
        if (now - settled_at_ > WATCH) {
            state_ = State::Off;
        }
        return false;
    }

    int focus_claim_selftest() {
        int failures = 0;
        const auto expect = [&failures](bool ok, const char* what) {
            if (!ok) {
                std::fprintf(stderr, "FOCUS_CLAIM_SELFTEST_FAILED: %s\n", what);
                ++failures;
            }
        };

        FocusClaim idle;
        expect(!idle.step(0.0, true, false), "an unarmed claim took the focus");

        // Play into fullscreen: unsettled while the renderer switches, then the switch leaves the
        // window without the focus.
        FocusClaim play;
        play.arm(10.0);
        expect(!play.step(10.1, false, false), "the focus was taken before the window settled");
        expect(!play.step(11.0, false, true), "the focus was taken before the window settled");
        expect(play.step(11.2, true, false), "a settled window without the focus did not take it");
        expect(!play.armed() && !play.step(11.3, true, false), "the focus was taken twice");

        // The window keeps the focus through the watch: nothing to do, and the claim ends.
        FocusClaim kept;
        kept.arm(0.0);
        expect(!kept.step(0.5, true, true), "a focused window took the focus");
        expect(!kept.step(1.4, true, true) && kept.armed(), "the watch ended early");
        expect(!kept.step(1.6, true, true) && !kept.armed(), "the watch did not end after its second");
        expect(!kept.step(2.0, true, false), "a focus lost after the watch was taken back");

        // The focus goes a moment after the window settles: still in the watch, so it is taken.
        FocusClaim late;
        late.arm(0.0);
        expect(!late.step(0.2, true, true), "a focused window took the focus");
        expect(late.step(0.9, true, false), "a focus lost within the watch was not taken");

        // A window that never settles: the claim lapses, and a later settle takes nothing.
        FocusClaim stuck;
        stuck.arm(0.0);
        expect(!stuck.step(FocusClaim::LIMIT + 0.1, false, false) && !stuck.armed(), "an unsettled claim did not lapse");
        expect(!stuck.step(FocusClaim::LIMIT + 0.2, true, false), "a lapsed claim took the focus");

        // Armed again (a second Play is never one, but a claim is reusable): it starts over.
        stuck.arm(20.0);
        expect(stuck.step(20.1, true, false), "a claim armed again did not take the focus");

        if (failures == 0) {
            std::printf("FOCUS_CLAIM_SELFTEST_OK\n");
        }
        return failures == 0 ? 0 : 1;
    }

} // namespace oot::launch
