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
        float react = 0.5f;      ///< React parameter, 0..1
        float brightness = 0.5f; ///< Brightness parameter, 0..1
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
