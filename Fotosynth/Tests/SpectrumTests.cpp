/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.
*/

#include "../Source/Analysis/Spectrum.h"

#include <cmath>
#include <cstdio>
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

    std::vector<float> sine(double frequency, float amplitude, double rate)
    {
        std::vector<float> samples(fotosynth::SpectrumAnalyzer::fftSize);
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] = amplitude * (float) std::sin(2.0 * pi * frequency * (double) i / rate);
        return samples;
    }

    int loudestBand(const fotosynth::SpectrumAnalyzer& analyzer)
    {
        int best = 0;
        for (int i = 1; i < fotosynth::SpectrumAnalyzer::numBands; ++i)
            if (analyzer.bands()[i] > analyzer.bands()[best])
                best = i;
        return best;
    }
}

int main()
{
    using fotosynth::ScopeBuffer;
    using fotosynth::SpectrumAnalyzer;
    using std::to_string;

    for (double frequency : { 60.0, 440.0, 1000.0, 5000.0, 12000.0 })
    {
        SpectrumAnalyzer analyzer;
        analyzer.prepare(48000.0);
        analyzer.process(sine(frequency, 0.5f, 48000.0).data(), 1.0f / 60.0f);
        const int band = loudestBand(analyzer);
        const double found = SpectrumAnalyzer::bandFrequency(band);
        check(std::fabs(std::log2(found / frequency)) < 0.08,
              "a " + to_string((int) frequency) + " Hz tone peaks at " + to_string((int) found) + " Hz");
    }

    {
        // A 1 kHz tone at half scale is -6 dB, with no tilt at 1 kHz: (72 - 6) / 72 = 0.917.
        SpectrumAnalyzer analyzer;
        analyzer.prepare(48000.0);
        analyzer.process(sine(1000.0, 0.5f, 48000.0).data(), 1.0f / 60.0f);
        const float value = analyzer.bands()[loudestBand(analyzer)];
        check(std::fabs(value - 0.917f) < 0.02f, "a 1 kHz tone at half scale reads " + to_string(value) + " (expected 0.917)");
    }

    {
        SpectrumAnalyzer analyzer;
        analyzer.prepare(96000.0);
        analyzer.process(sine(1000.0, 0.5f, 96000.0).data(), 1.0f / 60.0f);
        const double found = SpectrumAnalyzer::bandFrequency(loudestBand(analyzer));
        check(std::fabs(std::log2(found / 1000.0)) < 0.08, "at 96 kHz the same tone still reads as 1 kHz: " + to_string((int) found));
    }

    {
        SpectrumAnalyzer analyzer;
        analyzer.prepare(48000.0);
        std::vector<float> silence(SpectrumAnalyzer::fftSize, 0.0f);
        analyzer.process(silence.data(), 1.0f / 60.0f);
        float highest = 0.0f;
        for (int i = 0; i < SpectrumAnalyzer::numBands; ++i)
            highest = std::max(highest, analyzer.bands()[i]);
        check(highest == 0.0f, "silence reads zero in every band");
    }

    {
        // After the tone stops, the display falls steadily and the peak trace waits, then follows.
        SpectrumAnalyzer analyzer;
        analyzer.prepare(48000.0);
        analyzer.process(sine(1000.0, 0.5f, 48000.0).data(), 1.0f / 60.0f);
        const int band = loudestBand(analyzer);
        std::vector<float> silence(SpectrumAnalyzer::fftSize, 0.0f);
        for (int i = 0; i < 30; ++i) // half a second
            analyzer.process(silence.data(), 1.0f / 60.0f);
        const float shown = analyzer.bands()[band], peak = analyzer.peaks()[band];
        check(shown > 0.3f && shown < 0.6f && peak > 0.9f,
              "half a second after a tone stops the display has fallen (" + to_string(shown) + ") and the peak is still held (" + to_string(peak) + ")");
        for (int i = 0; i < 300; ++i)
            analyzer.process(silence.data(), 1.0f / 60.0f);
        check(analyzer.bands()[band] == 0.0f && analyzer.peaks()[band] == 0.0f, "five seconds later both have reached zero");
    }

    {
        std::vector<float> bad = sine(1000.0, 0.5f, 48000.0);
        bad[10] = std::nanf("");
        bad[20] = INFINITY;
        SpectrumAnalyzer analyzer;
        analyzer.prepare(48000.0);
        analyzer.process(bad.data(), 1.0f / 60.0f);
        bool finite = true;
        for (int i = 0; i < SpectrumAnalyzer::numBands; ++i)
            finite = finite && std::isfinite(analyzer.bands()[i]) && analyzer.bands()[i] <= 1.0f;
        check(finite, "NaN and infinity in the input are ignored");
    }

    {
        ScopeBuffer scope;
        std::vector<float> left(1000), right(1000);
        for (int i = 0; i < 1000; ++i)
        {
            left[(size_t) i] = (float) i;
            right[(size_t) i] = (float) -i;
        }
        scope.push(left.data(), right.data(), 1000);
        std::vector<float> outLeft(256), outRight(256);
        scope.copyLatest(outLeft.data(), outRight.data(), 256);
        check(outLeft[0] == 744.0f && outLeft[255] == 999.0f && outRight[255] == -999.0f,
              "the scope buffer returns the newest samples, oldest first");

        // Far more than the buffer holds, in odd-sized blocks: still the newest, in order.
        std::vector<float> ramp(30000);
        for (size_t i = 0; i < ramp.size(); ++i)
            ramp[i] = (float) i;
        for (size_t offset = 0; offset < ramp.size(); offset += 777)
            scope.push(ramp.data() + offset, nullptr, (int) std::min<size_t>(777, ramp.size() - offset));
        scope.copyLatest(outLeft.data(), outRight.data(), 256);
        check(outLeft[0] == 29744.0f && outLeft[255] == 29999.0f && outRight[255] == 29999.0f,
              "after wrapping many times it still returns the newest; mono fills both channels");
    }

    std::printf("\n%s\n", failures == 0 ? "All spectrum tests passed." : "Spectrum tests FAILED.");
    return failures == 0 ? 0 : 1;
}
