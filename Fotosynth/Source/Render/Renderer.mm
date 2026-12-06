/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.
    See Renderer.h for how the renderer is used.

    Each frame is drawn in passes, all full-screen triangles:
      scene  -> the scene, in linear light, into a half-float texture
      frame  -> symmetry fold plus trails (feedback from the previous frame)
      bright -> the parts bright enough to glow, at quarter size
      blur   -> four separable blur passes over that
      output -> picture plus glow, exposure, vignette, tone map, to the screen
*/

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#import "Renderer.h"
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
        float brightness, symmetry, vignette, transition;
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

@implementation FSRenderer
{
    id<MTLDevice> _device;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _scenePipelines[fotosynth::numScenes]; ///< each built the first time its scene is shown
    id<MTLLibrary> _library;
    id<MTLRenderPipelineState> _framePipeline, _brightPipeline, _blurPipeline, _outputPipeline;
    id<MTLSamplerState> _sampler;
    id<MTLTexture> _audioData;

    id<MTLTexture> _sceneTexture;
    id<MTLTexture> _accum[2];
    id<MTLTexture> _bloom[2];
    int _accumIndex;
    bool _historyValid;

    std::function<fotosynth::FrameInputs()> _source;
    double _time;
    CFTimeInterval _statsWindowStart;
    int _statsWindowFrames;
    id<MTLTexture> _picture;
    id<MTLTexture> _readback;

    float _smoothedLevel, _bass, _mid, _high, _kickPulse, _flow;
    unsigned int _lastKicks;
    bool _haveKickCount;
    fotosynth::FlashGuard _flashGuard;

    unsigned int _lastAccents;
    bool _haveAccentCount;
    float _morph, _morphTarget, _accentPulse;

    float _palette[5][4];
    bool _havePalette;

    int _lastScene, _lastSymmetry;
    bool _haveLook;
    float _transition;

    Uniforms _outputUniforms;
    fotosynth::RenderStats _stats;
}

/// The pipeline for a scene, built on first use. Nil if it cannot be built.
- (id<MTLRenderPipelineState>)pipelineForScene:(int)scene error:(NSString**)error
{
    if (_scenePipelines[scene] == nil)
    {
        NSString* fragment = [NSString stringWithUTF8String:fotosynth::scenes[scene].fragment];
        NSString* vertex = fotosynth::scenes[scene].vertex != nullptr ? [NSString stringWithUTF8String:fotosynth::scenes[scene].vertex] : nil;
        _scenePipelines[scene] = [self pipelineWithLibrary:_library vertex:vertex fragment:fragment format:workingFormat error:error];
    }
    return _scenePipelines[scene];
}

- (BOOL)buildEveryScene:(NSString**)error
{
    for (int i = 0; i < fotosynth::numScenes; ++i)
        if ([self pipelineForScene:i error:error] == nil)
            return NO;
    return YES;
}

