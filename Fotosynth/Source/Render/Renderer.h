/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    The Metal renderer. Objective-C++; include only from .mm files.

    The renderer owns the picture. It is not tied to any window: views,
    the output window and tests all ask it to advance a frame and then draw
    or read the result. Use from the main thread only.
*/

#pragma once

#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#include "FrameInputs.h"

#include <functional>

@interface FSRenderer : NSObject

- (instancetype)initWithDevice:(id<MTLDevice>)device error:(NSString**)error;

@property (nonatomic, readonly) id<MTLDevice> device;

/// When set (non-zero), the picture is drawn at exactly this size, whatever
/// the display and the frame shape ask for. Used while recording.
@property (nonatomic) CGSize fixedSize;

/// Called once per frame for the current audio readings and control values.
- (void)setSource:(std::function<fotosynth::FrameInputs()>)source;

/// The size the picture is drawn at for a display of `size` pixels. With
/// an aspect (width over height) the picture is the largest of that shape
/// that fits the display; with 0 it fills the display. Either way it is
/// capped at about 2560 x 1440 pixels, keeping its shape.
+ (CGSize)renderSizeForDisplaySize:(CGSize)size aspect:(float)aspect;

/// Advances the picture by `dt` seconds and draws it for a display of the
/// given pixel size, in the shape the current settings ask for.
- (void)renderFrameWithDelta:(float)dt displayWidth:(NSUInteger)width displayHeight:(NSUInteger)height;

/// Draws the finished picture into `pass`, whose target is `targetSize`
/// pixels, fitted inside it with black bars if the shapes differ.
- (void)encodeOutputOn:(id<MTLCommandBuffer>)commandBuffer
                  pass:(MTLRenderPassDescriptor*)pass
            targetSize:(CGSize)targetSize;

/// The finished picture as 8-bit BGRA pixels, top row first. Waits for the GPU.
/// Returns nil before the first frame.
- (NSData*)copyOutputPixelsWidth:(NSUInteger*)width height:(NSUInteger*)height;

/// Scenes are built the first time each is shown. This builds them all
/// now, and reports the first that fails: for tests.
- (BOOL)buildEveryScene:(NSString**)error;

/// For tests. How many pixels hold a value that is not a number (or is
/// infinite): in the scene as just drawn, or in the picture kept between frames.
- (NSUInteger)brokenPixelsInScene;
- (NSUInteger)brokenPixelsInPicture;

/// For tests. Fills the red and blue of the kept picture with infinity,
/// as one bad pixel from a scene would in time.
- (void)spoilPictureForTesting;

- (id<MTLCommandQueue>)commandQueue;
- (fotosynth::RenderStats)stats;
- (void)noteFramePresented:(CFTimeInterval)now;

@end
