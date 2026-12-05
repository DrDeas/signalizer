/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.
*/

#import "Recorder.h"

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <algorithm>
#include <cmath>
#include <vector>

@implementation FSRecorder
{
    id<MTLDevice> _device;
    fotosynth::AudioTap* _tap;

    AVAssetWriter* _writer;
    AVAssetWriterInput* _videoInput;
    AVAssetWriterInput* _audioInput;
    AVAssetWriterInputPixelBufferAdaptor* _adaptor;
    CVMetalTextureCacheRef _textureCache;
    CMAudioFormatDescriptionRef _audioFormat;

    NSURL* _url;
    NSUInteger _width, _height;
    int _framesPerSecond;
    double _sampleRate;
    CFTimeInterval _startTime;
    long long _lastFrameIndex;
    long long _audioFramesWritten;
    long long _delayFrames;
    std::vector<float> _pending; // interleaved stereo waiting for the writer
    std::vector<float> _scratch;
}

- (instancetype)initWithDevice:(id<MTLDevice>)device tap:(fotosynth::AudioTap*)tap
{
    self = [super init];
    if (self != nil)
    {
        _device = device;
        _tap = tap;
        _audioDelaySeconds = [FSRecorder defaultAudioDelaySeconds];
        CVMetalTextureCacheCreate(kCFAllocatorDefault, nullptr, device, nullptr, &_textureCache);
    }
    return self;
}

+ (double)defaultAudioDelaySeconds
{
    return 0.0;
}

- (void)dealloc
{
    if (_textureCache != nullptr)
        CFRelease(_textureCache);
    if (_audioFormat != nullptr)
        CFRelease(_audioFormat);
}

- (double)seconds
{
    return _lastFrameIndex < 0 ? 0.0 : (double) (_lastFrameIndex + 1) / (double) std::max(1, _framesPerSecond);
}

- (BOOL)startWithURL:(NSURL*)url
               width:(NSUInteger)width
              height:(NSUInteger)height
     framesPerSecond:(int)framesPerSecond
            hostTime:(CFTimeInterval)hostTime
               error:(NSString**)error
{
    const auto fail = [error](NSString* message)
    {
        if (error != nullptr)
            *error = message;
        return NO;
    };

    if (_recording)
        return fail(@"already recording");
    if (_textureCache == nullptr)
        return fail(@"could not set up video capture");

    [[NSFileManager defaultManager] removeItemAtURL:url error:nil];

    NSError* writerError = nil;
    AVAssetWriter* writer = [[AVAssetWriter alloc] initWithURL:url fileType:AVFileTypeMPEG4 error:&writerError];
    if (writer == nil)
        return fail([NSString stringWithFormat:@"could not create the file: %@", writerError.localizedDescription]);

    // Smoke, grain and glow are hard to compress, so the bit rate is generous:
    // 40 Mbit/s for 1080p at 60 frames a second, about 62 for 1440p and 113
    // for 4K (it grows a little slower than the pixel count).
    const double pixels = (double) width * (double) height;
    const double bitRate = 40.0e6 * std::pow(pixels / (1920.0 * 1080.0), 0.75) * ((double) framesPerSecond / 60.0);
    NSDictionary* videoSettings = @{
        AVVideoCodecKey: AVVideoCodecTypeH264,
        AVVideoWidthKey: @(width),
        AVVideoHeightKey: @(height),
        AVVideoColorPropertiesKey: @{
            AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2,
            AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2,
            AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2,
        },
        AVVideoCompressionPropertiesKey: @{
            AVVideoAverageBitRateKey: @(bitRate),
            AVVideoExpectedSourceFrameRateKey: @(framesPerSecond),
            AVVideoMaxKeyFrameIntervalKey: @(framesPerSecond * 2),
            AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
        },
    };
    AVAssetWriterInput* videoInput = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:videoSettings];
    videoInput.expectsMediaDataInRealTime = YES;

    NSDictionary* bufferAttributes = @{
        (NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
        (NSString*) kCVPixelBufferWidthKey: @(width),
        (NSString*) kCVPixelBufferHeightKey: @(height),
        (NSString*) kCVPixelBufferMetalCompatibilityKey: @YES,
        (NSString*) kCVPixelBufferIOSurfacePropertiesKey: @{},
    };
    AVAssetWriterInputPixelBufferAdaptor* adaptor =
        [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:videoInput
                                                                         sourcePixelBufferAttributes:bufferAttributes];

    double sampleRate = _tap != nullptr ? _tap->getSampleRate() : 0.0;
    if (sampleRate < 8000.0)
        sampleRate = 48000.0;
    // AAC is written at 48 kHz at most; the encoder converts higher rates.
    const double encodedRate = std::min(sampleRate, 48000.0);
    NSDictionary* audioSettings = @{
        AVFormatIDKey: @(kAudioFormatMPEG4AAC),
        AVSampleRateKey: @(encodedRate),
        AVNumberOfChannelsKey: @2,
        AVEncoderBitRateKey: @256000,
    };
    AVAssetWriterInput* audioInput = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:audioSettings];
    audioInput.expectsMediaDataInRealTime = YES;

    if (! [writer canAddInput:videoInput] || ! [writer canAddInput:audioInput])
        return fail(@"this Mac cannot encode that video size");
    [writer addInput:videoInput];
    [writer addInput:audioInput];

    AudioStreamBasicDescription description = {};
    description.mSampleRate = sampleRate;
    description.mFormatID = kAudioFormatLinearPCM;
    description.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    description.mChannelsPerFrame = 2;
    description.mBitsPerChannel = 32;
    description.mBytesPerFrame = 8;
    description.mFramesPerPacket = 1;
    description.mBytesPerPacket = 8;
    if (_audioFormat != nullptr)
    {
        CFRelease(_audioFormat);
        _audioFormat = nullptr;
    }
    if (CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &description, 0, nullptr, 0, nullptr, nullptr, &_audioFormat) != noErr)
        return fail(@"could not set up audio capture");

    if (! [writer startWriting])
        return fail([NSString stringWithFormat:@"could not start writing: %@", writer.error.localizedDescription]);
    [writer startSessionAtSourceTime:kCMTimeZero];

    _writer = writer;
    _videoInput = videoInput;
    _audioInput = audioInput;
    _adaptor = adaptor;
    _url = url;
    _width = width;
    _height = height;
    _framesPerSecond = framesPerSecond;
    _sampleRate = sampleRate;
    _startTime = hostTime;
    _lastFrameIndex = -1;
    _audioFramesWritten = 0;

    // The sound starts this much later in the file than it arrived.
    _delayFrames = (long long) std::llround(std::max(0.0, _audioDelaySeconds) * sampleRate);
    _pending.assign((size_t) _delayFrames * 2, 0.0f);
    _framesWritten = 0;
    _framesDropped = 0;
    _failure = nil;
    _recording = YES;

    if (_tap != nullptr)
        _tap->arm();
    return YES;
}

