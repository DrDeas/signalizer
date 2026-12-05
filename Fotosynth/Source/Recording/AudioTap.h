/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Carries audio from the audio thread to the recorder without locks.
    Plain C++, so it can be tested. One writer (the audio thread) and one
    reader (the main thread).
*/

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace fotosynth
{
    class AudioTap
    {
    public:
        /// Room for about 2.7 seconds of stereo at 48 kHz. A power of two.
        static constexpr std::uint32_t capacityFrames = 1u << 17;

        AudioTap() : buffer((size_t) capacityFrames * 2, 0.0f) {}

        /// Called from prepareToPlay.
        void setSampleRate(double rate) noexcept { sampleRate.store(rate, std::memory_order_relaxed); }
        double getSampleRate() const noexcept { return sampleRate.load(std::memory_order_relaxed); }

        /// Audio thread. Does nothing unless armed. `right` may be null for
        /// mono. If the reader has fallen too far behind, the block is dropped
        /// whole, so the audio that is kept stays in order.
        void push(const float* left, const float* right, int numFrames) noexcept
        {
            if (! armed.load(std::memory_order_acquire) || left == nullptr || numFrames <= 0)
                return;

            const std::uint32_t write = writeIndex.load(std::memory_order_relaxed);
            const std::uint32_t read = readIndex.load(std::memory_order_acquire);
            const std::uint32_t space = capacityFrames - (write - read);
            if ((std::uint32_t) numFrames > space)
            {
                dropped.fetch_add((std::uint64_t) numFrames, std::memory_order_relaxed);
                return;
            }

            for (int i = 0; i < numFrames; ++i)
            {
                const size_t slot = (size_t) ((write + (std::uint32_t) i) & (capacityFrames - 1)) * 2;
                buffer[slot] = left[i];
                buffer[slot + 1] = right != nullptr ? right[i] : left[i];
            }
            writeIndex.store(write + (std::uint32_t) numFrames, std::memory_order_release);
        }

        /// Main thread. Starts collecting, discarding anything left from before.
        void arm() noexcept
        {
            readIndex.store(writeIndex.load(std::memory_order_acquire), std::memory_order_release);
            dropped.store(0, std::memory_order_relaxed);
            armed.store(true, std::memory_order_release);
        }

        /// Main thread. Stops collecting; what was collected can still be read.
        void disarm() noexcept { armed.store(false, std::memory_order_release); }

        /// Main thread. Copies up to `maxFrames` interleaved stereo frames out.
        int read(float* interleaved, int maxFrames) noexcept
        {
            const std::uint32_t read = readIndex.load(std::memory_order_relaxed);
            const std::uint32_t available = writeIndex.load(std::memory_order_acquire) - read;
            const std::uint32_t count = available < (std::uint32_t) maxFrames ? available : (std::uint32_t) maxFrames;
            for (std::uint32_t i = 0; i < count; ++i)
            {
                const size_t slot = (size_t) ((read + i) & (capacityFrames - 1)) * 2;
                interleaved[(size_t) i * 2] = buffer[slot];
                interleaved[(size_t) i * 2 + 1] = buffer[slot + 1];
            }
            readIndex.store(read + count, std::memory_order_release);
            return (int) count;
        }

        std::uint64_t droppedFrames() const noexcept { return dropped.load(std::memory_order_relaxed); }

    private:
        std::vector<float> buffer;
        std::atomic<std::uint32_t> writeIndex { 0 }, readIndex { 0 };
        std::atomic<bool> armed { false };
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<std::uint64_t> dropped { 0 };
    };
}
