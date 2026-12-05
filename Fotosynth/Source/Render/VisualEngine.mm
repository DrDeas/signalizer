/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.
*/

#import <AppKit/AppKit.h>
#import <MetalKit/MetalKit.h>

#import "Renderer.h"
#import "../Recording/Recorder.h"
#include "../Recording/RecordingSettings.h"
#include "VisualEngine.h"

#include <algorithm>
#include <cmath>

#include <pwd.h>
#include <unistd.h>

/// The output window. Borderless windows refuse keyboard focus unless told
/// otherwise, and this one is borderless while it fills the screen.
@interface FSOutputWindow : NSWindow
@end

@implementation FSOutputWindow
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return YES; }
@end

/// The view in the output window: double-click, or F, fills the screen; Esc leaves.
@interface FSOutputView : MTKView
@property (nonatomic, copy) void (^toggleFillScreen)(void);
@property (nonatomic, copy) BOOL (^isFillingScreen)(void);
@end

@implementation FSOutputView
- (BOOL)acceptsFirstResponder { return YES; }

- (void)mouseDown:(NSEvent*)event
{
    if (event.clickCount == 2 && self.toggleFillScreen != nil)
        self.toggleFillScreen();
    else
        [super mouseDown:event];
}

- (void)keyDown:(NSEvent*)event
{
    NSString* keys = event.charactersIgnoringModifiers.lowercaseString;
    const BOOL filling = self.isFillingScreen != nil && self.isFillingScreen();
    const BOOL escape = event.keyCode == 53;
    if (self.toggleFillScreen != nil && ([keys isEqualToString:@"f"] || (escape && filling)))
        self.toggleFillScreen();
    else
        [super keyDown:event];
}
@end

/// Drives the renderer from whichever views are on screen and draws the picture into each.
@interface FSDisplays : NSObject <MTKViewDelegate>
- (instancetype)initWithRenderer:(FSRenderer*)renderer;
- (MTKView*)makeViewOfClass:(Class)viewClass frame:(NSRect)frame;
- (MTKView*)makeEditorView;
- (void)forgetView:(MTKView*)view;
- (void)setOutputWindowVisible:(BOOL)visible title:(NSString*)title;
- (BOOL)outputWindowVisible;
- (BOOL)fillingScreen;
- (void)toggleFillScreen;
- (void)setAudioTap:(fotosynth::AudioTap*)tap;
- (BOOL)startRecordingWithLongEdge:(int)longEdge framesPerSecond:(int)framesPerSecond quality:(float)quality error:(NSString**)error;
- (void)stopRecording;
- (fotosynth::RecordingStatus)recordingStatus;
- (void)revealLastRecording;
- (void)shutDown;
@end

@implementation FSDisplays
{
    FSRenderer* _renderer;
    NSMutableArray<MTKView*>* _views; // the editor's views, newest last
    FSOutputWindow* _outputWindow;
    FSOutputView* _outputView;
    BOOL _fillingScreen;
    NSRect _windowedFrame;
    NSString* _outputTitle;
    CFTimeInterval _lastRender;
    CFTimeInterval _lastResize;
    CFTimeInterval _lastViewDraw;

    fotosynth::AudioTap* _tap;
    FSRecorder* _recorder;
    NSTimer* _recordingTimer;
    NSURL* _lastRecording;
    NSString* _recordingMessage;
}

- (instancetype)initWithRenderer:(FSRenderer*)renderer
{
    self = [super init];
    if (self != nil)
    {
        _renderer = renderer;
        _views = [NSMutableArray array];
    }
    return self;
}

- (MTKView*)makeViewOfClass:(Class)viewClass frame:(NSRect)frame
{
    MTKView* view = [[viewClass alloc] initWithFrame:frame device:_renderer.device];
    view.colorPixelFormat = MTLPixelFormatBGRA8Unorm;
    view.clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    view.framebufferOnly = YES;
    view.preferredFramesPerSecond = 60;
    view.enableSetNeedsDisplay = NO;
    view.paused = NO;
    view.autoResizeDrawable = YES;
    view.layerContentsPlacement = NSViewLayerContentsPlacementTopLeft;
    view.delegate = self;
    return view;
}