/// A pipeline for one pass. `vertex` is nil for a full-screen pass. A pass
/// drawn as points adds each point's light to what is already there.
- (id<MTLRenderPipelineState>)pipelineWithLibrary:(id<MTLLibrary>)library
                                           vertex:(NSString*)vertex
                                         fragment:(NSString*)fragment
                                           format:(MTLPixelFormat)format
                                            error:(NSString**)error
{
    MTLRenderPipelineDescriptor* descriptor = [MTLRenderPipelineDescriptor new];
    descriptor.vertexFunction = [library newFunctionWithName:vertex != nil ? vertex : @"fs_vertex"];
    descriptor.fragmentFunction = [library newFunctionWithName:fragment];
    descriptor.colorAttachments[0].pixelFormat = format;
    if (vertex != nil)
    {
        descriptor.colorAttachments[0].blendingEnabled = YES;
        descriptor.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
        descriptor.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
        descriptor.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
        descriptor.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOne;
        descriptor.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
        descriptor.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOne;
    }
    if (descriptor.vertexFunction == nil || descriptor.fragmentFunction == nil)
    {
        if (error != nullptr)
            *error = [NSString stringWithFormat:@"shader function %@ is missing", descriptor.fragmentFunction == nil ? fragment : vertex];
        return nil;
    }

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

    // With dozens of scenes, building every one's pipeline here would hold
    // up the window. Each is built when its scene is first shown instead.
    _library = library;
    _framePipeline = [self pipelineWithLibrary:library vertex:nil fragment:@"fs_frame" format:workingFormat error:error];
    _brightPipeline = [self pipelineWithLibrary:library vertex:nil fragment:@"fs_bright" format:workingFormat error:error];
    _blurPipeline = [self pipelineWithLibrary:library vertex:nil fragment:@"fs_blur" format:workingFormat error:error];
    _outputPipeline = [self pipelineWithLibrary:library vertex:nil fragment:@"fs_output" format:MTLPixelFormatBGRA8Unorm error:error];
    if (_framePipeline == nil || _brightPipeline == nil || _blurPipeline == nil || _outputPipeline == nil)
        return nil;

    MTLSamplerDescriptor* sampler = [MTLSamplerDescriptor new];
    sampler.minFilter = MTLSamplerMinMagFilterLinear;
    sampler.magFilter = MTLSamplerMinMagFilterLinear;
    sampler.sAddressMode = MTLSamplerAddressModeMirrorRepeat;
    sampler.tAddressMode = MTLSamplerAddressModeMirrorRepeat;
    _sampler = [device newSamplerStateWithDescriptor:sampler];

    // The spectrum and waveform, for scenes that draw the sound itself.
    MTLTextureDescriptor* dataDescriptor =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR32Float
                                                           width:fotosynth::audioDataWidth
                                                          height:fotosynth::audioDataRows
                                                       mipmapped:NO];
    dataDescriptor.usage = MTLTextureUsageShaderRead;
    dataDescriptor.storageMode = device.hasUnifiedMemory ? MTLStorageModeShared : MTLStorageModeManaged;
    _audioData = [device newTextureWithDescriptor:dataDescriptor];

    _statsWindowStart = CACurrentMediaTime();
    _transition = 1.0f;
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

+ (CGSize)renderSizeForDisplaySize:(CGSize)size aspect:(float)aspect
{
    if (aspect > 0.0f)
    {
        // The largest frame of the wanted shape that fits inside the display.
        const double displayAspect = size.width / std::max(1.0, size.height);
        if (displayAspect > aspect)
            size.width = size.height * aspect;
        else
            size.height = size.width / aspect;
    }

    const double pixels = std::max(1.0, size.width * size.height);
    const double scale = std::min(1.0, std::sqrt(maxRenderPixels / pixels));
    return CGSizeMake(std::max(16.0, std::round(size.width * scale)), std::max(16.0, std::round(size.height * scale)));
}

- (id<MTLCommandQueue>)commandQueue
{
    return _queue;
}

