/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Writes a video while the host bounces a song offline. macOS only; the
    interface is plain C++.

    A live recording follows the clock: it films what is on screen, and a
    busy computer costs it frames. A bounce has no clock. The host hands
    over the song's audio as fast as the computer can take it, and this
    class counts samples instead: after exactly one frame's worth of audio
    it draws one picture, however long that takes. Every frame is drawn, at
    full size, and picture and sound line up to the sample.

    The caller feeds the audio in pieces that end where a picture is due
    (see samplesUntilNextPicture), so that the analysis the picture reads
    has heard the song exactly as far as that picture's moment.

    One thread at a time may use an object of this class; which thread does
    not matter.
*/

#pragma once

#include "../Render/FrameInputs.h"

#include <functional>
#include <memory>
#include <string>

namespace fotosynth
{
    class BounceExport
    {
    public:
        struct Settings
        {
            int width = 1920, height = 1080; ///< both even
            int framesPerSecond = 60;
            float quality = 2.0f / 3.0f;     ///< 0 to 1; see RecordingSettings.h
            double sampleRate = 48000.0;
            std::string path;                ///< the file to write; see newFilePath
            double audioDelaySeconds = defaultAudioDelaySeconds;
        };

        /// How much later the sound is placed in the file than the picture
        /// that has heard it. The picture needs a moment to answer a sound
        /// (the analysis, then the rise of the flash); this puts the two
        /// back in line. Measured by Tests/SyncCheck.mm.
        static constexpr double defaultAudioDelaySeconds = 0.016;

        BounceExport();
        ~BounceExport();

        /// Starts a file. `source` is called once for each picture, on the
        /// thread that calls addAudio or drawDuePictures.
        bool begin(const Settings&, std::function<FrameInputs()> source, std::string& error);
        bool isRunning() const;

        /// Draws the picture that is due now, if one is. Call before each addAudio.
        void drawDuePictures();

        /// How much audio the next picture is still waiting for, in samples.
        /// Never less than 1 after drawDuePictures.
        int samplesUntilNextPicture() const;

        /// Takes the next stretch of the song. `right` may be null for mono.
        /// Pass no more than samplesUntilNextPicture at a time.
        void addAudio(const float* left, const float* right, int numSamples);

        /// Adds a line to "Fotosynth export log.txt" in ~/Movies/Fotosynth,
        /// which records how every export began and ended.
        static void log(const std::string& line);

        /// True once the file writer has failed; the export cannot go on.
        bool hasFailed() const;

        /// Closes the file. `why` says what ended the export, for the log. `done` runs on the main thread when it is
        /// complete, with the file's path, or with an empty path and the reason.
        void finish(const std::string& why, std::function<void(std::string path, std::string error)> done);

        double seconds() const;         ///< length of the song taken so far
        long long picturesDrawn() const;
        long long picturesMissing() const; ///< pictures the encoder refused; 0 in a good file

        /// A new file name in ~/Movies/Fotosynth, by today's date and time.
        static std::string newFilePath();
        static void revealInFinder(const std::string& path);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
