/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.

    Each frame is drawn in passes, all full-screen triangles:
      scene  -> the scene, in linear light, into a half-float texture
      frame  -> symmetry fold plus trails (feedback from the previous frame)
      bright -> the parts bright enough to glow, at quarter size
      blur   -> four separable blur passes over that
      output -> picture plus glow, exposure, vignette, tone map, to the screen
*/

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>

#include "MetalView.h"
#include "FlashGuard.h"
#include "Palettes.h"
#include "Scenes.h"
#include "Shaders.h"

#include <algorithm>
#include <cmath>

namespace
{
    // Must match `Uniforms` in Shaders.h, field for field.
    struct Uniforms
    {
        float resolution[2];
        float time;
        float flow;
        float bass, mid, high, kick;
        float react, chaos, trails, heat;
        float brightness, symmetry, vignette, level;
        float palette[5][4];
        float blurStep[2];
        float morph;
        float accent;
    };
    static_assert(sizeof(Uniforms) == 160, "Uniforms must match the shader's layout");

    constexpr MTLPixelFormat workingFormat = MTLPixelFormatRGBA16Float;

    // The picture is drawn at the window's pixel size up to this many
    // pixels (about 2560 x 1440), then scaled up, so a very large window
    // does not cost more than the GPU can draw at 60 frames a second.
    constexpr double maxRenderPixels = 2560.0 * 1440.0 * 1.15;

    float srgbToLinear(unsigned int channel)
    {
        const float c = (float) channel / 255.0f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }

    void paletteToLinear(int index, float out[5][4])
    {
        const auto& palette = fotosynth::palettes[std::min(std::max(index, 0), fotosynth::numPalettes - 1)];
        for (int i = 0; i < 5; ++i)
        {
            const unsigned int hex = palette.colours[i];
            out[i][0] = srgbToLinear((hex >> 16) & 0xff);
            out[i][1] = srgbToLinear((hex >> 8) & 0xff);
            out[i][2] = srgbToLinear(hex & 0xff);
            out[i][3] = 1.0f;
        }
    }

    float clamp01(float x) { return std::min(1.0f, std::max(0.0f, x)); }
}

@interface FSRenderer : NSObject <MTKViewDelegate>
- (instancetype)initWithDevice:(id<MTLDevice>)device error:(NSString**)error;
- (void)setSource:(std::function<fotosynth::FrameInputs()>)source;
- (fotosynth::RenderStats)stats;
@end

@implementation FSRenderer
{
    id<MTLDevice> _device;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _scenePipelines[fotosynth::numScenes];
    id<MTLRenderPipelineState> _framePipeline, _brightPipeline, _blurPipeline, _outputPipeline;
    id<MTLSamplerState> _sampler;

    id<MTLTexture> _sceneTexture;
    id<MTLTexture> _accum[2];
    id<MTLTexture> _bloom[2];
    int _accumIndex;
    bool _historyValid;

    std::function<fotosynth::FrameInputs()> _source;
    CFTimeInterval _startTime, _lastFrameTime, _statsWindowStart, _lastResizeTime;
    int _statsWindowFrames;

    float _smoothedLevel, _bass, _mid, _high, _kickPulse, _flow;
    unsigned int _lastKicks;
    bool _haveKickCount;
    fotosynth::FlashGuard _flashGuard;

    unsigned int _lastAccents;
    bool _haveAccentCount;
    float _morph, _morphTarget, _accentPulse;

    float _palette[5][4];
    bool _havePalette;

    fotosynth::RenderStats _stats;
}

