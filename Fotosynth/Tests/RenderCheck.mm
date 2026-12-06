/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Draws every scene with the real Metal renderer, without a window, and
    checks that a picture comes out. With --images it also prints each
    picture as a small base64 JPEG, so it can be looked at from a build log.

        FotosynthRenderCheck [--images]
*/

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <Metal/Metal.h>

#import "../Source/Render/Renderer.h"
#include "../Source/Render/Palettes.h"
#include "../Source/Render/Scenes.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
    constexpr NSUInteger width = 480, height = 270;

    NSData* jpegFromBGRA(NSData* pixels, NSUInteger w, NSUInteger h)
    {
        CGColorSpaceRef colourSpace = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef) pixels);
        CGImageRef image = CGImageCreate(w, h, 8, 32, w * 4, colourSpace,
                                         (CGBitmapInfo) kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little,
                                         provider, nullptr, false, kCGRenderingIntentDefault);
        NSMutableData* jpeg = [NSMutableData data];
        CGImageDestinationRef destination =
            CGImageDestinationCreateWithData((__bridge CFMutableDataRef) jpeg, CFSTR("public.jpeg"), 1, nullptr);
        NSDictionary* options = @{ (__bridge NSString*) kCGImageDestinationLossyCompressionQuality: @0.55 };
        CGImageDestinationAddImage(destination, image, (__bridge CFDictionaryRef) options);
        CGImageDestinationFinalize(destination);
        CFRelease(destination);
        CGImageRelease(image);
        CGDataProviderRelease(provider);
        CGColorSpaceRelease(colourSpace);
        return jpeg;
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
            printf("SKIPPED: this machine has no Metal device, so nothing was drawn.\n");
            return 77;
        }
        printf("Metal device: %s\n", device.name.UTF8String);

        int failures = 0;
        for (int scene = 0; scene < fotosynth::numScenes; ++scene)
        {
            NSString* error = nil;
            FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&error];
            if (renderer == nil)
            {
                printf("FAIL  renderer: %s\n", error.UTF8String);
                return 1;
            }

            // Synthetic music: a kick every half second and an accent every four.
            int frame = 0;
            const int palette = scene % fotosynth::numPalettes;
            [renderer setSource:[&frame, scene, palette]
            {
                const float t = (float) frame / 60.0f;
                const float beat = std::fmod(t, 0.5f) / 0.5f;
                fotosynth::FrameInputs inputs;
                inputs.scene = scene;
                inputs.palette = palette;
                inputs.kicks = (unsigned int) (t / 0.5f);
                inputs.accents = (unsigned int) (t / 4.0f);
                inputs.kickStrength = 1.0f;
                inputs.bass = beat < 0.1f ? 1.0f : 0.2f;
                inputs.mid = 0.45f + 0.3f * std::sin(t * 0.7f);
                inputs.high = (beat > 0.5f && beat < 0.56f) ? 0.8f : 0.1f;
                inputs.level = 0.5f;

                // A made-up spectrum and waveform for the scenes that draw them.
                for (int i = 0; i < fotosynth::FrameInputs::audioDataPoints; ++i)
                {
                    const float x = (float) i / 255.0f;
                    inputs.spectrum[i] = std::fmin(1.0f, 0.75f * std::exp(-x * 9.0f) * (0.4f + 0.6f * inputs.bass) + 0.3f * (1.0f - x)
                                                         + 0.3f * std::exp(-std::pow((x - 0.45f) / 0.18f, 2.0f)));
                    inputs.spectrumPeaks[i] = std::fmin(1.0f, inputs.spectrum[i] + 0.06f);
                    inputs.waveformLeft[i] = 0.5f * std::sin(x * 14.0f + t * 20.0f) + 0.2f * std::sin(x * 61.0f + t * 31.0f);
                    // The right channel a little out of step with the left, so the stereo picture opens up.
                    inputs.waveformRight[i] = 0.5f * std::sin(x * 14.0f + t * 20.0f + 0.9f) + 0.2f * std::sin(x * 47.0f + t * 31.0f);
                }
                return inputs;
            }];

            for (frame = 0; frame < 300; ++frame)
                [renderer renderFrameWithDelta:1.0f / 60.0f displayWidth:width displayHeight:height];

            NSUInteger w = 0, h = 0;
            NSData* pixels = [renderer copyOutputPixelsWidth:&w height:&h];
            const char* name = fotosynth::scenes[scene].name;
            if (pixels == nil || w != width || h != height)
            {
                printf("FAIL  %s: no picture came back\n", name);
                ++failures;
                continue;
            }

            // A real picture is neither black nor one flat colour.
            const unsigned char* bytes = (const unsigned char*) pixels.bytes;
            double sum = 0.0, sumSquares = 0.0;
            const double count = (double) (w * h);
            for (NSUInteger i = 0; i < w * h; ++i)
            {
                const double luma = (0.114 * bytes[i * 4] + 0.587 * bytes[i * 4 + 1] + 0.299 * bytes[i * 4 + 2]) / 255.0;
                sum += luma;
                sumSquares += luma * luma;
            }
            const double mean = sum / count;
            const double spread = std::sqrt(std::max(0.0, sumSquares / count - mean * mean));
            const bool ok = mean > 0.02 && mean < 0.95 && spread > 0.03;
            printf("%s  %s: average brightness %.3f, contrast %.3f\n", ok ? "ok  " : "FAIL", name, mean, spread);
            if (! ok)
                ++failures;

            if (printImages)
            {
                NSString* encoded = [jpegFromBGRA(pixels, w, h) base64EncodedStringWithOptions:0];
                printf("IMAGE-BEGIN %s\n", name);
                for (NSUInteger offset = 0; offset < encoded.length; offset += 120)
                    printf("IMAGE-DATA %s\n",
                           [encoded substringWithRange:NSMakeRange(offset, MIN((NSUInteger) 120, encoded.length - offset))].UTF8String);
                printf("IMAGE-END %s\n", name);
            }
        }
        // Every scene with unusual settings: none may draw a value that is
        // not a number, which the trails would then keep and spread.
        for (int scene = 0; scene < fotosynth::numScenes; ++scene)
        {
            NSString* error = nil;
            FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&error];
            unsigned int seed = 12345u + (unsigned int) scene * 977u;
            auto next = [&seed] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; };
            fotosynth::FrameInputs look;
            int frame = 0;
            [renderer setSource:[&look, &frame]
            {
                fotosynth::FrameInputs inputs = look;
                const float t = (float) frame / 60.0f;
                inputs.kicks = (unsigned int) (t / 0.25f);
                inputs.accents = (unsigned int) (t / 1.0f);
                inputs.bass = (frame % 15) < 3 ? 1.0f : 0.0f;
                inputs.mid = (frame % 40) < 20 ? 1.0f : 0.0f;
                inputs.high = (frame % 7) < 2 ? 1.0f : 0.0f;
                for (int i = 0; i < fotosynth::FrameInputs::audioDataPoints; ++i)
                {
                    inputs.spectrum[i] = (i + frame) % 9 < 4 ? 1.0f : 0.0f;
                    inputs.spectrumPeaks[i] = 1.0f;
                    inputs.waveformLeft[i] = (i % 2) ? 1.0f : -1.0f;
                    inputs.waveformRight[i] = -inputs.waveformLeft[i];
                }
                return inputs;
            }];

            NSUInteger broken = 0, brokenKept = 0;
            for (int round = 0; round < 8; ++round)
            {
                // The first rounds sit at the ends of every range; the rest are drawn by lot.
                auto pick = [&] { return round == 0 ? 0.0f : round == 1 ? 1.0f : (next() < 0.3f ? std::round(next()) : next()); };
                look.scene = scene;
                look.palette = round % fotosynth::numPalettes;
                look.react = pick(); look.brightness = pick(); look.chaos = pick();
                look.trails = pick(); look.heat = pick(); look.vignette = pick();
                look.symmetry = (int) (pick() * 12.0f + 0.5f);
                look.kickStrength = 1.0f;
                look.level = 1.0f;
                for (int i = 0; i < 40; ++i, ++frame)
                {
                    [renderer renderFrameWithDelta:1.0f / 30.0f displayWidth:480 displayHeight:270];
                    if (i % 8 == 7)
                        broken += [renderer brokenPixelsInScene];
                }
                brokenKept += [renderer brokenPixelsInPicture];
            }
            printf("%s  %s with unusual settings: %lu broken pixels drawn, %lu kept\n", brokenKept == 0 ? (broken == 0 ? "ok  " : "note") : "FAIL",
                   fotosynth::scenes[scene].name, (unsigned long) broken, (unsigned long) brokenKept);
            if (brokenKept != 0)
                ++failures;
        }

        // A broken value that does get into the kept picture must not stay there.
        {
            NSString* error = nil;
            FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&error];
            [renderer setSource:[]
            {
                fotosynth::FrameInputs inputs;
                inputs.scene = 0;
                inputs.palette = 1;
                inputs.chaos = 0.6f;
                inputs.trails = 0.6f;
                inputs.mid = 0.5f;
                return inputs;
            }];
            auto redAndBlue = [&]
            {
                NSUInteger w = 0, h = 0;
                NSData* pixels = [renderer copyOutputPixelsWidth:&w height:&h];
                const unsigned char* bytes = (const unsigned char*) pixels.bytes;
                double sum = 0.0;
                for (NSUInteger i = 0; i < w * h; ++i)
                    sum += bytes[i * 4] + bytes[i * 4 + 2];
                return sum / (double) (w * h * 2) / 255.0;
            };
            for (int i = 0; i < 60; ++i)
                [renderer renderFrameWithDelta:1.0f / 60.0f displayWidth:480 displayHeight:270];
            const double before = redAndBlue();
            [renderer spoilPictureForTesting];
            const NSUInteger spoiled = [renderer brokenPixelsInPicture];
            for (int i = 0; i < 240; ++i)
                [renderer renderFrameWithDelta:1.0f / 60.0f displayWidth:480 displayHeight:270];
            const double after = redAndBlue();
            const NSUInteger left = [renderer brokenPixelsInPicture];
            const bool ok = spoiled > 0 && left == 0 && after > before * 0.6 && after < before * 1.6;
            printf("%s  a spoiled picture recovers: %lu broken pixels, then %lu; red and blue %.3f before, %.3f after\n",
                   ok ? "ok  " : "FAIL", (unsigned long) spoiled, (unsigned long) left, before, after);
            if (! ok)
                ++failures;
        }

        // The frame shape: the picture is the largest of that shape that fits the display.
        struct ShapeCase { float aspect; NSUInteger displayWidth, displayHeight, expectWidth, expectHeight; };
        const ShapeCase cases[] = {
            { 0.0f,          1280, 720, 1280, 720 },  // fills the display
            { 16.0f / 9.0f,  1280, 720, 1280, 720 },
            { 9.0f / 16.0f,  1280, 720,  405, 720 },  // vertical inside a wide window
            { 1.0f,          1280, 720,  720, 720 },
            { 2.39f,         1280, 720, 1280, 536 },  // cinema inside 16:9
            { 16.0f / 9.0f,   720, 1280, 720, 405 },  // wide inside a tall window
        };
        for (const auto& c : cases)
        {
            NSString* error = nil;
            FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&error];
            const float aspect = c.aspect;
            [renderer setSource:[aspect]
            {
                fotosynth::FrameInputs inputs;
                inputs.aspect = aspect;
                return inputs;
            }];
            [renderer renderFrameWithDelta:1.0f / 60.0f displayWidth:c.displayWidth displayHeight:c.displayHeight];
            NSUInteger w = 0, h = 0;
            [renderer copyOutputPixelsWidth:&w height:&h];
            const bool ok = w == c.expectWidth && h == c.expectHeight;
            printf("%s  frame shape %.3f in a %lux%lu display draws %lux%lu\n", ok ? "ok  " : "FAIL", (double) c.aspect,
                   (unsigned long) c.displayWidth, (unsigned long) c.displayHeight, (unsigned long) w, (unsigned long) h);
            if (! ok)
                ++failures;
        }

        return failures == 0 ? 0 : 1;
    }
}
