/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.
*/

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>

#include "MetalView.h"

#include <algorithm>
#include <cmath>

namespace
{
    // Must match `Uniforms` in the shader source below, field for field.
    // Twelve floats, 48 bytes, in both.
    struct Uniforms
    {
        float resolution[2];
        float time;
        float level;
        float flow;
        float react;
        float brightness;
        float bass;
        float mid;
        float high;
        float kick;
        float padding;
    };

    // The shader is compiled from source when the view is created, so the
    // build needs no Metal toolchain step and the bundle carries no .metallib.
    NSString* const shaderSource = @R"METAL(
#include <metal_stdlib>
using namespace metal;

struct Uniforms
{
    float2 resolution;
    float time;
    float level;
    float flow;
    float react;
    float brightness;
    float bass;
    float mid;
    float high;
    float kick;
    float padding;
};

struct VertexOut
{
    float4 position [[position]];
    float2 uv;
};

vertex VertexOut fs_vertex(uint vid [[vertex_id]])
{
    // One triangle that covers the whole screen.
    float2 p = float2(float((vid << 1) & 2), float(vid & 2));
    VertexOut out;
    out.position = float4(p * 2.0 - 1.0, 0.0, 1.0);
    out.uv = p;
    return out;
}

static float hash21(float2 p)
{
    p = fract(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

static float valueNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + float2(1.0, 0.0));
    float c = hash21(i + float2(0.0, 1.0));
    float d = hash21(i + float2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

static float fbm(float2 p)
{
    float amplitude = 0.5;
    float sum = 0.0;
    for (int i = 0; i < 5; ++i)
    {
        sum += amplitude * valueNoise(p);
        p = p * 2.02 + float2(17.0, 9.0);
        amplitude *= 0.5;
    }
    return sum;
}

fragment float4 fs_fragment(VertexOut in [[stage_in]], constant Uniforms& u [[buffer(0)]])
{
    float aspect = u.resolution.x / max(u.resolution.y, 1.0);
    float2 uv = (in.uv - 0.5) * float2(aspect, 1.0) * 3.0;
    float t = u.flow;

    // Domain-warped smoke: the bass deepens the warp.
    float2 q = float2(fbm(uv + float2(0.0, t * 0.25)),
                      fbm(uv + float2(5.2, -t * 0.20)));
    float warp = 1.5 + 2.5 * u.bass * u.react;
    float2 r = float2(fbm(uv + warp * q + float2(1.7, 9.2) + 0.150 * t),
                      fbm(uv + warp * q + float2(8.3, 2.8) - 0.126 * t));
    float f = fbm(uv + warp * r);

    float3 background = float3(0.03, 0.02, 0.08);
    float3 mid = float3(0.10, 0.45, 0.55);
    float3 accent = float3(0.95, 0.62, 0.25);

    float3 colour = mix(background, mid, smoothstep(0.20, 0.75, f));
    colour = mix(colour, accent, smoothstep(0.55, 1.00, length(r)) * (0.35 + 0.65 * u.mid));

    // The highs sharpen the fine detail; a kick pushes light through the folds.
    float detail = fbm(uv * 4.0 + warp * r + float2(t * 0.3, 0.0));
    colour += accent * 0.25 * u.high * u.react * smoothstep(0.55, 0.90, detail);
    colour *= (0.6 + 1.8 * u.brightness) * (0.80 + 0.45 * u.kick * u.react);

    float2 v = in.uv - 0.5;
    colour *= 1.0 - 0.6 * dot(v, v);
    return float4(colour, 1.0);
}
)METAL";
}

@interface FSRenderer : NSObject <MTKViewDelegate>
- (instancetype)initWithDevice:(id<MTLDevice>)device error:(NSString**)error;
- (void)setSource:(std::function<fotosynth::FrameInputs()>)source;
- (fotosynth::RenderStats)stats;
@end

@implementation FSRenderer
{
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _pipeline;
    std::function<fotosynth::FrameInputs()> _source;
    CFTimeInterval _startTime;
    CFTimeInterval _lastFrameTime;
    CFTimeInterval _statsWindowStart;
    int _statsWindowFrames;
    CFTimeInterval _lastResizeTime;
    float _smoothedLevel;
    float _bass, _mid, _high;
    float _kickPulse;
    unsigned int _lastKicks;
    bool _haveKickCount;
    float _flow;
    fotosynth::RenderStats _stats;
}

- (instancetype)initWithDevice:(id<MTLDevice>)device error:(NSString**)error
{
    self = [super init];
    if (self == nil)
        return nil;

    _queue = [device newCommandQueue];

    NSError* libraryError = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:shaderSource options:nil error:&libraryError];
    if (library == nil)
    {
        if (error != nullptr)
            *error = [NSString stringWithFormat:@"shader compile failed: %@", libraryError.localizedDescription];
        return nil;
    }

