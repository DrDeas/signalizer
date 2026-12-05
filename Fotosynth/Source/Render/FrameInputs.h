/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    What the renderer is told each frame, and what it reports back.
    Plain C++, shared by the plugin side and the Metal side.
*/

#pragma once

namespace fotosynth
{
    /// Everything the picture needs for one frame, read on the main thread.
    struct FrameInputs
    {
        float level = 0.0f;      ///< smoothed audio level, 0..1
        float bass = 0.0f, mid = 0.0f, high = 0.0f; ///< band envelopes, 0..1
        unsigned int kicks = 0;  ///< running count of low-band hits
        float kickStrength = 0.0f;
        float react = 0.5f;      ///< how hard the music moves the picture, 0..1
        float brightness = 0.5f; ///< exposure, 0..1
        float chaos = 0.5f;      ///< turbulence, 0..1
        float trails = 0.3f;     ///< how long the previous picture lingers, 0..1
        float heat = 0.5f;       ///< glow, 0..1
        float vignette = 0.3f;   ///< darkening toward the edges, 0..1
        int symmetry = 0;        ///< 0 off, 1 mirror, 2 quad, 3..12 kaleidoscope segments
        int palette = 0;         ///< index into `palettes`
        int scene = 0;           ///< index into `scenes`
        unsigned int accents = 0; ///< running count of accents
        bool flashGuard = true;  ///< limit flashes to three a second
        float aspect = 0.0f;     ///< the picture's width over height; 0 fills the display

        /// For scenes that draw the sound itself (see SceneInfo::usesAudioData):
        /// the spectrum and its peak-hold trace, each 0..1 on a logarithmic
        /// frequency scale, and the left and right waveform, -1..1.
        static constexpr int audioDataPoints = 256;
        float spectrum[audioDataPoints] = {};
        float spectrumPeaks[audioDataPoints] = {};
        float waveformLeft[audioDataPoints] = {};
        float waveformRight[audioDataPoints] = {};
    };

    /// Counters the status line shows, so problems can be reported precisely.
    struct RenderStats
    {
        double framesPerSecond = 0.0;
        int pixelWidth = 0, pixelHeight = 0;
        unsigned long long framesDrawn = 0;
    };
}
