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
            __block int frame = 0;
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
                return inputs;
            }];

            for (frame = 0; frame < 300; ++frame)
                [renderer renderFrameWithDelta:1.0f / 60.0f width:width height:height];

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
        return failures == 0 ? 0 : 1;
    }
}
