/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.
*/

#include "BounceExport.h"

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#import "Recorder.h"
#import "../Render/Renderer.h"
#include "AudioTap.h"

#include <algorithm>
#include <cmath>

#include <pwd.h>
#include <unistd.h>

namespace fotosynth
{
    struct BounceExport::Impl
    {
        FSRenderer* renderer = nil;
        FSRecorder* recorder = nil;
        AudioTap tap;

        Settings settings;
        bool running = false;
        long long samplesTaken = 0;
        long long nextPicture = 0; ///< the index of the next picture to draw

        /// The sample at which picture `index` is due.
        long long sampleOfPicture(long long index) const
        {
            return (long long) std::ceil((double) index * settings.sampleRate / (double) settings.framesPerSecond - 1.0e-9);
        }

        double timeOfSample(long long sample) const { return (double) sample / settings.sampleRate; }
    };

    namespace
    {
        NSString* exportFolder()
        {
            NSString* home = NSHomeDirectory();
            if (const struct passwd* entry = getpwuid(getuid()))
                if (entry->pw_dir != nullptr)
                    home = @(entry->pw_dir) ?: home;

            NSFileManager* files = [NSFileManager defaultManager];
            NSString* folder = [[home stringByAppendingPathComponent:@"Movies"] stringByAppendingPathComponent:@"Fotosynth"];
            if (! ([files createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil]
                   && [files isWritableFileAtPath:folder]))
            {
                folder = [NSTemporaryDirectory() stringByAppendingPathComponent:@"Fotosynth"];
                [files createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil];
            }
            return folder;
        }
    }

    void BounceExport::log(const std::string& line)
    {
        @autoreleasepool
        {
            NSDateFormatter* formatter = [NSDateFormatter new];
            formatter.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
            formatter.dateFormat = @"yyyy-MM-dd HH:mm:ss.SSS";
            NSString* text = [NSString stringWithFormat:@"%@  %@\n", [formatter stringFromDate:[NSDate date]],
                              [NSString stringWithUTF8String:line.c_str()] ?: @"(unreadable line)"];
            NSString* path = [exportFolder() stringByAppendingPathComponent:@"Fotosynth export log.txt"];
            if (FILE* file = fopen(path.fileSystemRepresentation, "a"))
            {
                fputs(text.UTF8String, file);
                fclose(file);
            }
        }
    }

    BounceExport::BounceExport() : impl(std::make_unique<Impl>()) {}

    BounceExport::~BounceExport()
    {
        if (impl->running)
            finish("the exporter was destroyed", nullptr);
    }

    bool BounceExport::hasFailed() const
    {
        return impl->running && impl->recorder != nil && ! impl->recorder.recording;
    }

