/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Limits how often the picture can flash. Plain C++, so it can be tested.

    Every scene's sudden brightening is driven by one value, the kick pulse.
    With the guard on, the pulse can reach full strength at most three times
    a second (the limit in the WCAG 2.3.1 guideline on flashing), and it
    rises over a few frames instead of in one. Kicks that come faster than
    that still move the picture through the band levels, but do not flash it.

    This lowers the risk for people with photosensitive epilepsy. It is not
    a guarantee, and it does not measure the picture on screen.
*/

#pragma once

#include <algorithm>
#include <cmath>

namespace fotosynth
{
    class FlashGuard
    {
    public:
        /// The shortest time between two full-strength pulses. A little over
        /// a third of a second, so that with the pulse's rise time and frame
        /// timing there are never more than three flashes in any one second.
        static constexpr float minimumInterval = 0.36f;

        /// Call once per frame. Returns the kick pulse to draw with, 0..1.
        /// `kick` is true on the frame a kick arrives; `strength` is 0..1.
        float process(float dt, bool kick, float strength, bool enabled)
        {
            sinceAccepted += dt;

            if (kick)
            {
                const float wanted = 0.5f + 0.5f * std::min(1.0f, std::max(0.0f, strength));
                if (! enabled)
                {
                    target = std::max(target, wanted);
                    pulse = std::max(pulse, wanted);
                    sinceAccepted = 0.0f;
                }
                else if (sinceAccepted >= minimumInterval)
                {
                    target = std::max(target, wanted);
                    sinceAccepted = 0.0f;
                }
                // Otherwise it came too soon after the last flash: let it pass.
            }

            if (enabled)
            {
                // Rise toward the target over about 50 ms, not in one frame.
                if (pulse < target)
                    pulse = std::min(target, pulse + dt / 0.05f);
            }

            const float decay = std::exp(-7.0f * dt);
            pulse *= decay;
            target *= decay;
            return pulse;
        }

    private:
        float pulse = 0.0f, target = 0.0f;
        float sinceAccepted = 10.0f;
    };
}
