/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Objective-C++ with ARC. Deliberately includes no JUCE headers.
*/

#import <AppKit/AppKit.h>
#import <MetalKit/MetalKit.h>

#import "Renderer.h"
#include "VisualEngine.h"

#include <algorithm>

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

    // Several views may be showing; each has its own 60 Hz clock. Advance
    // the picture once per frame, on whichever view asks first.
    if (_lastRender == 0.0 || now - _lastRender >= 1.0 / 120.0)
    {
        MTKView* primary = [self primaryView];
        CGSize displaySize = primary != nil ? primary.drawableSize : view.drawableSize;
        if (displaySize.width < 1.0 || displaySize.height < 1.0)
            displaySize = CGSizeMake(1280, 720);
        const float dt = _lastRender == 0.0 ? 1.0f / 60.0f : (float) (now - _lastRender);
        [_renderer renderFrameWithDelta:dt
                           displayWidth:(NSUInteger) displaySize.width
                          displayHeight:(NSUInteger) displaySize.height];
        [_renderer noteFramePresented:now];
        _lastRender = now;
    }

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

    RenderStats VisualEngine::stats() const
    {
        return impl->renderer != nil ? [impl->renderer stats] : RenderStats {};
    }
}
