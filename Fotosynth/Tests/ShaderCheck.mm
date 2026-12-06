/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Starts the renderer exactly as the plugin does when its window opens:
    that compiles the shader source and builds the pipeline for every scene
    and every pass. The shaders are compiled at run time, so without this a
    shader error would only show up on screen.
*/

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>

#import "../Source/Render/Renderer.h"
#include "../Source/Render/Scenes.h"

int main()
{
    @autoreleasepool
    {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil)
        {
            printf("SKIPPED: this machine has no Metal device, so the shaders were not checked.\n");
            return 77;
        }
        printf("Metal device: %s\n", device.name.UTF8String);

        NSString* error = nil;
        FSRenderer* renderer = [[FSRenderer alloc] initWithDevice:device error:&error];
        if (renderer == nil)
        {
            printf("FAIL  %s\n", error != nil ? error.UTF8String : "the renderer did not start");
            return 1;
        }

        const CFTimeInterval began = CACurrentMediaTime();
        if (! [renderer buildEveryScene:&error])
        {
            printf("FAIL  %s\n", error != nil ? error.UTF8String : "a scene did not build");
            return 1;
        }
        printf("ok    the shaders compile and every pass builds (all %d scenes in %.1f s)\n",
               fotosynth::numScenes, CACurrentMediaTime() - began);
        for (const auto& scene : fotosynth::scenes)
            printf("ok    scene %s\n", scene.name);
        return 0;
    }
}
