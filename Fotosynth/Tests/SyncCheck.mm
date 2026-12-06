/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Measures how well sound and picture line up in a recording.

    It runs the whole chain as the plugin does, on a simulated clock: audio
    arrives in blocks and goes through the real Analyzer, pictures are drawn
    60 times a second by the real renderer, and the real recorder writes the
    file. The audio is a kick every half second. The file is then read back:
    the time of each kick's sound is compared with the time the picture
    brightens for it.

        FotosynthSyncCheck [audio block size, default 512]

    A positive figure means the picture is late.
*/

#import <AVFoundation/AVFoundation.h>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#import "../Source/Recording/Recorder.h"
#include "../Source/Recording/BounceExport.h"
#import "../Source/Render/Renderer.h"
#include "../Source/Recording/RecordingSettings.h"
#include "../Source/Analysis/Analyzer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr double seconds = 8.0;
    constexpr NSUInteger width = 640, height = 360;

    /// A kick every half second: a 55 Hz burst with a short pitch drop.
    std::vector<float> makeKicks()
    {
        std::vector<float> samples((size_t) (sampleRate * seconds), 0.0f);
        for (double at = 0.5; at < seconds - 0.4; at += 0.5)
        {
            const size_t start = (size_t) (at * sampleRate);
            double phase = 0.0;
            for (size_t i = 0; i < (size_t) (0.3 * sampleRate) && start + i < samples.size(); ++i)
            {
                const double t = (double) i / sampleRate;
                phase += 2.0 * M_PI * (55.0 + 90.0 * std::exp(-t / 0.02)) / sampleRate;
                samples[start + i] += 0.8f * (float) (std::sin(phase) * std::exp(-t / 0.12));
            }
        }
        return samples;
    }

    struct Measurement
    {
        bool ok = false;
        int kicks = 0;
        long long pictures = 0;  ///< pictures in the file
        long long missing = 0;   ///< pictures an export could not write
        double soundSeconds = 0.0;
        double meanOffset = 0.0, smallest = 0.0, largest = 0.0;
    };

    Measurement measureFile(NSURL* url);

    /// Records one take with the given audio delay and block size, and measures the file.
    /// From `silentFrom` for `silentFor` seconds the host sends no audio at all,
    /// as when a transport is stopped, and then carries on where it left off.
    Measurement recordAndMeasure(id<MTLDevice> device, double audioDelay, int blockSize, NSURL* url,
                                 double silentFrom = -1.0, double silentFor = 0.0)
    {
        Measurement result;

        NSString* error = nil;
        FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&error];
        renderer.fixedSize = CGSizeMake(width, height);

        fotosynth::Analyzer analyzer;
        analyzer.prepare(sampleRate);
        __block fotosynth::Analyzer::Reading reading;
        [renderer setSource:^{
            fotosynth::FrameInputs inputs;
            inputs.level = reading.level;
            inputs.bass = reading.bass;
            inputs.mid = reading.mid;
            inputs.high = reading.high;
            inputs.kicks = reading.kicks;
            inputs.kickStrength = reading.kickStrength;
            inputs.accents = reading.accents;
            inputs.react = 1.0f;
            inputs.heat = 0.8f;
            inputs.trails = 0.0f;
            return inputs;
        }];

        fotosynth::AudioTap tap;
        tap.setSampleRate(sampleRate);
        FSRecorder* recorder = [[FSRecorder alloc] initWithDevice:device tap:&tap];
        recorder.audioDelaySeconds = audioDelay;
        recorder.waitsForEncoder = YES; // this take runs on a simulated clock, not live
        if (! [recorder startWithURL:url width:width height:height framesPerSecond:60 quality:fotosynth::defaultRecordQuality hostTime:0.0 error:&error])
        {
            printf("FAIL  could not start recording: %s\n", error.UTF8String);
            return result;
        }

        // The simulated clock. A block that arrives at time t holds the audio
        // from t onwards, as in a host. Pictures are drawn every 60th of a
        // second, a few milliseconds out of step with the audio blocks.
        const std::vector<float> audio = makeKicks();
        const double blockSeconds = (double) blockSize / sampleRate;
        size_t nextSample = 0;
        double nextBlockTime = 0.0, nextFrameTime = 0.004;
        while (nextFrameTime < seconds - 0.1)
        {
            if (nextBlockTime <= nextFrameTime && nextSample + (size_t) blockSize <= audio.size())
            {
                const bool hostSilent = nextBlockTime >= silentFrom && nextBlockTime < silentFrom + silentFor;
                if (! hostSilent)
                {
                    analyzer.process(audio.data() + nextSample, nullptr, blockSize);
                    tap.push(audio.data() + nextSample, nullptr, blockSize, nextBlockTime);
                    reading = analyzer.reading();
                    nextSample += (size_t) blockSize;
                }
                nextBlockTime += blockSeconds;
            }
            else
            {
                [renderer renderFrameWithDelta:1.0f / 60.0f displayWidth:width displayHeight:height];
                [recorder captureFromRenderer:renderer hostTime:nextFrameTime];
                nextFrameTime += 1.0 / 60.0;
            }
        }

        __block bool finished = false;
        __block NSString* stopError = nil;
        [recorder stopAtHostTime:nextFrameTime completion:^(NSURL*, NSString* message) {
            stopError = message;
            finished = true;
        }];
        for (int i = 0; i < 300 && ! finished; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        if (! finished || stopError != nil)
        {
            printf("FAIL  the take was not written: %s\n", stopError != nil ? stopError.UTF8String : "timed out");
            return result;
        }
        return measureFile(url);
    }

    /// Exports the same kicks as a bounce would: no clock, audio handed over
    /// in blocks as fast as they are taken, cut where each picture is due.
    Measurement exportAndMeasure(double audioDelay, int blockSize, int framesPerSecond, NSURL* url)
    {
        Measurement result;
        fotosynth::Analyzer analyzer;
        analyzer.prepare(sampleRate);
        fotosynth::Analyzer::Reading reading;

        fotosynth::BounceExport::Settings settings;
        settings.width = width;
        settings.height = height;
        settings.framesPerSecond = framesPerSecond;
        settings.sampleRate = sampleRate;
        settings.path = url.path.UTF8String;
        settings.audioDelaySeconds = audioDelay;

        fotosynth::BounceExport exporter;
        std::string error;
        if (! exporter.begin(settings, [&reading]
            {
                fotosynth::FrameInputs inputs;
                inputs.level = reading.level;
                inputs.bass = reading.bass;
                inputs.mid = reading.mid;
                inputs.high = reading.high;
                inputs.kicks = reading.kicks;
                inputs.kickStrength = reading.kickStrength;
                inputs.accents = reading.accents;
                inputs.react = 1.0f;
                inputs.heat = 0.8f;
                inputs.trails = 0.0f;
                return inputs;
            }, error))
        {
            printf("FAIL  could not start the export: %s\n", error.c_str());
            return result;
        }

        const std::vector<float> audio = makeKicks();
        for (size_t start = 0; start < audio.size(); start += (size_t) blockSize)
        {
            const int block = (int) std::min<size_t>((size_t) blockSize, audio.size() - start);
            int offset = 0;
            while (offset < block)
            {
                exporter.drawDuePictures();
                const int piece = std::min(block - offset, std::max(1, exporter.samplesUntilNextPicture()));
                analyzer.process(audio.data() + start + (size_t) offset, nullptr, piece);
                reading = analyzer.reading();
                exporter.addAudio(audio.data() + start + (size_t) offset, nullptr, piece);
                offset += piece;
            }
        }
        const long long missing = exporter.picturesMissing();

        bool finished = false;
        std::string stopError;
        exporter.finish("the test ended", [&finished, &stopError](std::string, std::string message)
        {
            stopError = message;
            finished = true;
        });
        for (int i = 0; i < 300 && ! finished; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        if (! finished || ! stopError.empty())
        {
            printf("FAIL  the export was not written: %s\n", stopError.empty() ? "timed out" : stopError.c_str());
            return result;
        }

        result = measureFile(url);
        result.missing = missing;
        return result;
    }
}

