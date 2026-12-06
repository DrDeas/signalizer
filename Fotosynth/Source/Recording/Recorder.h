/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Records the picture and the audio to an MP4 file (H.264 video, AAC audio).
    Objective-C++; include only from .mm files. Main thread only.

    The recorder is handed each finished frame and the time it was drawn. It
    writes video on a fixed frame grid and takes audio from an AudioTap,
    filling any stretch where the host sent no audio with silence, so sound
    and picture stay in step for the whole take.
*/

#pragma once

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#import "../Render/Renderer.h"
#include "AudioTap.h"

@interface FSRecorder : NSObject

/// `tap` may be null, in which case the file has a silent audio track.
- (instancetype)initWithDevice:(id<MTLDevice>)device tap:(fotosynth::AudioTap*)tap;

/// Starts a take. Width and height must be even. `quality` is 0 to 1; see RecordingSettings.h. `hostTime` is the time of the take's first moment.
- (BOOL)startWithURL:(NSURL*)url
               width:(NSUInteger)width
              height:(NSUInteger)height
     framesPerSecond:(int)framesPerSecond
             quality:(float)quality
            hostTime:(CFTimeInterval)hostTime
               error:(NSString**)error;

/// Call after the renderer has drawn a frame, with the time it was drawn.
- (void)captureFromRenderer:(FSRenderer*)renderer hostTime:(CFTimeInterval)hostTime;

/// Takes in the audio that has arrived by `hostTime` without drawing a
/// picture, and returns the time in the file that moment belongs at.
- (double)advanceClockTo:(CFTimeInterval)hostTime;

/// Ends the take. The completion runs on the main thread when the file is closed.
- (void)stopAtHostTime:(CFTimeInterval)hostTime completion:(void (^)(NSURL* url, NSString* error))completion;

/// How much later the sound is placed in the file than it arrived, in
/// seconds. The picture answers a sound a few frames after the sound
/// arrives (analysis, then the next frame, then the rise of the flash);
/// live, the audio's own output delay hides that, but a file has none. Set
/// before starting a take. See Tests/SyncCheck.mm, which measures it.
@property (nonatomic) double audioDelaySeconds;

/// A live take must never hold up the picture, so when the encoder falls
/// behind a frame is dropped. Set this, before starting, for a take that is
/// not live (a test, or an export faster or slower than real time): the
/// recorder then waits for the encoder and drops nothing.
@property (nonatomic) BOOL waitsForEncoder;

/// The state of the file writer in a line, for a log: its status and, if it failed, the error in full.
- (NSString*)writerReport;

/// The default for audioDelaySeconds.
+ (double)defaultAudioDelaySeconds;

@property (nonatomic, readonly) BOOL recording;
@property (nonatomic, readonly) double seconds;       ///< length of the take so far
@property (nonatomic, readonly) NSUInteger framesWritten;
@property (nonatomic, readonly) NSUInteger framesDropped;
@property (nonatomic, readonly) NSString* failure;    ///< set if the writer failed mid-take

@end