- (MTKView*)makeEditorView
{
    MTKView* view = [self makeViewOfClass:[MTKView class] frame:NSMakeRect(0, 0, 960, 540)];
    // JUCE sets this view's frame itself. With an autoresizing mask AppKit
    // resizes it as well, and in Logic the two fight: the window flickers
    // larger and can run away.
    view.autoresizingMask = NSViewNotSizable;
    [_views addObject:view];
    return view;
}

- (void)forgetView:(MTKView*)view
{
    view.paused = YES;
    view.delegate = nil;
    [_views removeObject:view];
}

- (BOOL)outputWindowVisible
{
    return _outputWindow != nil && _outputWindow.visible;
}

/// Fills the screen the output window is on, or returns it to a normal
/// window. This does not use the system's full-screen mode, which a plugin's
/// window cannot enter inside some hosts: the window drops its frame and
/// covers the screen, menu bar and all.
- (void)toggleFillScreen
{
    if (_outputWindow == nil)
        return;

    static const NSWindowStyleMask windowedStyle =
        NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;

    if (! _fillingScreen)
    {
        NSScreen* screen = _outputWindow.screen != nil ? _outputWindow.screen : NSScreen.mainScreen;
        _windowedFrame = _outputWindow.frame;
        _outputWindow.styleMask = NSWindowStyleMaskBorderless;
        _outputWindow.level = NSMainMenuWindowLevel + 1;
        [_outputWindow setFrame:screen.frame display:YES];
        _fillingScreen = YES;
        [NSCursor setHiddenUntilMouseMoves:YES];
    }
    else
    {
        _outputWindow.styleMask = windowedStyle;
        _outputWindow.level = NSNormalWindowLevel;
        _outputWindow.title = _outputTitle != nil ? _outputTitle : @"";
        [_outputWindow setFrame:_windowedFrame display:YES];
        _fillingScreen = NO;
    }

    [_outputWindow makeKeyAndOrderFront:nil];
    [_outputWindow makeFirstResponder:_outputView];
}

- (void)setOutputWindowVisible:(BOOL)visible title:(NSString*)title
{
    if (! visible)
    {
        if (_outputWindow != nil)
        {
            if (_fillingScreen)
                [self toggleFillScreen];
            _outputView.paused = YES;
            [_outputWindow orderOut:nil];
        }
        return;
    }

    if (_outputWindow == nil)
    {
        const NSRect frame = NSMakeRect(0, 0, 960, 540);
        _outputWindow = [[FSOutputWindow alloc] initWithContentRect:frame
                                                          styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                                                    | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                                            backing:NSBackingStoreBuffered
                                                              defer:NO];
        _outputWindow.releasedWhenClosed = NO;
        _outputWindow.hidesOnDeactivate = NO;
        _outputWindow.backgroundColor = NSColor.blackColor;
        _outputWindow.contentMinSize = NSMakeSize(320, 180);
        _outputView = (FSOutputView*) [self makeViewOfClass:[FSOutputView class] frame:frame];
        _outputView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;

        __weak FSDisplays* weakSelf = self;
        _outputView.toggleFillScreen = ^{ [weakSelf toggleFillScreen]; };
        _outputView.isFillingScreen = ^BOOL { return [weakSelf fillingScreen]; };

        _outputWindow.contentView = _outputView;
        [_outputWindow center];
    }

    _outputTitle = [title copy];
    _outputWindow.title = title;
    _outputView.paused = NO;
    [_outputWindow makeKeyAndOrderFront:nil];
    [_outputWindow makeFirstResponder:_outputView];
}