    bool BounceExport::begin(const Settings& settings, std::function<FrameInputs()> source, std::string& error)
    {
        @autoreleasepool
        {
            if (impl->running)
            {
                error = "an export is already running";
                return false;
            }

            id<MTLDevice> device = MTLCreateSystemDefaultDevice();
            if (device == nil)
            {
                error = "no Metal device is available on this Mac";
                return false;
            }

            // The export has a renderer of its own, so the picture on screen
            // and the picture in the file never disturb each other.
            NSString* message = nil;
            FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&message];
            if (renderer == nil)
            {
                error = message != nil ? message.UTF8String : "the renderer failed to start";
                return false;
            }

            impl->settings = settings;
            impl->settings.framesPerSecond = std::max(1, settings.framesPerSecond);
            if (impl->settings.sampleRate < 8000.0)
                impl->settings.sampleRate = 48000.0;
            impl->settings.width = std::max(2, settings.width & ~1);
            impl->settings.height = std::max(2, settings.height & ~1);

            renderer.fixedSize = CGSizeMake((CGFloat) impl->settings.width, (CGFloat) impl->settings.height);
            [renderer setSource:std::move(source)];

            impl->tap.setSampleRate(impl->settings.sampleRate);
            FSRecorder* recorder = [[FSRecorder alloc] initWithDevice:device tap:&impl->tap];
            recorder.audioDelaySeconds = settings.audioDelaySeconds;
            recorder.waitsForEncoder = YES;

            NSURL* url = [NSURL fileURLWithPath:@(settings.path.c_str()) ?: @""];
            if (! [recorder startWithURL:url
                                   width:(NSUInteger) impl->settings.width
                                  height:(NSUInteger) impl->settings.height
                         framesPerSecond:impl->settings.framesPerSecond
                                 quality:settings.quality
                                hostTime:0.0
                                   error:&message])
            {
                error = message != nil ? message.UTF8String : "the file could not be started";
                return false;
            }

            impl->renderer = renderer;
            impl->recorder = recorder;
            impl->samplesTaken = 0;
            impl->nextPicture = 0;
            impl->running = true;
            log("BEGIN " + settings.path + "  " + std::to_string(impl->settings.width) + "x" + std::to_string(impl->settings.height)
                + " at " + std::to_string(impl->settings.framesPerSecond) + " fps, quality " + std::to_string(settings.quality)
                + ", sample rate " + std::to_string(impl->settings.sampleRate));
            return true;
        }
    }

    bool BounceExport::isRunning() const { return impl->running; }

    void BounceExport::drawDuePictures()
    {
        if (! impl->running)
            return;
        @autoreleasepool
        {
            while (impl->sampleOfPicture(impl->nextPicture) <= impl->samplesTaken)
            {
                [impl->renderer renderFrameWithDelta:1.0f / (float) impl->settings.framesPerSecond
                                        displayWidth:(NSUInteger) impl->settings.width
                                       displayHeight:(NSUInteger) impl->settings.height];
                // The recorder reads the picture's time off the audio it has been given.
                [impl->recorder captureFromRenderer:impl->renderer hostTime:impl->timeOfSample(impl->samplesTaken)];
                ++impl->nextPicture;
            }
        }
    }

    int BounceExport::samplesUntilNextPicture() const
    {
        const long long left = impl->sampleOfPicture(impl->nextPicture) - impl->samplesTaken;
        return (int) std::min<long long>(1 << 20, std::max<long long>(0, left));
    }

    void BounceExport::addAudio(const float* left, const float* right, int numSamples)
    {
        if (! impl->running || left == nullptr || numSamples <= 0)
            return;

        // The tap holds a few seconds. Should a caller hand over more than
        // that between pictures, pass it on in pieces the recorder empties.
        int offset = 0;
        while (offset < numSamples)
        {
            const int piece = std::min(numSamples - offset, 16384);
            impl->tap.push(left + offset, right != nullptr ? right + offset : nullptr, piece, impl->timeOfSample(impl->samplesTaken));
            impl->samplesTaken += piece;
            offset += piece;
            if (offset < numSamples)
                [impl->recorder advanceClockTo:impl->timeOfSample(impl->samplesTaken)];
        }
    }

    void BounceExport::finish(const std::string& why, std::function<void(std::string, std::string)> done)
    {
        if (! impl->running)
        {
            if (done)
                done({}, "no export was running");
            return;
        }
        impl->running = false;

        @autoreleasepool
        {
            log("END   because " + why + "; song taken " + std::to_string(seconds()) + " s; pictures written "
                + std::to_string(picturesDrawn()) + ", missing " + std::to_string(picturesMissing()) + "; "
                + std::string([impl->recorder writerReport].UTF8String ?: ""));
            auto callback = std::make_shared<std::function<void(std::string, std::string)>>(std::move(done));
            [impl->recorder stopAtHostTime:impl->timeOfSample(impl->samplesTaken)
                                completion:^(NSURL* url, NSString* message) {
                log(url != nil ? "DONE  " + std::string(url.path.UTF8String ?: "")
                               : "FAILED " + std::string(message.UTF8String ?: "no reason given"));
                if (*callback)
                    (*callback)(url != nil ? std::string(url.path.UTF8String ?: "") : std::string(),
                                message != nil ? std::string(message.UTF8String ?: "") : std::string());
            }];
            impl->renderer = nil;
        }
    }

    double BounceExport::seconds() const { return impl->timeOfSample(impl->samplesTaken); }
    long long BounceExport::picturesDrawn() const { return impl->recorder != nil ? (long long) impl->recorder.framesWritten : 0; }
    long long BounceExport::picturesMissing() const { return impl->recorder != nil ? (long long) impl->recorder.framesDropped : 0; }

    std::string BounceExport::newFilePath()
    {
        @autoreleasepool
        {
            NSDateFormatter* formatter = [NSDateFormatter new];
            formatter.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
            formatter.dateFormat = @"yyyy-MM-dd 'at' HH.mm.ss";
            NSString* name = [NSString stringWithFormat:@"Fotosynth bounce %@.mp4", [formatter stringFromDate:[NSDate date]]];
            return std::string([exportFolder() stringByAppendingPathComponent:name].UTF8String ?: "");
        }
    }

    void BounceExport::revealInFinder(const std::string& path)
    {
        if (path.empty())
            return;
        NSURL* url = [NSURL fileURLWithPath:@(path.c_str()) ?: @""];
        dispatch_async(dispatch_get_main_queue(), ^{
            [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ url ]];
        });
    }
}
