/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Feeds synthetic audio to the Analyzer and checks what it reports.
*/

#include "../Source/Analysis/Analyzer.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace
{
    constexpr double pi = 3.14159265358979323846;
    int failures = 0;

    void check(bool ok, const std::string& what)
    {
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
        if (! ok)
            ++failures;
    }

    struct Signal
    {
        double rate;
        std::vector<float> samples;

        Signal(double sampleRate, double seconds)
            : rate(sampleRate), samples((size_t) (sampleRate * seconds), 0.0f) {}

        void addSine(double frequency, float gain)
        {
            for (size_t i = 0; i < samples.size(); ++i)
                samples[i] += gain * (float) std::sin(2.0 * pi * frequency * (double) i / rate);
        }

        /// A kick: a 55 Hz burst with a short pitch drop and a 120 ms decay.
        void addKick(double atSeconds, float gain)
        {
            const size_t start = (size_t) (atSeconds * rate);
            const size_t length = (size_t) (0.30 * rate);
            double phase = 0.0;
            for (size_t i = 0; i < length && start + i < samples.size(); ++i)
            {
                const double t = (double) i / rate;
                const double frequency = 55.0 + 90.0 * std::exp(-t / 0.02);
                phase += 2.0 * pi * frequency / rate;
                samples[start + i] += gain * (float) (std::sin(phase) * std::exp(-t / 0.12));
            }
        }

        /// A hi-hat: 40 ms of high-passed noise.
        void addHat(double atSeconds, float gain, std::mt19937& random)
        {
            std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
            const size_t start = (size_t) (atSeconds * rate);
            const size_t length = (size_t) (0.04 * rate);
            float previous = 0.0f;
            for (size_t i = 0; i < length && start + i < samples.size(); ++i)
            {
                const float n = noise(random);
                samples[start + i] += gain * (n - previous) * (float) std::exp(-(double) i / (0.01 * rate));
                previous = n;
            }
        }

        void scale(float gain)
        {
            for (auto& s : samples)
                s *= gain;
        }
    };

    fotosynth::Analyzer::Reading run(const Signal& signal, int blockSize = 512, bool stereo = true)
    {
        fotosynth::Analyzer analyzer;
        analyzer.prepare(signal.rate);
        for (size_t offset = 0; offset < signal.samples.size(); offset += (size_t) blockSize)
        {
            const int n = (int) std::min((size_t) blockSize, signal.samples.size() - offset);
            const float* data = signal.samples.data() + offset;
            analyzer.process(data, stereo ? data : nullptr, n);
        }
        return analyzer.reading();
    }

    Signal fourOnTheFloor(double rate, float kickGain, bool withHats, bool withBass)
    {
        // 8 seconds at 120 bpm: 16 kicks, hats on the off-beats.
        Signal signal(rate, 8.0);
        std::mt19937 random(7);
        for (int beat = 0; beat < 16; ++beat)
        {
            signal.addKick(beat * 0.5, kickGain);
            if (withHats)
                signal.addHat(beat * 0.5 + 0.25, kickGain * 0.4f, random);
        }
        if (withBass)
            signal.addSine(70.0, kickGain * 0.35f);
        signal.addSine(440.0, kickGain * 0.15f);
        return signal;
    }
}

