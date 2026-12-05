/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The picture and the places it is shown, behind a plain C++ interface so
    that neither JUCE nor Objective-C headers cross this boundary. macOS only.

    One engine belongs to one plugin instance and outlives its editor: the
    editor's view and the separate output window both show the engine's
    picture, and the output window keeps running when the editor is closed.
    Create, use and destroy on the main thread.
*/

#pragma once

#include "FrameInputs.h"

#include <functional>
#include <memory>
#include <string>

namespace fotosynth
{
    class AudioTap;

    struct RecordingStatus
    {
        bool recording = false;
        double seconds = 0.0;   ///< length of the take so far
        std::string message;    ///< where the last take was saved, or why recording failed
        bool hasFile = false;   ///< a finished take exists and can be shown in the Finder
    };

    class VisualEngine
    {
    public:
        VisualEngine();
        ~VisualEngine();

        /// False when Metal could not start; see error().
        bool isAvailable() const;
        std::string error() const;
        std::string deviceName() const;

        /// Called once per frame on the main thread.
        void setFrameSource(std::function<FrameInputs()> source);

        /// Makes a view that shows the picture and returns its NSView*, for
        /// juce::NSViewComponent::setView. Pass it to releaseView when done.
        void* createView();
        void releaseView(void* view);

        /// The separate output window: visuals only, for a second screen.
        /// Double-click it, or press F, to fill the screen; Esc returns.
        void setOutputWindowVisible(bool shouldBeVisible, const std::string& title);
        bool isOutputWindowVisible() const;

        /// Recording: an MP4 of the picture and the audio from `tap`, in
        /// ~/Movies/Fotosynth. A take keeps running with every window closed.
        void setAudioTap(AudioTap* tap);
        /// `longEdge` is the size of the file's longer side in pixels,
        /// `framesPerSecond` is 60 or 30, and `quality` is 0 to 1; see
        /// Recording/RecordingSettings.h.
        bool startRecording(int longEdge, int framesPerSecond, float quality, std::string& error);
        void stopRecording();
        RecordingStatus recordingStatus() const;
        void revealLastRecording();

        RenderStats stats() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