namespace
{
    Measurement measureFile(NSURL* url)
    {
        Measurement result;

        // ---- Read the file back.
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:url options:nil];
        AVAssetTrack* videoTrack = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
        AVAssetTrack* audioTrack = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
        NSError* readerError = nil;
        AVAssetReader* reader = [AVAssetReader assetReaderWithAsset:asset error:&readerError];
        if (videoTrack == nil || audioTrack == nil || reader == nil)
        {
            printf("FAIL  the file could not be opened\n");
            return result;
        }

        AVAssetReaderTrackOutput* videoOutput =
            [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:videoTrack
                                                       outputSettings:@{ (NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) }];
        AVAssetReaderTrackOutput* audioOutput =
            [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:audioTrack
                                                       outputSettings:@{ AVFormatIDKey: @(kAudioFormatLinearPCM),
                                                                         AVLinearPCMBitDepthKey: @32,
                                                                         AVLinearPCMIsFloatKey: @YES,
                                                                         AVLinearPCMIsBigEndianKey: @NO,
                                                                         AVLinearPCMIsNonInterleaved: @NO }];
        [reader addOutput:videoOutput];
        [reader addOutput:audioOutput];
        [reader startReading];

        // The brightness of every picture, with its time.
        std::vector<double> frameTimes, brightness;
        while (CMSampleBufferRef sample = [videoOutput copyNextSampleBuffer])
        {
            CVImageBufferRef image = CMSampleBufferGetImageBuffer(sample);
            if (image != nullptr)
            {
                CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
                const unsigned char* base = (const unsigned char*) CVPixelBufferGetBaseAddress(image);
                const size_t rowBytes = CVPixelBufferGetBytesPerRow(image);
                const size_t w = CVPixelBufferGetWidth(image), h = CVPixelBufferGetHeight(image);
                double sum = 0.0;
                size_t count = 0;
                for (size_t y = 0; y < h; y += 4)
                    for (size_t x = 0; x < w; x += 4, ++count)
                    {
                        const unsigned char* p = base + y * rowBytes + x * 4;
                        sum += 0.114 * p[0] + 0.587 * p[1] + 0.299 * p[2];
                    }
                CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
                frameTimes.push_back(CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample)));
                brightness.push_back(sum / (255.0 * (double) std::max<size_t>(1, count)));
            }
            CFRelease(sample);
        }

        // The sound, as one channel, with the time of its first sample.
        std::vector<float> sound;
        double soundStart = -1.0, soundRate = sampleRate;
        while (CMSampleBufferRef sample = [audioOutput copyNextSampleBuffer])
        {
            if (soundStart < 0.0)
            {
                soundStart = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
                if (const AudioStreamBasicDescription* format =
                        CMAudioFormatDescriptionGetStreamBasicDescription(CMSampleBufferGetFormatDescription(sample)))
                    soundRate = format->mSampleRate;
            }
            CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample);
            const size_t bytes = CMBlockBufferGetDataLength(block);
            std::vector<float> interleaved(bytes / sizeof(float));
            CMBlockBufferCopyDataBytes(block, 0, bytes, interleaved.data());
            for (size_t i = 0; i + 1 < interleaved.size(); i += 2)
                sound.push_back(interleaved[i]);
            CFRelease(sample);
        }

        if (frameTimes.size() < 100 || sound.size() < (size_t) soundRate)
        {
            printf("FAIL  the file is too short to measure (%lu pictures, %lu samples)\n",
                   (unsigned long) frameTimes.size(), (unsigned long) sound.size());
            return result;
        }

        // Kicks in the sound: the first loud sample after a quarter second of quiet.
        std::vector<double> kickTimes;
        double lastLoud = -1.0;
        for (size_t i = 0; i < sound.size(); ++i)
        {
            if (std::fabs(sound[i]) > 0.1f)
            {
                const double t = soundStart + (double) i / soundRate;
                if (t - lastLoud > 0.25)
                    kickTimes.push_back(t);
                lastLoud = t;
            }
        }

        // For each kick, when the picture is halfway from its level before the kick to its brightest after it.
        const auto brightnessBetween = [&](double from, double to, bool wantMax)
        {
            double value = wantMax ? 0.0 : 0.0, total = 0.0;
            int n = 0;
            for (size_t i = 0; i < frameTimes.size(); ++i)
                if (frameTimes[i] >= from && frameTimes[i] <= to)
                {
                    if (wantMax)
                        value = std::max(value, brightness[i]);
                    total += brightness[i];
                    ++n;
                }
            return wantMax ? value : (n > 0 ? total / n : 0.0);
        };

        double sum = 0.0;
        result.smallest = 1.0e9;
        result.largest = -1.0e9;
        for (size_t k = 2; k < kickTimes.size(); ++k) // the first two kicks include the start-up
        {
            const double kick = kickTimes[k];
            const double before = brightnessBetween(kick - 0.20, kick - 0.12, false);
            const double peak = brightnessBetween(kick - 0.10, kick + 0.30, true);
            if (peak - before < 0.004)
                continue; // the picture did not visibly answer this kick
            const double halfway = before + 0.5 * (peak - before);

            for (size_t i = 1; i < frameTimes.size(); ++i)
            {
                if (frameTimes[i] < kick - 0.10 || frameTimes[i] > kick + 0.30)
                    continue;
                if (brightness[i - 1] < halfway && brightness[i] >= halfway)
                {
                    const double fraction = (halfway - brightness[i - 1]) / (brightness[i] - brightness[i - 1]);
                    const double offset = frameTimes[i - 1] + fraction * (frameTimes[i] - frameTimes[i - 1]) - kick;
                    sum += offset;
                    result.smallest = std::min(result.smallest, offset);
                    result.largest = std::max(result.largest, offset);
                    ++result.kicks;
                    break;
                }
            }
        }

        [[NSFileManager defaultManager] removeItemAtURL:url error:nil];
        result.pictures = (long long) frameTimes.size();
        result.soundSeconds = (double) sound.size() / soundRate;
        if (result.kicks < 6)
        {
            printf("FAIL  only %d kicks could be measured\n", result.kicks);
            return result;
        }
        result.meanOffset = sum / result.kicks;
        result.ok = true;
        return result;
    }
}

