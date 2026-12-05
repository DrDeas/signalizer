/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "Spectrum.h"

#include <algorithm>
#include <cmath>

namespace fotosynth
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;
        constexpr double lowestFrequency = 30.0, highestFrequency = 18000.0;
        constexpr float floorDecibels = -72.0f;

        // Music carries far less energy in the treble than the bass. A tilt
        // of 3 dB per octave around 1 kHz keeps the whole display in use.
        constexpr float tiltDecibelsPerOctave = 3.0f;
    }

    // ---- ScopeBuffer ---------------------------------------------------

    ScopeBuffer::ScopeBuffer() : leftSamples(capacity, 0.0f), rightSamples(capacity, 0.0f) {}

    void ScopeBuffer::push(const float* left, const float* right, int numFrames) noexcept
    {
        if (left == nullptr || numFrames <= 0)
            return;

        // Only the newest `capacity` frames of a very large block matter.
        if (numFrames > capacity)
        {
            left += numFrames - capacity;
            if (right != nullptr)
                right += numFrames - capacity;
            numFrames = capacity;
        }

        std::uint32_t index = writeIndex.load(std::memory_order_relaxed);
        for (int i = 0; i < numFrames; ++i, ++index)
        {
            const std::uint32_t slot = index & (std::uint32_t) (capacity - 1);
            leftSamples[slot] = left[i];
            rightSamples[slot] = right != nullptr ? right[i] : left[i];
        }
        writeIndex.store(index, std::memory_order_release);
    }

    void ScopeBuffer::copyLatest(float* left, float* right, int count) const noexcept
    {
        count = std::min(count, (int) capacity);
        const std::uint32_t end = writeIndex.load(std::memory_order_acquire);
        const std::uint32_t start = end - (std::uint32_t) count;
        for (int i = 0; i < count; ++i)
        {
            const std::uint32_t slot = (start + (std::uint32_t) i) & (std::uint32_t) (capacity - 1);
            if (left != nullptr)
                left[i] = leftSamples[slot];
            if (right != nullptr)
                right[i] = rightSamples[slot];
        }
    }

    // ---- SpectrumAnalyzer ----------------------------------------------

    SpectrumAnalyzer::SpectrumAnalyzer()
        : window(fftSize), real(fftSize), imaginary(fftSize), cosines(fftSize / 2), sines(fftSize / 2),
          magnitudes(fftSize / 2), reversed(fftSize), smoothed(numBands, 0.0f), held(numBands, 0.0f), holdTimes(numBands, 0.0f)
    {
        for (int i = 0; i < fftSize; ++i)
            window[(size_t) i] = (float) (0.5 - 0.5 * std::cos(2.0 * pi * i / (fftSize - 1))); // Hann

        for (int i = 0; i < fftSize / 2; ++i)
        {
            cosines[(size_t) i] = (float) std::cos(2.0 * pi * i / fftSize);
            sines[(size_t) i] = (float) std::sin(2.0 * pi * i / fftSize);
        }

        int bits = 0;
        while ((1 << bits) < fftSize)
            ++bits;
        for (int i = 0; i < fftSize; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b))
                    r |= 1 << (bits - 1 - b);
            reversed[(size_t) i] = r;
        }
    }

    void SpectrumAnalyzer::prepare(double sampleRate)
    {
        rate = sampleRate > 1000.0 ? sampleRate : 48000.0;
        std::fill(smoothed.begin(), smoothed.end(), 0.0f);
        std::fill(held.begin(), held.end(), 0.0f);
        std::fill(holdTimes.begin(), holdTimes.end(), 0.0f);
    }

    double SpectrumAnalyzer::bandFrequency(int band)
    {
        const double t = (double) band / (double) (numBands - 1);
        return lowestFrequency * std::pow(highestFrequency / lowestFrequency, t);
    }

    void SpectrumAnalyzer::transform()
    {
        for (int i = 0; i < fftSize; ++i)
        {
            const int j = reversed[(size_t) i];
            if (j > i)
            {
                std::swap(real[(size_t) i], real[(size_t) j]);
                std::swap(imaginary[(size_t) i], imaginary[(size_t) j]);
            }
        }

        for (int size = 2; size <= fftSize; size *= 2)
        {
            const int half = size / 2, step = fftSize / size;
            for (int start = 0; start < fftSize; start += size)
            {
                for (int k = 0; k < half; ++k)
                {
                    const float c = cosines[(size_t) (k * step)], s = sines[(size_t) (k * step)];
                    const size_t a = (size_t) (start + k), b = a + (size_t) half;
                    const float tr = real[b] * c + imaginary[b] * s;
                    const float ti = imaginary[b] * c - real[b] * s;
                    real[b] = real[a] - tr;
                    imaginary[b] = imaginary[a] - ti;
                    real[a] += tr;
                    imaginary[a] += ti;
                }
            }
        }
    }

    void SpectrumAnalyzer::process(const float* mono, float dt)
    {
        if (mono == nullptr)
            return;
        dt = std::min(0.25f, std::max(0.0f, dt));

        for (int i = 0; i < fftSize; ++i)
        {
            const float sample = std::isfinite(mono[i]) ? mono[i] : 0.0f;
            real[(size_t) i] = sample * window[(size_t) i];
            imaginary[(size_t) i] = 0.0f;
        }
        transform();

        // A sine of amplitude 1 reads 1 here: the Hann window halves it and
        // the transform spreads it over two halves of the spectrum.
        const float scale = 4.0f / (float) fftSize;
        for (int i = 0; i < fftSize / 2; ++i)
            magnitudes[(size_t) i] = scale * std::sqrt(real[(size_t) i] * real[(size_t) i] + imaginary[(size_t) i] * imaginary[(size_t) i]);

        const double binWidth = rate / fftSize;
        const double ratio = std::pow(highestFrequency / lowestFrequency, 0.5 / (numBands - 1)); // half a band
        for (int band = 0; band < numBands; ++band)
        {
            const double centre = bandFrequency(band);
            const double low = centre / ratio / binWidth, high = centre * ratio / binWidth;
            const int last = fftSize / 2 - 1;

            float magnitude = 0.0f;
            if (high - low < 1.0)
            {
                // Narrower than one bin (the bass): read between the two nearest bins.
                const double position = std::min((double) last, centre / binWidth);
                const int bin = std::min(last - 1, (int) position);
                const float mix = (float) (position - bin);
                magnitude = magnitudes[(size_t) bin] * (1.0f - mix) + magnitudes[(size_t) bin + 1] * mix;
            }
            else
            {
                // Wider than a bin (the treble): the loudest bin inside the band.
                for (int bin = std::max(0, (int) low); bin <= std::min(last, (int) high); ++bin)
                    magnitude = std::max(magnitude, magnitudes[(size_t) bin]);
            }

            const float decibels = 20.0f * std::log10(std::max(magnitude, 1.0e-9f))
                                 + tiltDecibelsPerOctave * (float) std::log2(centre / 1000.0);
            const float value = std::min(1.0f, std::max(0.0f, 1.0f - decibels / floorDecibels));

            // Rise at once, fall at a steady rate, so the display is quick but calm.
            float& shown = smoothed[(size_t) band];
            shown = std::max(value, shown - 0.9f * dt);

            // The peak trace waits where it is for a moment, then drifts down.
            float& peak = held[(size_t) band];
            float& holdTime = holdTimes[(size_t) band];
            if (shown >= peak)
            {
                peak = shown;
                holdTime = 0.0f;
            }
            else
            {
                holdTime += dt;
                if (holdTime > 0.7f)
                    peak = std::max(shown, peak - 0.25f * dt);
            }
        }
    }
}
