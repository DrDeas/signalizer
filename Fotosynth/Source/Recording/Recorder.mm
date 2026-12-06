/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.
*/

#import "Recorder.h"
#include "RecordingSettings.h"

#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include <unistd.h>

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

    // The take's clock; see advanceClockTo.
    std::uint64_t _baseTotal;   // the tap's running total when the take began
    long long _framesRead;      // audio frames taken from the tap this take
    long long _silenceFrames;   // silence written in place of missing audio
    double _clockTime;          // the file time...
    CFTimeInterval _clockHost;  // ...at this host time
    std::vector<float> _incoming;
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
    // Measured by Tests/SyncCheck.mm: without a correction the picture is
    // about 15 ms behind the sound, at host buffers of 128 and 512 samples.
    return 0.015;
}

- (NSString*)writerReport
{
    if (_writer == nil)
        return @"no writer";
    NSError* error = _writer.error;
    NSError* underlying = error.userInfo[NSUnderlyingErrorKey];
    return [NSString stringWithFormat:@"writer status %ld; video input ready %d; audio input ready %d; audio written %.3f s; "
                                      @"audio waiting %.3f s; error %@ %ld \"%@\"; underlying %@ %ld \"%@\"",
            (long) _writer.status, (int) _videoInput.readyForMoreMediaData, (int) _audioInput.readyForMoreMediaData,
            (double) _audioFramesWritten / std::max(1.0, _sampleRate), (double) (_pending.size() / 2) / std::max(1.0, _sampleRate),
            error.domain, (long) error.code, error.localizedDescription,
            underlying.domain, (long) underlying.code, underlying.localizedDescription];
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
             quality:(float)quality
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

    // A take that runs out of disk leaves a file no player can open, so
    // refuse to start one with less than about a minute's room at this size.
    NSNumber* freeBytes = nil;
    NSURL* folder = url.URLByDeletingLastPathComponent;
    if ([folder getResourceValue:&freeBytes forKey:NSURLVolumeAvailableCapacityForImportantUsageKey error:nil] && freeBytes != nil)
    {
        const double needed = std::max(1.0e9, 60.0 * fotosynth::videoBitRate((double) width, (double) height, framesPerSecond, quality) / 8.0);
        if (freeBytes.doubleValue < needed)
            return fail([NSString stringWithFormat:@"the disk is nearly full (%.1f GB free). Free some space and try again",
                         freeBytes.doubleValue / 1.0e9]);
    }

    [[NSFileManager defaultManager] removeItemAtURL:url error:nil];

    NSError* writerError = nil;
    AVAssetWriter* writer = [[AVAssetWriter alloc] initWithURL:url fileType:AVFileTypeMPEG4 error:&writerError];
    if (writer == nil)
        return fail([NSString stringWithFormat:@"could not create the file: %@", writerError.localizedDescription]);

    const double bitRate = fotosynth::videoBitRate((double) width, (double) height, framesPerSecond, quality);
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
        AVEncoderBitRateKey: @(fotosynth::audioBitRate),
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

    _framesRead = 0;
    _silenceFrames = 0;
    _clockTime = 0.0;
    _clockHost = hostTime;
    _baseTotal = 0;
    if (_tap != nullptr)
    {
        _tap->arm();
        _baseTotal = _tap->stamp().totalFrames;
    }
    return YES;
}

/// For a take that is not live: gives the encoder up to two seconds to be ready for more.
///
/// The writer's inputs stay in their real-time mode even then. In the
/// other mode the writer refuses one track until the other catches up,
/// which deadlocks a caller that feeds sound and picture in turn.
- (void)waitFor:(AVAssetWriterInput*)input
{
    if (! _waitsForEncoder)
        return;
    for (int i = 0; i < 2000 && ! input.readyForMoreMediaData && _writer.status == AVAssetWriterStatusWriting; ++i)
        usleep(1000);
}