- (id<MTLRenderPipelineState>)pipelineWithLibrary:(id<MTLLibrary>)library
                                         fragment:(NSString*)fragment
                                           format:(MTLPixelFormat)format
                                            error:(NSString**)error
{
    MTLRenderPipelineDescriptor* descriptor = [MTLRenderPipelineDescriptor new];
    descriptor.vertexFunction = [library newFunctionWithName:@"fs_vertex"];
    descriptor.fragmentFunction = [library newFunctionWithName:fragment];
    descriptor.colorAttachments[0].pixelFormat = format;

    NSError* pipelineError = nil;
    id<MTLRenderPipelineState> pipeline = [_device newRenderPipelineStateWithDescriptor:descriptor error:&pipelineError];
    if (pipeline == nil && error != nullptr)
        *error = [NSString stringWithFormat:@"pipeline %@ failed: %@", fragment, pipelineError.localizedDescription];
    return pipeline;
}

- (instancetype)initWithDevice:(id<MTLDevice>)device error:(NSString**)error
{
    self = [super init];
    if (self == nil)
        return nil;

    _device = device;
    _queue = [device newCommandQueue];

    NSError* libraryError = nil;
    NSString* source = [NSString stringWithUTF8String:fotosynth::shaderSource];
    id<MTLLibrary> library = [device newLibraryWithSource:source options:nil error:&libraryError];
    if (library == nil)
    {
        if (error != nullptr)
            *error = [NSString stringWithFormat:@"shader compile failed: %@", libraryError.localizedDescription];
        return nil;
    }

    for (int i = 0; i < fotosynth::numScenes; ++i)
    {
        NSString* fragment = [NSString stringWithUTF8String:fotosynth::scenes[i].fragment];
        _scenePipelines[i] = [self pipelineWithLibrary:library fragment:fragment format:workingFormat error:error];
        if (_scenePipelines[i] == nil)
            return nil;
    }
    _framePipeline = [self pipelineWithLibrary:library fragment:@"fs_frame" format:workingFormat error:error];
    _brightPipeline = [self pipelineWithLibrary:library fragment:@"fs_bright" format:workingFormat error:error];
    _blurPipeline = [self pipelineWithLibrary:library fragment:@"fs_blur" format:workingFormat error:error];
    _outputPipeline = [self pipelineWithLibrary:library fragment:@"fs_output" format:MTLPixelFormatBGRA8Unorm error:error];
    if (_framePipeline == nil || _brightPipeline == nil || _blurPipeline == nil || _outputPipeline == nil)
        return nil;

    MTLSamplerDescriptor* sampler = [MTLSamplerDescriptor new];
    sampler.minFilter = MTLSamplerMinMagFilterLinear;
    sampler.magFilter = MTLSamplerMinMagFilterLinear;
    sampler.sAddressMode = MTLSamplerAddressModeMirrorRepeat;
    sampler.tAddressMode = MTLSamplerAddressModeMirrorRepeat;
    _sampler = [device newSamplerStateWithDescriptor:sampler];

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

- (id<MTLTexture>)textureWithWidth:(NSUInteger)width height:(NSUInteger)height
{
    MTLTextureDescriptor* descriptor =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:workingFormat width:width height:height mipmapped:NO];
    descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    descriptor.storageMode = MTLStorageModePrivate;
    return [_device newTextureWithDescriptor:descriptor];
}

