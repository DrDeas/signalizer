/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    A native Metal view, kept behind a plain C++ interface so that neither
    JUCE nor Objective-C headers leak across this boundary. Only built on
    macOS; other platforms never include the implementation.
*/

#pragma once

#include <functional>
#include <memory>
#include <string>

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
    };

    /// Counters the status line shows, so problems can be reported precisely.
    struct RenderStats
    {
        double framesPerSecond = 0.0;
        int pixelWidth = 0, pixelHeight = 0;
        unsigned long long framesDrawn = 0;
    };

    class MetalView
    {
    public:
        MetalView();
        ~MetalView();

        /// False when Metal could not start; see error().
        bool isAvailable() const;
        std::string error() const;
        std::string deviceName() const;

        /// The NSView*, for juce::NSViewComponent::setView.
        void* nativeView() const;

        /// Called once per frame on the main thread.
        void setFrameSource(std::function<FrameInputs()> source);

        /// Stops drawing; call before the view leaves its window.
        void stop();

        RenderStats stats() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