- (BOOL)fillingScreen
{
    return _fillingScreen;
}

/// The display that decides the picture's size: the output window while it
/// is showing, otherwise the newest editor view.
- (MTKView*)primaryView
{
    if ([self outputWindowVisible])
        return _outputView;
    return _views.lastObject;
}

/// Advances the picture by one frame, unless that was done a moment ago.
/// Several views may be showing, each with its own 60 Hz clock, and while
/// recording a timer calls this too: the picture advances once per frame,
/// for whichever asks first.
- (void)advanceIfDue:(CFTimeInterval)now hintSize:(CGSize)hint
{
    if (_lastRender != 0.0 && now - _lastRender < 1.0 / 120.0)
        return;

    MTKView* primary = [self primaryView];
    CGSize displaySize = primary != nil ? primary.drawableSize : hint;
    if (displaySize.width < 1.0 || displaySize.height < 1.0)
        displaySize = CGSizeMake(1280, 720);

    const float dt = _lastRender == 0.0 ? 1.0f / 60.0f : (float) (now - _lastRender);
    [_renderer renderFrameWithDelta:dt
                       displayWidth:(NSUInteger) displaySize.width
                      displayHeight:(NSUInteger) displaySize.height];
    [_renderer noteFramePresented:now];
    _lastRender = now;

    // The recorder keeps time on the clock it shares with the audio tap.
    if (_recorder != nil && _recorder.recording)
        [_recorder captureFromRenderer:_renderer hostTime:fotosynth::AudioTap::now()];
}

// ---- Recording ------------------------------------------------------------

- (void)setAudioTap:(fotosynth::AudioTap*)tap
{
    _tap = tap;
}

/// ~/Movies/Fotosynth in the user's real home folder, or a temporary folder if that cannot be written.
- (NSURL*)recordingsFolder
{
    NSString* home = NSHomeDirectory();
    if (const struct passwd* entry = getpwuid(getuid()))
        if (entry->pw_dir != nullptr)
            home = [NSString stringWithUTF8String:entry->pw_dir];

    NSFileManager* files = [NSFileManager defaultManager];
    NSString* folder = [[home stringByAppendingPathComponent:@"Movies"] stringByAppendingPathComponent:@"Fotosynth"];
    if ([files createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil]
        && [files isWritableFileAtPath:folder])
        return [NSURL fileURLWithPath:folder isDirectory:YES];

    folder = [NSTemporaryDirectory() stringByAppendingPathComponent:@"Fotosynth"];
    [files createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil];
    return [NSURL fileURLWithPath:folder isDirectory:YES];
}

- (BOOL)startRecordingWithLongEdge:(int)longEdge framesPerSecond:(int)framesPerSecond quality:(float)quality error:(NSString**)error
{
    if (_recorder != nil && _recorder.recording)
        return YES;

    // The take keeps the picture's current shape.
    const fotosynth::RenderStats stats = [_renderer stats];
    const double aspect = stats.pixelHeight > 0 ? (double) stats.pixelWidth / (double) stats.pixelHeight : 16.0 / 9.0;
    int recordWidth = 0, recordHeight = 0;
    fotosynth::recordDimensions(aspect, longEdge, recordWidth, recordHeight);
    const NSUInteger evenWidth = (NSUInteger) recordWidth, evenHeight = (NSUInteger) recordHeight;
    const int rate = framesPerSecond == 30 ? 30 : 60;

    NSDateFormatter* formatter = [NSDateFormatter new];
    formatter.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    formatter.dateFormat = @"yyyy-MM-dd 'at' HH.mm.ss";
    NSString* name = [NSString stringWithFormat:@"Fotosynth %@.mp4", [formatter stringFromDate:[NSDate date]]];
    NSURL* url = [[self recordingsFolder] URLByAppendingPathComponent:name];

    if (_recorder == nil)
        _recorder = [[FSRecorder alloc] initWithDevice:_renderer.device tap:_tap];

    NSString* startError = nil;
    if (! [_recorder startWithURL:url width:evenWidth height:evenHeight framesPerSecond:rate quality:quality
                         hostTime:fotosynth::AudioTap::now() error:&startError])
    {
        _recordingMessage = [NSString stringWithFormat:@"Could not record: %@", startError];
        if (error != nullptr)
            *error = startError;
        return NO;
    }

    _renderer.fixedSize = CGSizeMake((CGFloat) evenWidth, (CGFloat) evenHeight);
    _recordingMessage = nil;

    // Keeps the picture, and so the take, running when no window is showing it.
    __weak FSDisplays* weakSelf = self;
    _recordingTimer = [NSTimer timerWithTimeInterval:1.0 / 60.0 repeats:YES block:^(NSTimer*) { [weakSelf recordingTick]; }];
    [[NSRunLoop mainRunLoop] addTimer:_recordingTimer forMode:NSRunLoopCommonModes];
    return YES;
}