/// Makes the working textures for a drawable of the given size, if they are not that size already.
- (void)prepareTexturesForDrawableSize:(CGSize)size
{
    const double pixels = std::max(1.0, size.width * size.height);
    const double scale = std::min(1.0, std::sqrt(maxRenderPixels / pixels));
    const NSUInteger width = (NSUInteger) std::max(16.0, std::round(size.width * scale));
    const NSUInteger height = (NSUInteger) std::max(16.0, std::round(size.height * scale));

    if (_sceneTexture != nil && _sceneTexture.width == width && _sceneTexture.height == height)
        return;

    _sceneTexture = [self textureWithWidth:width height:height];
    _accum[0] = [self textureWithWidth:width height:height];
    _accum[1] = [self textureWithWidth:width height:height];
    const NSUInteger bloomWidth = std::max<NSUInteger>(4, width / 4);
    const NSUInteger bloomHeight = std::max<NSUInteger>(4, height / 4);
    _bloom[0] = [self textureWithWidth:bloomWidth height:bloomHeight];
    _bloom[1] = [self textureWithWidth:bloomWidth height:bloomHeight];

    // New textures hold no previous picture, so trails start afresh.
    _historyValid = false;
    _stats.pixelWidth = (int) width;
    _stats.pixelHeight = (int) height;
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size
{
    (void) view;
    (void) size;
    _lastResizeTime = CACurrentMediaTime();
}

/// Draws one full-screen pass into `target`.
- (void)runPass:(id<MTLRenderPipelineState>)pipeline
             on:(id<MTLCommandBuffer>)commandBuffer
         target:(id<MTLTexture>)target
       uniforms:(const Uniforms&)uniforms
       textureA:(id<MTLTexture>)textureA
       textureB:(id<MTLTexture>)textureB
{
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLRenderCommandEncoder> encoder = [commandBuffer renderCommandEncoderWithDescriptor:pass];
    [self encode:pipeline with:encoder uniforms:uniforms textureA:textureA textureB:textureB];
    [encoder endEncoding];
}

- (void)encode:(id<MTLRenderPipelineState>)pipeline
          with:(id<MTLRenderCommandEncoder>)encoder
      uniforms:(const Uniforms&)uniforms
      textureA:(id<MTLTexture>)textureA
      textureB:(id<MTLTexture>)textureB
{
    [encoder setRenderPipelineState:pipeline];
    [encoder setFragmentBytes:&uniforms length:sizeof(uniforms) atIndex:0];
    [encoder setFragmentSamplerState:_sampler atIndex:0];
    if (textureA != nil)
        [encoder setFragmentTexture:textureA atIndex:0];
    if (textureB != nil)
        [encoder setFragmentTexture:textureB atIndex:1];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
}

- (void)drawInMTKView:(MTKView*)view
{
    MTLRenderPassDescriptor* screenPass = view.currentRenderPassDescriptor;
    id<CAMetalDrawable> drawable = view.currentDrawable;
    if (screenPass == nil || drawable == nil)
        return;

    const CGSize drawableSize = view.drawableSize;
    if (drawableSize.width < 1.0 || drawableSize.height < 1.0)
        return;
    [self prepareTexturesForDrawableSize:drawableSize];

    const CFTimeInterval now = CACurrentMediaTime();
    const float dt = (float) std::min(0.1, std::max(0.0, now - _lastFrameTime));
    _lastFrameTime = now;

    fotosynth::FrameInputs inputs;
    if (_source)
        inputs = _source();

    // Ease toward the incoming values so the picture swells, not flickers.
    const float target = clamp01(inputs.level);
    const float rate = target > _smoothedLevel ? 30.0f : 6.0f;
    _smoothedLevel += (target - _smoothedLevel) * (1.0f - std::exp(-rate * dt));

    const float bandBlend = 1.0f - std::exp(-18.0f * dt);
    _bass += (clamp01(inputs.bass) - _bass) * bandBlend;
    _mid += (clamp01(inputs.mid) - _mid) * bandBlend;
    _high += (clamp01(inputs.high) - _high) * bandBlend;

    // Each new kick sets a pulse that fades over about a third of a second.
    // The flash guard decides how much of it reaches the picture.
    const bool newKick = _haveKickCount && inputs.kicks != _lastKicks;
    _lastKicks = inputs.kicks;
    _haveKickCount = true;
    _kickPulse = _flashGuard.process(dt, newKick, inputs.kickStrength, inputs.flashGuard);

    // Each accent moves the scenes' "morph" value on by one, eased over
    // about a second, and sets a slower pulse.
    if (_haveAccentCount && inputs.accents != _lastAccents)
    {
        _morphTarget += 1.0f;
        _accentPulse = 1.0f;
    }
    _lastAccents = inputs.accents;
    _haveAccentCount = true;
    _morph += (_morphTarget - _morph) * (1.0f - std::exp(-2.5f * dt));
    _accentPulse *= std::exp(-1.5f * dt);

    // Motion runs on its own clock, which the mids push forward and a kick nudges.
    const float react = clamp01(inputs.react);
    _flow += dt * (0.6f + (2.2f * _mid + 1.5f * _kickPulse) * react);

    // A palette change glides over about half a second.
    float targetPalette[5][4];
    paletteToLinear(inputs.palette, targetPalette);
    const float paletteBlend = _havePalette ? 1.0f - std::exp(-6.0f * dt) : 1.0f;
    for (int i = 0; i < 5; ++i)
        for (int c = 0; c < 4; ++c)
            _palette[i][c] += (targetPalette[i][c] - _palette[i][c]) * paletteBlend;
    _havePalette = true;

    // Trails: how much of the previous picture survives this frame. The
    // control sets a fade time from a thirtieth of a second to 2.5 seconds,
    // so the look does not depend on the frame rate.
    const float trails = clamp01(inputs.trails);
    const float fadeSeconds = 0.03f + 2.5f * trails * trails;
    const float persistence = (trails <= 0.001f || ! _historyValid) ? 0.0f : std::exp(-dt / fadeSeconds);

    Uniforms uniforms {};
    uniforms.resolution[0] = (float) _sceneTexture.width;
    uniforms.resolution[1] = (float) _sceneTexture.height;
    uniforms.time = (float) (now - _startTime);
    uniforms.flow = _flow;
    uniforms.bass = _bass;
    uniforms.mid = _mid;
    uniforms.high = _high;
    uniforms.kick = _kickPulse;
    uniforms.react = react;
    uniforms.chaos = clamp01(inputs.chaos);
    uniforms.trails = persistence;
    uniforms.heat = clamp01(inputs.heat);
    uniforms.brightness = clamp01(inputs.brightness);
    uniforms.symmetry = (float) std::min(12, std::max(0, inputs.symmetry));
    uniforms.vignette = clamp01(inputs.vignette);
    uniforms.level = _smoothedLevel;
    uniforms.morph = _morph;
    uniforms.accent = _accentPulse;
    std::copy(&_palette[0][0], &_palette[0][0] + 20, &uniforms.palette[0][0]);

    id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];

    id<MTLTexture> previous = _accum[_accumIndex];
    id<MTLTexture> picture = _accum[1 - _accumIndex];

    const int scene = std::min(std::max(inputs.scene, 0), fotosynth::numScenes - 1);
    [self runPass:_scenePipelines[scene] on:commandBuffer target:_sceneTexture uniforms:uniforms textureA:nil textureB:nil];
    [self runPass:_framePipeline on:commandBuffer target:picture uniforms:uniforms textureA:_sceneTexture textureB:previous];
    [self runPass:_brightPipeline on:commandBuffer target:_bloom[0] uniforms:uniforms textureA:picture textureB:nil];

    // Two rounds of horizontal then vertical blur, the second twice as wide.
    const float texelX = 1.0f / (float) _bloom[0].width;
    const float texelY = 1.0f / (float) _bloom[0].height;
    for (int round = 0; round < 2; ++round)
    {
        const float spread = round == 0 ? 1.0f : 2.0f;
        Uniforms blur = uniforms;
        blur.blurStep[0] = texelX * spread;
        blur.blurStep[1] = 0.0f;
        [self runPass:_blurPipeline on:commandBuffer target:_bloom[1] uniforms:blur textureA:_bloom[0] textureB:nil];
        blur.blurStep[0] = 0.0f;
        blur.blurStep[1] = texelY * spread;
        [self runPass:_blurPipeline on:commandBuffer target:_bloom[0] uniforms:blur textureA:_bloom[1] textureB:nil];
    }

    id<MTLRenderCommandEncoder> screen = [commandBuffer renderCommandEncoderWithDescriptor:screenPass];
    [self encode:_outputPipeline with:screen uniforms:uniforms textureA:picture textureB:_bloom[0]];
    [screen endEncoding];

    _accumIndex = 1 - _accumIndex;
    _historyValid = true;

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
