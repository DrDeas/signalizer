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

/// A view in the output window: double-click, or F, toggles full screen; Esc leaves it.
@interface FSOutputView : MTKView
@end

@implementation FSOutputView
- (BOOL)acceptsFirstResponder { return YES; }

- (void)mouseDown:(NSEvent*)event
{
    if (event.clickCount == 2)
        [self.window toggleFullScreen:nil];
    else
        [super mouseDown:event];
}

- (void)keyDown:(NSEvent*)event
{
    NSString* keys = event.charactersIgnoringModifiers.lowercaseString;
    const bool fullScreen = (self.window.styleMask & NSWindowStyleMaskFullScreen) != 0;
    if ([keys isEqualToString:@"f"] || (event.keyCode == 53 && fullScreen)) // 53 is Esc
        [self.window toggleFullScreen:nil];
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
- (void)shutDown;
@end

@implementation FSDisplays
{
    FSRenderer* _renderer;
    NSMutableArray<MTKView*>* _views; // the editor's views, newest last
    NSWindow* _outputWindow;
    MTKView* _outputView;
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

- (void)setOutputWindowVisible:(BOOL)visible title:(NSString*)title
{
    if (! visible)
    {
        if (_outputWindow != nil)
        {
            _outputView.paused = YES;
            [_outputWindow orderOut:nil];
        }
        return;
    }

    if (_outputWindow == nil)
    {
        const NSRect frame = NSMakeRect(0, 0, 960, 540);
        _outputWindow = [[NSWindow alloc] initWithContentRect:frame
                                                    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                                              | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        _outputWindow.releasedWhenClosed = NO;
        _outputWindow.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
        _outputWindow.backgroundColor = NSColor.blackColor;
        _outputWindow.contentMinSize = NSMakeSize(320, 180);
        _outputView = [self makeViewOfClass:[FSOutputView class] frame:frame];
        _outputView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _outputWindow.contentView = _outputView;
        [_outputWindow center];
    }

    _outputWindow.title = title;
    _outputView.paused = NO;
    [_outputWindow makeKeyAndOrderFront:nil];
    [_outputWindow makeFirstResponder:_outputView];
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
        const CGSize size = [FSRenderer renderSizeForDisplaySize:displaySize];
        const float dt = _lastRender == 0.0 ? 1.0f / 60.0f : (float) (now - _lastRender);
        [_renderer renderFrameWithDelta:dt width:(NSUInteger) size.width height:(NSUInteger) size.height];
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