/// Hands `frames` interleaved stereo frames to the writer. Returns NO if it would not take them.
- (BOOL)appendAudio:(const float*)interleaved frames:(int)frames
{
    if (frames <= 0)
        return YES;
    if (! _audioInput.readyForMoreMediaData)
        return NO;

    const size_t bytes = (size_t) frames * 8;
    CMBlockBufferRef block = nullptr;
    if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, bytes, kCFAllocatorDefault, nullptr, 0, bytes,
                                           kCMBlockBufferAssureMemoryNowFlag, &block) != noErr)
        return NO;
    CMBlockBufferReplaceDataBytes(interleaved, block, 0, bytes);

    CMSampleBufferRef sample = nullptr;
    const OSStatus status = CMAudioSampleBufferCreateReadyWithPacketDescriptions(
        kCFAllocatorDefault, block, _audioFormat, frames,
        CMTimeMake(_audioFramesWritten, (int32_t) std::lround(_sampleRate)), nullptr, &sample);
    BOOL ok = NO;
    if (status == noErr && sample != nullptr)
    {
        ok = [_audioInput appendSampleBuffer:sample];
        CFRelease(sample);
    }
    CFRelease(block);
    if (ok)
        _audioFramesWritten += frames;
    return ok;
}

/// Moves audio from the tap to the file, and keeps the audio as long as the
/// picture: where the host sent none, silence takes its place.
- (void)pumpAudioToHostTime:(CFTimeInterval)hostTime
{
    if (_tap != nullptr)
    {
        _scratch.resize(4096 * 2);
        for (;;)
        {
            const int got = _tap->read(_scratch.data(), 4096);
            if (got <= 0)
                break;
            _pending.insert(_pending.end(), _scratch.begin(), _scratch.begin() + got * 2);
        }
    }

    const long long expected = (long long) std::floor((hostTime - _startTime) * _sampleRate) + _delayFrames;
    const long long have = _audioFramesWritten + (long long) (_pending.size() / 2);
    const long long allowedLag = (long long) (0.25 * _sampleRate);
    if (expected - have > allowedLag)
    {
        // Catch up to a twentieth of a second behind now.
        const long long silence = expected - have - (long long) (0.05 * _sampleRate);
        _pending.insert(_pending.end(), (size_t) silence * 2, 0.0f);
    }

    size_t offset = 0;
    while (offset < _pending.size())
    {
        const int frames = (int) std::min<size_t>(4096, (_pending.size() - offset) / 2);
        if (! [self appendAudio:_pending.data() + offset frames:frames])
            break;
        offset += (size_t) frames * 2;
    }
    _pending.erase(_pending.begin(), _pending.begin() + (std::ptrdiff_t) offset);

    // If the writer has stalled for seconds, do not let the backlog grow without limit.
    const size_t limit = (size_t) (10.0 * _sampleRate) * 2;
    if (_pending.size() > limit)
        _pending.erase(_pending.begin(), _pending.end() - (std::ptrdiff_t) limit);
}