    MTLRenderPipelineDescriptor* descriptor = [MTLRenderPipelineDescriptor new];
    descriptor.vertexFunction = [library newFunctionWithName:@"fs_vertex"];
    descriptor.fragmentFunction = [library newFunctionWithName:@"fs_fragment"];
    descriptor.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;

    NSError* pipelineError = nil;
    _pipeline = [device newRenderPipelineStateWithDescriptor:descriptor error:&pipelineError];
    if (_pipeline == nil)
    {
        if (error != nullptr)
            *error = [NSString stringWithFormat:@"pipeline creation failed: %@", pipelineError.localizedDescription];
        return nil;
    }

    _startTime = CACurrentMediaTime();
    _lastFrameTime = _startTime;
    _statsWindowStart = _startTime;
    return self;
}

- (void)setSource:(std::function<fotosynth::FrameInputs()>)source
{
    _source = std::move(source);
}

- (fotosynth::RenderStats)stats
{
    return _stats;
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size
{
    (void) view;
    _lastResizeTime = CACurrentMediaTime();
    _stats.pixelWidth = (int) size.width;
    _stats.pixelHeight = (int) size.height;
}

- (void)drawInMTKView:(MTKView*)view
{
    MTLRenderPassDescriptor* pass = view.currentRenderPassDescriptor;
    id<CAMetalDrawable> drawable = view.currentDrawable;
    if (pass == nil || drawable == nil)
        return;

    const CFTimeInterval now = CACurrentMediaTime();
    const float dt = (float) std::min(0.1, std::max(0.0, now - _lastFrameTime));
    _lastFrameTime = now;

    fotosynth::FrameInputs inputs;
    if (_source)
        inputs = _source();

    // Ease toward the incoming level so the picture swells, not flickers.
    const float target = std::min(1.0f, std::max(0.0f, inputs.level));
    const float rate = target > _smoothedLevel ? 30.0f : 6.0f;
    _smoothedLevel += (target - _smoothedLevel) * (1.0f - std::exp(-rate * dt));

    const float bandBlend = 1.0f - std::exp(-18.0f * dt);
    _bass += (std::min(1.0f, std::max(0.0f, inputs.bass)) - _bass) * bandBlend;
    _mid += (std::min(1.0f, std::max(0.0f, inputs.mid)) - _mid) * bandBlend;
    _high += (std::min(1.0f, std::max(0.0f, inputs.high)) - _high) * bandBlend;

    // Each new kick sets a pulse that fades over about a third of a second.
    if (_haveKickCount && inputs.kicks != _lastKicks)
        _kickPulse = std::max(_kickPulse, 0.5f + 0.5f * std::min(1.0f, inputs.kickStrength));
    _lastKicks = inputs.kicks;
    _haveKickCount = true;
    _kickPulse *= std::exp(-7.0f * dt);

    // Motion runs on its own clock, which the mids push forward and a kick nudges.
    _flow += dt * (0.6f + (2.2f * _mid + 1.5f * _kickPulse) * inputs.react);

    const CGSize size = view.drawableSize;
    Uniforms uniforms {};
    uniforms.resolution[0] = (float) size.width;
    uniforms.resolution[1] = (float) size.height;
    uniforms.time = (float) (now - _startTime);
    uniforms.level = _smoothedLevel;
    uniforms.flow = _flow;
    uniforms.react = inputs.react;
    uniforms.brightness = inputs.brightness;
    uniforms.bass = _bass;
    uniforms.mid = _mid;
    uniforms.high = _high;
    uniforms.kick = _kickPulse;

    id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];
    id<MTLRenderCommandEncoder> encoder = [commandBuffer renderCommandEncoderWithDescriptor:pass];
    [encoder setRenderPipelineState:_pipeline];
    [encoder setFragmentBytes:&uniforms length:sizeof(uniforms) atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];

    // While the window is being resized, present in step with the window's
    // own redraw. Otherwise the previous frame is shown stretched or torn
    // for a moment at each new size.
    const bool resizing = view.inLiveResize || (now - _lastResizeTime) < 0.25;
    CAMetalLayer* metalLayer = [view.layer isKindOfClass:[CAMetalLayer class]] ? (CAMetalLayer*) view.layer : nil;
    if (metalLayer != nil && metalLayer.presentsWithTransaction != resizing)
        metalLayer.presentsWithTransaction = resizing;

    if (resizing && metalLayer != nil)
    {
        [commandBuffer commit];
        [commandBuffer waitUntilScheduled];
        [drawable present];
    }
    else
    {
        [commandBuffer presentDrawable:drawable];
        [commandBuffer commit];
    }

    _stats.pixelWidth = (int) size.width;
    _stats.pixelHeight = (int) size.height;
    ++_stats.framesDrawn;
    ++_statsWindowFrames;
    if (now - _statsWindowStart >= 1.0)
    {
        _stats.framesPerSecond = _statsWindowFrames / (now - _statsWindowStart);
        _statsWindowFrames = 0;
        _statsWindowStart = now;
    }
}
@end

