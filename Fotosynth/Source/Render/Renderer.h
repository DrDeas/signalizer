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

/// Called once per frame for the current audio readings and control values.
- (void)setSource:(std::function<fotosynth::FrameInputs()>)source;

/// The largest size the picture is drawn at for a display of `size` pixels:
/// the same size up to about 2560 x 1440, the same shape beyond that.
+ (CGSize)renderSizeForDisplaySize:(CGSize)size;

/// Advances the picture by `dt` seconds and draws it at the given pixel size.
- (void)renderFrameWithDelta:(float)dt width:(NSUInteger)width height:(NSUInteger)height;

/// Draws the finished picture into `pass`, whose target is `targetSize`
/// pixels, fitted inside it with black bars if the shapes differ.
- (void)encodeOutputOn:(id<MTLCommandBuffer>)commandBuffer
                  pass:(MTLRenderPassDescriptor*)pass
            targetSize:(CGSize)targetSize;

/// The finished picture as 8-bit BGRA pixels, top row first. Waits for the GPU.
/// Returns nil before the first frame.
- (NSData*)copyOutputPixelsWidth:(NSUInteger*)width height:(NSUInteger*)height;

- (id<MTLCommandQueue>)commandQueue;
- (fotosynth::RenderStats)stats;
- (void)noteFramePresented:(CFTimeInterval)now;

@end