- (void)recordingTick
{
    const CFTimeInterval now = CACurrentMediaTime();
    if (_recorder != nil && ! _recorder.recording && _recorder.failure != nil)
    {
        // The writer failed mid-take: close what there is and say why.
        [self stopRecording];
        return;
    }
    if (now - _lastViewDraw > 0.05)
        [self advanceIfDue:now hintSize:CGSizeMake(1280, 720)];
}

- (void)stopRecording
{
    [_recordingTimer invalidate];
    _recordingTimer = nil;
    _renderer.fixedSize = CGSizeZero;
    if (_recorder == nil)
        return;

    const NSUInteger dropped = _recorder.framesDropped;
    __weak FSDisplays* weakSelf = self;
    [_recorder stopAtHostTime:fotosynth::AudioTap::now() completion:^(NSURL* url, NSString* error) {
        FSDisplays* strongSelf = weakSelf;
        if (strongSelf == nil)
            return;
        if (url != nil)
        {
            strongSelf->_lastRecording = url;
            NSString* where = [url.path.stringByDeletingLastPathComponent.stringByAbbreviatingWithTildeInPath copy];
            strongSelf->_recordingMessage = dropped > 0
                ? [NSString stringWithFormat:@"Saved to %@ (%lu frames were dropped)", where, (unsigned long) dropped]
                : [NSString stringWithFormat:@"Saved to %@", where];
        }
        else
        {
            strongSelf->_recordingMessage = [NSString stringWithFormat:@"Recording failed: %@", error];
        }
    }];
}

- (fotosynth::RecordingStatus)recordingStatus
{
    fotosynth::RecordingStatus status;
    status.recording = _recorder != nil && _recorder.recording;
    status.seconds = _recorder != nil ? _recorder.seconds : 0.0;
    status.message = _recordingMessage != nil ? _recordingMessage.UTF8String : "";
    status.hasFile = _lastRecording != nil;
    return status;
}

- (void)revealLastRecording
{
    if (_lastRecording != nil)
        [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ _lastRecording ]];
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size
{
    (void) view;
    (void) size;
    _lastResize = CACurrentMediaTime();
}

- (void)drawInMTKView:(MTKView*)view
{
    MTLRenderPassDescriptor* pass = view.currentRenderPassDescriptor;
    id<CAMetalDrawable> drawable = view.currentDrawable;
    if (pass == nil || drawable == nil)
        return;

    const CFTimeInterval now = CACurrentMediaTime();
    _lastViewDraw = now;
    [self advanceIfDue:now hintSize:view.drawableSize];

    id<MTLCommandBuffer> commandBuffer = [[_renderer commandQueue] commandBuffer];
    [_renderer encodeOutputOn:commandBuffer pass:pass targetSize:view.drawableSize];

    // While the window is being resized, present in step with the window's
    // own redraw. Otherwise the previous frame is shown stretched or torn
    // for a moment at each new size.
    const bool resizing = view.inLiveResize || (now - _lastResize) < 0.25;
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
}