namespace fotosynth
{
    struct MetalView::Impl
    {
        MTKView* view = nil;
        FSRenderer* renderer = nil;
        std::string error;
        std::string deviceName;
    };

    MetalView::MetalView() : impl(std::make_unique<Impl>())
    {
        @autoreleasepool
        {
            id<MTLDevice> device = MTLCreateSystemDefaultDevice();
            if (device == nil)
            {
                impl->error = "no Metal device is available on this Mac";
                return;
            }
            impl->deviceName = device.name.UTF8String != nullptr ? device.name.UTF8String : "";

            NSString* rendererError = nil;
            FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&rendererError];
            if (renderer == nil)
            {
                impl->error = rendererError != nil ? rendererError.UTF8String : "renderer failed to start";
                return;
            }

            MTKView* view = [[MTKView alloc] initWithFrame:NSMakeRect(0, 0, 960, 540) device:device];
            view.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
            view.clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
            view.framebufferOnly = YES;
            view.preferredFramesPerSecond = 60;
            view.enableSetNeedsDisplay = NO;
            view.paused = NO;
            // JUCE sets this view's frame itself. With an autoresizing mask
            // AppKit resizes it as well, and in Logic the two fight: the
            // window flickers larger and can run away.
            view.autoresizingMask = NSViewNotSizable;
            view.autoResizeDrawable = YES;
            view.layerContentsPlacement = NSViewLayerContentsPlacementTopLeft;
            view.delegate = renderer;

            impl->renderer = renderer;
            impl->view = view;
        }
    }

    MetalView::~MetalView()
    {
        stop();
    }

    bool MetalView::isAvailable() const { return impl->view != nil; }
    std::string MetalView::error() const { return impl->error; }
    std::string MetalView::deviceName() const { return impl->deviceName; }
    void* MetalView::nativeView() const { return (__bridge void*) impl->view; }

    void MetalView::setFrameSource(std::function<FrameInputs()> source)
    {
        if (impl->renderer != nil)
            [impl->renderer setSource:std::move(source)];
    }

    void MetalView::stop()
    {
        if (impl->view != nil)
        {
            impl->view.paused = YES;
            impl->view.delegate = nil;
        }
        if (impl->renderer != nil)
            [impl->renderer setSource:nullptr];
    }

    RenderStats MetalView::stats() const
    {
        return impl->renderer != nil ? [impl->renderer stats] : RenderStats {};
    }
}
