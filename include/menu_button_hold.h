#pragma once

// Short/long press detection for the Back button, matching the on-device panel
// (Menu::update_inputs() in menu.h):
//   - released within LONGPRESS_MILLIS      -> short action (Menu::button_back)
//   - held past LONGPRESS_MILLIS            -> long action once, while still held
//                                              (Menu::button_back_longpress -> QuickJump)
//   - released past the threshold without a long action having fired (the loop stalled
//     while it was held)                    -> long action on release
// A press only ever produces one of the two actions.
//
// Used by input sources other than the panel (USB keyboards, controllers) so they behave
// like the hardware Back button.  Times are millis(); wraparound-safe.

#include <stdint.h>

#ifndef LONGPRESS_MILLIS
    #define LONGPRESS_MILLIS 250
#endif

class MenuBackHoldTracker {
    public:
        enum Release : uint8_t {
            RELEASE_NONE = 0,   // nothing to do (long action already fired, or wasn't pressed)
            RELEASE_SHORT,      // do the short action
            RELEASE_LONG        // do the long action (hold went unnoticed while held)
        };

        explicit MenuBackHoldTracker(uint32_t threshold_ms = LONGPRESS_MILLIS) : threshold(threshold_ms) {}

        void press(uint32_t now) {
            down = true;
            long_fired = false;
            pressed_at = now;
        }

        // Call regularly while the button may be held: true exactly once when the hold
        // passes the threshold.
        bool poll(uint32_t now) {
            if (down && !long_fired && (uint32_t)(now - pressed_at) > threshold) {
                long_fired = true;
                return true;
            }
            return false;
        }

        Release release(uint32_t now) {
            if (!down) return RELEASE_NONE;
            down = false;
            if (long_fired) return RELEASE_NONE;
            return (uint32_t)(now - pressed_at) > threshold ? RELEASE_LONG : RELEASE_SHORT;
        }

        bool is_down() const { return down; }

    private:
        uint32_t threshold;
        uint32_t pressed_at = 0;
        bool down = false;
        bool long_fired = false;
};