/// Makes the working textures at the given size, if they are not that size already.
- (void)prepareTexturesWidth:(NSUInteger)width height:(NSUInteger)height
{
    width = std::max<NSUInteger>(16, width);
    height = std::max<NSUInteger>(16, height);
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
    _picture = nil;
    _readback = nil;
    _stats.pixelWidth = (int) width;
    _stats.pixelHeight = (int) height;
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

- (void)renderFrameWithDelta:(float)dt displayWidth:(NSUInteger)width displayHeight:(NSUInteger)height
{
    fotosynth::FrameInputs inputs;
    if (_source)
        inputs = _source();

    const CGSize size = _fixedSize.width >= 16.0 && _fixedSize.height >= 16.0
                      ? _fixedSize
                      : [FSRenderer renderSizeForDisplaySize:CGSizeMake((CGFloat) width, (CGFloat) height)
                                                      aspect:inputs.aspect];
    [self prepareTexturesWidth:(NSUInteger) size.width height:(NSUInteger) size.height];
    dt = std::min(0.1f, std::max(0.0f, dt));
    _time += dt;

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
    uniforms.time = (float) _time;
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

    // A change of scene or symmetry starts a dissolve of a little under a second.
    const int sceneNow = std::min(std::max(inputs.scene, 0), fotosynth::numScenes - 1);
    const int symmetryNow = std::min(12, std::max(0, inputs.symmetry));
    if (_haveLook && _historyValid && (sceneNow != _lastScene || symmetryNow != _lastSymmetry))
        _transition = 0.0f;
    _lastScene = sceneNow;
    _lastSymmetry = symmetryNow;
    _haveLook = true;
    _transition = std::min(1.0f, _transition + dt / 0.85f);
    uniforms.transition = _historyValid ? _transition : 1.0f;
    uniforms.morph = _morph;
    uniforms.accent = _accentPulse;
    std::copy(&_palette[0][0], &_palette[0][0] + 20, &uniforms.palette[0][0]);

    id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];

    id<MTLTexture> previous = _accum[_accumIndex];
    id<MTLTexture> picture = _accum[1 - _accumIndex];

    const int scene = std::min(std::max(inputs.scene, 0), fotosynth::numScenes - 1);
    const fotosynth::SceneInfo& info = fotosynth::scenes[scene];

    if (info.usesAudioData)
    {
        static_assert(fotosynth::FrameInputs::audioDataPoints == fotosynth::audioDataWidth, "the data texture is one point wide per texel");
        const float* rows[fotosynth::audioDataRows] = { inputs.spectrum, inputs.spectrumPeaks, inputs.waveformLeft, inputs.waveformRight };
        for (int row = 0; row < fotosynth::audioDataRows; ++row)
            [_audioData replaceRegion:MTLRegionMake2D(0, (NSUInteger) row, fotosynth::audioDataWidth, 1)
                          mipmapLevel:0
                            withBytes:rows[row]
                          bytesPerRow:fotosynth::audioDataWidth * sizeof(float)];
    }

    id<MTLRenderPipelineState> scenePipeline = [self pipelineForScene:scene error:nil];

    if (scenePipeline == nil)
    {
        // The scene could not be built on this Mac: leave the picture as it was.
    }
    else if (info.pointCount > 0)
    {
        // A scene drawn as points: start from the background colour and
        // add the light of every point.
        MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = _sceneTexture;
        pass.colorAttachments[0].loadAction = MTLLoadActionClear;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;
        pass.colorAttachments[0].clearColor = MTLClearColorMake(_palette[0][0], _palette[0][1], _palette[0][2], 1.0);

        id<MTLRenderCommandEncoder> encoder = [commandBuffer renderCommandEncoderWithDescriptor:pass];
        [encoder setRenderPipelineState:scenePipeline];
        [encoder setVertexBytes:&uniforms length:sizeof(uniforms) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypePoint vertexStart:0 vertexCount:(NSUInteger) info.pointCount];
        [encoder endEncoding];
    }
    else
    {
        [self runPass:scenePipeline on:commandBuffer target:_sceneTexture uniforms:uniforms
             textureA:info.usesAudioData ? _audioData : nil textureB:nil];
    }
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

    [commandBuffer commit];

    _picture = picture;
    _outputUniforms = uniforms;
    _accumIndex = 1 - _accumIndex;
    _historyValid = true;
    ++_stats.framesDrawn;
}

- (void)encodeOutputOn:(id<MTLCommandBuffer>)commandBuffer
                  pass:(MTLRenderPassDescriptor*)pass
            targetSize:(CGSize)targetSize
{
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    id<MTLRenderCommandEncoder> encoder = [commandBuffer renderCommandEncoderWithDescriptor:pass];

    if (_picture != nil && targetSize.width >= 1.0 && targetSize.height >= 1.0)
    {
        // Fit the picture inside the target, keeping its shape.
        const double pictureAspect = (double) _picture.width / (double) _picture.height;
        const double targetAspect = targetSize.width / targetSize.height;
        double width = targetSize.width, height = targetSize.height;
        if (targetAspect > pictureAspect * 1.002)
            width = std::round(height * pictureAspect);
        else if (targetAspect < pictureAspect / 1.002)
            height = std::round(width / pictureAspect);

        MTLViewport viewport;
        viewport.originX = std::floor((targetSize.width - width) * 0.5);
        viewport.originY = std::floor((targetSize.height - height) * 0.5);
        viewport.width = width;
        viewport.height = height;
        viewport.znear = 0.0;
        viewport.zfar = 1.0;
        [encoder setViewport:viewport];
        [self encode:_outputPipeline with:encoder uniforms:_outputUniforms textureA:_picture textureB:_bloom[0]];
    }
    [encoder endEncoding];
}

