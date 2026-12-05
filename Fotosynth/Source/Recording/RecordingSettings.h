/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The choices that decide a recording's size on disk. Plain C++: used by
    the recorder and by the settings shown to the user, so the estimate the
    user sees is the figure the recorder uses.
*/

#pragma once

#include <algorithm>
#include <cmath>

namespace fotosynth
{
    /// The length of the recording's longer side, by the Size setting.
    inline constexpr int recordLongEdges[] = { 1920, 2560, 3840 };
    inline constexpr const char* const recordSizeNames[] = { "1080p", "1440p", "4K" };
    inline constexpr int numRecordSizes = 3;

    inline constexpr int recordFrameRates[] = { 60, 30 };
    inline constexpr int numRecordFrameRates = 2;

    /// Quality runs from 0 to 1. The default gives the standard bit rate.
    inline constexpr float defaultRecordQuality = 2.0f / 3.0f;

    /// The video bit rate, in bits a second.
    ///
    /// Smoke, grain and glow are hard to compress, so the standard rate is
    /// generous: 40 Mbit/s for 1080p at 60 frames a second, about 62 for
    /// 1440p and 113 for 4K (it grows a little slower than the pixel
    /// count). Quality scales that from a quarter (0) to double (1).
    inline double videoBitRate(double width, double height, int framesPerSecond, float quality)
    {
        const double pixels = std::max(1.0, width * height);
        const double standard = 40.0e6 * std::pow(pixels / (1920.0 * 1080.0), 0.75)
                              * std::pow((double) std::max(1, framesPerSecond) / 60.0, 0.75);
        const double q = std::min(1.0, std::max(0.0, (double) quality));
        return standard * std::pow(2.0, 3.0 * q - 2.0);
    }

    /// The audio bit rate, in bits a second.
    inline constexpr double audioBitRate = 256000.0;

    /// The recording's pixel size for a picture of the given shape: `longEdge`
    /// on the longer side, both dimensions even, as the encoder requires.
    inline void recordDimensions(double aspect, int longEdge, int& width, int& height)
    {
        aspect = std::min(5.0, std::max(0.2, aspect));
        const double edge = (double) std::min(3840, std::max(640, longEdge));
        const double w = aspect >= 1.0 ? edge : edge * aspect;
        const double h = aspect >= 1.0 ? edge / aspect : edge;
        width = (int) (std::round(w / 2.0) * 2.0);
        height = (int) (std::round(h / 2.0) * 2.0);
    }
}
