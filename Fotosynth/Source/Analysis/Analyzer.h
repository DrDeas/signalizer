/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Turns audio into the handful of numbers the picture reacts to. Plain C++
    with no JUCE dependency, so it can be tested on its own. Not thread safe:
    call everything from the audio thread.
*/

#pragma once

#include <cstdint>

namespace fotosynth
{
    class Analyzer
    {
    public:
        /// The current reading. Band values are 0..1 and follow the input's
        /// own recent loudness, so quiet and loud sources both use the range.
        struct Reading
        {
            float level = 0.0f;         ///< overall peak envelope, 0..1 (not normalised)
            float bass = 0.0f;          ///< below about 150 Hz
            float mid = 0.0f;           ///< about 150 Hz to 2.5 kHz
            float high = 0.0f;          ///< above about 2.5 kHz
            std::uint32_t kicks = 0;    ///< counts low-band hits
            std::uint32_t accents = 0;  ///< counts strong hits and hits after a rest
            float kickStrength = 0.0f;  ///< strength of the latest hit, 0..1
            float lastGapSeconds = 0.0f; ///< time between the latest hit and the one before
            int lastAccentReason = 0;    ///< for the latest hit: 0 not an accent, 1 after a rest, 2 louder than recent hits
        };

        void prepare(double sampleRate);

        /// `right` may be null for mono input.
        void process(const float* left, const float* right, int numSamples);

        const Reading& reading() const { return current; }

    private:
        struct Biquad
        {
            float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            void setLowPass(double sampleRate, double frequency);
            void setHighPass(double sampleRate, double frequency);
            void reset() { z1 = z2 = 0; }
            float tick(float x)
            {
                const float y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };

        struct Band
        {
            float envelope = 0.0f;   ///< fast peak envelope
            float reference = 0.0f;  ///< recent maximum, used to normalise
            float normalised(float loudestReference) const;
        };

        static float coefficient(double seconds, double sampleRate);
        void follow(Band& band, float rectified) const;
        void detectKick(float lowRectified, float punchRectified);

        Reading current;
        double rate = 48000.0;

        Biquad low1, low2, midHigh, midHigh2, midLow, midLow2, high1, high2;
        Biquad punchHigh1, punchHigh2, punchLow; ///< about 100 to 300 Hz: where a kick starts, above a sub bass
        Band bassBand, midBand, highBand;
        float levelEnvelope = 0.0f;

        float attack = 0, release = 0, referenceDecay = 0, levelRelease = 0;

        // Kick detection, on the low band.
        float kickFast = 0, kickSlow = 0;
        float punchFast = 0, punchSlow = 0;
        float kickFastAttack = 0, kickFastRelease = 0, kickSlowCoefficient = 0;
        bool armed = true;
        int holdRemaining = 0, holdLength = 0;
        float holdPeak = 0;
        int samplesSinceKick = 0, minimumGap = 0, restGap = 0;
        float recentPeaks[8] = {};
        int recentIndex = 0;
        int samplesSinceAccent = 0, accentGap = 0;
        float usualGap = 0.0f; ///< running average spacing of hits, in samples
    };
}
