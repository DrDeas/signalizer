/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The audio as a picture can show it: its recent waveform and its
    spectrum. Plain C++ with no JUCE dependency, so it can be tested.
*/

#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace fotosynth
{
    /// The most recent stretch of audio. The audio thread writes; the main
    /// thread copies the newest samples out. No locks: a copy taken while a
    /// block is being written may mix old and new samples, which a
    /// waveform display does not show.
    class ScopeBuffer
    {
    public:
        static constexpr int capacity = 8192; // a power of two

        ScopeBuffer();

        /// Audio thread. `right` may be null for mono.
        void push(const float* left, const float* right, int numFrames) noexcept;

        /// Main thread. Copies the newest `count` frames, oldest first.
        void copyLatest(float* left, float* right, int count) const noexcept;

    private:
        std::vector<float> leftSamples, rightSamples;
        std::atomic<std::uint32_t> writeIndex { 0 };
    };

    /// Turns a stretch of audio into a spectrum on a logarithmic frequency
    /// scale, from 30 Hz to 18 kHz, with values from 0 (silence, -72 dB) to
    /// 1 (full scale), smoothed for display and with a peak-hold trace.
    /// Main thread.
    class SpectrumAnalyzer
    {
    public:
        static constexpr int fftSize = 4096;
        static constexpr int numBands = 256;

        SpectrumAnalyzer();

        void prepare(double sampleRate);

        /// `mono` holds fftSize samples; `dt` is the time since the last call, in seconds.
        void process(const float* mono, float dt);

        const float* bands() const { return smoothed.data(); }
        const float* peaks() const { return held.data(); }

        /// The centre frequency of a band, in Hz.
        static double bandFrequency(int band);

    private:
        void transform(); // in-place FFT of `real` and `imaginary`

        double rate = 48000.0;
        std::vector<float> window, real, imaginary, cosines, sines, magnitudes;
        std::vector<int> reversed;
        std::vector<float> smoothed, held, holdTimes;
    };
}
