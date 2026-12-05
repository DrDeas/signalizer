/*
    Fotosynth - a music-reactive visualizer plugin.
    Copyright (C) 2026 Eldrin. Licensed under GPLv3 or later.

    Compiles the shader source and builds every render pipeline, exactly as
    the plugin does when its window opens. The shaders are compiled at run
    time, so without this a shader error would only show up on screen.
*/

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include "../Source/Render/Scenes.h"
#include "../Source/Render/Shaders.h"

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

        NSError* error = nil;
        id<MTLLibrary> library = [device newLibraryWithSource:[NSString stringWithUTF8String:fotosynth::shaderSource]
                                                      options:nil
                                                        error:&error];
        if (library == nil)
        {
            printf("FAIL  shader compile: %s\n", error.localizedDescription.UTF8String);
            return 1;
        }
        printf("ok    shader source compiles\n");

        int failures = 0;
        NSMutableDictionary<NSString*, NSNumber*>* passes = [@{
            @"fs_frame": @(MTLPixelFormatRGBA16Float),
            @"fs_bright": @(MTLPixelFormatRGBA16Float),
            @"fs_blur": @(MTLPixelFormatRGBA16Float),
            @"fs_output": @(MTLPixelFormatBGRA8Unorm),
        } mutableCopy];
        for (const auto& scene : fotosynth::scenes)
            passes[[NSString stringWithUTF8String:scene.fragment]] = @(MTLPixelFormatRGBA16Float);
        for (NSString* name in passes)
        {
            MTLRenderPipelineDescriptor* descriptor = [MTLRenderPipelineDescriptor new];
            descriptor.vertexFunction = [library newFunctionWithName:@"fs_vertex"];
            descriptor.fragmentFunction = [library newFunctionWithName:name];
            descriptor.colorAttachments[0].pixelFormat = (MTLPixelFormat) passes[name].unsignedIntegerValue;
            NSError* pipelineError = nil;
            if ([device newRenderPipelineStateWithDescriptor:descriptor error:&pipelineError] == nil)
            {
                printf("FAIL  pipeline %s: %s\n", name.UTF8String, pipelineError.localizedDescription.UTF8String);
                ++failures;
            }
            else
            {
                printf("ok    pipeline %s\n", name.UTF8String);
            }
        }
        return failures == 0 ? 0 : 1;
    }
}
