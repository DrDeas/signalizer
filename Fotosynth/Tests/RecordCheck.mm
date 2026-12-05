/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Records a short take with the real renderer and recorder, without a
    window, then opens the finished file and checks it: its length, its
    picture size, and that it has sound. With --images it also prints one
    frame read back from the file as a small base64 JPEG.

        FotosynthRecordCheck [--images]
*/

#import <AVFoundation/AVFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <Metal/Metal.h>

#import "../Source/Recording/Recorder.h"
#import "../Source/Render/Renderer.h"
#include "../Source/Recording/RecordingSettings.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace
{
    int failures = 0;

    void check(bool ok, NSString* what)
    {
        printf("%s  %s\n", ok ? "ok  " : "FAIL", what.UTF8String);
        if (! ok)
            ++failures;
    }
}

int main(int argc, const char* argv[])
{
    @autoreleasepool
    {
        const bool printImages = argc > 1 && std::strcmp(argv[1], "--images") == 0;

        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil)
        {
            printf("SKIPPED: this machine has no Metal device, so nothing was recorded.\n");
            return 77;
        }

        NSString* error = nil;
        FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&error];
        if (renderer == nil)
        {
            printf("FAIL  renderer: %s\n", error.UTF8String);
            return 1;
        }

        const NSUInteger width = 1280, height = 720;
        const int framesPerSecond = 60, totalFrames = 150; // two and a half seconds
        const double sampleRate = 48000.0;
        renderer.fixedSize = CGSizeMake(width, height);

        int frame = 0;
        [renderer setSource:[&frame]
        {
            const float t = (float) frame / 60.0f;
            fotosynth::FrameInputs inputs;
            inputs.kicks = (unsigned int) (t / 0.5f);
            inputs.kickStrength = 1.0f;
            inputs.bass = std::fmod(t, 0.5f) < 0.05f ? 1.0f : 0.2f;
            inputs.mid = 0.5f;
            inputs.high = 0.2f;
            return inputs;
        }];

        fotosynth::AudioTap tap;
        tap.setSampleRate(sampleRate);

        NSURL* url = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:@"fotosynth-record-check.mp4"]];
        FSRecorder* recorder = [[FSRecorder alloc] initWithDevice:device tap:&tap];
        recorder.waitsForEncoder = YES; // this take runs as fast as the machine allows, not live
        if (! [recorder startWithURL:url width:width height:height framesPerSecond:framesPerSecond quality:fotosynth::defaultRecordQuality hostTime:0.0 error:&error])
        {
            printf("FAIL  could not start recording: %s\n", error.UTF8String);
            return 1;
        }

        // Each frame: a 60th of a second of a 440 Hz tone, then one picture.
        std::vector<float> tone(800);
        long long sample = 0;
        for (frame = 0; frame < totalFrames; ++frame)
        {
            for (auto& s : tone)
                s = 0.25f * (float) std::sin(2.0 * M_PI * 440.0 * (double) sample++ / sampleRate);
            tap.push(tone.data(), tone.data(), (int) tone.size(), (double) frame / framesPerSecond);

            [renderer renderFrameWithDelta:1.0f / 60.0f displayWidth:width displayHeight:height];
            [recorder captureFromRenderer:renderer hostTime:(double) frame / framesPerSecond];
        }

        __block bool finished = false;
        __block NSString* stopError = nil;
        [recorder stopAtHostTime:(double) totalFrames / framesPerSecond completion:^(NSURL*, NSString* message) {
            stopError = message;
            finished = true;
        }];
        for (int i = 0; i < 300 && ! finished; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);

        check(finished && stopError == nil,
              [NSString stringWithFormat:@"the take was written and closed%@", stopError != nil ? [@": " stringByAppendingString:stopError] : @""]);
        check(recorder.framesWritten == (NSUInteger) totalFrames && recorder.framesDropped == 0,
              [NSString stringWithFormat:@"%lu of %d frames written, %lu dropped",
                  (unsigned long) recorder.framesWritten, totalFrames, (unsigned long) recorder.framesDropped]);
        if (! finished || stopError != nil)
            return 1;

        // Open the finished file the way a player would.
        AVURLAsset* asset = [AVURLAsset URLAssetWithURL:url options:nil];
        const double duration = CMTimeGetSeconds(asset.duration);
        check(std::fabs(duration - 2.5) < 0.1, [NSString stringWithFormat:@"the file is %.2f seconds long (expected 2.50)", duration]);

        AVAssetTrack* video = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
        AVAssetTrack* audio = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
        check(video != nil && (NSUInteger) video.naturalSize.width == width && (NSUInteger) video.naturalSize.height == height,
              [NSString stringWithFormat:@"video track is %.0f x %.0f at %.1f frames a second",
                  video.naturalSize.width, video.naturalSize.height, (double) video.nominalFrameRate]);
        check(video != nil && std::fabs(video.nominalFrameRate - 60.0f) < 1.0f, @"the frame rate is 60");
        const double audioSeconds = audio != nil ? CMTimeGetSeconds(audio.timeRange.duration) : 0.0;
        check(audio != nil && std::fabs(audioSeconds - 2.5) < 0.15,
              [NSString stringWithFormat:@"audio track is %.2f seconds long", audioSeconds]);

        NSNumber* size = nil;
        [url getResourceValue:&size forKey:NSURLFileSizeKey error:nil];
        printf("      file size: %.0f KB\n", size.doubleValue / 1024.0);

        // Read one frame back out of the file and check it is a real picture.
        AVAssetImageGenerator* generator = [AVAssetImageGenerator assetImageGeneratorWithAsset:asset];
        generator.appliesPreferredTrackTransform = YES;
        generator.maximumSize = CGSizeMake(480, 270);
        NSError* imageError = nil;
        CGImageRef image = [generator copyCGImageAtTime:CMTimeMakeWithSeconds(2.0, 600) actualTime:nullptr error:&imageError];
        check(image != nullptr, @"a frame can be read back from the file");
        if (image != nullptr)
        {
            NSMutableData* jpeg = [NSMutableData data];
            CGImageDestinationRef destination =
                CGImageDestinationCreateWithData((__bridge CFMutableDataRef) jpeg, CFSTR("public.jpeg"), 1, nullptr);
            NSDictionary* options = @{ (__bridge NSString*) kCGImageDestinationLossyCompressionQuality: @0.55 };
            CGImageDestinationAddImage(destination, image, (__bridge CFDictionaryRef) options);
            CGImageDestinationFinalize(destination);
            CFRelease(destination);
            CGImageRelease(image);

            if (printImages)
            {
                NSString* encoded = [jpeg base64EncodedStringWithOptions:0];
                printf("IMAGE-BEGIN RecordedFrame\n");
                for (NSUInteger offset = 0; offset < encoded.length; offset += 120)
                    printf("IMAGE-DATA %s\n",
                           [encoded substringWithRange:NSMakeRange(offset, MIN((NSUInteger) 120, encoded.length - offset))].UTF8String);
                printf("IMAGE-END RecordedFrame\n");
            }
        }

        [[NSFileManager defaultManager] removeItemAtURL:url error:nil];
        return failures == 0 ? 0 : 1;
    }
}
