/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "Analyzer.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace fotosynth
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;
        constexpr double butterworthQ = 0.70710678118654752440;

        // Below this (about -54 dBFS) a band counts as silent, so noise
        // is never stretched up to full scale.
        constexpr float silenceFloor = 0.002f;
        constexpr float relativeFloor = 0.1f;
    }

    void Analyzer::Biquad::setLowPass(double sampleRate, double frequency)
    {
        const double w = 2.0 * pi * std::min(frequency, sampleRate * 0.45) / sampleRate;
        const double alpha = std::sin(w) / (2.0 * butterworthQ);
        const double c = std::cos(w);
        const double a0 = 1.0 + alpha;
        b0 = (float) ((1.0 - c) * 0.5 / a0);
        b1 = (float) ((1.0 - c) / a0);
        b2 = b0;
        a1 = (float) (-2.0 * c / a0);
        a2 = (float) ((1.0 - alpha) / a0);
    }

    void Analyzer::Biquad::setHighPass(double sampleRate, double frequency)
    {
        const double w = 2.0 * pi * std::min(frequency, sampleRate * 0.45) / sampleRate;
        const double alpha = std::sin(w) / (2.0 * butterworthQ);
        const double c = std::cos(w);
        const double a0 = 1.0 + alpha;
        b0 = (float) ((1.0 + c) * 0.5 / a0);
        b1 = (float) (-(1.0 + c) / a0);
        b2 = b0;
        a1 = (float) (-2.0 * c / a0);
        a2 = (float) ((1.0 - alpha) / a0);
    }

    float Analyzer::Band::normalised(float loudestReference) const
    {
        // Each band is measured against its own recent maximum, but never
        // against less than a tenth of the loudest band's: otherwise the
        // faint leakage of a bass note would read as full-scale treble.
        const float floor = std::max(silenceFloor, loudestReference * relativeFloor);
        return std::min(1.0f, envelope / std::max(reference, floor));
    }

    float Analyzer::coefficient(double seconds, double sampleRate)
    {
        return (float) std::exp(-1.0 / (seconds * sampleRate));
    }

    void Analyzer::prepare(double sampleRate)
    {
        rate = sampleRate > 1000.0 ? sampleRate : 48000.0;

        low1.setLowPass(rate, 150.0);
        low2.setLowPass(rate, 150.0);
        midHigh.setHighPass(rate, 150.0);
        midHigh2.setHighPass(rate, 150.0);
        midLow.setLowPass(rate, 2500.0);
        midLow2.setLowPass(rate, 2500.0);
        high1.setHighPass(rate, 2500.0);
        high2.setHighPass(rate, 2500.0);
        punchHigh1.setHighPass(rate, 100.0);
        punchHigh2.setHighPass(rate, 100.0);
        punchLow.setLowPass(rate, 300.0);
        for (auto* filter : { &low1, &low2, &midHigh, &midHigh2, &midLow, &midLow2, &high1, &high2, &punchHigh1, &punchHigh2, &punchLow })
            filter->reset();

        attack = coefficient(0.003, rate);
        release = coefficient(0.140, rate);
        referenceDecay = coefficient(6.0, rate);
        levelRelease = coefficient(0.250, rate);

        kickFastAttack = coefficient(0.001, rate);
        kickFastRelease = coefficient(0.050, rate);
        kickSlowCoefficient = coefficient(0.400, rate);
        holdLength = (int) (0.012 * rate);
        minimumGap = (int) (0.090 * rate);
        restGap = (int) (2.5 * rate);
        usualGap = 0.0f;

        bassBand = midBand = highBand = Band {};
        levelEnvelope = 0;
        kickFast = kickSlow = 0;
        punchFast = punchSlow = 0;
        armed = true;
        holdRemaining = 0;
        holdPeak = 0;
        samplesSinceKick = restGap * 8;
        std::fill(std::begin(recentPeaks), std::end(recentPeaks), 0.0f);
        recentIndex = 0;
        accentGap = (int) (1.0 * rate);
        samplesSinceAccent = accentGap;
        current = Reading {};
    }

    void Analyzer::follow(Band& band, float rectified) const
    {
        const float c = rectified > band.envelope ? attack : release;
        band.envelope = rectified + (band.envelope - rectified) * c;
        band.reference = std::max(band.envelope, band.reference * referenceDecay);
    }

    void Analyzer::detectKick(float lowRectified, float punchRectified)
    {
        const float c = lowRectified > kickFast ? kickFastAttack : kickFastRelease;
        kickFast = lowRectified + (kickFast - lowRectified) * c;
        kickSlow = kickFast + (kickSlow - kickFast) * kickSlowCoefficient;

        const float pc = punchRectified > punchFast ? kickFastAttack : kickFastRelease;
        punchFast = punchRectified + (punchFast - punchRectified) * pc;
        punchSlow = punchFast + (punchSlow - punchFast) * kickSlowCoefficient;

        if (samplesSinceKick < restGap * 8)
            ++samplesSinceKick;
        if (samplesSinceAccent < accentGap)
            ++samplesSinceAccent;

        const float reference = std::max(bassBand.reference, silenceFloor);

        if (holdRemaining > 0)
        {
            // A hit was seen: wait a few milliseconds for it to peak, so
            // its strength is measured at the top instead of on the way up.
            holdPeak = std::max(holdPeak, kickFast);
            if (--holdRemaining == 0)
            {
                // An accent is the first hit after a rest, or a hit louder than
                // every one of the last few. Measuring against the loudest
                // recent hit keeps accents rare whatever the pattern, and they
                // are never closer together than a second.
                //
                // A rest is a gap of at least 2.5 seconds that is also three
                // times the usual spacing of this track's hits, so a sparse
                // pattern's ordinary gaps do not count as rests.
                const float gap = (float) samplesSinceKick;
                const bool afterRest = gap >= std::max((float) restGap, 3.0f * usualGap);
                usualGap = usualGap <= 0.0f ? std::min(gap, (float) restGap)
                                            : usualGap + (std::min(gap, 2.0f * (float) restGap) - usualGap) * 0.2f;

                current.lastGapSeconds = (float) (gap / rate);
                current.lastAccentReason = 0;
                if (afterRest)
                    std::fill(std::begin(recentPeaks), std::end(recentPeaks), 0.0f);

                const float loudestRecent = *std::max_element(std::begin(recentPeaks), std::end(recentPeaks));
                const bool strong = holdPeak > loudestRecent * 1.05f && samplesSinceAccent >= accentGap;

                current.kickStrength = std::min(1.0f, holdPeak / reference);
                ++current.kicks;
                if (afterRest || strong)
                {
                    current.lastAccentReason = afterRest ? 1 : 2;
                    ++current.accents;
                    samplesSinceAccent = 0;
                }

                recentPeaks[recentIndex] = holdPeak;
                recentIndex = (recentIndex + 1) % (int) std::size(recentPeaks);
                samplesSinceKick = 0;
            }
            return;
        }

        if (armed)
        {
            // A kick starts higher than it rings: its first milliseconds sit
            // around 100 to 300 Hz, above any sub bass. A held bass note can
            // hide a kick in the low band (the two cancel as often as they
            // add) and two low notes beating can imitate one there, so the
            // start of a hit is looked for in that upper band, and the low
            // band only has to show that there is bass at all.
            const bool rising = punchFast > punchSlow * 1.5f + 0.15f * reference
                             || (kickFast > kickSlow * 1.3f + 0.05f * reference && punchFast > punchSlow * 1.3f);
            // Loud enough to matter, both absolutely and beside the other
            // bands: the faint low thump of a mid-range note starting is not a kick.
            const float loudest = std::max({ bassBand.reference, midBand.reference, highBand.reference });
            const bool audible = kickFast > silenceFloor * 2.0f && kickFast > loudest * 0.15f;
            if (rising && audible && samplesSinceKick >= minimumGap)
            {
                armed = false;
                holdRemaining = std::max(1, holdLength);
                holdPeak = kickFast;
            }
        }
        else if (kickFast < kickSlow * 1.1f || punchFast < punchSlow * 1.1f)
        {
            armed = true;
        }
    }

    void Analyzer::process(const float* left, const float* right, int numSamples)
    {
        if (left == nullptr)
            return;

        for (int i = 0; i < numSamples; ++i)
        {
            float x = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];
            if (! std::isfinite(x))
                x = 0.0f;

            const float low = low2.tick(low1.tick(x));
            const float mid = midLow2.tick(midLow.tick(midHigh2.tick(midHigh.tick(x))));
            const float high = high2.tick(high1.tick(x));

            const float lowRectified = std::fabs(low);
            follow(bassBand, lowRectified);
            follow(midBand, std::fabs(mid));
            follow(highBand, std::fabs(high));
            detectKick(lowRectified, std::fabs(punchLow.tick(punchHigh2.tick(punchHigh1.tick(x)))));

            const float magnitude = std::fabs(x);
            levelEnvelope = magnitude > levelEnvelope ? magnitude : levelEnvelope * levelRelease;
        }

        current.level = std::min(1.0f, levelEnvelope);
        const float loudest = std::max({ bassBand.reference, midBand.reference, highBand.reference });
        current.bass = bassBand.normalised(loudest);
        current.mid = midBand.normalised(loudest);
        current.high = highBand.normalised(loudest);
    }
}