- (void)shutDown
{
    if (_recorder != nil && _recorder.recording)
        [self stopRecording];
    for (MTKView* view in [_views copy])
        [self forgetView:view];
    if (_outputView != nil)
    {
        _outputView.paused = YES;
        _outputView.delegate = nil;
    }
    if (_outputWindow != nil)
    {
        [_outputWindow orderOut:nil];
        _outputWindow.contentView = nil;
        _outputWindow = nil;
    }
    _outputView = nil;
    [_renderer setSource:nullptr];
}
@end

namespace fotosynth
{
    struct VisualEngine::Impl
    {
        FSRenderer* renderer = nil;
        FSDisplays* displays = nil;
        std::string error;
        std::string deviceName;
    };

    VisualEngine::VisualEngine() : impl(std::make_unique<Impl>())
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

            impl->renderer = renderer;
            impl->displays = [[FSDisplays alloc] initWithRenderer:renderer];
        }
    }

    VisualEngine::~VisualEngine()
    {
        // Windows and views must be torn down on the main thread. Hosts
        // normally destroy plugins there; if this one did not, hand the
        // objects to the main thread instead of touching them here.
        FSDisplays* displays = impl->displays;
        impl->displays = nil;
        impl->renderer = nil;
        if (displays == nil)
            return;
        if ([NSThread isMainThread])
            [displays shutDown];
        else
            dispatch_async(dispatch_get_main_queue(), ^{ [displays shutDown]; });
    }

    bool VisualEngine::isAvailable() const { return impl->renderer != nil; }
    std::string VisualEngine::error() const { return impl->error; }
    std::string VisualEngine::deviceName() const { return impl->deviceName; }

    void VisualEngine::setFrameSource(std::function<FrameInputs()> source)
    {
        if (impl->renderer != nil)
            [impl->renderer setSource:std::move(source)];
    }

    void* VisualEngine::createView()
    {
        if (impl->displays == nil)
            return nullptr;
        return (__bridge void*) [impl->displays makeEditorView];
    }

    void VisualEngine::releaseView(void* view)
    {
        if (impl->displays != nil && view != nullptr)
            [impl->displays forgetView:(__bridge MTKView*) view];
    }

    void VisualEngine::setOutputWindowVisible(bool shouldBeVisible, const std::string& title)
    {
        if (impl->displays != nil)
            [impl->displays setOutputWindowVisible:shouldBeVisible
                                             title:[NSString stringWithUTF8String:title.c_str()]];
    }

    bool VisualEngine::isOutputWindowVisible() const
    {
        return impl->displays != nil && [impl->displays outputWindowVisible];
    }

    void VisualEngine::setAudioTap(AudioTap* tap)
    {
        if (impl->displays != nil)
            [impl->displays setAudioTap:tap];
    }

    bool VisualEngine::startRecording(int longEdge, int framesPerSecond, float quality, std::string& error)
    {
        if (impl->displays == nil)
        {
            error = "the renderer is not running";
            return false;
        }
        NSString* message = nil;
        if ([impl->displays startRecordingWithLongEdge:longEdge framesPerSecond:framesPerSecond quality:quality error:&message])
            return true;
        error = message != nil ? message.UTF8String : "unknown error";
        return false;
    }

    void VisualEngine::stopRecording()
    {
        if (impl->displays != nil)
            [impl->displays stopRecording];
    }

    RecordingStatus VisualEngine::recordingStatus() const
    {
        return impl->displays != nil ? [impl->displays recordingStatus] : RecordingStatus {};
    }

    void VisualEngine::revealLastRecording()
    {
        if (impl->displays != nil)
            [impl->displays revealLastRecording];
    }

    RenderStats VisualEngine::stats() const
    {
        return impl->renderer != nil ? [impl->renderer stats] : RenderStats {};
    }
}