int main(int argc, const char* argv[])
{
    @autoreleasepool
    {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil)
        {
            printf("SKIPPED: this machine has no Metal device, so nothing was recorded.\n");
            return 77;
        }

        NSURL* url = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:@"fotosynth-sync-check.mp4"]];
        int failures = 0;

        // What the chain does on its own, at three host buffer sizes.
        for (int blockSize : { 128, 512, 1024 })
        {
            const Measurement raw = recordAndMeasure(device, 0.0, blockSize, url);
            if (! raw.ok)
                return 1;
            printf("      no correction, %4d-sample blocks: picture is %+.1f ms from the sound (%+.1f to %+.1f over %d kicks)\n",
                   blockSize, raw.meanOffset * 1000.0, raw.smallest * 1000.0, raw.largest * 1000.0, raw.kicks);
        }

        // With the recorder's own correction, the two should be within a frame or so:
        // in a plain take, in a take where the host sends nothing for a while in the
        // middle, and in a take that starts before the host sends any audio.
        const int blockSize = argc > 1 ? std::max(32, std::atoi(argv[1])) : 512;
        const double delay = [FSRecorder defaultAudioDelaySeconds];
        struct Case { const char* name; double silentFrom, silentFor; };
        const Case cases[] = {
            { "a plain take", -1.0, 0.0 },
            { "the host silent for 1.3 s mid-take", 2.9, 1.3 },
            { "the host silent for the first 0.7 s", 0.0, 0.7 },
        };
        for (const auto& c : cases)
        {
            const Measurement m = recordAndMeasure(device, delay, blockSize, url, c.silentFrom, c.silentFor);
            if (! m.ok)
            {
                ++failures;
                continue;
            }
            const bool ok = std::fabs(m.meanOffset) < 0.020 && m.smallest > -0.035 && m.largest < 0.035;
            printf("%s  %s: picture is %+.1f ms from the sound (%+.1f to %+.1f over %d kicks)\n",
                   ok ? "ok  " : "FAIL", c.name, m.meanOffset * 1000.0, m.smallest * 1000.0, m.largest * 1000.0, m.kicks);
            if (! ok)
                ++failures;
        }

        // An export with the bounce: every picture is there, and sound and
        // picture are in line, whatever the host's block size and the frame rate.
        {
            const Measurement raw = exportAndMeasure(0.0, 512, 60, url);
            if (! raw.ok)
                return 1;
            printf("      export, no correction: picture is %+.1f ms from the sound (%+.1f to %+.1f over %d kicks)\n",
                   raw.meanOffset * 1000.0, raw.smallest * 1000.0, raw.largest * 1000.0, raw.kicks);
        }
        struct ExportCase { int blockSize, framesPerSecond; };
        for (const ExportCase c : { ExportCase { 512, 60 }, ExportCase { 4096, 60 }, ExportCase { 441, 30 } })
        {
            const Measurement m = exportAndMeasure(fotosynth::BounceExport::defaultAudioDelaySeconds, c.blockSize, c.framesPerSecond, url);
            if (! m.ok)
            {
                ++failures;
                continue;
            }
            // One picture for every frame of the song, the first at its very start.
            const long long expected = (long long) std::ceil(seconds * c.framesPerSecond - 1.0e-6);
            const double window = 1.0 / c.framesPerSecond;
            const bool ok = std::fabs(m.meanOffset) < 0.015 && m.smallest > -0.012 - window && m.largest < 0.012 + window
                         && m.pictures == expected && m.missing == 0;
            printf("%s  export, %d-sample blocks at %d frames a second: picture is %+.1f ms from the sound (%+.1f to %+.1f over %d kicks); "
                   "%lld of %lld pictures, %lld missing\n",
                   ok ? "ok  " : "FAIL", c.blockSize, c.framesPerSecond, m.meanOffset * 1000.0, m.smallest * 1000.0, m.largest * 1000.0,
                   m.kicks, m.pictures, expected, m.missing);
            if (! ok)
                ++failures;
        }
        return failures == 0 ? 0 : 1;
    }
}