- (void)captureFromRenderer:(FSRenderer*)renderer hostTime:(CFTimeInterval)hostTime
{
    if (! _recording)
        return;

    if (_writer.status == AVAssetWriterStatusFailed)
    {
        _failure = _writer.error.localizedDescription != nil ? _writer.error.localizedDescription : @"the recording failed";
        _recording = NO;
        if (_tap != nullptr)
            _tap->disarm();
        return;
    }

    [self pumpAudioToHostTime:hostTime];

    // Video lands on a fixed grid of frame times. Two draws inside one
    // slot write one frame; a late draw leaves the slots it missed empty,
    // and players hold the frame before.
    const long long index = (long long) std::floor((hostTime - _startTime) * _framesPerSecond + 0.5);
    if (index <= _lastFrameIndex)
        return;

    CVPixelBufferPoolRef pool = _adaptor.pixelBufferPool;
    if (! _videoInput.readyForMoreMediaData || pool == nullptr)
    {
        ++_framesDropped;
        return;
    }

    CVPixelBufferRef pixelBuffer = nullptr;
    if (CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, (CVPixelBufferPoolRef _Nonnull) pool, &pixelBuffer) != kCVReturnSuccess)
    {
        ++_framesDropped;
        return;
    }

    CVMetalTextureRef wrapped = nullptr;
    const CVReturn result = CVMetalTextureCacheCreateTextureFromImage(
        kCFAllocatorDefault, _textureCache, pixelBuffer, nullptr, MTLPixelFormatBGRA8Unorm, _width, _height, 0, &wrapped);
    id<MTLTexture> target = result == kCVReturnSuccess ? CVMetalTextureGetTexture(wrapped) : nil;

    if (target != nil)
    {
        MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = target;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;

        id<MTLCommandBuffer> commandBuffer = [[renderer commandQueue] commandBuffer];
        [renderer encodeOutputOn:commandBuffer pass:pass targetSize:CGSizeMake((CGFloat) _width, (CGFloat) _height)];
        [commandBuffer commit];
        [commandBuffer waitUntilCompleted];

        if ([_adaptor appendPixelBuffer:pixelBuffer withPresentationTime:CMTimeMake(index, _framesPerSecond)])
        {
            _lastFrameIndex = index;
            ++_framesWritten;
        }
        else
        {
            ++_framesDropped;
        }
    }
    else
    {
        ++_framesDropped;
    }

    if (wrapped != nullptr)
        CFRelease(wrapped);
    CVPixelBufferRelease(pixelBuffer);
}

- (void)stopAtHostTime:(CFTimeInterval)hostTime completion:(void (^)(NSURL* url, NSString* error))completion
{
    if (_writer == nil)
    {
        if (completion != nil)
            completion(nil, @"not recording");
        return;
    }

    const BOOL wasRecording = _recording;
    _recording = NO;
    if (_tap != nullptr)
        _tap->disarm();
    if (wasRecording && _writer.status == AVAssetWriterStatusWriting)
        [self pumpAudioToHostTime:hostTime];

    AVAssetWriter* writer = _writer;
    NSURL* url = _url;
    NSString* earlierFailure = _failure;
    _writer = nil;

    if (writer.status != AVAssetWriterStatusWriting)
    {
        NSString* message = earlierFailure != nil ? earlierFailure
                          : writer.error.localizedDescription != nil ? writer.error.localizedDescription : @"the recording failed";
        if (completion != nil)
            completion(nil, message);
        return;
    }

    [_videoInput markAsFinished];
    [_audioInput markAsFinished];
    [writer finishWritingWithCompletionHandler:^{
        NSString* message = writer.status == AVAssetWriterStatusCompleted ? nil
                          : writer.error.localizedDescription != nil ? writer.error.localizedDescription : @"the file could not be finished";
        dispatch_async(dispatch_get_main_queue(), ^{
            if (completion != nil)
                completion(message == nil ? url : nil, message);
        });
    }];
}

@end
