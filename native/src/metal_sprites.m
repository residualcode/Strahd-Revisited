#import <Metal/Metal.h>
#include "sprite_batch.h"

/* The shader reads raw integer offsets. Catch incompatible host layouts
   at compile time, including accidental changes to the tile list stride. */
typedef char MatchingSpriteLayout[
    BATCH_TILE == 16 && BATCH_LIST == 256 && BATCH_PALETTE == 8 &&
    BATCH_TREES == 264 && BATCH_WALL == 520 && sizeof(float) == 4 ? 1 : -1];

/* Runtime MSL compilation avoids an external shader toolchain. Integer
   operations match the indexed, dithered CPU path including both truncations. */
#define MSL(...) #__VA_ARGS__
static const char program[] = "#include <metal_stdlib>\n" MSL(
using namespace metal;
kernel void composite(device const uint *data [[buffer(0)]],
                      device const ushort *atlas [[buffer(1)]],
                      device uint *pixels [[buffer(2)]],
                      device uint *depth [[buffer(3)]],
                      uint2 p [[thread_position_in_grid]]) {
    uint w=data[0], h=data[1], x=p.x, y=p.y;
    if (x>=w || y>=h) return;
    uint tile=(y/16)*data[2]+x/16;
    device const uint *list=data+data[3]+tile*256;
    uint wall=data[520+(data[4] ? y*w+x : x)], pixel=y*w+x;
    bool covered=y>=(wall&65535) && y<(wall>>16);
    uint color=pixels[pixel], z=depth[pixel], shift=((y*256/h)&1)*8;
    for (uint j=1; j<=list[0]; ++j) {
        device const uint *cmd=data+list[j];
        if (y<cmd[2] || y>=cmd[3]) continue;
        device const uint *r=cmd+8+6*(y-cmd[2]);
        uint left=r[0]&65535;
        if (x<left || x>=((r[0]>>16)&32767)) continue;
        uint col=data[cmd[1]+x-cmd[0]];
        if (!(col&1) && (data[4] ? cmd[6]-(cmd[5]>>18)>=wall : (covered && (col&2)))) continue;
        ulong start=((ulong)r[3]<<32)|r[2], step=((ulong)r[5]<<32)|r[4];
        uint src=(r[0]>>31) ? col>>16 : (uint)((start+(x-left)*step)>>40), sw=cmd[5]&65535;
        if (src>=sw) continue;
        if (cmd[5]&65536) src=sw-1-src;
        uint index=atlas[cmd[7]+r[1]+src];
        if (!index) continue;
        uint pair=cmd[4];
        if (col&4) pair=(pair<<8)|(pair>>8);
        uint texel=(((index&255)*257-pair)>>shift)&255;
        if (cmd[5]&131072) {
            uint a=(col>>8)&255, b=256-a, rgb=data[264+texel];
            uint rb=0xff00ff, g=0xff00;
            color=0xff000000u | ((((rgb&rb)*a+(color&rb)*b)>>8)&rb)
                              | ((((rgb&g)*a+(color&g)*b)>>8)&g);
        } else color=data[8+texel];
        z=cmd[6];
    }
    pixels[pixel]=color; depth[pixel]=z;
}
);
#undef MSL

struct MetalSprites {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLComputePipelineState> pipeline;
    id<MTLBuffer> words, atlas, rgb, depth;
    double milliseconds;
    const float *pitched;
};

enum { MAX_PIXELS = 1024*512 };

void metal_sprites_close(MetalSprites *gpu) {
    if (!gpu) return;
    [gpu->depth release]; [gpu->rgb release];
    [gpu->atlas release]; [gpu->words release];
    [gpu->pipeline release]; [gpu->queue release]; [gpu->device release];
    free(gpu);
}

MetalSprites *metal_sprites_open(void) {
    @autoreleasepool {
        MetalSprites *gpu = calloc(1,sizeof(*gpu));
        if (!gpu) return NULL;
        gpu->device = MTLCreateSystemDefaultDevice();
        gpu->queue = [gpu->device newCommandQueue];
        NSError *error = nil;
        id<MTLLibrary> lib = [gpu->device newLibraryWithSource:[NSString stringWithUTF8String:program]
                                                        options:nil error:&error];
        id<MTLFunction> kernel = [lib newFunctionWithName:@"composite"];
        if (kernel) gpu->pipeline = [gpu->device newComputePipelineStateWithFunction:kernel error:&error];
        [kernel release]; [lib release];
        if (!gpu->queue || !gpu->pipeline || gpu->pipeline.maxTotalThreadsPerThreadgroup < 256) {
            metal_sprites_close(gpu);
            return NULL;
        }
        gpu->words = [gpu->device newBufferWithLength:4*BATCH_WORDS options:MTLResourceStorageModeShared];
        gpu->atlas = [gpu->device newBufferWithLength:2*BATCH_TEXELS options:MTLResourceStorageModeShared];
        gpu->rgb = [gpu->device newBufferWithLength:4*MAX_PIXELS options:MTLResourceStorageModeShared];
        gpu->depth = [gpu->device newBufferWithLength:4*MAX_PIXELS options:MTLResourceStorageModeShared];
        if (!gpu->words || !gpu->atlas || !gpu->rgb || !gpu->depth) {
            metal_sprites_close(gpu);
            return NULL;
        }
        return gpu;
    }
}

double metal_sprites_ms(const MetalSprites *gpu) { return gpu ? gpu->milliseconds : 0; }

bool metal_sprites_prepare(MetalSprites *gpu, const void *frame) {
    gpu->milliseconds = 0;
    bool ok = scene_pack_sprites(frame,(SpriteBatch){gpu->words.contents,gpu->atlas.contents,&gpu->pitched});
    if (!ok) gpu->pitched = NULL;
    return ok;
}

bool metal_sprites_draw(MetalSprites *gpu, uint32_t *pixels,
                        unsigned stride, float *depth, unsigned w, unsigned h) {
    @autoreleasepool {
        if (gpu->pitched) {
            memcpy((uint32_t *)gpu->words.contents+BATCH_WALL,gpu->pitched,w*h*sizeof(float));
            gpu->pitched = NULL;
        }
        uint32_t *shared = gpu->rgb.contents;
        for (unsigned y=0; y<h; ++y) memcpy(shared+y*w,pixels+y*stride,w*4);
        memcpy(gpu->depth.contents,depth,w*h*4);
        id<MTLCommandBuffer> cmd = [gpu->queue commandBuffer];
        id<MTLComputeCommandEncoder> encoder = [cmd computeCommandEncoder];
        if (!encoder) return false;
        [encoder setComputePipelineState:gpu->pipeline];
        [encoder setBuffer:gpu->words offset:0 atIndex:0];
        [encoder setBuffer:gpu->atlas offset:0 atIndex:1];
        [encoder setBuffer:gpu->rgb offset:0 atIndex:2];
        [encoder setBuffer:gpu->depth offset:0 atIndex:3];
        [encoder dispatchThreadgroups:MTLSizeMake((w+15)/16,(h+15)/16,1)
               threadsPerThreadgroup:MTLSizeMake(16,16,1)];
        [encoder endEncoding];
        [cmd commit];
        [cmd waitUntilCompleted];
        if (cmd.status != MTLCommandBufferStatusCompleted) return false;
        gpu->milliseconds = (cmd.GPUEndTime-cmd.GPUStartTime)*1000;
        for (unsigned y=0; y<h; ++y) memcpy(pixels+y*stride,shared+y*w,w*4);
        memcpy(depth,gpu->depth.contents,w*h*4);
        return true;
    }
}