- (NSUInteger)brokenPixelsIn:(id<MTLTexture>)texture
{
    if (texture == nil)
        return 0;

    // Four 16-bit floats a pixel. One whose exponent bits are all set is
    // infinite or not a number.
    const NSUInteger width = texture.width, height = texture.height;
    id<MTLBuffer> buffer = [_device newBufferWithLength:width * height * 8 options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];
    id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
    [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(width, height, 1)
                 toBuffer:buffer destinationOffset:0 destinationBytesPerRow:width * 8
 destinationBytesPerImage:width * height * 8];
    [blit endEncoding];
    [commandBuffer commit];
    [commandBuffer waitUntilCompleted];

    const uint16_t* values = (const uint16_t*) buffer.contents;
    NSUInteger broken = 0;
    for (NSUInteger i = 0; i < width * height; ++i)
        for (NSUInteger c = 0; c < 3; ++c)
            if ((values[i * 4 + c] & 0x7C00) == 0x7C00)
            {
                ++broken;
                break;
            }
    return broken;
}

- (NSUInteger)brokenPixelsInScene
{
    return [self brokenPixelsIn:_sceneTexture];
}

- (NSUInteger)brokenPixelsInPicture
{
    return [self brokenPixelsIn:_picture];
}

- (void)spoilPictureForTesting
{
    if (_picture == nil)
        return;
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = _picture;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(INFINITY, 0.2, INFINITY, 1.0);
    id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];
    [[commandBuffer renderCommandEncoderWithDescriptor:pass] endEncoding];
    [commandBuffer commit];
    [commandBuffer waitUntilCompleted];
}

- (NSData*)copyOutputPixelsWidth:(NSUInteger*)outWidth height:(NSUInteger*)outHeight
{
    if (_picture == nil)
        return nil;

    const NSUInteger width = _picture.width, height = _picture.height;
    if (_readback == nil || _readback.width != width || _readback.height != height)
    {
        MTLTextureDescriptor* descriptor =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:width height:height mipmapped:NO];
        descriptor.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        descriptor.storageMode = _device.hasUnifiedMemory ? MTLStorageModeShared : MTLStorageModeManaged;
        _readback = [_device newTextureWithDescriptor:descriptor];
    }

    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = _readback;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;

    id<MTLCommandBuffer> commandBuffer = [_queue commandBuffer];
    [self encodeOutputOn:commandBuffer pass:pass targetSize:CGSizeMake((CGFloat) width, (CGFloat) height)];
    if (_readback.storageMode == MTLStorageModeManaged)
    {
        id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];
        [blit synchronizeResource:_readback];
        [blit endEncoding];
    }
    [commandBuffer commit];
    [commandBuffer waitUntilCompleted];

    NSMutableData* pixels = [NSMutableData dataWithLength:width * height * 4];
    [_readback getBytes:pixels.mutableBytes
            bytesPerRow:width * 4
             fromRegion:MTLRegionMake2D(0, 0, width, height)
            mipmapLevel:0];
    if (outWidth != nullptr)
        *outWidth = width;
    if (outHeight != nullptr)
        *outHeight = height;
    return pixels;
}

- (void)noteFramePresented:(CFTimeInterval)now
{
    ++_statsWindowFrames;
    if (now - _statsWindowStart >= 1.0)
    {
        _stats.framesPerSecond = _statsWindowFrames / (now - _statsWindowStart);
        _statsWindowFrames = 0;
        _statsWindowStart = now;
    }
}
@end
