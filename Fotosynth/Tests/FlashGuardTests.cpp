/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "../Source/Render/FlashGuard.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
    int failures = 0;

    void check(bool ok, const std::string& what)
    {
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        if (! ok)
            ++failures;
    }

    struct Result
    {
        int flashes = 0;          ///< times the pulse rose through 0.6
        int mostInOneSecond = 0;  ///< the largest number of those in any one-second window
        float largestJump = 0.0f; ///< the biggest rise between two frames
        float peak = 0.0f;
    };

    /// Runs `seconds` of 60 fps frames with a kick every `interval` seconds.
    Result run(float interval, float seconds, bool enabled)
    {
        fotosynth::FlashGuard guard;
        const float dt = 1.0f / 60.0f;
        std::vector<float> flashTimes;
        Result result;
        float previous = 0.0f, nextKick = 0.0f;

        for (float t = 0.0f; t < seconds; t += dt)
        {
            const bool kick = t >= nextKick;
            if (kick)
                nextKick += interval;
            const float pulse = guard.process(dt, kick, 1.0f, enabled);
            if (previous < 0.6f && pulse >= 0.6f)
                flashTimes.push_back(t);
            result.largestJump = std::max(result.largestJump, pulse - previous);
            result.peak = std::max(result.peak, pulse);
            previous = pulse;
        }

        result.flashes = (int) flashTimes.size();
        for (size_t i = 0; i < flashTimes.size(); ++i)
        {
            int count = 0;
            for (size_t j = i; j < flashTimes.size() && flashTimes[j] < flashTimes[i] + 1.0f; ++j)
                ++count;
            result.mostInOneSecond = std::max(result.mostInOneSecond, count);
        }
        return result;
    }
}

int main()
{
    using std::to_string;

    {
        const auto r = run(0.5f, 8.0f, true);
        check(r.flashes == 16 && r.peak > 0.7f, "kicks at 120 bpm all come through: " + to_string(r.flashes) + " of 16");
    }

    for (float interval : { 0.25f, 0.125f, 0.0625f, 0.04f })
    {
        const auto r = run(interval, 8.0f, true);
        check(r.mostInOneSecond <= 3 && r.flashes > 0,
              "a kick every " + to_string(interval) + " s: at most 3 flashes in any second, got " + to_string(r.mostInOneSecond));
    }

    {
        const auto r = run(0.5f, 4.0f, true);
        check(r.largestJump < 0.4f, "with the guard on, the pulse rises over several frames: largest step " + to_string(r.largestJump));
    }

    {
        const auto r = run(0.125f, 8.0f, false);
        check(r.mostInOneSecond >= 7, "with the guard off, eight kicks a second all flash: " + to_string(r.mostInOneSecond));
    }

    std::printf("\n%s\n", failures == 0 ? "All flash guard tests passed." : "Flash guard tests FAILED.");
    return failures == 0 ? 0 : 1;
}
