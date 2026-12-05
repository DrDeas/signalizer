/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "../Source/Recording/AudioTap.h"

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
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
}

int main()
{
    using fotosynth::AudioTap;

    {
        AudioTap tap;
        std::vector<float> left(512, 0.25f), right(512, -0.5f), out(1024);
        tap.push(left.data(), right.data(), 512, 0.0);
        check(tap.read(out.data(), 512) == 0, "nothing is collected before the tap is armed");

        tap.arm();
        tap.push(left.data(), right.data(), 512, 0.0);
        const int got = tap.read(out.data(), 512);
        check(got == 512 && out[0] == 0.25f && out[1] == -0.5f && out[1022] == 0.25f && out[1023] == -0.5f,
              "stereo comes out interleaved, left then right");

        tap.push(left.data(), nullptr, 100, 0.0);
        tap.read(out.data(), 100);
        check(out[0] == 0.25f && out[1] == 0.25f, "mono is copied to both channels");
    }

    {
        // Old audio is discarded when a new take starts.
        AudioTap tap;
        std::vector<float> a(256, 1.0f), b(256, 2.0f), out(1024);
        tap.arm();
        tap.push(a.data(), a.data(), 256, 0.0);
        tap.disarm();
        tap.arm();
        tap.push(b.data(), b.data(), 256, 0.0);
        const int got = tap.read(out.data(), 512);
        check(got == 256 && out[0] == 2.0f, "arming discards audio left from the take before");
    }

    {
        // When the reader stalls, whole blocks are dropped and nothing is corrupted.
        AudioTap tap;
        tap.arm();
        std::vector<float> block(1024);
        for (int i = 0; i < 200; ++i)
        {
            for (auto& s : block)
                s = (float) i;
            tap.push(block.data(), block.data(), 1024, 0.0);
        }
        std::vector<float> out((size_t) AudioTap::capacityFrames * 2);
        const int got = tap.read(out.data(), (int) AudioTap::capacityFrames);
        bool ordered = got == (int) AudioTap::capacityFrames;
        for (int i = 0; ordered && i < got; ++i)
            ordered = out[(size_t) i * 2] == (float) (i / 1024);
        check(ordered && tap.droppedFrames() == (200 - 128) * 1024u,
              "an overfull tap keeps the first 128 blocks in order and counts the rest as dropped");
    }

    {
        // One thread writes a counting ramp while another reads: every frame arrives once, in order.
        AudioTap tap;
        tap.arm();
        const int total = 2'000'000;
        std::atomic<bool> done { false };
        std::thread writer([&]
        {
            std::vector<float> block(480);
            int next = 0;
            while (next < total)
            {
                const int n = std::min(480, total - next);
                for (int i = 0; i < n; ++i)
                    block[(size_t) i] = (float) ((next + i) % 4096);
                const auto before = tap.droppedFrames();
                tap.push(block.data(), block.data(), n, 0.0);
                if (tap.droppedFrames() == before)
                    next += n;          // accepted
                else
                    std::this_thread::yield(); // full: try the same block again
            }
            done = true;
        });

        std::vector<float> out(8192);
        int received = 0;
        bool ordered = true;
        while (received < total)
        {
            const int got = tap.read(out.data(), 4096);
            for (int i = 0; i < got; ++i, ++received)
                ordered = ordered && out[(size_t) i * 2] == (float) (received % 4096) && out[(size_t) i * 2 + 1] == out[(size_t) i * 2];
            if (got == 0 && done && received < total)
                break;
        }
        writer.join();
        check(ordered && received == total, "two threads: " + std::to_string(received) + " frames arrived once each, in order");
    }

    {
        AudioTap tap;
        tap.arm();
        std::vector<float> block(256, 0.5f);
        tap.push(block.data(), block.data(), 256, 10.0);
        tap.push(block.data(), block.data(), 128, 10.5);
        const auto stamp = tap.stamp();
        check(stamp.totalFrames == 384 && stamp.lastPushTime == 10.5 && stamp.lastBlockFrames == 128,
              "the stamp reports the total taken in and when the newest block arrived");
    }

    std::printf("\n%s\n", failures == 0 ? "All audio tap tests passed." : "Audio tap tests FAILED.");
    return failures == 0 ? 0 : 1;
}