/// Hands `frames` interleaved stereo frames to the writer. Returns NO if it would not take them.
- (BOOL)appendAudio:(const float*)interleaved frames:(int)frames
{
    if (frames <= 0)
        return YES;
    [self waitFor:_audioInput];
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

/// Moves the take's clock on to `hostTime`, takes new audio from the tap,
/// and returns the time in the file that a picture drawn now belongs at.
///
/// The audio is the master clock. A block's first sample belongs at the
/// moment the block arrived, so while audio flows the picture's time is
/// read off the audio: no drift, however long the take. When the host
/// sends no audio (transport stopped, or a track put to rest), the clock
/// runs on by the wall clock; when audio returns, exactly the missing
/// stretch is written as silence in front of it, so everything afterwards
/// is still in step.
- (double)advanceClockTo:(CFTimeInterval)hostTime
{
    // New audio, and when its newest block arrived.
    fotosynth::AudioTap::Stamp stamp;
    long long total = 0;
    if (_tap != nullptr)
    {
        stamp = _tap->stamp();
        total = (long long) (stamp.totalFrames - _baseTotal);
    }

    _incoming.clear();
    long long want = total - _framesRead;
    while (want > 0 && _tap != nullptr)
    {
        _scratch.resize(4096 * 2);
        const int got = _tap->read(_scratch.data(), (int) std::min<long long>(4096, want));
        if (got <= 0)
            break;
        _incoming.insert(_incoming.end(), _scratch.begin(), _scratch.begin() + got * 2);
        want -= got;
    }
    const long long arrived = (long long) (_incoming.size() / 2);
    _framesRead += arrived;

    // Where the wall clock alone would put this moment.
    const double predicted = _clockTime + std::max(0.0, hostTime - _clockHost);
    double time = predicted;

    if (arrived > 0)
    {
        // Where the audio puts it: the newest block's first sample sits at
        // the moment that block arrived.
        const long long blockStart = _framesRead - std::min<long long>(stamp.lastBlockFrames, _framesRead);
        const double fromAudio = (double) (_silenceFrames + blockStart) / _sampleRate + (hostTime - stamp.lastPushTime);

        if (predicted - fromAudio > 0.015)
        {
            // Audio stopped for a while and is back. Write the gap as silence in front of it.
            const long long gap = (long long) std::llround((predicted - fromAudio) * _sampleRate);
            _pending.insert(_pending.end(), (size_t) gap * 2, 0.0f);
            _silenceFrames += gap;
        }
        else if (fromAudio - predicted > 0.015)
        {
            // More audio arrived than the wall clock expected: follow it.
            time = fromAudio;
        }
        else
        {
            // In step. Lean gently toward the audio so the two clocks cannot drift apart.
            time = predicted + 0.1 * (fromAudio - predicted);
        }
        _pending.insert(_pending.end(), _incoming.begin(), _incoming.end());
    }

    _clockTime = time;
    _clockHost = hostTime;

    // With no audio arriving, keep a silent track going a little behind
    // the picture. The exact remainder is added when audio returns.
    const double audioEnd = (double) (_silenceFrames + _framesRead) / _sampleRate;
    if (time - audioEnd > 0.30)
    {
        const long long filler = (long long) std::llround((time - 0.15 - audioEnd) * _sampleRate);
        _pending.insert(_pending.end(), (size_t) filler * 2, 0.0f);
        _silenceFrames += filler;
    }

    [self writePendingAudio];
    return time;
}

- (void)writePendingAudio
{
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

    const double time = [self advanceClockTo:hostTime];

    // Video lands on a fixed grid of frame times. Two draws inside one
    // slot write one frame; a late draw leaves the slots it missed empty,
    // and players hold the frame before.
    const long long index = (long long) std::floor(time * _framesPerSecond + 0.5);
    if (index <= _lastFrameIndex)
        return;

    [self waitFor:_videoInput];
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
    {
        // Bring the sound up to the end of the picture, with silence if need be.
        const double time = [self advanceClockTo:hostTime];
        const double audioEnd = (double) (_silenceFrames + _framesRead) / _sampleRate;
        if (time > audioEnd)
            _pending.insert(_pending.end(), (size_t) std::llround((time - audioEnd) * _sampleRate) * 2, 0.0f);
        [self writePendingAudio];
    }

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