int main()
{
    using std::to_string;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto r = run(fourOnTheFloor(rate, 0.8f, true, false));
        check(r.kicks == 16, "16 kicks at 120 bpm, " + to_string((int) rate) + " Hz: got " + to_string(r.kicks));
    }

    {
        const auto r = run(fourOnTheFloor(48000.0, 0.8f, true, false), 64, false);
        check(r.kicks == 16, "16 kicks with 64-sample mono blocks: got " + to_string(r.kicks));
    }

    {
        auto quiet = fourOnTheFloor(48000.0, 0.8f, true, false);
        quiet.scale(0.03f); // about -30 dB
        const auto r = run(quiet);
        check(r.kicks == 16, "16 kicks when the source is 30 dB quieter: got " + to_string(r.kicks));
    }

    {
        const auto r = run(fourOnTheFloor(48000.0, 0.8f, true, true));
        check(r.kicks >= 15 && r.kicks <= 17,
              "kicks still found over a sustained sub bass: got " + to_string(r.kicks));
    }

    // A held sub bass as loud as the kicks, or louder, at pitches that beat
    // against the kick's own: every kick is found and none is imagined. The
    // one extra hit allowed is the bass note's own sudden start.
    for (double subHz : { 40.0, 47.0, 55.0, 63.0, 70.0 })
    {
        for (float subGain : { 0.35f, 0.7f, 1.0f, 1.4f })
        {
            Signal signal(48000.0, 17.0);
            signal.addSine(subHz, 0.6f * subGain);
            signal.addSine(440.0, 0.08f);
            for (int beat = 0; beat < 32; ++beat)
                signal.addKick(1.0 + beat * 60.0 / 128.0, 0.6f);
            const auto r = run(signal);
            check(r.kicks == 32 || r.kicks == 33,
                  "32 kicks over a " + to_string((int) subHz) + " Hz bass at " + to_string((int) (subGain * 100.0f))
                  + "% of their level: got " + to_string(r.kicks));
        }
    }

    {
        Signal silence(48000.0, 4.0);
        const auto r = run(silence);
        check(r.kicks == 0 && r.bass == 0.0f && r.level == 0.0f, "silence: no kicks, all zero");
    }

    {
        Signal noiseFloor(48000.0, 4.0);
        std::mt19937 random(3);
        std::uniform_real_distribution<float> noise(-0.0003f, 0.0003f);
        for (auto& s : noiseFloor.samples)
            s = noise(random);
        const auto r = run(noiseFloor);
        check(r.kicks == 0 && r.bass < 0.2f && r.mid < 0.2f && r.high < 0.2f,
              "a -70 dB noise floor is not stretched up: bands stay low, no kicks");
    }

    {
        Signal tone(48000.0, 6.0);
        tone.addSine(60.0, 0.5f);
        const auto r = run(tone);
        check(r.kicks <= 1, "a steady 60 Hz tone gives at most its one onset: got " + to_string(r.kicks));
        check(r.bass > 0.8f && r.mid < 0.3f && r.high < 0.05f, "a 60 Hz tone reads as bass only");
    }

    {
        Signal tone(48000.0, 3.0);
        tone.addSine(800.0, 0.5f);
        const auto r = run(tone);
        check(r.mid > 0.8f && r.bass < 0.3f && r.high < 0.3f && r.kicks == 0, "an 800 Hz tone reads as mid only, no kicks");
    }

    {
        Signal tone(48000.0, 3.0);
        tone.addSine(9000.0, 0.5f);
        const auto r = run(tone);
        check(r.high > 0.8f && r.bass < 0.05f && r.mid < 0.3f && r.kicks == 0, "a 9 kHz tone reads as high only, no kicks");
    }

    {
        Signal hats(48000.0, 4.0);
        std::mt19937 random(11);
        for (int i = 0; i < 32; ++i)
            hats.addHat(i * 0.125, 0.6f, random);
        const auto r = run(hats);
        check(r.kicks == 0, "hi-hats alone give no kicks: got " + to_string(r.kicks));
    }

    {
        // Three soft kicks then one loud: only the first (after a rest) and the loud one are accents.
        Signal signal(48000.0, 2.5);
        signal.addKick(0.0, 0.4f);
        signal.addKick(0.5, 0.4f);
        signal.addKick(1.0, 0.4f);
        signal.addKick(1.5, 0.9f);
        const auto r = run(signal);
        check(r.kicks == 4 && r.accents == 2,
              "accents: first hit and the loud hit, got " + to_string(r.accents) + " of " + to_string(r.kicks) + " kicks");
    }

    {
        // Loud and soft hits alternating: after the first, none is an accent.
        Signal signal(48000.0, 8.0);
        for (int i = 0; i < 16; ++i)
            signal.addKick(i * 0.5, i % 2 == 0 ? 0.8f : 0.45f);
        const auto r = run(signal);
        check(r.kicks == 16 && r.accents <= 2,
              "alternating loud and soft hits are not accents: got " + to_string(r.accents) + " of " + to_string(r.kicks));
    }

    {
        // A long run of kicks whose loudness wanders by a few percent.
        Signal signal(48000.0, 32.0);
        std::mt19937 random(21);
        std::uniform_real_distribution<float> wander(0.76f, 0.84f);
        for (int i = 0; i < 64; ++i)
            signal.addKick(i * 0.5, wander(random));
        const auto r = run(signal);
        check(r.kicks == 64 && r.accents <= 6,
              "steady kicks with slight variation give few accents: got " + to_string(r.accents) + " of " + to_string(r.kicks));
    }

    {
        // A sparse pattern: two close hits, then nearly two seconds of nothing, repeated.
        Signal signal(48000.0, 32.0);
        for (int bar = 0; bar < 16; ++bar)
        {
            signal.addKick(bar * 2.0, 0.8f);
            signal.addKick(bar * 2.0 + 0.25, 0.8f);
        }
        const auto r = run(signal);
        check(r.kicks == 32 && r.accents <= 3,
              "a sparse pattern's own gaps are not rests: got " + to_string(r.accents) + " accents of " + to_string(r.kicks));
    }

    {
        // Kicks, a six-second breakdown, kicks again: the return is an accent.
        Signal signal(48000.0, 16.0);
        for (int i = 0; i < 8; ++i)
            signal.addKick(i * 0.5, 0.8f);
        for (int i = 0; i < 8; ++i)
            signal.addKick(10.0 + i * 0.5, 0.8f);
        const auto r = run(signal);
        check(r.kicks == 16 && r.accents == 2,
              "the first kick after a breakdown is an accent: got " + to_string(r.accents) + " accents");
    }

    {
        // However the hits fall, accents are at least a second apart.
        Signal signal(48000.0, 10.0);
        for (int i = 0; i < 80; ++i)
            signal.addKick(i * 0.125, 0.2f + 0.008f * (float) i);
        const auto r = run(signal);
        check(r.accents <= 11, "ever-louder rapid hits: at most one accent a second, got " + to_string(r.accents));
    }

    {
        Signal bad(48000.0, 1.0);
        bad.addKick(0.1, 0.8f);
        bad.samples[100] = std::nanf("");
        bad.samples[200] = INFINITY;
        const auto r = run(bad);
        check(std::isfinite(r.level) && std::isfinite(r.bass) && r.level <= 1.0f, "NaN and infinity in the input are ignored");
    }

    std::printf("\n%s\n", failures == 0 ? "All analyzer tests passed." : "Analyzer tests FAILED.");
    return failures == 0 ? 0 : 1;
}
