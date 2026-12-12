// The Switch's graphics driver interface (NVN), implemented on Metal.
//
// The game's own Switch renderer runs unchanged and calls about 114 driver entry
// points. This file takes over those entry points when a window exists; anything
// it does not define falls back to the do-nothing driver in ../null/.
//
// How commands are handled. NVN records commands into a buffer and submits them
// later. The game records on one render thread and submits in recording order, so
// here every command takes effect as it is recorded, and submission is a no-op.
//
// State. The driver's objects (textures, builders, windows ...) are storage the
// game allocates at the size the Switch's driver needs. Each structure below lives
// at the start of that storage and must fit: see the size notes and static_asserts.
//
// Shaders. The game hands over GPU machine code. tools/shader_translate.py turns it
// into Metal source; this file looks each shader up by a hash of its code in the
// shader cache folder, and writes the code there when no translation exists yet, so
// that `python3 tools/shader_translate.py --cache <folder>` can fill the gap. A draw
// whose shaders are not translated is skipped and counted.
//
// Not done: stencil-cull criteria, scissor, 3D and array textures, texture views,
// draws that are not indexed. D3_METAL_STATS=1 prints what was drawn and skipped.
#include "compat/d3_mod_settings.h"
#include "../null/nvn_null.h"
#include "../block_linear.h"
#include "../shader_pass.h"
#include "host/startup.h"
#include "host/frame_log.h"
#include "host/window.h"
#ifdef D3_OVERLAY
#include "host/overlay.h"
#include "imgui.h"
#include "imgui_impl_metal.h"
#endif

#include <unordered_map>
#include <vector>
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>    // iOS and iPadOS (docs/IOS.md)
#else
#import <AppKit/AppKit.h>
#endif
#import <Foundation/Foundation.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#import <Metal/Metal.h>
// The iOS Simulator's SDK has no MetalFX: there the "upscale" filter falls back to the
// present pass's plain stretch.
#if __has_include(<MetalFX/MetalFX.h>)
#import <MetalFX/MetalFX.h>
#define D3_METALFX 1
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <math.h>
#include <mutex>
#include <string>
#import <QuartzCore/CAMetalLayer.h>

#ifdef D3_BC_DECODE
// BC texture decoding on the CPU, for GPUs without BC formats (the iOS Simulator's): bcdec, by
// Sergii Kudlai (MIT or the Unlicense), downloaded at configure time (CMakeLists.txt).
#define BCDEC_IMPLEMENTATION
#define BCDEC_STATIC
#include "bcdec.h"
#endif

#include <mach/vm_page_size.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

// src/host/window.cpp: where the picture goes in the window, its shape kept.
extern "C" void d3_fit_picture(int pictureWidth, int pictureHeight, int width, int height, int * x, int * y, int * w, int * h);

namespace {

// The display's vsync switch. iOS has none: its layer always presents in step with the
// display (CADisplayLink paces it), so vsync reads as on there and cannot be turned off.
#if TARGET_OS_IPHONE
inline BOOL LayerSync(CAMetalLayer *) { return YES; }
inline void SetLayerSync(CAMetalLayer *, BOOL) {}
inline long DisplayMaxFps() { return static_cast<long>([UIScreen mainScreen].maximumFramesPerSecond); }
#else
inline BOOL LayerSync(CAMetalLayer * layer) { return layer.displaySyncEnabled; }
inline void SetLayerSync(CAMetalLayer * layer, BOOL on) { layer.displaySyncEnabled = on; }
inline long DisplayMaxFps() { return static_cast<long>([NSScreen mainScreen].maximumFramesPerSecond); }
#endif

// ---- statistics (D3_METAL_STATS=1) ----

enum Stat { kDrawn, kNoShader, kNoPipeline, kNoBuffer, kNoTarget, kUnsupported, kDrawnPs4, kStatCount };
unsigned g_stats[kStatCount];
const char * const kStatNames[kStatCount] = {"drawn", "skipped: shader not translated", "skipped: pipeline rejected",
                                             "skipped: data not in a known memory pool", "skipped: no render target",
                                             "skipped: primitive or index type not supported", "drawn with PS4 shaders"};

// ---- formats ----

struct FormatInfo {
    MTLPixelFormat metal;
    int bytes;          // per pixel, or per 4x4 block when `block` is set
    bool block;
    bool depth;
};

FormatInfo Format(int nvn)
{
    switch (nvn)
    {
    case 1: return {MTLPixelFormatR8Unorm, 1};
    case 5: return {MTLPixelFormatR16Float, 2};
    case 6: return {MTLPixelFormatR16Unorm, 2};
    case 10: return {MTLPixelFormatR32Float, 4};
    case 13: return {MTLPixelFormatRG8Unorm, 2};
    case 17: return {MTLPixelFormatRG16Float, 4};
    case 22: return {MTLPixelFormatRG32Float, 8};
    case 37: case 109: return {MTLPixelFormatRGBA8Unorm, 4};
    case 38: return {MTLPixelFormatRGBA8Snorm, 4};
    case 39: return {MTLPixelFormatRGBA8Uint, 4};
    case 41: return {MTLPixelFormatRGBA16Float, 8};
    case 42: return {MTLPixelFormatRGBA16Unorm, 8};
    case 43: return {MTLPixelFormatRGBA16Snorm, 8};
    case 46: return {MTLPixelFormatRGBA32Float, 16};
    case 50: return {MTLPixelFormatDepth16Unorm, 2, false, true};
    case 51: case 52: return {MTLPixelFormatDepth32Float, 4, false, true};
    case 53: case 54: return {MTLPixelFormatDepth32Float_Stencil8, 4, false, true};     // no 24-bit depth on Apple GPUs
    case 55: case 56: return {MTLPixelFormatRGBA8Unorm_sRGB, 4};
    case 59: return {MTLPixelFormatA1BGR5Unorm, 2};
    case 60: return {MTLPixelFormatB5G6R5Unorm, 2};
    case 61: return {MTLPixelFormatRGB10A2Unorm, 4};
    case 63: return {MTLPixelFormatRG11B10Float, 4};
    case 65: case 66: return {MTLPixelFormatBC1_RGBA, 8, true};
    case 67: return {MTLPixelFormatBC2_RGBA, 16, true};
    case 68: return {MTLPixelFormatBC3_RGBA, 16, true};
    case 69: case 70: return {MTLPixelFormatBC1_RGBA_sRGB, 8, true};
    case 71: return {MTLPixelFormatBC2_RGBA_sRGB, 16, true};
    case 72: return {MTLPixelFormatBC3_RGBA_sRGB, 16, true};
    case 73: return {MTLPixelFormatBC4_RUnorm, 8, true};
    case 75: return {MTLPixelFormatBC5_RGUnorm, 16, true};
    case 77: return {MTLPixelFormatBC7_RGBAUnorm, 16, true};
    case 78: return {MTLPixelFormatBC7_RGBAUnorm_sRGB, 16, true};
    case 153: case 154: return {MTLPixelFormatBGRA8Unorm, 4};
    case 155: case 156: return {MTLPixelFormatBGRA8Unorm_sRGB, 4};
    default: return {MTLPixelFormatInvalid, 4};
    }
}

// ---- object state, kept at the start of the game's own objects ----

// MemoryPool is 256 bytes. The first two fields are what the do-nothing driver keeps,
// so its pool and buffer functions keep working on these objects.
struct PoolState {
    void * memory;
    size_t size;
    void * buffer;              // retained id<MTLBuffer> over the same memory, no copy
    uintptr_t base;             // start of that buffer (the pool's memory rounded down to a page)
    size_t length;
};

struct BufferState { PoolState * pool; ptrdiff_t offset; size_t size; };   // as in the do-nothing driver

struct TextureDesc {                // TextureBuilder is 0x80 bytes
    int width, height, depth;
    int format, target, flags, levels;
    uint8_t swizzle[4];             // which source channel each of r, g, b, a reads: 0 zero, 1 one, 2 r, 3 g, 4 b, 5 a
    PoolState * pool;
    ptrdiff_t offset;
    ptrdiff_t stride;               // bytes per row of a plain-row ("linear") texture; 0 if not set
};

struct TextureState {               // Texture is 0xc0 bytes
    TextureDesc desc;
    void * metal;                   // retained id<MTLTexture>
    bool cleared;                   // a clear is waiting for the next render pass
    float clearColor[4];
    float clearDepth;
    int clearStencil;
    bool clearDepthPending, clearStencilPending;
    unsigned usedFrame;             // 1 + the last frame (g_frame) a draw read it in; 0 for none
    void * msaa;                    // retained id<MTLTexture>: the multisampled one passes draw into instead (MSAA)
    int msaaSamples;
    bool msaaFresh;                 // msaa holds what this one holds
};
static_assert(sizeof(TextureDesc) <= 0x80 && sizeof(TextureState) <= 0xc0, "texture state must fit the game's objects");

struct WindowDesc {                 // WindowBuilder is 0x40 bytes, Window 0x180
    int count;
    TextureState * textures[4];
    int interval;
};
static_assert(sizeof(WindowDesc) <= 0x40, "window state must fit the game's objects");

struct SamplerDesc {                // SamplerBuilder and Sampler are 0x60 bytes
    int minFilter, magFilter;
    int wrap[3];
    void * metal;                   // retained id<MTLSamplerState>
};

// The small state objects are only 4 or 8 bytes, so their settings are packed.
struct AttribState { uint32_t format : 8, stream : 5, offset : 18, set : 1; };      // VertexAttribState: 4 bytes
struct StreamState { int32_t stride; int32_t divisor; };                              // VertexStreamState: 8 bytes
struct BlendDesc { uint8_t srcColor, dstColor, srcAlpha, dstAlpha, opColor, opAlpha, target, pad; };   // BlendState: 8 bytes
struct ColorDesc { uint32_t blendEnable; };                                           // ColorState
struct MaskDesc { uint32_t mask; };                                                   // ChannelMaskState: 4 bits per target
struct PolygonDesc { uint32_t cull : 2, frontFace : 1, mode : 2; };                   // PolygonState
struct DepthDesc {                                                                    // DepthStencilState: 8 bytes
    uint64_t depthTest : 1, depthWrite : 1, depthFunc : 4, stencilTest : 1;
    uint64_t frontFunc : 4, frontFail : 4, frontDepthFail : 4, frontPass : 4;
    uint64_t backFunc : 4, backFail : 4, backDepthFail : 4, backPass : 4;
};
static_assert(sizeof(AttribState) == 4 && sizeof(StreamState) == 8 && sizeof(BlendDesc) == 8 && sizeof(DepthDesc) == 8 &&
              sizeof(PolygonDesc) == 4, "packed state sizes");

struct ProgramState {               // Program is 0xc0 bytes
    void * function;                // retained id<MTLFunction>, null if the shader has no translation
    void * ps4Function;             // retained id<MTLFunction> of the PS4 shader for it, or null (see Ps4FunctionFor)
    int ps4Looked;                  // ps4Function has been looked for (on the first draw that could use it)
    uint32_t ps4Lights;             // bit n: Metal buffer n is CBLights, read in the PS4 layout (see LightsPs4)
    uint16_t ps4Stubs;              // bit n: texture/sampler unit n is a stand-in (see StubTexture)
    uint8_t ps4StubKind[16];        // its kind, a StubKind
    const std::vector<uint8_t> * ps4Data;  // a table the PS4 program reads from its own address (kPs4DataBuffer), or null
    int stage;                      // 0 vertex, 1 fragment
    const void * literals;          // the shader's pool of literal constants (its c[1])
    uint32_t literalSize;
    uint64_t hash;                  // of its code: the name of its file in the shader cache
};
static_assert(sizeof(ProgramState) <= 0xc0, "ProgramState lives in the game's Program");

struct UniformBinding { uint64_t address; size_t size; };
struct TextureBinding { TextureState * texture; SamplerDesc * sampler; };

// Everything the next draw depends on.
struct DrawState {
    ProgramState * program[2];
    AttribState attribs[16];
    int attribCount;
    StreamState streams[16];
    UniformBinding vertexBuffers[16];
    UniformBinding uniforms[2][14];
    TextureBinding textures[2][16];
    BlendDesc blend;
    ColorDesc color;
    MaskDesc mask;
    PolygonDesc polygon;
    DepthDesc depth;
    float blendColor[4];
    int stencilRef;
    int viewport[4];
    float depthRange[2];
    bool viewportSet;
} g_draw;

// ---- the device ----

id<MTLDevice> g_device;

#ifdef D3_BC_DECODE
// Whether BC textures are decoded on upload: where the GPU has no BC formats (the iOS
// Simulator's Metal), or with D3_METAL_DECODE_BC=1 to try it on any GPU.
bool g_decodeBC;

// The plain format a BC format is decoded into (bcdec writes 8-bit texels).
MTLPixelFormat DecodedFormat(MTLPixelFormat bc)
{
    switch (bc)
    {
    case MTLPixelFormatBC4_RUnorm: return MTLPixelFormatR8Unorm;
    case MTLPixelFormatBC5_RGUnorm: return MTLPixelFormatRG8Unorm;
    case MTLPixelFormatBC1_RGBA_sRGB: case MTLPixelFormatBC2_RGBA_sRGB: case MTLPixelFormatBC3_RGBA_sRGB:
    case MTLPixelFormatBC7_RGBAUnorm_sRGB: return MTLPixelFormatRGBA8Unorm_sRGB;
    default: return MTLPixelFormatRGBA8Unorm;
    }
}

// Decodes rows of BC blocks into a level of a texture made with DecodedFormat.
void ReplaceDecoded(id<MTLTexture> texture, const FormatInfo & f, int level, int face, int w, int h, const uint8_t * blocks,
                    size_t rowBytes, size_t rows)
{
    const size_t across = rowBytes / f.bytes;
    const int texel = f.metal == MTLPixelFormatBC4_RUnorm ? 1 : f.metal == MTLPixelFormatBC5_RGUnorm ? 2 : 4;
    const size_t pitch = across * 4 * texel;
    static thread_local std::vector<uint8_t> out;
    out.resize(pitch * rows * 4);
    for (size_t by = 0; by < rows; by++)
    {
        for (size_t bx = 0; bx < across; bx++)
        {
            const uint8_t * block = blocks + by * rowBytes + bx * f.bytes;
            uint8_t * dst = out.data() + by * 4 * pitch + bx * 4 * texel;
            switch (f.metal)
            {
            case MTLPixelFormatBC1_RGBA: case MTLPixelFormatBC1_RGBA_sRGB: bcdec_bc1(block, dst, static_cast<int>(pitch)); break;
            case MTLPixelFormatBC2_RGBA: case MTLPixelFormatBC2_RGBA_sRGB: bcdec_bc2(block, dst, static_cast<int>(pitch)); break;
            case MTLPixelFormatBC3_RGBA: case MTLPixelFormatBC3_RGBA_sRGB: bcdec_bc3(block, dst, static_cast<int>(pitch)); break;
            case MTLPixelFormatBC4_RUnorm: bcdec_bc4(block, dst, static_cast<int>(pitch)); break;
            case MTLPixelFormatBC5_RGUnorm: bcdec_bc5(block, dst, static_cast<int>(pitch)); break;
            default: bcdec_bc7(block, dst, static_cast<int>(pitch)); break;
            }
        }
    }
    [texture replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:level slice:face withBytes:out.data() bytesPerRow:pitch bytesPerImage:0];
}
#endif
id<MTLCommandQueue> g_queue;
CAMetalLayer * g_layer;
id<MTLRenderPipelineState> g_presentPipeline;

// The render thread's work in progress.
id<MTLCommandBuffer> g_commands;
id<MTLRenderCommandEncoder> g_pass;
TextureState * g_color;
TextureState * g_depth;
TextureState * g_lastDepth;     // the last depth target drawn with (the picture filters' depth)
unsigned g_frame;
id<MTLTexture> g_depthCopy, g_depthCopyOf;      // see CopyOfDepth
unsigned g_drawIndex, g_drawsLastFrame;      // draws so far this frame, for D3_DRAW_SWEEP and D3_DRAW_LOG

// ---- occlusion queries ----
// The game counts the samples that pass while it draws an actor's occlusion test
// (nvnCommandBufferResetCounter, the draws, nvnCommandBufferReportCounter) and draws the
// actor as a silhouette when walls hide it. Each draw made while a count is open counts
// into a slot of its own in the passes' visibility result buffer; a report adds them up
// once the GPU has finished (ResolveCounters) and the sum reaches the game at its next
// draw or count (FlushCounterWrites). As in the Vulkan driver.
constexpr uint32_t kQueryCount = 4096;
bool g_counting;
uint32_t g_countFirst;                  // the open count's first slot
bool g_countIncomplete;                 // it ran out of slots, or lost some to a read
struct CounterReport {
    uint64_t address;
    uint32_t first, count;
    bool incomplete;
};
std::vector<std::pair<uint64_t, uint64_t>> g_counterWrites;    // address, samples

// ---- frames in flight ----
// As in the Vulkan driver (issue #157): the CPU records the next frame while the GPU still draws
// the last one. Everything a frame's commands read that the CPU writes again each frame has a
// copy for each frame in flight, a "slot": the copies of constants, vertices and indices
// (Snapshot), and the visibility results of the occlusion counts. A slot is reused only once
// the GPU has finished the frame that last used it (Recycle).
//
// Metal reads most of the game's geometry in place, from its own memory (the pools are
// wrapped, not copied), and the game rewrites that memory as soon as the frame is shown. So a
// frame can stay on the GPU while the next is recorded only when every draw in it read copies:
// while frames overlap, every draw is copied (g_copyAll), as the Vulkan driver always does. A
// frame with any draw read in place (g_frameInPlace), or one recorded before the overlap
// started, is waited for as it is shown, as before.
//
// By default there are 2 slots, and the second is used only while the GPU sets the pace, or game
// and GPU one after the other miss the frame (GpuSetsThePace); otherwise each frame is waited for
// as it is shown and draws are copied only when small, as before. D3_FRAMES_IN_FLIGHT=1 always
// waits for each frame; 2 or 3 always overlap.
constexpr int kMaxFramesInFlight = 3;
struct FrameSlot {
    id<MTLBuffer> visibility;                   // kQueryCount sample counts
    uint32_t queriesUsed;                       // since the counts were last read
    std::vector<CounterReport> reports;
    uint8_t querySamples[kQueryCount];          // each count's samples a pixel (MSAA): counts are of pixels, as on the Switch
    std::vector<id<MTLCommandBuffer>> committed;    // the slot's frame's command buffers, not yet waited for
    unsigned frame;                             // g_frame while it was recorded
    bool copied;                                // every draw read copies: it may stay on the GPU
    std::vector<id> keep;                       // objects its commands use that nothing else may hold (MetalFX's)
};
FrameSlot g_slots[kMaxFramesInFlight];
// Guards the slots' committed and keep lists: the game uploads texels from its main thread too
// (TextureFlushTexels, WaitForTexture) while the render thread records and recycles.
std::mutex g_slotsLock;
int g_slot;                                     // the slot being recorded
int g_framesInFlight = 2;
bool g_framesInFlightAsked;                     // D3_FRAMES_IN_FLIGHT was set
bool g_copyAll;                                 // this frame copies every draw's data
bool g_frameInPlace;                            // some draw of this frame read the game's memory in place
FrameSlot & Cur() { return g_slots[g_slot]; }

id<MTLTexture> Metal(const TextureState * t)
{
    return t && t->metal ? (__bridge id<MTLTexture>)t->metal : nil;
}

id<MTLCommandBuffer> Commands()
{
    if (!g_commands)
    {
        g_commands = [g_queue commandBuffer];
        std::lock_guard<std::mutex> lock(g_slotsLock);
        Cur().committed.push_back(g_commands);     // committed later, in order
    }
    return g_commands;
}

void EndPass()
{
    if (g_pass)
    {
        [g_pass endEncoding];
        g_pass = nil;
    }
}

// ---- MSAA (setting msaa: 1, 2 or 4), as in the Vulkan driver ----
// The game draws its 3D scene with one sample a pixel, as on the Switch. With MSAA on, the
// passes that draw the scene (its colour and depth targets, at the size of the picture the
// window shows) draw into multisampled textures instead, which each pass resolves into the
// game's own as it ends (the colour averaged, depth and stencil from the first sample).
// Everything that reads those targets afterwards, the game's post effects included, sees the
// smoothed picture.
//
// A multisampled texture holds the scene only while nothing else has written the game's
// texture: a pass with one sample, an upload or a copy into it leaves it stale (msaaFresh
// false), and the next pass on it then also draws with one sample, until a clear starts the
// picture again. Colour-only passes continue an MSAA picture but do not start one, which keeps
// the full-screen post passes (no depth) at one sample.
int g_msaa = 1;                         // the setting, as this GPU allows
int g_sceneWidth, g_sceneHeight;        // the size of the picture the window shows
int g_passSamples = 1;                  // the open pass's (Pass)
std::vector<TextureState *> g_msaaHolders;

bool MsaaFormat(MTLPixelFormat f)
{
    switch (f)
    {
    case MTLPixelFormatRGBA8Unorm: case MTLPixelFormatRGBA8Unorm_sRGB: case MTLPixelFormatBGRA8Unorm: case MTLPixelFormatBGRA8Unorm_sRGB:
    case MTLPixelFormatRGB10A2Unorm: case MTLPixelFormatRGBA16Float: case MTLPixelFormatRG11B10Float: case MTLPixelFormatRG16Float:
    case MTLPixelFormatR32Float: case MTLPixelFormatR16Float: case MTLPixelFormatR8Unorm: case MTLPixelFormatRG8Unorm:
    case MTLPixelFormatDepth32Float: case MTLPixelFormatDepth32Float_Stencil8: case MTLPixelFormatDepth16Unorm:
        return true;
    default:
        return false;
    }
}

bool MsaaCurrent(const TextureState * t)
{
    return t->msaa && t->msaaFresh && t->msaaSamples == g_msaa;
}

void DropMsaa(TextureState * t)
{
    t->msaaFresh = false;
    if (t->msaa)
    {
        CFRelease(t->msaa);     // a frame still on the GPU keeps its own reference
        t->msaa = nullptr;
        g_msaaHolders.erase(std::remove(g_msaaHolders.begin(), g_msaaHolders.end(), t), g_msaaHolders.end());
    }
}

// The samples the pass on the current targets draws with (the one open, or the next).
int PassSamples()
{
    if (g_pass)
    {
        return g_passSamples;
    }
    if (g_msaa <= 1)
    {
        return 1;
    }
    id<MTLTexture> color = Metal(g_color), depth = Metal(g_depth);
    if (!color && !depth)
    {
        return 1;
    }
    id<MTLTexture> size = color ? color : depth;
    if (static_cast<int>(size.width) != g_sceneWidth || static_cast<int>(size.height) != g_sceneHeight || size.mipmapLevelCount != 1 ||
        size.textureType != MTLTextureType2D)
    {
        return 1;
    }
    if (color && (!MsaaFormat(color.pixelFormat) || (depth && (depth.width != color.width || depth.height != color.height))))
    {
        return 1;
    }
    if (color && !g_color->cleared && !MsaaCurrent(g_color))
    {
        return 1;
    }
    if (!depth && !MsaaCurrent(g_color))
    {
        return 1;     // a colour-only pass continues an MSAA picture, never starts one
    }
    if (depth)
    {
        const bool stencil = depth.pixelFormat == MTLPixelFormatDepth32Float_Stencil8;
        const bool clearing = g_depth->clearDepthPending && (!stencil || g_depth->clearStencilPending);
        if (!MsaaFormat(depth.pixelFormat) || (!clearing && !MsaaCurrent(g_depth)))
        {
            return 1;
        }
    }
    return g_msaa;
}

// `t`'s multisampled texture at `samples`, made when missing (false when it cannot be).
bool MakeMsaa(TextureState * t, int samples)
{
    if (t->msaa && t->msaaSamples == samples)
    {
        return true;
    }
    DropMsaa(t);
    id<MTLTexture> real = Metal(t);
    MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:real.pixelFormat width:real.width height:real.height mipmapped:NO];
    d.textureType = MTLTextureType2DMultisample;
    d.sampleCount = static_cast<NSUInteger>(samples);
    d.usage = MTLTextureUsageRenderTarget;
    d.storageMode = MTLStorageModePrivate;
    id<MTLTexture> m = [g_device newTextureWithDescriptor:d];
    if (!m)
    {
        return false;
    }
    t->msaa = (__bridge_retained void *)m;
    t->msaaSamples = samples;
    t->msaaFresh = false;
    g_msaaHolders.push_back(t);
    static bool s_told;
    if (!s_told)
    {
        s_told = true;
        fprintf(stderr, "metal: MSAA %dx at %lux%lu\n", samples, static_cast<unsigned long>(real.width), static_cast<unsigned long>(real.height));
    }
    return true;
}

void QueueMsaaAhead(int samples);

// The msaa setting, read at the start of each frame; the multisampled textures go when it changes.
void MsaaSetting()
{
    static unsigned s_generation = ~0u;
    const unsigned generation = d3_mod_generation();
    if (generation == s_generation)
    {
        return;
    }
    s_generation = generation;
    int want = d3_mod_int("msaa", 1);
    want = want >= 8 ? 8 : want >= 4 ? 4 : want >= 2 ? 2 : 1;
    while (want > 1 && ![g_device supportsTextureSampleCount:static_cast<NSUInteger>(want)])
    {
        want /= 2;
    }
    if (want == g_msaa)
    {
        return;
    }
    fprintf(stderr, "metal: MSAA %s\n", want > 1 ? (want == 2 ? "2x" : want == 4 ? "4x" : "8x") : "off");
    g_msaa = want;
    if (want > 1)
    {
        QueueMsaaAhead(want);
    }
    while (!g_msaaHolders.empty())
    {
        DropMsaa(g_msaaHolders.back());
    }
}

// Starts a render pass on the current targets if none is open. Clears that were
// requested since the last pass are applied as the pass begins.
id<MTLRenderCommandEncoder> Pass()
{
    if (g_pass)
    {
        return g_pass;
    }
    if (!Metal(g_color) && !Metal(g_depth))
    {
        return nil;
    }
    g_passSamples = PassSamples();
    if (g_passSamples > 1 && ((Metal(g_color) && !MakeMsaa(g_color, g_passSamples)) || (Metal(g_depth) && !MakeMsaa(g_depth, g_passSamples))))
    {
        fprintf(stderr, "metal: no memory for MSAA; turned off\n");
        g_msaa = 1;
        g_passSamples = 1;
    }
    const bool multisampled = g_passSamples > 1;
    MTLRenderPassDescriptor * d = [MTLRenderPassDescriptor renderPassDescriptor];
    d.visibilityResultBuffer = Cur().visibility;
    if (id<MTLTexture> color = Metal(g_color))
    {
        d.colorAttachments[0].texture = color;
        d.colorAttachments[0].storeAction = MTLStoreActionStore;
        if (multisampled)
        {
            d.colorAttachments[0].texture = (__bridge id<MTLTexture>)g_color->msaa;
            d.colorAttachments[0].resolveTexture = color;
            d.colorAttachments[0].storeAction = MTLStoreActionStoreAndMultisampleResolve;
        }
        if (g_color->msaa)
        {
            g_color->msaaFresh = multisampled;
        }
        d.colorAttachments[0].loadAction = g_color->cleared ? MTLLoadActionClear : MTLLoadActionLoad;
        const float * c = g_color->clearColor;
        d.colorAttachments[0].clearColor = MTLClearColorMake(c[0], c[1], c[2], c[3]);
        g_color->cleared = false;
    }
    if (id<MTLTexture> depth = Metal(g_depth))
    {
        id<MTLTexture> drawn = multisampled ? (__bridge id<MTLTexture>)g_depth->msaa : depth;
        d.depthAttachment.texture = drawn;
        d.depthAttachment.storeAction = MTLStoreActionStore;
        if (multisampled)
        {
            d.depthAttachment.resolveTexture = depth;
            d.depthAttachment.depthResolveFilter = MTLMultisampleDepthResolveFilterSample0;
            d.depthAttachment.storeAction = MTLStoreActionStoreAndMultisampleResolve;
        }
        if (g_depth->msaa)
        {
            g_depth->msaaFresh = multisampled;
        }
        d.depthAttachment.loadAction = g_depth->clearDepthPending ? MTLLoadActionClear : MTLLoadActionLoad;
        d.depthAttachment.clearDepth = g_depth->clearDepth;
        if (depth.pixelFormat == MTLPixelFormatDepth32Float_Stencil8)
        {
            d.stencilAttachment.texture = drawn;
            d.stencilAttachment.storeAction = MTLStoreActionStore;
            if (multisampled)
            {
                d.stencilAttachment.resolveTexture = depth;
                d.stencilAttachment.storeAction = MTLStoreActionStoreAndMultisampleResolve;
            }
            d.stencilAttachment.loadAction = g_depth->clearStencilPending ? MTLLoadActionClear : MTLLoadActionLoad;
            d.stencilAttachment.clearStencil = static_cast<uint32_t>(g_depth->clearStencil);
        }
        g_depth->clearDepthPending = g_depth->clearStencilPending = false;
    }
    g_pass = [Commands() renderCommandEncoderWithDescriptor:d];
    return g_pass;
}

// A clear with no draw after it still has to happen: open a pass and close it.
void FlushClears()
{
    bool pending = (g_color && g_color->cleared) || (g_depth && (g_depth->clearDepthPending || g_depth->clearStencilPending));
    if (pending && !g_pass)
    {
        Pass();
    }
    EndPass();
}

// ---- counters ----
// Sample counts (counter type 1, SAMPLES_PASSED) come from the visibility results; other
// counters, such as timestamps, are answered as the do-nothing driver answers them.

extern "C" void d3_nvn_write_counter(uint64_t address, uint64_t counter);     // src/gfx/null/nvn_null.cpp

// Reads the sample counts a slot's frame reported, once the GPU has finished it.
void ResolveCounters(FrameSlot & f)
{
    const uint64_t * results = f.visibility ? static_cast<const uint64_t *>(f.visibility.contents) : nullptr;
    for (const CounterReport & r : f.reports)
    {
        if (!r.address)
        {
            continue;       // reported again in a later frame, whose count is the one wanted
        }
        uint64_t samples = 0;
        for (uint32_t i = r.first; results && i < r.first + r.count && i < f.queriesUsed; i++)
        {
            const uint64_t perPixel = f.querySamples[i] > 1 ? f.querySamples[i] : 1;
            samples += (results[i] + perPixel - 1) / perPixel;
        }
        // A count that could not be made whole says "visible": a wall silhouette drawn
        // over an actor in the open is worse than one missing behind a wall.
        g_counterWrites.push_back({r.address, r.incomplete ? 1u << 24 : samples});
    }
    f.reports.clear();
    f.queriesUsed = 0;
}

// A new slot (or the same one, emptied) is being recorded into: a count left open loses
// what it had.
void CountsRestart()
{
    g_countFirst = 0;
    g_countIncomplete = g_counting;
}

// The counts go to the game at its next draw or count, not as soon as they are read.
// The game drops the queries that are finished at the end of its frame, after the frame
// has been presented (and waited for, here): on the Switch the GPU is still working then,
// and the game reads the counts in the next frame.
void FlushCounterWrites()
{
    for (const auto & w : g_counterWrites)
    {
        d3_nvn_write_counter(w.first, w.second);
    }
    g_counterWrites.clear();
}

void ResetCounter(void * cb, int type)
{
    (void)cb;
    d3_nvn_called("nvnCommandBufferResetCounter");
    FlushCounterWrites();
    if (type == 1)
    {
        g_counting = true;
        g_countFirst = Cur().queriesUsed;
        g_countIncomplete = false;
    }
}

void ReportCounter(void * cb, int type, uint64_t address)
{
    (void)cb;
    d3_nvn_called("nvnCommandBufferReportCounter");
    if (type != 1 || !Cur().visibility)
    {
        d3_nvn_write_counter(address, 0);
        return;
    }
    if (address)
    {
        // Not finished until the count is written (the game looks for either field to be set).
        memset(reinterpret_cast<void *>(address), 0, 16);
        for (auto & w : g_counterWrites)
        {
            if (w.first == address)
            {
                w.first = 0;        // that query has been used again; its old count is not wanted
            }
        }
        // The same in frames still on the GPU: their counts arrive after this one's would.
        for (FrameSlot & f : g_slots)
        {
            if (&f != &Cur())
            {
                for (CounterReport & r : f.reports)
                {
                    r.address = r.address == address ? 0 : r.address;
                }
            }
        }
        Cur().reports.push_back({address, g_countFirst, Cur().queriesUsed - g_countFirst, g_countIncomplete || !g_counting});
    }
}

// ---- frames in flight (see FrameSlot) ----

double g_gpuFrameSeconds;   // the GPU's time for the last finished frame (d3_gpu_frame_us)
double g_gameSeconds;       // the CPU's time for the last frame, outside presenting

double NowSecs()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Waits for the GPU to finish the frame that last used slot `i`, then frees what it used: the
// slot can be recorded into again. The counts it read go to the game (FlushCounterWrites).
void Recycle(int i)
{
    FrameSlot & f = g_slots[i];
    double gpu = 0;
    bool waited = false;
    std::vector<id<MTLCommandBuffer>> committed;
    {
        std::lock_guard<std::mutex> lock(g_slotsLock);
        committed = f.committed;
    }
    for (id<MTLCommandBuffer> cb : committed)
    {
        if (cb.status == MTLCommandBufferStatusNotEnqueued)
        {
            continue;       // the slot being recorded: its open command buffer (QueueFinish commits it first)
        }
        [cb waitUntilCompleted];
        waited = true;
        if (cb.GPUEndTime > cb.GPUStartTime)
        {
            gpu += cb.GPUEndTime - cb.GPUStartTime;
        }
    }
    std::vector<id> released;       // let go of outside the lock
    {
        std::lock_guard<std::mutex> lock(g_slotsLock);
        f.committed.erase(std::remove_if(f.committed.begin(), f.committed.end(),
                                         [](id<MTLCommandBuffer> cb) { return cb.status != MTLCommandBufferStatusNotEnqueued; }),
                          f.committed.end());
        if (f.committed.empty())
        {
            released.swap(f.keep);
        }
    }
    if (waited && gpu > 0)
    {
        g_gpuFrameSeconds = gpu;
    }
    ResolveCounters(f);
}

// Whether the next frame should be recorded while the GPU still draws this one (the Vulkan
// driver's rule, nvn_vulkan.cpp): when the GPU sets the pace (its work takes most of the time
// between frames), or when the game's CPU work and the GPU's one after the other miss the
// frame's budget though either alone would nearly fit. Otherwise a frame recorded ahead waits
// for the display anyway, and frames go short-long, which the game's movement shows as judder.
bool GpuSetsThePace()
{
    static bool bound = false, missed = false;
    static double ratio = 0, last = 0, game = 0, gpu = 0;
    const double now = NowSecs();
    const double interval = last > 0 ? now - last : 0;
    last = now;
    if (interval > 0 && interval < 0.25 && g_gpuFrameSeconds > 0)
    {
        ratio += (std::min(g_gpuFrameSeconds / interval, 1.0) - ratio) * 0.1;
        game += (std::min(g_gameSeconds, 0.25) - game) * 0.1;
        gpu += (std::min(g_gpuFrameSeconds, 0.25) - gpu) * 0.1;
    }
    // The frame's budget: the frame cap, or with none the display's refresh rate.
    int fps = d3_present_cap();
    if (fps <= 0 || fps >= 360)
    {
        fps = d3_window_refresh();
    }
    const bool wasMissed = missed;
    if (fps > 0)
    {
        const double budget = 1.0 / fps, serial = game + gpu;
        const bool helps = gpu > 0.2 * budget && game > 0.1 * budget;     // the GPU's part is a real share of the frame
        missed = helps && (missed ? serial > 0.85 * budget : serial > 0.97 * budget);
    }
    else
    {
        missed = false;
    }
    const bool was = bound;
    bound = bound ? ratio > 0.5 : ratio > 0.7;    // some hysteresis, so it doesn't flip every frame
    if (bound != was || missed != wasMissed)
    {
        const bool on = bound || missed, wasOn = was || wasMissed;
        if (on != wasOn)
        {
            fprintf(stderr, "metal: %s (game %.1f ms, GPU %.1f ms a frame)\n",
                    !on ? "the GPU keeps up: each frame is waited for as it is shown"
                    : bound ? "the GPU sets the pace: the next frame is drawn while it works"
                            : "game and GPU one after the other miss the frame: the next frame is drawn while the GPU works",
                    game * 1000, gpu * 1000);
        }
    }
    return bound || missed;
}

void ResetScratch();

// After a frame is committed and shown: the next slot, once the GPU has finished the frame
// that used it before. The frame just shown is waited for too unless it may overlap the next
// one (every draw in it read copies) and that helps, or `wait` asks for it (the picture is
// read back for a screenshot).
void NextSlot(bool wait)
{
    const int shown = g_slot;
    g_slots[shown].copied = g_copyAll && !g_frameInPlace;
    const bool overlap = g_framesInFlight > 1 && (g_framesInFlightAsked || GpuSetsThePace());
    g_slot = (g_slot + 1) % g_framesInFlight;
    if (g_slot != shown)
    {
        Recycle(g_slot);
    }
    if (g_slot == shown || wait || !overlap || !g_slots[shown].copied)
    {
        Recycle(shown);
    }
    Cur().frame = g_frame;
    g_copyAll = overlap;
    g_frameInPlace = false;
    ResetScratch();
    CountsRestart();
}

// Waits for every frame on the GPU, oldest first, so that a count reported in two frames ends
// with the later one. The same slot is recorded into next.
void FinishAll()
{
    for (int k = 1; k <= g_framesInFlight; k++)
    {
        Recycle((g_slot + k) % g_framesInFlight);
    }
    CountsRestart();
}

// The game is about to write a texture's texels again (TextureFlushTexels writes them at once):
// a frame still on the GPU that drew with it must finish first.
void WaitForTexture(const TextureState * t)
{
    if (!t->usedFrame)
    {
        return;
    }
    // Only waits: this can be the game's main thread, while the render thread records and
    // recycles the slots. Command buffers on one queue finish in order, so waiting for those of
    // every frame from the one that drew with it is enough.
    const unsigned used = t->usedFrame - 1;
    std::vector<id<MTLCommandBuffer>> wait;
    {
        std::lock_guard<std::mutex> lock(g_slotsLock);
        for (int i = 0; i < g_framesInFlight; i++)
        {
            if (static_cast<int>(g_slots[i].frame - used) >= 0)
            {
                for (id<MTLCommandBuffer> cb : g_slots[i].committed)
                {
                    if (cb.status != MTLCommandBufferStatusNotEnqueued)
                    {
                        wait.push_back(cb);
                    }
                }
            }
        }
    }
    for (id<MTLCommandBuffer> cb : wait)
    {
        [cb waitUntilCompleted];
    }
}

// ---- memory pools ----
// The game owns the memory of every pool and writes vertices, indices and constants
// into it directly. Each pool is wrapped in a Metal buffer over the same pages, so
// the GPU reads what the game wrote without a copy.

PoolState * g_pools[512];
int g_poolCount;

int PoolInitialize(PoolState * pool, const PoolState * builder)
{
    @autoreleasepool
    {
        memset(pool, 0, sizeof(*pool));
        pool->memory = builder->memory;
        pool->size = builder->size;
        if (!pool->memory || !pool->size)
        {
            return 1;
        }
        uintptr_t page = vm_page_size;
        uintptr_t start = reinterpret_cast<uintptr_t>(pool->memory) & ~(page - 1);
        uintptr_t end = (reinterpret_cast<uintptr_t>(pool->memory) + pool->size + page - 1) & ~(page - 1);
        id<MTLBuffer> buffer = [g_device newBufferWithBytesNoCopy:reinterpret_cast<void *>(start)
                                                           length:end - start
                                                          options:MTLResourceStorageModeShared
                                                      deallocator:nil];
        if (!buffer)
        {
            fprintf(stderr, "metal: could not wrap a %zu-byte memory pool; draws that use it will be skipped\n", pool->size);
            return 1;
        }
        pool->buffer = (__bridge_retained void *)buffer;
        pool->base = start;
        pool->length = end - start;
        if (g_poolCount < 512)
        {
            g_pools[g_poolCount++] = pool;
        }
        return 1;
    }
}

void PoolFinalize(PoolState * pool)
{
    for (int i = 0; i < g_poolCount; i++)
    {
        if (g_pools[i] == pool)
        {
            g_pools[i] = g_pools[--g_poolCount];
            break;
        }
    }
    if (pool->buffer)
    {
        CFRelease(pool->buffer);
        pool->buffer = nullptr;
    }
}

// The Metal buffer and offset for an address inside some pool.
id<MTLBuffer> BufferAt(uint64_t address, size_t size, NSUInteger * offset)
{
    for (int i = 0; i < g_poolCount; i++)
    {
        PoolState * p = g_pools[i];
        if (address >= p->base && address + size <= p->base + p->length)
        {
            *offset = address - p->base;
            return (__bridge id<MTLBuffer>)p->buffer;
        }
    }
    return nil;
}

// Constant blocks change between draws within a frame, and the GPU reads them only
// after the frame is submitted, so each draw gets its own copy. The copies live in
// large buffers that are reused a few frames later. A frame that needs more than one
// buffer gets another: a draw whose copy did not fit used to go without its constants,
// which turned whole screens a single colour.
const int kScratchFrames = kMaxFramesInFlight;     // one set for each slot
const int kScratchChunks = 32;
const NSUInteger kScratchSize = 32 << 20;
id<MTLBuffer> g_scratch[kScratchFrames][kScratchChunks];
int g_scratchChunk;
NSUInteger g_scratchUsed;

id<MTLBuffer> Snapshot(const void * data, size_t size, NSUInteger * offset)
{
    int slot = g_slot;
    NSUInteger at = (g_scratchUsed + 255) & ~static_cast<NSUInteger>(255);
    if (size > kScratchSize)
    {
        return nil;
    }
    if (at + size > kScratchSize)
    {
        if (g_scratchChunk + 1 >= kScratchChunks)
        {
            return nil;
        }
        g_scratchChunk++;
        at = 0;
    }
    if (!g_scratch[slot][g_scratchChunk])
    {
        g_scratch[slot][g_scratchChunk] = [g_device newBufferWithLength:kScratchSize options:MTLResourceStorageModeShared];
    }
    memcpy(static_cast<char *>(g_scratch[slot][g_scratchChunk].contents) + at, data, size);
    g_scratchUsed = at + size;
    *offset = at;
    return g_scratch[slot][g_scratchChunk];
}

// A slot's copies start again once the GPU has finished its last frame (NextSlot).
void ResetScratch()
{
    g_scratchUsed = 0;
    g_scratchChunk = 0;
}

// ---- device ----

int DeviceInitialize(void * device, const void * builder)
{
    (void)device;
    (void)builder;
    return 1;
}

// ---- textures ----

void TextureBuilderSetDefaults(TextureDesc * b)
{
    memset(b, 0, sizeof(*b));
    b->width = b->height = b->depth = 1;
    b->target = 1;      // 2D
    b->levels = 1;
    b->swizzle[0] = 2; b->swizzle[1] = 3; b->swizzle[2] = 4; b->swizzle[3] = 5;
}

// Fonts and masks are single-channel textures that the game reads as alpha.
void TextureBuilderSetSwizzle(TextureDesc * b, int r, int g, int bl, int a)
{
    b->swizzle[0] = r; b->swizzle[1] = g; b->swizzle[2] = bl; b->swizzle[3] = a;
}

MTLTextureSwizzle Swizzle(int s)
{
    switch (s)
    {
    case 0: return MTLTextureSwizzleZero;
    case 1: return MTLTextureSwizzleOne;
    case 3: return MTLTextureSwizzleGreen;
    case 4: return MTLTextureSwizzleBlue;
    case 5: return MTLTextureSwizzleAlpha;
    default: return MTLTextureSwizzleRed;
    }
}

void TextureBuilderSetSize3D(TextureDesc * b, int w, int h, int d) { b->width = w; b->height = h; b->depth = d; }
void TextureBuilderSetFormat(TextureDesc * b, int format) { b->format = format; }
void TextureBuilderSetTarget(TextureDesc * b, int target) { b->target = target; }
void TextureBuilderSetFlags(TextureDesc * b, int flags) { b->flags = flags; }
void TextureBuilderSetLevels(TextureDesc * b, int levels) { b->levels = levels < 1 ? 1 : levels; }
void TextureBuilderSetStorage(TextureDesc * b, PoolState * pool, ptrdiff_t offset) { b->pool = pool; b->offset = offset; }

void TextureBuilderSetStride(TextureDesc * b, ptrdiff_t stride) { b->stride = stride; }

size_t AlignUp(size_t v, size_t a) { return (v + a - 1) / a * a; }

// A texture made with the LINEAR flag keeps its texels as plain rows, not in the
// tiled layout. The game writes into these directly (it asks for the row size) and
// rewrites them while running.
const int kTextureFlagLinear = 0x10;

size_t RowStride(const TextureDesc & d)
{
    return d.stride > 0 ? static_cast<size_t>(d.stride) : static_cast<size_t>(d.width) * Format(d.format).bytes;
}

// Size of one mip level in the Switch GPU's block-linear layout: rows of 64-byte
// by 8-row tiles, stacked into blocks of up to 16 tiles that shrink for small levels.
size_t LevelSize(const FormatInfo & f, int w, int h, int layers, int baseHeight)
{
    size_t wb = f.block ? (static_cast<size_t>(w) + 3) / 4 * f.bytes : static_cast<size_t>(w) * f.bytes;
    size_t rows = f.block ? (static_cast<size_t>(h) + 3) / 4 : static_cast<size_t>(h);
    size_t baseRows = f.block ? (static_cast<size_t>(baseHeight) + 3) / 4 : static_cast<size_t>(baseHeight);
    size_t blockHeight = BlockLinearBlockHeight(rows, baseRows);
    return AlignUp(wb, 64) * AlignUp(rows, 8 * blockHeight) * layers;
}

size_t TextureBuilderGetStorageSize(const TextureDesc * b)
{
    FormatInfo f = Format(b->format);
    if (b->flags & kTextureFlagLinear)
    {
        return AlignUp(RowStride(*b) * b->height, 0x1000);
    }
    int layers = b->target == 8 ? 6 : b->target == 2 ? 1 : b->depth > 1 && b->target == 4 ? b->depth : 1;
    size_t total = 0;
    for (int level = 0; level < b->levels; level++)
    {
        int w = b->width >> level ? b->width >> level : 1;
        int h = b->height >> level ? b->height >> level : 1;
        int d = b->target == 2 ? (b->depth >> level ? b->depth >> level : 1) : 1;
        // A 3D level is stored in whole blocks of up to 16 slices.
        total += LevelSize(f, w, h, layers * (b->target == 2 ? static_cast<int>(AlignUp(d, 16)) : 1), b->height);
    }
    return AlignUp(total, 0x1000);
}

size_t TextureBuilderGetStorageAlignment(const TextureDesc *)
{
    return 0x1000;
}

int TextureInitialize(TextureState * t, const TextureDesc * b)
{
    @autoreleasepool
    {
        memset(t, 0, sizeof(*t));
        t->desc = *b;
        FormatInfo f = Format(b->format);
        if (f.metal == MTLPixelFormatInvalid)
        {
            fprintf(stderr, "metal: texture format %d is not mapped yet; the texture is left empty\n", b->format);
            return 1;
        }
        MTLPixelFormat pixelFormat = f.metal;
#ifdef D3_BC_DECODE
        if (f.block && g_decodeBC)
        {
            pixelFormat = DecodedFormat(f.metal);
        }
#endif
        MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pixelFormat
                                                                                      width:b->width
                                                                                     height:b->height
                                                                                  mipmapped:b->levels > 1];
        d.mipmapLevelCount = b->levels;
        if (b->target == 8)
        {
            d.textureType = MTLTextureTypeCube;
        }
        else if (b->target == 2)
        {
            d.textureType = MTLTextureType3D;
            d.depth = b->depth;
        }
        d.usage = MTLTextureUsageShaderRead | (f.block ? 0 : MTLTextureUsageRenderTarget);
        if (b->swizzle[0] != 2 || b->swizzle[1] != 3 || b->swizzle[2] != 4 || b->swizzle[3] != 5)
        {
            d.swizzle = MTLTextureSwizzleChannelsMake(Swizzle(b->swizzle[0]), Swizzle(b->swizzle[1]), Swizzle(b->swizzle[2]),
                                                      Swizzle(b->swizzle[3]));
            d.usage = MTLTextureUsageShaderRead;     // a remapped texture cannot also be drawn into
        }
        d.storageMode = f.depth ? MTLStorageModePrivate : MTLStorageModeShared;
        id<MTLTexture> texture = [g_device newTextureWithDescriptor:d];
        if (!texture)
        {
            fprintf(stderr, "metal: could not create a %dx%d texture of format %d\n", b->width, b->height, b->format);
            return 1;
        }
        t->metal = (__bridge_retained void *)texture;
        return 1;
    }
}

void TextureFinalize(TextureState * t)
{
    if (t->metal)
    {
        if (g_color == t || g_depth == t)
        {
            EndPass();
            g_color = g_color == t ? nullptr : g_color;
            g_depth = g_depth == t ? nullptr : g_depth;
            g_lastDepth = g_lastDepth == t ? nullptr : g_lastDepth;
        }
        DropMsaa(t);
        CFRelease(t->metal);
        t->metal = nullptr;
    }
}

ptrdiff_t TextureGetStride(const TextureState * t) { return static_cast<ptrdiff_t>(RowStride(t->desc)); }
int TextureGetWidth(const TextureState * t) { return t->desc.width; }
int TextureGetHeight(const TextureState * t) { return t->desc.height; }
int TextureGetFormat(const TextureState * t) { return t->desc.format; }

// ---- window ----

void WindowBuilderSetDefaults(WindowDesc * b) { memset(b, 0, sizeof(*b)); b->interval = 1; }
void WindowBuilderSetPresentInterval(WindowDesc * b, int interval) { b->interval = interval; }

void WindowBuilderSetTextures(WindowDesc * b, int count, TextureState * const * textures)
{
    b->count = count > 4 ? 4 : count;
    for (int i = 0; i < b->count; i++)
    {
        b->textures[i] = textures[i];
    }
}

int WindowInitialize(WindowDesc * window, const WindowDesc * builder)
{
    *window = *builder;
    return 1;
}

// ---- render targets and clears ----

void SetRenderTargets(void * cb, int numColors, TextureState * const * colors, const void * colorViews, TextureState * depth,
                      const void * depthView)
{
    (void)cb;
    (void)colorViews;
    (void)depthView;
    d3_nvn_called("nvnCommandBufferSetRenderTargets");
    TextureState * color = numColors > 0 && colors ? colors[0] : nullptr;
    if (color == g_color && depth == g_depth)
    {
        return;
    }
    @autoreleasepool
    {
        FlushClears();
        g_color = color;
        g_depth = depth;
        if (depth)
        {
            g_lastDepth = depth;
        }
        if (getenv("D3_DRAW_LOG") && g_frame == static_cast<unsigned>(atoi(getenv("D3_DRAW_LOG"))))
        {
            fprintf(stderr, "targets: colour %p (%dx%d format %d) depth %p, after draw %u\n", static_cast<void *>(color), color ? color->desc.width : 0,
                    color ? color->desc.height : 0, color ? color->desc.format : 0, static_cast<void *>(depth), g_drawIndex);
        }
    }
}

void ClearColor(void * cb, int index, const float * color, int mask)
{
    (void)cb;
    (void)mask;
    d3_nvn_called("nvnCommandBufferClearColor");
    if (index != 0 || !g_color)
    {
        return;
    }
    @autoreleasepool
    {
        EndPass();
        if (getenv("D3_DRAW_LOG") && g_frame == static_cast<unsigned>(atoi(getenv("D3_DRAW_LOG"))))
        {
            fprintf(stderr, "clear: colour %p to %.2f %.2f %.2f %.2f mask %d, after draw %u\n", static_cast<void *>(g_color), color[0], color[1], color[2],
                    color[3], mask, g_drawIndex);
        }
        memcpy(g_color->clearColor, color, sizeof(g_color->clearColor));
        g_color->cleared = true;
    }
}

void ClearDepthStencil(void * cb, float depth, uint8_t depthMask, int stencil, int stencilMask)  // NVNboolean depthMask
{
    g_depthCopyOf = nil;        // see CopyOfDepth
    (void)cb;
    d3_nvn_called("nvnCommandBufferClearDepthStencil");
    if (!g_depth)
    {
        return;
    }
    @autoreleasepool
    {
        EndPass();
        if (depthMask)
        {
            g_depth->clearDepth = depth;
            g_depth->clearDepthPending = true;
        }
        if (stencilMask)
        {
            g_depth->clearStencil = stencil;
            g_depth->clearStencilPending = true;
        }
    }
}

// ---- texture contents ----
// The game stores texel data in the pool the texture was created on, in the Switch
// GPU's "block linear" layout: 64-byte by 8-row tiles with a fixed order inside each
// tile, stacked into blocks. FlushTexels says the data is ready; it is rearranged
// into plain rows and handed to Metal.

size_t TileOffset(size_t x, size_t y)
{
    return ((x % 64) / 32) * 256 + ((y % 8) / 2) * 64 + ((x % 32) / 16) * 32 + (y % 2) * 16 + (x % 16);
}

void Deswizzle(const uint8_t * src, uint8_t * dst, size_t rowBytes, size_t rows, size_t baseRows)
{
    size_t blockHeight = BlockLinearBlockHeight(rows, baseRows);
    size_t tilesAcross = AlignUp(rowBytes, 64) / 64;
    size_t blockBytes = 512 * blockHeight;
    for (size_t y = 0; y < rows; y++)
    {
        size_t tileRow = y / 8;
        size_t rowBase = (tileRow / blockHeight) * tilesAcross * blockBytes + (tileRow % blockHeight) * 512;
        for (size_t x = 0; x < rowBytes; x += 16)
        {
            size_t n = rowBytes - x < 16 ? rowBytes - x : 16;
            memcpy(dst + y * rowBytes + x, src + rowBase + (x / 64) * blockBytes + TileOffset(x, y), n);
        }
    }
}

// A 3D texture is grouped by slice instead of by row: each block is one tile high and
// up to 16 slices deep. Established from the game's 64x64x64 colour lookup table,
// whose contents are (nearly) their own coordinates.
void Deswizzle3D(const uint8_t * src, uint8_t * dst, size_t rowBytes, size_t rows, size_t slices)
{
    size_t blockHeight = 1, blockDepth = 16;
    while (blockDepth > 1 && slices <= blockDepth / 2)
    {
        blockDepth /= 2;
    }
    size_t tilesAcross = AlignUp(rowBytes, 64) / 64;
    size_t blocksDown = AlignUp(rows, 8 * blockHeight) / (8 * blockHeight);
    size_t sliceBytes = 512 * blockHeight;                  // one slice of one block
    size_t blockBytes = sliceBytes * blockDepth;
    for (size_t z = 0; z < slices; z++)
    {
        size_t zBase = (z / blockDepth) * tilesAcross * blocksDown * blockBytes + (z % blockDepth) * sliceBytes;
        for (size_t y = 0; y < rows; y++)
        {
            size_t tileRow = y / 8;
            size_t rowBase = zBase + (tileRow / blockHeight) * tilesAcross * blockBytes + (tileRow % blockHeight) * 512;
            for (size_t x = 0; x < rowBytes; x += 16)
            {
                size_t n = rowBytes - x < 16 ? rowBytes - x : 16;
                memcpy(dst + (z * rows + y) * rowBytes + x, src + rowBase + (x / 64) * blockBytes + TileOffset(x, y), n);
            }
        }
    }
}

void TextureFlushTexels(TextureState * t, const void * view, const void * region)
{
    (void)view;
    (void)region;
    d3_nvn_called("nvnTextureFlushTexels");
    id<MTLTexture> texture = Metal(t);
    if (!texture || !t->desc.pool || !t->desc.pool->memory)
    {
        return;
    }
    WaitForTexture(t);
    t->msaaFresh = false;
    if (t->desc.target == 2)
    {
        @autoreleasepool
        {
            // Only the first mip level; the game's 3D textures are small lookup tables.
            FormatInfo f = Format(t->desc.format);
            size_t rowBytes = static_cast<size_t>(t->desc.width) * f.bytes;
            NSMutableData * plain = [NSMutableData dataWithLength:rowBytes * t->desc.height * t->desc.depth];
            Deswizzle3D(static_cast<const uint8_t *>(t->desc.pool->memory) + t->desc.offset, static_cast<uint8_t *>(plain.mutableBytes),
                        rowBytes, t->desc.height, t->desc.depth);
            [texture replaceRegion:MTLRegionMake3D(0, 0, 0, t->desc.width, t->desc.height, t->desc.depth)
                       mipmapLevel:0
                             slice:0
                         withBytes:plain.bytes
                       bytesPerRow:rowBytes
                     bytesPerImage:rowBytes * t->desc.height];
            static int shown;
            if (shown++ < 4 && getenv("D3_METAL_STATS"))
            {
                fprintf(stderr, "metal: 3D texture %dx%dx%d format %d uploaded\n", t->desc.width, t->desc.height, t->desc.depth, t->desc.format);
            }
        }
        return;
    }
    if (t->desc.flags & kTextureFlagLinear)
    {
        @autoreleasepool
        {
            [texture replaceRegion:MTLRegionMake2D(0, 0, t->desc.width, t->desc.height)
                       mipmapLevel:0
                             slice:0
                         withBytes:static_cast<const uint8_t *>(t->desc.pool->memory) + t->desc.offset
                       bytesPerRow:RowStride(t->desc)
                     bytesPerImage:0];
        }
        return;
    }
    @autoreleasepool
    {
        FormatInfo f = Format(t->desc.format);
        const uint8_t * src = static_cast<const uint8_t *>(t->desc.pool->memory) + t->desc.offset;
        if (getenv("D3_TEXTURE_LIST"))
        {
            fprintf(stderr, "texture: format %d %dx%d levels %d target %d flags %x\n", t->desc.format, t->desc.width, t->desc.height,
                    t->desc.levels, t->desc.target, t->desc.flags);
        }
        int faces = t->desc.target == 8 ? 6 : 1;
        NSMutableData * plain = [NSMutableData data];
        for (int face = 0; face < faces; face++)
        {
            for (int level = 0; level < t->desc.levels; level++)
            {
                int w = t->desc.width >> level ? t->desc.width >> level : 1;
                int h = t->desc.height >> level ? t->desc.height >> level : 1;
                size_t rowBytes = f.block ? (static_cast<size_t>(w) + 3) / 4 * f.bytes : static_cast<size_t>(w) * f.bytes;
                size_t rows = f.block ? (static_cast<size_t>(h) + 3) / 4 : static_cast<size_t>(h);
                plain.length = rowBytes * rows;
                Deswizzle(src, static_cast<uint8_t *>(plain.mutableBytes), rowBytes, rows,
                          f.block ? (static_cast<size_t>(t->desc.height) + 3) / 4 : static_cast<size_t>(t->desc.height));
#ifdef D3_BC_DECODE
                if (f.block && g_decodeBC)
                {
                    ReplaceDecoded(texture, f, level, face, w, h, static_cast<const uint8_t *>(plain.bytes), rowBytes, rows);
                    src += LevelSize(f, w, h, 1, t->desc.height);
                    continue;
                }
#endif
                [texture replaceRegion:MTLRegionMake2D(0, 0, w, h)
                           mipmapLevel:level
                                 slice:face
                             withBytes:plain.bytes
                           bytesPerRow:rowBytes
                         bytesPerImage:0];
                src += LevelSize(f, w, h, 1, t->desc.height);
            }
        }
    }
}

// ---- samplers, and the tables that give textures and samplers their numbers ----

// The Graphics mod (the graphics setting, D3_MOD_GRAPHICS in cmake/DecompSources.cmake):
// Anisotropic 16x and TextureDetail (below 0 picks sharper mip levels) as the game started,
// Sharpen as it is now.
#define D3_MOD_GFX_ANISOTROPY (d3_mod_start_has("graphics", "Anisotropic") ? 16 : 0)
#define D3_MOD_GFX_SHARPEN (d3_mod_has("graphics", "Sharpen") ? 0.6f : 0.0f)
#define D3_MOD_GFX_MIP_BIAS (d3_mod_start_has("graphics", "TextureDetail") ? -0.5f : 0.0f)

void SamplerBuilderSetDefaults(SamplerDesc * b)
{
    memset(b, 0, sizeof(*b));
    b->minFilter = 0;
    b->magFilter = 0;
    b->wrap[0] = b->wrap[1] = b->wrap[2] = 7;      // clamp to edge
}

void SamplerBuilderSetMinMagFilter(SamplerDesc * b, int minFilter, int magFilter) { b->minFilter = minFilter; b->magFilter = magFilter; }
void SamplerBuilderSetWrapMode(SamplerDesc * b, int s, int t, int r) { b->wrap[0] = s; b->wrap[1] = t; b->wrap[2] = r; }

MTLSamplerAddressMode Wrap(int mode)
{
    switch (mode)
    {
    case 1: return MTLSamplerAddressModeRepeat;
    case 6: return MTLSamplerAddressModeMirrorRepeat;
    case 2: case 3: return MTLSamplerAddressModeMirrorClampToEdge;
    case 5: case 4: return MTLSamplerAddressModeClampToBorderColor;
    default: return MTLSamplerAddressModeClampToEdge;
    }
}

int SamplerInitialize(SamplerDesc * sampler, const SamplerDesc * builder)
{
    @autoreleasepool
    {
        *sampler = *builder;
        MTLSamplerDescriptor * d = [MTLSamplerDescriptor new];
        d.minFilter = (builder->minFilter == 0 || builder->minFilter == 2 || builder->minFilter == 4) ? MTLSamplerMinMagFilterNearest
                                                                                                      : MTLSamplerMinMagFilterLinear;
        d.magFilter = builder->magFilter == 0 ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
        d.mipFilter = builder->minFilter < 2 ? MTLSamplerMipFilterNotMipmapped
                                             : builder->minFilter < 4 ? MTLSamplerMipFilterNearest : MTLSamplerMipFilterLinear;
        d.sAddressMode = Wrap(builder->wrap[0]);
        d.tAddressMode = Wrap(builder->wrap[1]);
        d.rAddressMode = Wrap(builder->wrap[2]);
        // The Graphics mod's anisotropic filtering: textures seen at a slant, such as the
        // floor, stay sharp into the distance. Only for filtered, mipmapped samplers.
        if (D3_MOD_GFX_ANISOTROPY > 1 && d.minFilter == MTLSamplerMinMagFilterLinear && d.mipFilter != MTLSamplerMipFilterNotMipmapped)
        {
            d.maxAnisotropy = D3_MOD_GFX_ANISOTROPY;
        }
        sampler->metal = (__bridge_retained void *)[g_device newSamplerStateWithDescriptor:d];
        return 1;
    }
}

const int kMaxIds = 16384;
TextureState * g_textureById[kMaxIds];
SamplerDesc * g_samplerById[kMaxIds];

void TexturePoolRegisterTexture(const void * pool, int id, TextureState * texture, const void * view)
{
    (void)pool;
    (void)view;
    if (id >= 0 && id < kMaxIds)
    {
        g_textureById[id] = texture;
    }
}

void SamplerPoolRegisterSampler(const void * pool, int id, SamplerDesc * sampler)
{
    (void)pool;
    if (id >= 0 && id < kMaxIds)
    {
        g_samplerById[id] = sampler;
    }
}

uint64_t DeviceGetTextureHandle(const void * device, int textureId, int samplerId)
{
    (void)device;
    return static_cast<uint64_t>(static_cast<uint32_t>(textureId)) << 32 | static_cast<uint32_t>(samplerId);
}

void BindTexture(void * cb, int stage, int index, uint64_t handle)
{
    (void)cb;
    uint32_t textureId = static_cast<uint32_t>(handle >> 32), samplerId = static_cast<uint32_t>(handle);
    if (stage < 0 || stage > 1 || index < 0 || index >= 16)
    {
        return;
    }
    g_draw.textures[stage][index].texture = textureId < kMaxIds ? g_textureById[textureId] : nullptr;
    g_draw.textures[stage][index].sampler = samplerId < kMaxIds ? g_samplerById[samplerId] : nullptr;
}

// ---- small state objects ----

void AttribSetDefaults(AttribState * a) { memset(a, 0, sizeof(*a)); }
void AttribSetFormat(AttribState * a, int format, ptrdiff_t offset) { a->format = format; a->offset = static_cast<uint32_t>(offset); a->set = 1; }
void AttribSetStreamIndex(AttribState * a, int stream) { a->stream = stream; }
void StreamSetDefaults(StreamState * s) { s->stride = 0; s->divisor = 0; }
void StreamSetStride(StreamState * s, ptrdiff_t stride) { s->stride = static_cast<int32_t>(stride); }

void BlendSetDefaults(BlendDesc * b) { *b = BlendDesc{2, 1, 2, 1, 1, 1, 0, 0}; }      // one, zero, add
void BlendSetBlendFunc(BlendDesc * b, int srcColor, int dstColor, int srcAlpha, int dstAlpha)
{
    b->srcColor = srcColor; b->dstColor = dstColor; b->srcAlpha = srcAlpha; b->dstAlpha = dstAlpha;
}
void BlendSetBlendEquation(BlendDesc * b, int color, int alpha) { b->opColor = color; b->opAlpha = alpha; }
void ColorSetDefaults(ColorDesc * c) { c->blendEnable = 0; }
// The NVN functions below take NVNboolean arguments, which are one byte (uint8_t). They are
// declared that way here: an int would read the bytes above it too, which the caller
// leaves undefined (on Windows x64 the fifth and later arguments are on the stack, where
// they held whatever was there before, so the channel mask's "no alpha" read as alpha on).
void ColorSetBlendEnable(ColorDesc * c, int index, uint8_t enable)
{
    c->blendEnable = enable ? c->blendEnable | 1u << index : c->blendEnable & ~(1u << index);
}
void MaskSetDefaults(MaskDesc * m) { m->mask = 0xffffffffu; }
void MaskSetChannelMask(MaskDesc * m, int index, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    uint32_t bits = (r ? 1u : 0) | (g ? 2u : 0) | (b ? 4u : 0) | (a ? 8u : 0);
    m->mask = (m->mask & ~(15u << (index * 4))) | bits << (index * 4);
}
void PolygonSetDefaults(PolygonDesc * p) { p->cull = 0; p->frontFace = 1; p->mode = 2; }
void PolygonSetCullFace(PolygonDesc * p, int face) { p->cull = face; }
void PolygonSetFrontFace(PolygonDesc * p, int frontFace) { p->frontFace = frontFace; }
void PolygonSetPolygonMode(PolygonDesc * p, int mode) { p->mode = mode; }

void DepthSetDefaults(DepthDesc * d)
{
    memset(d, 0, sizeof(*d));
    d->depthWrite = 1;
    d->depthFunc = 2;       // less
    d->frontFunc = d->backFunc = 8;                 // always
    d->frontFail = d->frontDepthFail = d->frontPass = 1;    // keep
    d->backFail = d->backDepthFail = d->backPass = 1;
}
void DepthSetDepthTestEnable(DepthDesc * d, uint8_t on) { d->depthTest = on != 0; }
void DepthSetDepthWriteEnable(DepthDesc * d, uint8_t on) { d->depthWrite = on != 0; }
void DepthSetDepthFunc(DepthDesc * d, int func) { d->depthFunc = func; }
void DepthSetStencilTestEnable(DepthDesc * d, uint8_t on) { d->stencilTest = on != 0; }
void DepthSetStencilFunc(DepthDesc * d, int face, int func)
{
    if (face & 1) d->frontFunc = func;
    if (face & 2) d->backFunc = func;
}
void DepthSetStencilOp(DepthDesc * d, int face, int fail, int depthFail, int pass)
{
    if (face & 1) { d->frontFail = fail; d->frontDepthFail = depthFail; d->frontPass = pass; }
    if (face & 2) { d->backFail = fail; d->backDepthFail = depthFail; d->backPass = pass; }
}

// ---- binding state for the next draw ----

void BindVertexAttribState(void * cb, int count, const AttribState * states)
{
    (void)cb;
    g_draw.attribCount = count > 16 ? 16 : count;
    memcpy(g_draw.attribs, states, sizeof(AttribState) * g_draw.attribCount);
}

void BindVertexStreamState(void * cb, int count, const StreamState * states)
{
    (void)cb;
    memcpy(g_draw.streams, states, sizeof(StreamState) * (count > 16 ? 16 : count));
}

void BindVertexBuffers(void * cb, int first, int count, const UniformBinding * ranges)
{
    (void)cb;
    for (int i = 0; i < count && first + i < 16; i++)
    {
        g_draw.vertexBuffers[first + i] = ranges[i];
    }
}

void BindUniformBuffer(void * cb, int stage, int index, uint64_t address, size_t size)
{
    (void)cb;
    if (stage >= 0 && stage <= 1 && index >= 0 && index < 14)
    {
        g_draw.uniforms[stage][index] = UniformBinding{address, size};
    }
}

// An update recorded between draws applies to the draws after it. Commands take
// effect as they are recorded here, so the bytes are written straight away.
void UpdateUniformBuffer(void * cb, uint64_t buffer, size_t bufferSize, ptrdiff_t offset, size_t size, const void * data)
{
    (void)cb;
    (void)bufferSize;
    if (buffer && data)
    {
        memcpy(reinterpret_cast<void *>(buffer + offset), data, size);
    }
}

void BindBlendState(void * cb, const BlendDesc * b) { (void)cb; g_draw.blend = *b; }
void BindColorState(void * cb, const ColorDesc * c) { (void)cb; g_draw.color = *c; }
void BindChannelMaskState(void * cb, const MaskDesc * m) { (void)cb; g_draw.mask = *m; }
void BindPolygonState(void * cb, const PolygonDesc * p) { (void)cb; g_draw.polygon = *p; }
void BindDepthStencilState(void * cb, const DepthDesc * d) { (void)cb; g_draw.depth = *d; }
void SetBlendColor(void * cb, const float * c) { (void)cb; memcpy(g_draw.blendColor, c, sizeof(g_draw.blendColor)); }
void SetStencilRef(void * cb, int face, int ref) { (void)cb; (void)face; g_draw.stencilRef = ref; }
void SetDepthRange(void * cb, float n, float f) { (void)cb; g_draw.depthRange[0] = n; g_draw.depthRange[1] = f; }

void SetViewport(void * cb, int x, int y, int w, int h)
{
    (void)cb;
    g_draw.viewport[0] = x; g_draw.viewport[1] = y; g_draw.viewport[2] = w; g_draw.viewport[3] = h;
    g_draw.viewportSet = true;
}

// ---- shaders ----

struct ShaderData { uint64_t data; const void * control; };

NSString * CacheFolder()
{
    static NSString * folder;
    if (!folder)
    {
        const char * env = getenv("D3_SHADER_CACHE");
        folder = @(env ? env : D3_DEFAULT_SHADER_CACHE);
        [[NSFileManager defaultManager] createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil];
    }
    return folder;
}

unsigned g_missingShaders;

// The PS4 shaders' folder (D3_PS4_SHADERS), nil when there is none.
NSString * Ps4Folder()
{
    static NSString * const folder = [] {
        const char * env = getenv("D3_PS4_SHADERS");
        const char * path = env ? env : D3_DEFAULT_PS4_SHADERS;
        return path && *path ? @(path) : (NSString *)nil;
    }();
    return folder;
}

// Texture mip bias: a fragment shader's plain texture samples (those that leave the mip level
// to the GPU) get a bias, so a sharper or softer mip level is used. Metal's samplers have no
// bias of their own, so it goes into the shader's source as it is compiled: d3_fragment gets a
// constant (buffer kLodBiasBuffer, set by every draw) and its samples bias(d3LodBias). The
// bias is the Graphics mod's TextureDetail plus, while the 3D picture is drawn smaller for
// temporal upscaling, src/mods/fsr3.cpp's (d3_scene_lod_bias). Only samples of the forms
// sample(s, coord) and sample(s, coord, uint(layer)) get it; others keep theirs.
constexpr int kLodBiasBuffer = 26;
float g_sceneLodBias;           // d3_scene_lod_bias

NSString * WithLodBias(NSString * source)
{
    std::string in = source.UTF8String;
    size_t name = in.find("d3_fragment(");
    if (name == std::string::npos)
    {
        return source;
    }
    // The body of d3_fragment: from the brace after its parameters to the one that closes it.
    size_t open = name + 11, i = open;
    int depth = 0;
    for (; i < in.size(); i++)
    {
        depth += in[i] == '(';
        if (in[i] == ')' && --depth == 0)
        {
            break;
        }
    }
    size_t bodyBegin = in.find('{', i);
    if (i >= in.size() || bodyBegin == std::string::npos)
    {
        return source;
    }
    size_t bodyEnd = bodyBegin;
    depth = 0;
    for (; bodyEnd < in.size(); bodyEnd++)
    {
        depth += in[bodyEnd] == '{';
        if (in[bodyEnd] == '}' && --depth == 0)
        {
            break;
        }
    }
    if (bodyEnd >= in.size())
    {
        return source;
    }
    std::string out;
    out.reserve(in.size() + 1024);
    out.append(in, 0, open + 1);
    char param[64];
    snprintf(param, sizeof param, "constant float & d3LodBias [[buffer(%d)]]", kLodBiasBuffer);
    out += param;
    size_t next = open + 1;
    while (next < in.size() && (in[next] == ' ' || in[next] == '\n'))
    {
        next++;
    }
    if (in[next] != ')')
    {
        out += ", ";
    }
    size_t at = open + 1;
    for (;;)
    {
        size_t call = in.find(".sample(", at);
        if (call == std::string::npos || call > bodyEnd)
        {
            break;      // helpers after d3_fragment are left alone (d3LodBias is not theirs)
        }
        size_t args = call + 8, j = args;
        int d = 1, commas = 0;
        size_t thirdAt = 0;
        for (; j < in.size(); j++)
        {
            const char c = in[j];
            d += c == '(' || c == '[' || c == '{';
            d -= c == ')' || c == ']' || c == '}';
            if (d == 0)
            {
                break;
            }
            if (c == ',' && d == 1 && ++commas == 2)
            {
                thirdAt = j + 1;
            }
        }
        if (j >= in.size())
        {
            break;
        }
        bool plain = commas == 1;
        if (commas == 2)
        {
            size_t k = thirdAt;
            while (k < j && in[k] == ' ')
            {
                k++;
            }
            plain = in.compare(k, 5, "uint(") == 0;     // an array texture's layer
        }
        out.append(in, at, j - at);
        if (plain)
        {
            out += ", bias(d3LodBias)";
        }
        at = j;
    }
    out.append(in, at, std::string::npos);
    return @(out.c_str());
}

// Compiling the translated shaders ahead of the game. The game creates its shader programs one
// after another as it starts (about 1,300), and Metal compiling each from source on the one
// thread asking took 50 s on an iPhone. So as the renderer starts, every translated shader in
// the cache, and every PS4 one, is compiled on all cores (newLibraryWithSource is safe to call
// from any thread) into g_compiled, where the draws and the pipelines made ahead find it. A
// shader wanted before a worker reaches it is compiled where it is wanted (CompiledFunction);
// one being compiled is waited for. A <hash>.metallib next to the source (compiled on the Mac
// by tools/ios_setup.py) is loaded instead of compiling, unless it is older than the source.
struct Compiled
{
    int state;                  // 0 queued, 1 being compiled, 2 done
    id<MTLFunction> function;   // nil when there is no translation, or it does not compile
    NSError * error;
    bool missing;               // there is no translation
};
std::mutex g_compiledLock;
std::condition_variable g_compiledDone;
std::unordered_map<uint64_t, Compiled> g_compiled[2];       // [0] the cache's shaders, [1] the PS4's, by code hash
std::atomic<unsigned> g_preparedFromLib{0};

// The library for one translated shader: from its .metallib when there is a current one (iOS,
// tools/ios_setup.py: no mip bias then), else compiled from its source (a fragment shader with
// the mip bias, WithLodBias).
id<MTLLibrary> CompileShader(NSString * base, NSString * source, bool fragment, float bias, NSError ** error)
{
    if (!(fragment && bias != 0.0f))
    {
        NSString * lib = [base stringByAppendingString:@".metallib"];
        struct stat a, b;
        if (stat(lib.fileSystemRepresentation, &a) == 0 &&
            (stat([base stringByAppendingString:@".metal"].fileSystemRepresentation, &b) != 0 || a.st_mtime >= b.st_mtime))
        {
            id<MTLLibrary> library = [g_device newLibraryWithURL:[NSURL fileURLWithPath:lib] error:error];
            if (library)
            {
                g_preparedFromLib++;
                return library;
            }
        }
    }
    if (!source)
    {
        source = [NSString stringWithContentsOfFile:[base stringByAppendingString:@".metal"] encoding:NSUTF8StringEncoding error:nil];
    }
    if (!source)
    {
        return nil;
    }
    if (fragment)
    {
        source = WithLodBias(source);
    }
    return [g_device newLibraryWithSource:source options:nil error:error];
}

// A shader's function, compiled now unless it has been already. Any thread. <onlyQueued>:
// nothing when another thread has it already (PrepareShaders' workers need not wait for it).
Compiled CompiledFunction(uint64_t hash, bool ps4, bool onlyQueued = false)
{
    {
        std::unique_lock<std::mutex> lock(g_compiledLock);
        Compiled & c = g_compiled[ps4][hash];
        if (c.state != 0)
        {
            if (onlyQueued)
            {
                return {};
            }
            g_compiledDone.wait(lock, [&] { return c.state == 2; });     // (the map's values do not move)
            return c;
        }
        c.state = 1;
    }
    Compiled made = {2, nil, nil, true};
    @autoreleasepool
    {
        NSString * folder = ps4 ? Ps4Folder() : CacheFolder();
        NSString * base = [folder stringByAppendingPathComponent:[NSString stringWithFormat:@"%016llx", hash]];
        NSString * source = folder ? [NSString stringWithContentsOfFile:[base stringByAppendingString:@".metal"]
                                                               encoding:NSUTF8StringEncoding error:nil] : nil;
        if (source)
        {
            const bool fragment = [source rangeOfString:@"d3_fragment"].location != NSNotFound;
            NSError * error = nil;
            id<MTLLibrary> library = ps4 ? [g_device newLibraryWithSource:fragment ? WithLodBias(source) : source options:nil error:&error]
                                         : CompileShader(base, source, fragment, D3_MOD_GFX_MIP_BIAS, &error);
            made.function = [library newFunctionWithName:fragment ? @"d3_fragment" : @"d3_vertex"];
            made.error = error;
            made.missing = false;
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_compiledLock);
        g_compiled[ps4][hash] = made;
    }
    g_compiledDone.notify_all();
    return made;
}

void PrepareShaders()
{
    const char * env = getenv("D3_SHADER_PREPARE");
    if (env && !atoi(env))
    {
        return;
    }
    auto list = std::make_shared<std::vector<std::pair<uint64_t, bool>>>();
    for (int ps4 = 0; ps4 < 2; ps4++)
    {
        NSString * folder = ps4 ? Ps4Folder() : CacheFolder();
        for (NSString * name in folder ? [[NSFileManager defaultManager] contentsOfDirectoryAtPath:folder error:nil] : nil)
        {
            if ([name hasSuffix:@".metal"] && name.length == 22)
            {
                list->push_back({strtoull([name substringToIndex:16].UTF8String, nullptr, 16), ps4 != 0});
            }
        }
    }
    if (list->empty())
    {
        return;
    }
    const double began = d3_startup_seconds();
    fprintf(stderr, "metal: compiling %zu translated shaders on %ld cores\n", list->size(),
            (long)[NSProcessInfo processInfo].activeProcessorCount);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        dispatch_apply(list->size(), dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t i) {
            CompiledFunction((*list)[i].first, (*list)[i].second, true);
        });
        fprintf(stderr, "metal: %zu shaders ready (%u precompiled) %.1f s after they were started\n", list->size(),
                g_preparedFromLib.load(), d3_startup_seconds() - began);
    });
}

// `instructionBytes` is how much of the code is instructions; literal constants and
// padding follow, and must not be handed to the translator as if they were code.
id<MTLFunction> FunctionFor(const void * code, size_t size, size_t instructionBytes, int * stage, uint64_t * hashOut)
{
    uint64_t hash = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < size; i++)
    {
        hash = (hash ^ static_cast<const uint8_t *>(code)[i]) * 0x100000001b3ull;
    }
    *hashOut = hash;
    uint32_t word0;
    memcpy(&word0, static_cast<const uint8_t *>(code) + 0x30, 4);
    *stage = ((word0 >> 10) & 15) == 5 ? 1 : 0;
    // For finding a shader that draws wrongly: D3_SHADER_SKIP lists hashes (separated by
    // commas) to treat as untranslated, so their draws are skipped.
    static const char * skip = getenv("D3_SHADER_SKIP");
    if (skip && strstr(skip, [NSString stringWithFormat:@"%016llx", hash].UTF8String))
    {
        return nil;
    }
    static std::unordered_map<uint64_t, bool> seen;
    const bool first = seen.emplace(hash, true).second;
    d3_startup_keepalive();
    const double compileBegan = d3_startup_seconds();
    const Compiled c = CompiledFunction(hash, false);
    if (first && !c.missing)
    {
        d3_startup_add(D3_STARTUP_SHADERS, d3_startup_seconds() - compileBegan, 0);
        if (!c.function)
        {
            fprintf(stderr, "metal: translated shader %016llx does not compile: %s\n", hash, c.error.localizedDescription.UTF8String);
        }
    }
    else if (first)
    {
        // Leave the code where the translator will find it.
        NSString * codePath = [CacheFolder() stringByAppendingPathComponent:[NSString stringWithFormat:@"%016llx.code", hash]];
        if (![[NSFileManager defaultManager] fileExistsAtPath:codePath])
        {
            [[NSData dataWithBytes:code length:instructionBytes] writeToFile:codePath atomically:YES];
        }
        g_missingShaders++;
    }
    return c.function;
}

// PS4 shaders (tools/ps4shader): the PS4 version of a Switch shader, translated to Metal and
// laid out like the Switch translations (same buffers, textures, attributes), named by the
// Switch shader's hash (tools/ps4shader/prepare.py); or a PS4 program the game loaded itself
// from a converted shader file, named by its own hash (tools/ps4shader/direct.py). Varyings
// only match between two PS4 shaders, so a draw uses them when both of its shaders have one
// (UsePs4).
NSMutableDictionary<NSNumber *, id> * g_ps4Functions;
// What the header lines of a PS4 shader's .metal say (tools/ps4shader/main.cpp writes them).
struct Ps4Info
{
    uint32_t lights;
    uint16_t stubs;
    uint8_t stubKind[16];
    std::vector<uint8_t> data;      // "d3-ps4 data": bound at kPs4DataBuffer
};
// The Metal buffer of a table a PS4 program reads from its own address (tools/ps4shader's
// kInlineBuffer): the noisy-deform foliage's noise, stored after its program.
constexpr int kPs4DataBuffer = 27;
std::unordered_map<uint64_t, Ps4Info> g_ps4Info;

// Stand-ins for textures only the PS4 build has, so its shader draws as the Switch one does.
enum StubKind : uint8_t { kStubWhite, kStubFlatNormal, kStubKinds };

id<MTLFunction> Ps4FunctionFor(uint64_t hash, Ps4Info * info)
{
    NSString * const folder = Ps4Folder();
    static bool looked;
    if (folder && !looked)
    {
        fprintf(stderr, "metal: PS4 shaders from %s\n", folder.UTF8String);
    }
    looked = true;
    if (!folder)
    {
        return nil;
    }
    if (!g_ps4Functions)
    {
        g_ps4Functions = [NSMutableDictionary dictionary];
    }
    id known = g_ps4Functions[@(hash)];
    if (known)
    {
        *info = g_ps4Info[hash];
        return known == [NSNull null] ? nil : known;
    }
    NSString * file = [folder stringByAppendingPathComponent:[NSString stringWithFormat:@"%016llx.metal", hash]];
    NSString * source = [NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding error:nil];
    id<MTLFunction> function = nil;
    if (source)
    {
        d3_startup_keepalive();
        const double compileBegan = d3_startup_seconds();
        const Compiled c = CompiledFunction(hash, true);
        function = c.function;
        d3_startup_add(D3_STARTUP_SHADERS, d3_startup_seconds() - compileBegan, 0);
        if (!function)
        {
            fprintf(stderr, "metal: PS4 shader %016llx does not compile: %s\n", hash, c.error.localizedDescription.UTF8String);
        }
    }
    // tools/ps4shader names the constant buffers it reads in the PS4's CBLights layout, and
    // the units where it reads a texture the Switch build does not have.
    *info = {};
    for (NSString * line in [source componentsSeparatedByString:@"\n"])
    {
        NSArray<NSString *> * w = [line componentsSeparatedByString:@" "];
        if (w.count >= 4 && [w[1] isEqualToString:@"d3-ps4"] && [w[2] isEqualToString:@"lights"])
        {
            info->lights |= 1u << w[3].intValue;
        }
        else if (w.count >= 5 && [w[1] isEqualToString:@"d3-ps4"] && [w[2] isEqualToString:@"stub"] && w[3].intValue < 16)
        {
            int unit = w[3].intValue;
            info->stubs |= 1u << unit;
            info->stubKind[unit] = [w[4] isEqualToString:@"flatnormal"] ? kStubFlatNormal : kStubWhite;
        }
        else if (w.count >= 5 && [w[1] isEqualToString:@"d3-ps4"] && [w[2] isEqualToString:@"data"] && w[3].intValue == kPs4DataBuffer)
        {
            const char * hex = w[4].UTF8String;
            for (size_t i = 0; hex[i] && hex[i + 1]; i += 2)
            {
                char byte[3] = {hex[i], hex[i + 1], 0};
                info->data.push_back(static_cast<uint8_t>(strtoul(byte, nullptr, 16)));
            }
        }
        else
        {
            break;
        }
    }
    g_ps4Functions[@(hash)] = function ?: [NSNull null];
    g_ps4Info[hash] = *info;
    return function;
}

bool g_usePs4;      // this draw's shaders are the PS4 pair

id<MTLTexture> StubTexture(int kind)
{
    static id<MTLTexture> made[kStubKinds];
    if (!made[kind])
    {
        static const uint8_t texel[kStubKinds][4] = {{255, 255, 255, 255}, {128, 128, 255, 128}};
        MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
        made[kind] = [g_device newTextureWithDescriptor:d];
        [made[kind] replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:texel[kind] bytesPerRow:4];
    }
    return made[kind];
}

id<MTLSamplerState> StubSampler()
{
    static id<MTLSamplerState> made;
    if (!made)
    {
        made = [g_device newSamplerStateWithDescriptor:[MTLSamplerDescriptor new]];
    }
    return made;
}

// Attributes 29 and 30 of a PS4 vertex shader are the tangent and binormal the Switch meshes
// do not have (tools/ps4shader/prepare.py only asks for them where a flat normal map makes
// their direction irrelevant): one constant pair of packed byte vectors, from buffer 28.
constexpr int kStubAttribFirst = 29, kStubAttribBuffer = 28;
const uint8_t kStubAttribs[8] = {255, 128, 128, 255, 128, 255, 128, 255};

// CBLights holds 16 lights of each kind on the PS4 and 1 directional, 1 point, 4 spot,
// 1 cylindrical and 16 point-linear on the Switch; the members of each light are the same.
// Builds the PS4 buffer from the Switch one, the PS4's spare lights zero.
constexpr size_t kLightsPs4Size = 6192;

void LightsPs4(const uint8_t * nx, size_t size, uint8_t * ps4)
{
    struct Part { size_t ps4, nx, bytes; };
    static const Part parts[] = {
        {0, 0, 16},             // colAmbient
        {16, 16, 48},           // lightDirectionals: wv, colDiffuse, colSpecular
        {784, 64, 80},          // lightPoints: wp, atten, colAmbient, colDiffuse, colSpecular
        {2064, 144, 4 * 96},    // lightSpots: wp, wv, radii, colAmbient, colDiffuse, colSpecular
        {3600, 528, 96},        // lightCylindricals, the same members
        {5136, 624, 16 * 64},   // lightPointLinears: wp, colAmbient_radiiA, colDiffuse_radiiB, colSpecular
        {6160, 1648, 32},       // numLights, numLightsFloat
    };
    memset(ps4, 0, kLightsPs4Size);
    for (const Part & part : parts)
    {
        if (part.nx + part.bytes <= size)
        {
            memcpy(ps4 + part.ps4, nx + part.nx, part.bytes);
        }
    }
}

// Looked up on the first draw that uses the shader: PrepareShaders compiles them all in the
// background, and waiting for every one as the game makes its programs would hold up the title screen.
void * Ps4Function(ProgramState * p)
{
    if (!p->ps4Looked)
    {
        p->ps4Looked = 1;
        Ps4Info info;
        id<MTLFunction> ps4 = Ps4FunctionFor(p->hash, &info);
        p->ps4Lights = info.lights;
        p->ps4Stubs = info.stubs;
        memcpy(p->ps4StubKind, info.stubKind, sizeof(info.stubKind));
        p->ps4Data = info.data.empty() ? nullptr : &g_ps4Info[p->hash].data;
        p->ps4Function = ps4 ? (__bridge_retained void *)ps4 : nullptr;
    }
    return p->ps4Function;
}

bool UsePs4()
{
    return g_draw.program[0] && g_draw.program[1] && Ps4Function(g_draw.program[0]) && Ps4Function(g_draw.program[1]);
}

void * ActiveFunction(int stage)
{
    return g_usePs4 ? g_draw.program[stage]->ps4Function : g_draw.program[stage]->function;
}

// shadPS4 samples cube maps as six-layer 2D arrays.
NSMapTable<id<MTLTexture>, id<MTLTexture>> * g_cubeArrays;

id<MTLTexture> AsArray(id<MTLTexture> cube)
{
    if (!g_cubeArrays)
    {
        g_cubeArrays = [NSMapTable weakToStrongObjectsMapTable];
    }
    id<MTLTexture> view = [g_cubeArrays objectForKey:cube];
    if (!view)
    {
        view = [cube newTextureViewWithPixelFormat:cube.pixelFormat textureType:MTLTextureType2DArray
                                            levels:NSMakeRange(0, cube.mipmapLevelCount) slices:NSMakeRange(0, 6)];
        [g_cubeArrays setObject:view forKey:cube];
    }
    return view;
}

int ProgramInitialize(ProgramState * p, void * device)
{
    (void)device;
    memset(p, 0, sizeof(*p));
    return 1;
}

int ProgramSetShaders(ProgramState * p, int count, const ShaderData * shaders)
{
    d3_nvn_called("nvnProgramSetShaders");
    if (count < 1 || !shaders[0].data)
    {
        return 1;
    }
    @autoreleasepool
    {
        const void * code = reinterpret_cast<const void *>(shaders[0].data);
        void * last = nullptr;
        size_t size = 0;
        d3_nvn_last_buffer(&last, &size);
        if (last != code || size < 0x80)
        {
            return 1;       // the size of the code is only known from the buffer the game just made for it
        }
        p->ps4Function = nullptr;
        p->ps4Looked = 0;
        p->ps4Lights = 0;
        p->ps4Stubs = 0;
        p->ps4Data = nullptr;
        p->literals = nullptr;
        p->literalSize = 0;
        // A PS4 program in a shader file tools/ps4shader/direct.py converted: its header names
        // its translation, which Ps4Function loads on the first draw.
        if (size >= 0x20 && memcmp(code, "D3PS4GNM", 8) == 0)
        {
            uint32_t stage;
            memcpy(&stage, static_cast<const uint8_t *>(code) + 8, 4);
            memcpy(&p->hash, static_cast<const uint8_t *>(code) + 16, 8);
            p->stage = stage ? 1 : 0;
            p->function = nullptr;
            return 1;
        }
        size_t instructionBytes = size;
        if (shaders[0].control)
        {
            uint32_t end;
            memcpy(&end, static_cast<const uint8_t *>(shaders[0].control) + 0x6f8, 4);
            // The count leaves out the 0x30-byte header in front of the instructions.
            if (end >= 0x50 && end + 0x30 <= size)
            {
                instructionBytes = end + 0x30;
            }
        }
        id<MTLFunction> function = FunctionFor(code, size, instructionBytes, &p->stage, &p->hash);
        p->function = function ? (__bridge_retained void *)function : nullptr;
        // The control block says where the shader's literal constants sit inside its code.
        if (shaders[0].control)
        {
            uint32_t poolSize, poolOffset;
            memcpy(&poolSize, static_cast<const uint8_t *>(shaders[0].control) + 0x6fc, 4);
            memcpy(&poolOffset, static_cast<const uint8_t *>(shaders[0].control) + 0x700, 4);
            if (poolSize && poolOffset + poolSize <= size)
            {
                p->literals = static_cast<const uint8_t *>(code) + poolOffset;
                p->literalSize = poolSize;
            }
        }
        return 1;
    }
}

void BindProgram(void * cb, ProgramState * p, int stageBits)
{
    (void)cb;
    (void)stageBits;
    if (p)
    {
        g_draw.program[p->stage] = p;
    }
}

// ---- pipelines ----

MTLVertexFormat VertexFormat(int nvn, bool integer)
{
    switch (nvn)
    {
    case 10: return MTLVertexFormatFloat;
    case 22: return MTLVertexFormatFloat2;
    case 34: return MTLVertexFormatFloat3;
    case 46: return MTLVertexFormatFloat4;
    case 5: return MTLVertexFormatHalf;
    case 17: return MTLVertexFormatHalf2;
    case 41: return MTLVertexFormatHalf4;
    case 37: return integer ? MTLVertexFormatUChar4 : MTLVertexFormatUChar4Normalized;
    case 39: return MTLVertexFormatUChar4;
    case 38: return MTLVertexFormatChar4Normalized;
    case 42: return integer ? MTLVertexFormatUShort4 : MTLVertexFormatUShort4Normalized;
    case 43: return MTLVertexFormatShort4Normalized;
    case 44: return MTLVertexFormatUShort4;
    case 45: return MTLVertexFormatShort4;
    case 61: return MTLVertexFormatUInt1010102Normalized;
    case 13: return MTLVertexFormatUChar2Normalized;
    case 18: return MTLVertexFormatUShort2Normalized;
    default: return MTLVertexFormatInvalid;
    }
}

MTLBlendFactor BlendFactor(int f)
{
    switch (f)
    {
    case 1: return MTLBlendFactorZero;
    case 2: return MTLBlendFactorOne;
    case 3: return MTLBlendFactorSourceColor;
    case 4: return MTLBlendFactorOneMinusSourceColor;
    case 5: return MTLBlendFactorSourceAlpha;
    case 6: return MTLBlendFactorOneMinusSourceAlpha;
    case 7: return MTLBlendFactorDestinationAlpha;
    case 8: return MTLBlendFactorOneMinusDestinationAlpha;
    case 9: return MTLBlendFactorDestinationColor;
    case 10: return MTLBlendFactorOneMinusDestinationColor;
    case 11: return MTLBlendFactorSourceAlphaSaturated;
    case 97: return MTLBlendFactorBlendColor;
    case 98: return MTLBlendFactorOneMinusBlendColor;
    case 99: return MTLBlendFactorBlendAlpha;
    case 100: return MTLBlendFactorOneMinusBlendAlpha;
    default: return MTLBlendFactorOne;
    }
}

MTLBlendOperation BlendOp(int op)
{
    switch (op)
    {
    case 2: return MTLBlendOperationSubtract;
    case 3: return MTLBlendOperationReverseSubtract;
    case 4: return MTLBlendOperationMin;
    case 5: return MTLBlendOperationMax;
    default: return MTLBlendOperationAdd;
    }
}

MTLCompareFunction Compare(int f)
{
    switch (f)
    {
    case 1: return MTLCompareFunctionNever;
    case 2: return MTLCompareFunctionLess;
    case 3: return MTLCompareFunctionEqual;
    case 4: return MTLCompareFunctionLessEqual;
    case 5: return MTLCompareFunctionGreater;
    case 6: return MTLCompareFunctionNotEqual;
    case 7: return MTLCompareFunctionGreaterEqual;
    default: return MTLCompareFunctionAlways;
    }
}

MTLStencilOperation StencilOp(int op)
{
    switch (op)
    {
    case 2: return MTLStencilOperationZero;
    case 3: return MTLStencilOperationReplace;
    case 4: return MTLStencilOperationIncrementClamp;
    case 5: return MTLStencilOperationDecrementClamp;
    case 6: return MTLStencilOperationInvert;
    case 7: return MTLStencilOperationIncrementWrap;
    case 8: return MTLStencilOperationDecrementWrap;
    default: return MTLStencilOperationKeep;
    }
}

// What a pipeline is made from. The shaders are named by their hashes, so that a pipeline made
// ahead on another thread is found by the first draw that needs it.
struct PipelineKey {
    uint64_t vertex, fragment;      // code hashes
    uint32_t ps4;                   // the PS4 versions of both
    AttribState attribs[16];        // only those the vertex shader reads
    int32_t strides[16];
    BlendDesc blend;                // zero when not blending
    uint32_t blendEnable, mask;
    uint32_t colorFormat, depthFormat;
    uint32_t samples;               // MSAA: 1 for none
};

std::string Bytes(const PipelineKey & key) { return std::string(reinterpret_cast<const char *>(&key), sizeof key); }

PipelineKey MakeKey(uint64_t vertexHash, uint64_t fragmentHash, bool ps4, id<MTLFunction> vertex, const AttribState * attribs,
                    int attribCount, const StreamState * streams, const BlendDesc & blend, uint32_t colorState, uint32_t mask,
                    MTLPixelFormat color, MTLPixelFormat depth, int samples = 1)
{
    PipelineKey key;
    memset(&key, 0, sizeof(key));
    key.vertex = vertexHash;
    key.fragment = fragmentHash;
    key.ps4 = ps4;
    for (MTLVertexAttribute * a in vertex.vertexAttributes)
    {
        NSUInteger i = a.attributeIndex;
        if (a.active && i < 16 && i < static_cast<NSUInteger>(attribCount))
        {
            key.attribs[i] = attribs[i];
            key.strides[attribs[i].stream & 15] = streams[attribs[i].stream & 15].stride;
        }
    }
    key.blendEnable = colorState & 1;
    if (key.blendEnable)
    {
        key.blend = blend;
    }
    key.mask = mask & 15;
    key.colorFormat = static_cast<uint32_t>(color);
    key.depthFormat = static_cast<uint32_t>(depth);
    key.samples = samples > 1 ? static_cast<uint32_t>(samples) : 1;
    return key;
}

// The pipeline for a key, nil when it is rejected. Any thread.
id<MTLRenderPipelineState> BuildPipeline(const PipelineKey & key, id<MTLFunction> vertex, id<MTLFunction> fragment, NSError ** error)
{
    MTLRenderPipelineDescriptor * d = [MTLRenderPipelineDescriptor new];
    d.vertexFunction = vertex;
    d.fragmentFunction = fragment;
    MTLVertexDescriptor * layout = [MTLVertexDescriptor vertexDescriptor];
    for (MTLVertexAttribute * a in vertex.vertexAttributes)
    {
        NSUInteger i = a.attributeIndex;
        if (!a.active)
        {
            continue;
        }
        if (key.ps4 && i >= kStubAttribFirst && i < kStubAttribFirst + 2)
        {
            layout.attributes[i].format = MTLVertexFormatUChar4;
            layout.attributes[i].offset = (i - kStubAttribFirst) * 4;
            layout.attributes[i].bufferIndex = kStubAttribBuffer;
            layout.layouts[kStubAttribBuffer].stride = sizeof(kStubAttribs);
            layout.layouts[kStubAttribBuffer].stepFunction = MTLVertexStepFunctionConstant;
            layout.layouts[kStubAttribBuffer].stepRate = 0;
            continue;
        }
        if (i >= 16 || !key.attribs[i].set)
        {
            return nil;     // the shader reads an input the game did not describe
        }
        bool integer = a.attributeType == MTLDataTypeUInt4 || a.attributeType == MTLDataTypeInt4;
        MTLVertexFormat format = VertexFormat(key.attribs[i].format, integer);
        if (key.ps4 && integer)
        {
            // A PS4 shader's integer input is four bytes or four 16-bit values whatever the
            // Switch format calls them (two shorts of texture coordinates arrive as four
            // bytes the shader puts back together), so read the same bytes that way.
            switch (format)
            {
            case MTLVertexFormatUChar4Normalized: case MTLVertexFormatChar4Normalized: case MTLVertexFormatUShort2Normalized:
            case MTLVertexFormatUChar4: case MTLVertexFormatHalf2: case MTLVertexFormatFloat:
            case MTLVertexFormatUInt1010102Normalized:
                format = MTLVertexFormatUChar4;
                break;
            case MTLVertexFormatUShort4Normalized: case MTLVertexFormatShort4Normalized: case MTLVertexFormatShort4:
            case MTLVertexFormatUShort4: case MTLVertexFormatHalf4: case MTLVertexFormatFloat2:
                format = MTLVertexFormatUShort4;
                break;
            default:
                break;
            }
        }
        if (format == MTLVertexFormatInvalid)
        {
            fprintf(stderr, "metal: vertex format %d is not mapped yet\n", key.attribs[i].format);
            return nil;
        }
        int stream = key.attribs[i].stream & 15;
        layout.attributes[i].format = format;
        layout.attributes[i].offset = key.attribs[i].offset;
        layout.attributes[i].bufferIndex = 16 + stream;
        layout.layouts[16 + stream].stride = key.strides[stream];
        layout.layouts[16 + stream].stepFunction = MTLVertexStepFunctionPerVertex;
    }
    d.vertexDescriptor = layout;
    d.rasterSampleCount = key.samples > 1 ? key.samples : 1;
    if (key.colorFormat)
    {
        MTLRenderPipelineColorAttachmentDescriptor * c = d.colorAttachments[0];
        c.pixelFormat = static_cast<MTLPixelFormat>(key.colorFormat);
        c.blendingEnabled = key.blendEnable != 0;
        if (key.blendEnable)
        {
            c.sourceRGBBlendFactor = BlendFactor(key.blend.srcColor);
            c.destinationRGBBlendFactor = BlendFactor(key.blend.dstColor);
            c.sourceAlphaBlendFactor = BlendFactor(key.blend.srcAlpha);
            c.destinationAlphaBlendFactor = BlendFactor(key.blend.dstAlpha);
            c.rgbBlendOperation = BlendOp(key.blend.opColor);
            c.alphaBlendOperation = BlendOp(key.blend.opAlpha);
        }
        c.writeMask = ((key.mask & 1) ? MTLColorWriteMaskRed : 0) | ((key.mask & 2) ? MTLColorWriteMaskGreen : 0) |
                      ((key.mask & 4) ? MTLColorWriteMaskBlue : 0) | ((key.mask & 8) ? MTLColorWriteMaskAlpha : 0);
    }
    if (key.depthFormat)
    {
        d.depthAttachmentPixelFormat = static_cast<MTLPixelFormat>(key.depthFormat);
        if (key.depthFormat == MTLPixelFormatDepth32Float_Stencil8)
        {
            d.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
        }
    }
    return [g_device newRenderPipelineStateWithDescriptor:d error:error];
}

// ---- pipelines made ahead ----
// Metal compiles the two shaders of a pipeline for the GPU as the pipeline is made, together
// with its vertex layout and blending: 10 to 70 ms, a hitch when it is the first draw of a new
// monster or effect that makes it. macOS keeps the result between runs, so only a first play
// (or the first after an update of either) has them. The game loads every shader pass as it
// starts and src/mods/shader_passes.cpp tells them here, with the blending and the vertex
// layouts each can be drawn with: the pipelines for the game's own screen formats are made
// from that on background threads while the title screen and menus are up, and a draw finds
// its pipeline ready. A draw that comes first, or needs something else, makes its own as before.
// D3_METAL_AHEAD=0 turns it off; it is off on iOS unless D3_METAL_AHEAD=1 (not tried there).

struct ShaderPass {       // what d3_gfx_shader_pass was told
    uint64_t vertex, fragment;
    AttribState attribs[16];
    int attribCount;
    StreamState streams[16];
    BlendDesc blend;
    uint32_t color, mask;
    int samples;                // MSAA: the pipelines for multisampled scene passes (QueueMsaaAhead)
    bool noDepth;               // and the colour-only ones that continue them
};
struct Ahead {
    bool done;
    id<MTLRenderPipelineState> state;
};
std::mutex g_aheadLock;
std::condition_variable g_aheadDone;
std::deque<ShaderPass> g_passes;                              // not looked at yet
std::vector<ShaderPass> g_allPasses;                          // every one told, for MSAA's (QueueMsaaAhead)
std::unordered_map<std::string, Ahead> g_ahead;         // by Bytes(PipelineKey): made, being made, or made by a draw
int g_aheadWorkers;                                     // running now
double g_aheadBegan;
unsigned g_aheadMade, g_aheadUsed, g_aheadLate;         // made ahead; those draws used; made by draws instead

bool AheadOn()
{
    static const bool on = [] {
        const char * env = getenv("D3_METAL_AHEAD");
        return env ? atoi(env) != 0 : !TARGET_OS_IPHONE;
    }();
    return on;
}

void MakeAhead(const ShaderPass & pass)
{
    bool ps4 = Ps4Folder() != nil;
    id<MTLFunction> vertex = ps4 ? CompiledFunction(pass.vertex, true).function : nil;
    id<MTLFunction> fragment = vertex ? CompiledFunction(pass.fragment, true).function : nil;
    if (!vertex || !fragment)
    {
        ps4 = false;        // as UsePs4: both, or neither
        vertex = CompiledFunction(pass.vertex, false).function;
        fragment = CompiledFunction(pass.fragment, false).function;
    }
    if (!vertex || !fragment)
    {
        return;
    }
    const PipelineKey key = MakeKey(pass.vertex, pass.fragment, ps4, vertex, pass.attribs, pass.attribCount, pass.streams, pass.blend,
                                    pass.color, pass.mask, MTLPixelFormatRGBA8Unorm,
                                    pass.noDepth ? MTLPixelFormatInvalid : MTLPixelFormatDepth32Float_Stencil8, pass.samples);
    const std::string bytes = Bytes(key);
    {
        std::lock_guard<std::mutex> lock(g_aheadLock);
        if (!g_ahead.emplace(bytes, Ahead{}).second)
        {
            return;
        }
    }
    NSError * error = nil;
    id<MTLRenderPipelineState> state = BuildPipeline(key, vertex, fragment, &error);
    {
        std::lock_guard<std::mutex> lock(g_aheadLock);
        g_ahead[bytes] = {true, state};
        g_aheadMade += state != nil;
    }
    g_aheadDone.notify_all();
}

void AheadWorker()
{
    for (;;)
    {
        ShaderPass pass;
        {
            std::lock_guard<std::mutex> lock(g_aheadLock);
            if (g_passes.empty())
            {
                if (--g_aheadWorkers == 0)
                {
                    fprintf(stderr, "metal: pipelines: %u made ahead, %.1f s after the first was asked for\n", g_aheadMade,
                            d3_startup_seconds() - g_aheadBegan);
                }
                return;
            }
            pass = g_passes.front();
            g_passes.pop_front();
        }
        @autoreleasepool
        {
            MakeAhead(pass);
        }
    }
}

extern "C" void d3_at_quit(void (*handler)(void));   // src/nn/oe/oe.cpp

// Starts workers for g_passes (with g_aheadLock held). Some cores are left for the game,
// which is loading or playing meanwhile.
void StartAheadWorkers()
{
    static const int kWorkers = std::max(1, static_cast<int>([NSProcessInfo processInfo].activeProcessorCount) - 4);
    while (g_aheadWorkers < kWorkers && static_cast<size_t>(g_aheadWorkers) < g_passes.size())
    {
        g_aheadWorkers++;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{ AheadWorker(); });
    }
}

void AheadReport()
{
    std::lock_guard<std::mutex> lock(g_aheadLock);
    fprintf(stderr, "metal: pipelines: %u made ahead, %u of them used, %u made by draws\n", g_aheadMade, g_aheadUsed, g_aheadLate);
}

NSMutableDictionary<NSData *, id> * g_pipelines;        // the draws' own, by PipelineKey
NSMutableDictionary<NSNumber *, id<MTLDepthStencilState>> * g_depthStates;

int g_pipelineSamples;      // the samples the last Pipeline() was made for

id<MTLRenderPipelineState> Pipeline()
{
    id<MTLFunction> vertex = (__bridge id<MTLFunction>)ActiveFunction(0);
    id<MTLFunction> fragment = (__bridge id<MTLFunction>)ActiveFunction(1);
    const PipelineKey key = MakeKey(g_draw.program[0]->hash, g_draw.program[1]->hash, g_usePs4, vertex, g_draw.attribs, g_draw.attribCount,
                                    g_draw.streams, g_draw.blend, g_draw.color.blendEnable, g_draw.mask.mask,
                                    Metal(g_color).pixelFormat, Metal(g_depth).pixelFormat, PassSamples());
    g_pipelineSamples = static_cast<int>(key.samples);
    if (!g_pipelines)
    {
        g_pipelines = [NSMutableDictionary dictionary];
    }
    NSData * k = [NSData dataWithBytes:&key length:sizeof(key)];
    id known = g_pipelines[k];
    if (known)
    {
        return known == [NSNull null] ? nil : known;
    }
    NSError * error = nil;
    d3_startup_keepalive();
    const double pipelineBegan = d3_startup_seconds();
    id<MTLRenderPipelineState> state = nil;
    bool ahead = false;
    if (AheadOn())
    {
        std::unique_lock<std::mutex> lock(g_aheadLock);
        auto [it, mine] = g_ahead.emplace(Bytes(key), Ahead{true, nil});    // (when it is this draw's, no worker need make it)
        if (!mine)
        {
            Ahead & a = it->second;                                         // (the map's values do not move)
            g_aheadDone.wait(lock, [&] { return a.done; });
            state = a.state;
        }
        ahead = state != nil;
        (ahead ? g_aheadUsed : g_aheadLate)++;
    }
    if (!ahead)
    {
        state = BuildPipeline(key, vertex, fragment, &error);
    }
    d3_startup_add(D3_STARTUP_PIPELINES, d3_startup_seconds() - pipelineBegan, 0);
    if (!state && error)
    {
        static int shown;
        if (shown++ < 12)
        {
            fprintf(stderr, "metal: pipeline rejected: %s\n", error.localizedDescription.UTF8String);
        }
    }
    // D3_METAL_PIPELINES=1 lists each new combination of shaders and target, with the
    // cache file names of the shaders, for tracking down a pass that draws wrongly, and
    // whether it had been made ahead.
    if (getenv("D3_METAL_PIPELINES"))
    {
        fprintf(stderr, "metal: pipeline vs %016llx fs %016llx -> %lux%lu format %d blend %d mask %u stride %d targets %u %u%s%s\n",
                g_draw.program[0]->hash, g_draw.program[1]->hash, static_cast<unsigned long>(Metal(g_color).width),
                static_cast<unsigned long>(Metal(g_color).height), g_color ? g_color->desc.format : 0, static_cast<int>(key.blendEnable),
                key.mask, key.strides[0], key.colorFormat, key.depthFormat, ahead ? " ahead" : "", state ? "" : "  REJECTED");
    }
    g_pipelines[k] = state ?: [NSNull null];
    return state;
}

id<MTLDepthStencilState> DepthState()
{
    uint64_t packed;
    memcpy(&packed, &g_draw.depth, sizeof(packed));
    if (!g_depthStates)
    {
        g_depthStates = [NSMutableDictionary dictionary];
    }
    id<MTLDepthStencilState> state = g_depthStates[@(packed)];
    if (!state)
    {
        const DepthDesc & s = g_draw.depth;
        MTLDepthStencilDescriptor * d = [MTLDepthStencilDescriptor new];
        d.depthCompareFunction = s.depthTest ? Compare(s.depthFunc) : MTLCompareFunctionAlways;
        d.depthWriteEnabled = s.depthTest && s.depthWrite;
        if (s.stencilTest)
        {
            MTLStencilDescriptor * front = [MTLStencilDescriptor new];
            front.stencilCompareFunction = Compare(s.frontFunc);
            front.stencilFailureOperation = StencilOp(s.frontFail);
            front.depthFailureOperation = StencilOp(s.frontDepthFail);
            front.depthStencilPassOperation = StencilOp(s.frontPass);
            MTLStencilDescriptor * back = [MTLStencilDescriptor new];
            back.stencilCompareFunction = Compare(s.backFunc);
            back.stencilFailureOperation = StencilOp(s.backFail);
            back.depthFailureOperation = StencilOp(s.backDepthFail);
            back.depthStencilPassOperation = StencilOp(s.backPass);
            d.frontFaceStencil = front;
            d.backFaceStencil = back;
        }
        state = [g_device newDepthStencilStateWithDescriptor:d];
        g_depthStates[@(packed)] = state;
    }
    return state;
}

// ---- drawing ----

// The game's final gamma pass reads the picture and writes it back to the same
// texture, which the Switch's GPU allows when each pixel only reads itself. Metal
// does not, so a draw that samples its own target reads from a copy made just before.
id<MTLTexture> g_feedbackCopy;

id<MTLTexture> CopyOfTarget(id<MTLTexture> target)
{
    if (!g_feedbackCopy || g_feedbackCopy.width != target.width || g_feedbackCopy.height != target.height ||
        g_feedbackCopy.pixelFormat != target.pixelFormat)
    {
        MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:target.pixelFormat
                                                                                      width:target.width
                                                                                     height:target.height
                                                                                  mipmapped:NO];
        d.usage = MTLTextureUsageShaderRead;
        d.storageMode = MTLStorageModePrivate;
        g_feedbackCopy = [g_device newTextureWithDescriptor:d];
    }
    FlushClears();          // the copy must see everything drawn so far
    id<MTLBlitCommandEncoder> blit = [Commands() blitCommandEncoder];
    [blit copyFromTexture:target sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
               sourceSize:MTLSizeMake(target.width, target.height, 1)
                toTexture:g_feedbackCopy destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
    [blit endEncoding];
    return g_feedbackCopy;
}

// The same for depth. Soft particles (glows, fog, fire) fade out where they meet
// solid things by sampling the depth buffer they are being tested against. On Apple
// GPUs that reads tiles of stale memory, which shows as random dark squares. The
// copy is kept until something writes depth again, so a run of such draws shares one.

id<MTLTexture> CopyOfDepth(id<MTLTexture> depth)
{
    if (g_depthCopyOf == depth && g_depthCopy)
    {
        return g_depthCopy;
    }
    if (!g_depthCopy || g_depthCopy.width != depth.width || g_depthCopy.height != depth.height || g_depthCopy.pixelFormat != depth.pixelFormat)
    {
        MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:depth.pixelFormat
                                                                                      width:depth.width
                                                                                     height:depth.height
                                                                                  mipmapped:NO];
        d.usage = MTLTextureUsageShaderRead;
        d.storageMode = MTLStorageModePrivate;
        g_depthCopy = [g_device newTextureWithDescriptor:d];
    }
    FlushClears();
    id<MTLBlitCommandEncoder> blit = [Commands() blitCommandEncoder];
    [blit copyFromTexture:depth toTexture:g_depthCopy];
    [blit endEncoding];
    g_depthCopyOf = depth;
    return g_depthCopy;
}

bool g_hostIndices;     // set while DrawArrays draws from its own index list

void DrawElementsBaseVertex(void * cb, int primitive, int indexType, int count, uint64_t indices, int baseVertex)
{
    (void)cb;
    d3_nvn_called("nvnCommandBufferDrawElementsBaseVertex");
    if (!g_counterWrites.empty())
    {
        FlushCounterWrites();
    }
    @autoreleasepool
    {
        g_usePs4 = UsePs4();
        if (!g_draw.program[0] || !g_draw.program[1] || !ActiveFunction(0) || !ActiveFunction(1))
        {
            g_stats[kNoShader]++;
            return;
        }
        // For finding the draw that puts something wrong on screen.
        // D3_DRAW_LOG=<frame> lists every draw of that frame. D3_DRAW_SWEEP=<frame>,<n>
        // leaves out a different n-th of the draws in each of the n frames from <frame>
        // (or, with a third number, starts at that draw and leaves out one draw a frame;
        // or, with a fourth, stops drawing at that draw, that many draws later each frame).
        // With screenshots of those frames, the one without the fault names the draws.
        unsigned drawIndex = g_drawIndex++;
        static const char * drawLog = getenv("D3_DRAW_LOG");
        static const char * drawSweep = getenv("D3_DRAW_SWEEP");
        if (drawSweep)
        {
            static unsigned first, steps, total, from = ~0u, stride;
            if (!steps)
            {
                sscanf(drawSweep, "%u,%u,%u,%u", &first, &steps, &from, &stride);
                steps = steps ? steps : 1;
            }
            if (g_frame + 1 == first)
            {
                total = g_drawsLastFrame;
            }
            if (g_frame >= first && g_frame < first + steps)
            {
                unsigned step = g_frame - first;
                unsigned low = from != ~0u ? from + step : total * step / steps;
                unsigned high = from != ~0u ? low + 1 : total * (step + 1) / steps;
                if (stride)
                {
                    low = from + step * stride;     // a fourth number: stop each frame that many draws later
                    high = ~0u;
                }
                if (drawIndex == 0)
                {
                    fprintf(stderr, "metal: frame %u leaves out draws %u to %u of %u\n", g_frame, low, high - 1, total);
                }
                if (drawIndex >= low && drawIndex < high)
                {
                    return;
                }
            }
        }
        if (drawLog && g_frame == static_cast<unsigned>(atoi(drawLog)))
        {
            fprintf(stderr, "draw %u: view %d,%d %dx%d depth %d%d ", drawIndex, g_draw.viewport[0], g_draw.viewport[1], g_draw.viewport[2],
                    g_draw.viewport[3], static_cast<int>(g_draw.depth.depthTest), static_cast<int>(g_draw.depth.depthWrite));
            fprintf(stderr, "vs %016llx fs %016llx count %d target %lux%lu blend %u (%d %d / %d %d) textures",
                    g_draw.program[0]->hash, g_draw.program[1]->hash, count, static_cast<unsigned long>(Metal(g_color).width),
                    static_cast<unsigned long>(Metal(g_color).height), g_draw.color.blendEnable & 1, g_draw.blend.srcColor, g_draw.blend.dstColor,
                    g_draw.blend.srcAlpha, g_draw.blend.dstAlpha);
            for (int i = 0; i < 16; i++)
            {
                const TextureState * bound = g_draw.textures[1][i].texture;
                if (bound)
                {
                    fprintf(stderr, " %d:f%d,%dx%d,l%d%s", i, bound->desc.format, bound->desc.width, bound->desc.height, bound->desc.levels,
                            bound == g_color ? "(target)" : "");
                    if (bound->desc.width >= 1024 && !Format(bound->desc.format).block)
                    {
                        fprintf(stderr, "@%p", static_cast<const void *>(bound));     // which screen-sized buffer
                    }
                }
            }
            fprintf(stderr, " attribs");      // location:format,stream+offset (stride)
            for (int i = 0; i < g_draw.attribCount && i < 16; i++)
            {
                const AttribState & a = g_draw.attribs[i];
                if (a.set)
                {
                    fprintf(stderr, " %d:f%u,s%u+%u(%d)", i, a.format, a.stream, a.offset, g_draw.streams[a.stream].stride);
                }
            }
            fprintf(stderr, "\n");
        }
        MTLPrimitiveType type;
        switch (primitive)
        {
        case 0: type = MTLPrimitiveTypePoint; break;
        case 1: type = MTLPrimitiveTypeLine; break;
        case 3: type = MTLPrimitiveTypeLineStrip; break;
        case 4: type = MTLPrimitiveTypeTriangle; break;
        case 5: type = MTLPrimitiveTypeTriangleStrip; break;
        default: g_stats[kUnsupported]++; return;
        }
        if (indexType != 1 && indexType != 2)
        {
            g_stats[kUnsupported]++;
            return;
        }
        if (!Metal(g_color) && !Metal(g_depth))
        {
            g_stats[kNoTarget]++;
            return;
        }
        id<MTLRenderPipelineState> pipeline = Pipeline();
        if (!pipeline)
        {
            g_stats[kNoPipeline]++;
            return;
        }
        id<MTLTexture> selfCopy = nil;
        for (int stage = 0; stage < 2 && !selfCopy; stage++)
        {
            for (int i = 0; i < 16; i++)
            {
                if (Metal(g_color) && Metal(g_draw.textures[stage][i].texture) == Metal(g_color))
                {
                    selfCopy = CopyOfTarget(Metal(g_color));
                    break;
                }
            }
        }
        id<MTLTexture> depthCopy = nil;
        for (int stage = 0; stage < 2 && !depthCopy; stage++)
        {
            for (int i = 0; i < 16; i++)
            {
                if (Metal(g_depth) && Metal(g_draw.textures[stage][i].texture) == Metal(g_depth))
                {
                    depthCopy = CopyOfDepth(Metal(g_depth));
                    break;
                }
            }
        }
        if (Metal(g_depth) == g_depthCopyOf && g_draw.depth.depthTest && g_draw.depth.depthWrite)
        {
            g_depthCopyOf = nil;        // this draw changes the depth buffer
        }
        id<MTLRenderCommandEncoder> pass = Pass();
        if (pass && g_pipelineSamples != g_passSamples)
        {
            pipeline = Pipeline();      // the copies above ended the pass, and the new one draws with other samples
            if (!pipeline)
            {
                g_stats[kNoPipeline]++;
                return;
            }
        }
        NSUInteger offset = 0;
        id<MTLBuffer> indexBuffer = g_hostIndices ? nil : BufferAt(indices, static_cast<size_t>(count) * (indexType == 1 ? 2 : 4), &offset);
        bool indexInPlace = indexBuffer != nil;
        if (pass && !indexBuffer && g_hostIndices)
        {
            // DrawArrays' index list is the driver's own memory, not a game pool.
            indexBuffer = Snapshot(reinterpret_cast<const void *>(indices), static_cast<size_t>(count) * (indexType == 1 ? 2 : 4), &offset);
        }
        if (!pass || !indexBuffer)
        {
            g_stats[kNoBuffer]++;
            return;
        }
        NSUInteger indexOffset = offset;

        // Small draws are drawn from a copy of their vertices and indices, taken now.
        // The game rewrites the memory behind its per-frame geometry (cloth, effects,
        // interface) later in the same frame, after recording the draw but before
        // Metal has run it; without the copy such draws pick up the later contents.
        // Large draws are static meshes and are read in place, unless the frame may stay on
        // the GPU while the next is recorded (g_copyAll): then every draw is copied.
        const int kCopyIndexLimit = g_copyAll ? INT32_MAX : 6000;
        const size_t kCopyByteLimit = g_copyAll ? kScratchSize : 256 << 10;
        bool copied = false;
        uint32_t maxIndex = 0, minIndex = ~0u;
        if (count <= kCopyIndexLimit)
        {
            for (int k = 0; k < count; k++)
            {
                uint32_t idx = indexType == 1 ? reinterpret_cast<const uint16_t *>(indices)[k] : reinterpret_cast<const uint32_t *>(indices)[k];
                maxIndex = idx > maxIndex ? idx : maxIndex;
                minIndex = idx < minIndex ? idx : minIndex;
            }
            copied = baseVertex >= 0 || (g_copyAll && static_cast<int64_t>(baseVertex) + minIndex >= 0);
            // Every stream the shader reads must be small enough, or none is copied:
            // the copies start at the draw's first vertex and the originals do not.
            size_t total = 0;
            id<MTLFunction> vf = (__bridge id<MTLFunction>)ActiveFunction(0);
            for (MTLVertexAttribute * a in vf.vertexAttributes)
            {
                if (!a.active || a.attributeIndex >= 16)
                {
                    continue;
                }
                int stream = g_draw.attribs[a.attributeIndex].stream;
                size_t bytes = static_cast<size_t>(g_draw.streams[stream].stride) * (static_cast<size_t>(maxIndex - minIndex) + 1);
                total += bytes;
                if (!g_draw.streams[stream].stride || bytes > kCopyByteLimit || !g_draw.vertexBuffers[stream].address)
                {
                    copied = false;
                }
            }
            if (count <= 0)
            {
                copied = false;
            }
        }

        [pass setRenderPipelineState:pipeline];
        [pass setDepthStencilState:DepthState()];
        [pass setStencilReferenceValue:static_cast<uint32_t>(g_draw.stencilRef)];
        [pass setBlendColorRed:g_draw.blendColor[0] green:g_draw.blendColor[1] blue:g_draw.blendColor[2] alpha:g_draw.blendColor[3]];
        [pass setCullMode:g_draw.polygon.cull == 1 ? MTLCullModeFront : g_draw.polygon.cull == 2 ? MTLCullModeBack : MTLCullModeNone];
        [pass setFrontFacingWinding:g_draw.polygon.frontFace ? MTLWindingCounterClockwise : MTLWindingClockwise];
        [pass setTriangleFillMode:g_draw.polygon.mode == 1 ? MTLTriangleFillModeLines : MTLTriangleFillModeFill];
        if (g_draw.viewportSet)
        {
            MTLViewport v = {static_cast<double>(g_draw.viewport[0]), static_cast<double>(g_draw.viewport[1]),
                             static_cast<double>(g_draw.viewport[2]), static_cast<double>(g_draw.viewport[3]),
                             g_draw.depthRange[0], g_draw.depthRange[1] > g_draw.depthRange[0] ? g_draw.depthRange[1] : 1.0};
            [pass setViewport:v];
        }

        // Vertex data: straight from the game's pools.
        id<MTLFunction> vertex = (__bridge id<MTLFunction>)ActiveFunction(0);
        for (MTLVertexAttribute * a in vertex.vertexAttributes)
        {
            if (!a.active || a.attributeIndex >= 16)
            {
                continue;
            }
            int stream = g_draw.attribs[a.attributeIndex].stream;
            if (copied)
            {
                size_t stride = static_cast<size_t>(g_draw.streams[stream].stride);
                // Only the vertices this draw uses, from its lowest index to its highest.
                const uint8_t * first = reinterpret_cast<const uint8_t *>(g_draw.vertexBuffers[stream].address) +
                                        static_cast<int64_t>(stride) * (static_cast<int64_t>(baseVertex) + minIndex);
                id<MTLBuffer> copy = Snapshot(first, stride * (static_cast<size_t>(maxIndex - minIndex) + 1), &offset);
                if (copy)
                {
                    [pass setVertexBuffer:copy offset:offset atIndex:16 + stream];
                    continue;
                }
                g_stats[kNoBuffer]++;
                return;
            }
            id<MTLBuffer> buffer = BufferAt(g_draw.vertexBuffers[stream].address, 1, &offset);
            if (!buffer)
            {
                g_stats[kNoBuffer]++;
                return;
            }
            [pass setVertexBuffer:buffer offset:offset atIndex:16 + stream];
            g_frameInPlace = true;
        }
        if (g_usePs4)
        {
            [pass setVertexBytes:kStubAttribs length:sizeof(kStubAttribs) atIndex:kStubAttribBuffer];
            if (const std::vector<uint8_t> * data = g_draw.program[0]->ps4Data)
            {
                [pass setVertexBytes:data->data() length:data->size() atIndex:kPs4DataBuffer];
            }
            if (const std::vector<uint8_t> * data = g_draw.program[1]->ps4Data)
            {
                [pass setFragmentBytes:data->data() length:data->size() atIndex:kPs4DataBuffer];
            }
        }

        const float lodBias = D3_MOD_GFX_MIP_BIAS + g_sceneLodBias;     // see WithLodBias
        [pass setFragmentBytes:&lodBias length:sizeof lodBias atIndex:kLodBiasBuffer];

        // Constant blocks (a copy per draw), literal pools, textures.
        for (int stage = 0; stage < 2; stage++)
        {
            for (int i = 0; i < 14; i++)
            {
                const UniformBinding & u = g_draw.uniforms[stage][i];
                if (!u.address || !u.size)
                {
                    continue;
                }
                id<MTLBuffer> copy;
                if (g_usePs4 && (g_draw.program[stage]->ps4Lights >> (i + 3) & 1))
                {
                    uint8_t ps4[kLightsPs4Size];
                    LightsPs4(reinterpret_cast<const uint8_t *>(u.address), u.size, ps4);
                    copy = Snapshot(ps4, sizeof(ps4), &offset);
                }
                else
                {
                    copy = Snapshot(reinterpret_cast<const void *>(u.address), u.size, &offset);
                }
                if (!copy)
                {
                    continue;
                }
                if (stage == 0)
                {
                    [pass setVertexBuffer:copy offset:offset atIndex:i + 3];
                }
                else
                {
                    [pass setFragmentBuffer:copy offset:offset atIndex:i + 3];
                }
            }
            const ProgramState * p = g_draw.program[stage];
            if (p->literals && !g_usePs4)
            {
                id<MTLBuffer> copy = Snapshot(p->literals, p->literalSize, &offset);
                if (copy && stage == 0)
                {
                    [pass setVertexBuffer:copy offset:offset atIndex:1];
                }
                else if (copy)
                {
                    [pass setFragmentBuffer:copy offset:offset atIndex:1];
                }
            }
            for (int i = 0; i < 16; i++)
            {
                const TextureBinding & t = g_draw.textures[stage][i];
                id<MTLTexture> texture = Metal(t.texture);
                id<MTLSamplerState> sampler = t.sampler && t.sampler->metal ? (__bridge id<MTLSamplerState>)t.sampler->metal : nil;
                if (g_usePs4 && (p->ps4Stubs >> i & 1))
                {
                    texture = StubTexture(p->ps4StubKind[i]);
                    sampler = StubSampler();
                }
                if (!texture)
                {
                    continue;
                }
                if (t.texture)
                {
                    t.texture->usedFrame = g_frame + 1;     // see WaitForTexture
                }
                if (texture == Metal(g_color))
                {
                    texture = selfCopy;     // see CopyOfTarget
                }
                else if (depthCopy && texture == Metal(g_depth))
                {
                    texture = depthCopy;    // see CopyOfDepth
                }
                if (g_usePs4 && texture.textureType == MTLTextureTypeCube)
                {
                    texture = AsArray(texture);
                }
                if (stage == 0)
                {
                    [pass setVertexTexture:texture atIndex:i];
                    if (sampler) [pass setVertexSamplerState:sampler atIndex:i];
                }
                else
                {
                    [pass setFragmentTexture:texture atIndex:i];
                    if (sampler) [pass setFragmentSamplerState:sampler atIndex:i];
                }
            }
        }

        if (copied)
        {
            size_t indexBytes = static_cast<size_t>(count) * (indexType == 1 ? 2 : 4);
            id<MTLBuffer> copy = Snapshot(reinterpret_cast<const void *>(indices), indexBytes, &offset);
            if (copy)
            {
                indexBuffer = copy;
                indexOffset = offset;
                indexInPlace = false;
            }
        }
        if (indexInPlace)
        {
            g_frameInPlace = true;      // the indices are read from the game's memory
        }
        FrameSlot & slot = Cur();
        bool query = g_counting && slot.visibility;
        if (query && slot.queriesUsed == kQueryCount)
        {
            g_countIncomplete = true;
            query = false;
        }
        if (query)
        {
            static_cast<uint64_t *>(slot.visibility.contents)[slot.queriesUsed] = 0;
            slot.querySamples[slot.queriesUsed] = static_cast<uint8_t>(g_passSamples);
            [pass setVisibilityResultMode:MTLVisibilityResultModeCounting offset:slot.queriesUsed * sizeof(uint64_t)];
            slot.queriesUsed++;
        }
        [pass drawIndexedPrimitives:type
                         indexCount:count
                          indexType:indexType == 1 ? MTLIndexTypeUInt16 : MTLIndexTypeUInt32
                        indexBuffer:indexBuffer
                  indexBufferOffset:indexOffset
                      instanceCount:1
                         baseVertex:copied ? -static_cast<NSInteger>(minIndex) : baseVertex
                       baseInstance:0];
        if (query)
        {
            [pass setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
        }
        g_stats[kDrawn]++;
        g_stats[kDrawnPs4] += g_usePs4;
    }
}

// Draws without an index buffer (the game's 2D primitives: skill and potion cooldown sweeps,
// pie charts, lines and rectangles; GfxPrimitives.cpp sets no index buffer for them). They
// are drawn as indexed draws over the list 0..count-1, starting at vertex `first`.
void DrawArrays(void * cb, int primitive, int first, int count)
{
    d3_nvn_called("nvnCommandBufferDrawArrays");
    if (count <= 0 || first < 0)
    {
        return;
    }
    static std::vector<uint32_t> sequence;
    for (uint32_t i = static_cast<uint32_t>(sequence.size()); i < static_cast<uint32_t>(count); i++)
    {
        sequence.push_back(i);
    }
    g_hostIndices = true;
    DrawElementsBaseVertex(cb, primitive, 2, count, reinterpret_cast<uint64_t>(sequence.data()), first);
    g_hostIndices = false;
}

// ---- finishing early ----
// The game asks the queue to finish when it is about to reuse memory that draws
// already recorded still refer to (its vertex buffers for cloth and other per-frame
// geometry are rewritten several times a frame). Nothing is copied here, so those
// draws have to reach the GPU and complete before the game carries on.
void QueueFinish(void * queue)
{
    (void)queue;
    d3_nvn_called("nvnQueueFinish");
    @autoreleasepool
    {
        TextureState * color = g_color;
        TextureState * depth = g_depth;
        FlushClears();
        id<MTLCommandBuffer> done = g_commands;
        g_commands = nil;
        if (done)
        {
            [done commit];
        }
        FinishAll();        // this frame so far, and any still on the GPU before it
        g_color = color;        // the next draw opens a new pass on the same targets
        g_depth = depth;
    }
}

// ---- picture filters (src/mods/filters.cpp) ----
// The game calls d3_scene_filters once its 3D picture is in the swap chain and before the
// HUD is drawn over it, with the scene's depth buffer as the depth target. The picture is
// copied, ambient occlusion is worked out from the depth into a half-size texture, and one
// full-screen pass draws the filtered picture back over the swap chain.

// Shared with src/mods/filters.cpp (keep the two in step).
struct D3SceneFilters
{
    int look;
    float strength;
    float vignette, grain, fringe, crt, pixel;
    float tiltshift, ao, fog, outline;
    int upscale;
    float proj[4];
    int width, height;
    int colorblind;
};

const char * kFilterSource =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct V { float4 position [[position]]; float2 uv; };\n"
    "vertex V filter_vertex(uint id [[vertex_id]]) {\n"
    "    float2 p = float2((id << 1) & 2, id & 2);\n"
    "    V v; v.position = float4(p * 2.0 - 1.0, 0.0, 1.0); v.uv = float2(p.x, 1.0 - p.y); return v;\n"
    "}\n"
    // a: look, strength, vignette, grain; b: fringe, crt, pixel, tilt-shift;
    // c: ao, fog, outline, time; proj: _11, _22, _33 (signed), _43;
    // size: picture width, height, then the 3D picture's width and height in the depth buffer;
    // d: colour-blind mode (src/mods/filters.cpp's kColorblind), 1 when the picture is sRGB.
    "struct P { float4 a, b, c, proj, size, d; };\n"
    // Distance and view-space position from a depth value.
    "float dist(constant P & p, float d) { return p.proj.w / (d - p.proj.z); }\n"
    "float3 viewpos(constant P & p, float2 uv, float d) {\n"
    "    float t = dist(p, d);\n"
    "    return float3((uv.x * 2.0 - 1.0) * t / p.proj.x, (1.0 - uv.y * 2.0) * t / p.proj.y, t);\n"
    "}\n"
    "float depthat(depth2d<float> dt, constant P & p, float2 uv) {\n"
    "    uint2 ip = uint2(clamp(uv * p.size.zw, float2(0.0), p.size.zw - 1.0));\n"
    "    return dt.read(ip);\n"
    "}\n"
    "float noise(float2 q) { return fract(52.9829189 * fract(dot(q, float2(0.06711056, 0.00583715)))); }\n"
    // Ambient occlusion: the share of a hemisphere around each point (its normal from the
    // neighbouring depths) that nearby surfaces cover, from 12 samples on a spiral.
    "fragment float ao_fragment(V v [[stage_in]], depth2d<float> dt [[texture(1)]], constant P & p [[buffer(0)]]) {\n"
    "    float2 uv = (floor(v.uv * p.size.zw) + 0.5) / p.size.zw;\n"     // on a depth texel's centre (see ao.frag)
    "    float d = depthat(dt, p, uv);\n"
    "    if (d >= 0.99999) return 1.0;\n"
    "    float3 c = viewpos(p, uv, d);\n"
    "    float2 px = 1.0 / p.size.zw;\n"
    "    float3 r = viewpos(p, uv + float2(px.x, 0), depthat(dt, p, uv + float2(px.x, 0)));\n"
    "    float3 l = viewpos(p, uv - float2(px.x, 0), depthat(dt, p, uv - float2(px.x, 0)));\n"
    "    float3 u = viewpos(p, uv - float2(0, px.y), depthat(dt, p, uv - float2(0, px.y)));\n"
    "    float3 dn = viewpos(p, uv + float2(0, px.y), depthat(dt, p, uv + float2(0, px.y)));\n"
    "    float3 dx = abs(r.z - c.z) < abs(c.z - l.z) ? r - c : c - l;\n"
    "    float3 dy = abs(dn.z - c.z) < abs(c.z - u.z) ? dn - c : c - u;\n"
    "    float3 n = normalize(cross(dx, dy));\n"
    "    if (dot(n, -c) < 0.0) n = -n;\n"
    "    const float R = 8.0;\n"
    "    float rpx = clamp(R * p.proj.x * 0.5 * p.size.z / c.z, 6.0, 96.0);\n"
    "    float a0 = noise(v.position.xy) * 6.2831853;\n"
    "    float occ = 0.0;\n"
    "    for (int i = 0; i < 12; i++) {\n"
    "        float ang = a0 + float(i) * 2.3999632;\n"
    "        float rad = sqrt((float(i) + 0.5) / 12.0) * rpx;\n"
    "        float2 suv = uv + float2(cos(ang), sin(ang)) * rad * px;\n"
    "        float sd = depthat(dt, p, suv);\n"
    "        if (sd >= 0.99999) continue;\n"
    "        float3 w = viewpos(p, suv, sd) - c;\n"
    "        float len = length(w);\n"
    "        occ += max(0.0, dot(n, w / max(len, 1e-4)) - 0.15) * saturate(1.0 - len / R);\n"
    "    }\n"
    "    return pow(saturate(1.0 - occ / 12.0 * 3.0), 1.6);\n"
    "}\n"
    "float3 grade(float3 c, int look) {\n"
    "    float l = dot(c, float3(0.2126, 0.7152, 0.0722));\n"
    "    switch (look) {\n"
    "    case 1: c = mix(float3(l), c, 1.4); c = (c - 0.5) * 1.08 + 0.5; break;\n"
    "    case 2: c = mix(float3(l), c, 0.55) * float3(1.04, 1.0, 0.86); c = (c - 0.5) * 1.15 + 0.48; break;\n"
    "    case 3: c = float3((l - 0.5) * 1.35 + 0.5); break;\n"
    "    case 4: c = float3(dot(c, float3(0.393, 0.769, 0.189)), dot(c, float3(0.349, 0.686, 0.168)), dot(c, float3(0.272, 0.534, 0.131))); break;\n"
    "    case 5: c *= float3(1.08, 1.0, 0.88); break;\n"
    "    case 6: c *= float3(0.88, 0.98, 1.1); break;\n"
    "    case 7: { float3 o = select(1.0 - 2.0 * (1.0 - l) * (1.0 - c), 2.0 * l * c, float3(l) < 0.5);\n"
    "              c = mix(float3(l), mix(c, o, 0.7), 0.75); } break;\n"
    "    }\n"
    "    return saturate(c);\n"
    "}\n"
    // Colour-blind correction and simulation, as filter.frag has them (ported from
    // Blizzard-Shaders, BSD 3-Clause: src/gfx/vulkan/post/LICENSE-Blizzard-Shaders.txt).
    "float3 colorblind(float3 c, int mode) {\n"
    "    float3 r0 = float3(1.0, 0.0, 0.0), r1 = float3(0.0, 1.0, 0.0), r2 = float3(0.0, 0.0, 1.0);\n"
    "    switch (mode) {\n"
    "    case 1: r0 = float3(0.0, 2.02344, -2.52581); break;\n"
    "    case 2: r1 = float3(0.494207, 0.0, 1.24827); break;\n"
    "    case 3: r2 = float3(-0.395913, 0.801109, 0.0); break;\n"
    "    case 11: r0 = float3(0.567, 0.433, 0.0); r1 = float3(0.558, 0.442, 0.0); r2 = float3(0.0, 0.242, 0.758); break;\n"
    "    case 12: r0 = float3(0.817, 0.183, 0.0); r1 = float3(0.337, 0.667, 0.0); r2 = float3(0.0, 0.125, 0.875); break;\n"
    "    case 13: r0 = float3(0.625, 0.375, 0.0); r1 = float3(0.7, 0.3, 0.0); r2 = float3(0.0, 0.3, 0.7); break;\n"
    "    case 14: r0 = float3(0.8, 0.2, 0.0); r1 = float3(0.258, 0.742, 0.0); r2 = float3(0.0, 0.142, 0.858); break;\n"
    "    case 15: r0 = float3(0.95, 0.05, 0.0); r1 = float3(0.0, 0.433, 0.567); r2 = float3(0.0, 0.475, 0.525); break;\n"
    "    case 16: r0 = float3(0.967, 0.033, 0.0); r1 = float3(0.0, 0.733, 0.267); r2 = float3(0.0, 0.183, 0.817); break;\n"
    "    case 17: r0 = float3(0.299, 0.587, 0.114); r1 = r0; r2 = r0; break;\n"
    "    case 18: r0 = float3(0.618, 0.32, 0.062); r1 = float3(0.163, 0.775, 0.062); r2 = float3(0.163, 0.32, 0.516); break;\n"
    "    }\n"
    "    if (mode > 10) return saturate(float3(dot(r0, c), dot(r1, c), dot(r2, c)));\n"
    "    float3 lms = float3(dot(float3(17.8824005, 43.5161018, 4.119349956), c),\n"
    "                        dot(float3(3.455650091, 27.1553993, 3.867140055), c),\n"
    "                        dot(float3(0.0299565997, 0.184309006, 1.467090011), c));\n"
    "    float3 seen = float3(dot(r0, lms), dot(r1, lms), dot(r2, lms));\n"
    "    float3 sim = float3(dot(float3(0.0809444487, -0.130504414, 0.116721064), seen),\n"
    "                        dot(float3(-0.0102485335, 0.0540193282, -0.113614708), seen),\n"
    "                        dot(float3(-0.000365296932, -0.00412161462, 0.693511426), seen));\n"
    "    float3 lost = c - sim;\n"
    "    return saturate(c + float3(0.0, lost.r * 0.7 + lost.g, lost.r * 0.7 + lost.b));\n"
    "}\n"
    "fragment float4 filter_fragment(V v [[stage_in]], texture2d<float> t [[texture(0)]], depth2d<float> dt [[texture(1)]],\n"
    "                                texture2d<float> aot [[texture(2)]], constant P & p [[buffer(0)]]) {\n"
    "    constexpr sampler s(filter::linear, address::clamp_to_edge);\n"
    "    float2 size = p.size.xy, uv = v.uv;\n"
    "    if (p.b.z >= 2.0) uv = (floor(uv * size / p.b.z) + 0.5) * p.b.z / size;\n"
    "    float3 c;\n"
    "    float tilt = p.b.w * smoothstep(0.1, 0.45, abs(uv.y - 0.52));\n"
    "    if (tilt > 0.01) {\n"
    "        float rad = tilt * 0.012;\n"
    "        float2 asp = float2(size.y / size.x, 1.0);\n"
    "        c = float3(0.0);\n"
    "        for (int i = 0; i < 24; i++) {\n"
    "            float ang = float(i) * 2.3999632, r = sqrt((float(i) + 0.5) / 24.0) * rad;\n"
    "            c += t.sample(s, uv + float2(cos(ang), sin(ang)) * r * asp).rgb;\n"
    "        }\n"
    "        c /= 24.0;\n"
    "        c = mix(float3(dot(c, float3(0.2126, 0.7152, 0.0722))), c, 1.0 + 0.25 * p.b.w);\n"
    "    } else {\n"
    "        c = t.sample(s, uv).rgb;\n"
    "    }\n"
    "    if (p.b.x > 0.0) {\n"
    "        float2 off = (uv - 0.5) * p.b.x * 0.012;\n"
    "        c.r = t.sample(s, uv + off).r;\n"
    "        c.b = t.sample(s, uv - off).b;\n"
    "    }\n"
    "    bool depth = p.c.x > 0.0 || p.c.y > 0.0 || p.c.z > 0.0;\n"
    "    float d = depth ? depthat(dt, p, uv) : 1.0;\n"
    "    if (p.c.x > 0.0) {\n"
    "        float2 hp = 1.0 / float2(aot.get_width(), aot.get_height());\n"
    "        float ao = 0.0;\n"
    "        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) ao += aot.sample(s, uv + float2(x, y) * hp * 1.5).r;\n"
    "        c *= mix(1.0, ao / 9.0, p.c.x);\n"
    "        if (p.a.x > 99.5 && p.a.x < 100.5) return float4(float3(ao / 9.0), 1.0);\n"
    "    }\n"
    "    if (p.a.x > 100.5) return float4(float3(fract(dist(p, d) / 20.0)), 1.0);\n"
    "    if (p.c.z > 0.0 && d < 0.99999) {\n"
    "        float2 px = 1.0 / p.size.zw;\n"
    "        float t0 = dist(p, d), e = 0.0;\n"
    "        e = max(e, abs(dist(p, depthat(dt, p, uv + float2(px.x, 0))) - t0));\n"
    "        e = max(e, abs(dist(p, depthat(dt, p, uv - float2(px.x, 0))) - t0));\n"
    "        e = max(e, abs(dist(p, depthat(dt, p, uv + float2(0, px.y))) - t0));\n"
    "        e = max(e, abs(dist(p, depthat(dt, p, uv - float2(0, px.y))) - t0));\n"
    "        c *= 1.0 - p.c.z * 0.85 * smoothstep(0.015, 0.05, e / t0);\n"
    "    }\n"
    "    if (p.c.y > 0.0) {\n"
    "        float tc = dist(p, depthat(dt, p, float2(0.5, 0.5)));\n"
    "        float t0 = d < 0.99999 ? dist(p, d) : tc * 3.0;\n"
    "        float f = p.c.y * smoothstep(tc * 0.85, tc * 1.7, t0);\n"
    "        c = mix(c, float3(0.52, 0.55, 0.6), f * 0.85);\n"
    "    }\n"
    "    if (p.a.x > 0.0) c = mix(c, grade(c, int(p.a.x)), p.a.y);\n"
    "    if (p.a.z > 0.0) {\n"
    "        float r = length((v.uv - 0.5) * float2(size.x / size.y, 1.0)) / length(float2(size.x / size.y, 1.0) * 0.5);\n"
    "        c *= 1.0 - p.a.z * 0.85 * smoothstep(0.4, 1.0, r);\n"
    "    }\n"
    "    if (p.b.y > 0.0) {\n"
    "        float2 q = v.position.xy;\n"
    "        float line = 0.5 + 0.5 * cos(q.y * 2.0943951);\n"
    "        c *= 1.0 - p.b.y * 0.45 * (1.0 - line);\n"
    "        uint m = uint(q.x) % 3;\n"
    "        float3 mask = m == 0 ? float3(1.0, 0.75, 0.75) : m == 1 ? float3(0.75, 1.0, 0.75) : float3(0.75, 0.75, 1.0);\n"
    "        c *= mix(float3(1.0), mask, p.b.y * 0.5) * (1.0 + 0.2 * p.b.y);\n"
    "    }\n"
    "    if (p.a.w > 0.0) {\n"
    "        float n = noise(v.position.xy + fract(p.c.w * 7.31) * 512.0) - 0.5;\n"
    "        c += n * p.a.w * 0.16;\n"
    "    }\n"
    "    if (p.b.z >= 2.0) c = floor(c * 24.0 + 0.5) / 24.0;\n"
    "    if (p.d.x > 0.0) {\n"     // on the picture as stored (gamma-encoded), as the game's pass
    "        c = saturate(c);\n"
    "        if (p.d.y > 0.0) c = pow(c, float3(1.0 / 2.2));\n"
    "        c = colorblind(c, int(p.d.x));\n"
    "        if (p.d.y > 0.0) c = pow(c, float3(2.2));\n"
    "    }\n"
    "    return float4(saturate(c), 1.0);\n"
    "}\n";

double NowSeconds();

struct FilterGpu
{
    float a[4], b[4], c[4], proj[4], size[4], d[4];
};

id<MTLLibrary> g_filterLibrary;
NSMutableDictionary<NSNumber *, id<MTLRenderPipelineState>> * g_filterPipelines;
id<MTLRenderPipelineState> g_aoPipeline;
id<MTLTexture> g_aoTexture, g_noDepth;

id<MTLRenderPipelineState> FilterPipeline(NSString * fragment, MTLPixelFormat format)
{
    NSError * error = nil;
    if (!g_filterLibrary)
    {
        g_filterLibrary = [g_device newLibraryWithSource:@(kFilterSource) options:nil error:&error];
        if (!g_filterLibrary)
        {
            fprintf(stderr, "filters: could not build the filter shaders: %s\n", error.localizedDescription.UTF8String);
            return nil;
        }
    }
    MTLRenderPipelineDescriptor * p = [MTLRenderPipelineDescriptor new];
    p.vertexFunction = [g_filterLibrary newFunctionWithName:@"filter_vertex"];
    p.fragmentFunction = [g_filterLibrary newFunctionWithName:fragment];
    p.colorAttachments[0].pixelFormat = format;
    id<MTLRenderPipelineState> state = [g_device newRenderPipelineStateWithDescriptor:p error:&error];
    if (!state)
    {
        fprintf(stderr, "filters: could not build %s: %s\n", fragment.UTF8String, error.localizedDescription.UTF8String);
    }
    return state;
}

void SceneFilters(const D3SceneFilters & f)
{
    id<MTLTexture> color = Metal(g_color);
    id<MTLTexture> depth = Metal(g_depth) ? Metal(g_depth) : Metal(g_lastDepth);
    if (depth && (static_cast<int>(depth.width) < f.width || static_cast<int>(depth.height) < f.height))
    {
        depth = nil;        // not the scene's
    }
    static bool logged;
    if (!logged)
    {
        logged = true;
        fprintf(stderr, "filters: picture %lux%lu format %lu, depth %lux%lu format %lu\n",
                static_cast<unsigned long>(color.width), static_cast<unsigned long>(color.height),
                static_cast<unsigned long>(color.pixelFormat), static_cast<unsigned long>(depth.width),
                static_cast<unsigned long>(depth.height), static_cast<unsigned long>(depth.pixelFormat));
    }
    if (!color)
    {
        return;
    }
    g_color->msaaFresh = false;     // the picture changes under any multisampled one
    if (!g_filterPipelines)
    {
        g_filterPipelines = [NSMutableDictionary dictionary];
    }
    id<MTLRenderPipelineState> pipeline = g_filterPipelines[@(color.pixelFormat)];
    if (!pipeline)
    {
        pipeline = FilterPipeline(@"filter_fragment", color.pixelFormat);
        if (!pipeline)
        {
            return;
        }
        g_filterPipelines[@(color.pixelFormat)] = pipeline;
    }
    if (!g_noDepth)
    {
        MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float width:1 height:1 mipmapped:NO];
        d.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
        d.storageMode = MTLStorageModePrivate;
        g_noDepth = [g_device newTextureWithDescriptor:d];
        MTLRenderPassDescriptor * clear = [MTLRenderPassDescriptor renderPassDescriptor];
        clear.depthAttachment.texture = g_noDepth;
        clear.depthAttachment.loadAction = MTLLoadActionClear;
        clear.depthAttachment.clearDepth = 1.0;
        clear.depthAttachment.storeAction = MTLStoreActionStore;
        FlushClears();
        [[Commands() renderCommandEncoderWithDescriptor:clear] endEncoding];
    }
    const bool useDepth = depth && (f.ao > 0 || f.fog > 0 || f.outline > 0);
    FilterGpu gpu = {};
    gpu.a[0] = static_cast<float>(f.look);
    // D3_FILTER_DEBUG=ao shows the ambient occlusion alone, =depth the distance in bands of 20.
    static const char * debug = getenv("D3_FILTER_DEBUG");
    if (debug && strcmp(debug, "ao") == 0)
    {
        gpu.a[0] = 100;
    }
    else if (debug && strcmp(debug, "depth") == 0)
    {
        gpu.a[0] = 101;
    }
    gpu.a[1] = f.strength;
    gpu.a[2] = f.vignette;
    gpu.a[3] = f.grain;
    gpu.b[0] = f.fringe;
    gpu.b[1] = f.crt;
    gpu.b[2] = f.pixel;
    gpu.b[3] = f.tiltshift;
    gpu.c[0] = useDepth ? f.ao : 0;
    gpu.c[1] = useDepth ? f.fog : 0;
    gpu.c[2] = useDepth ? f.outline : 0;
    gpu.c[3] = static_cast<float>(fmod(NowSeconds(), 1000.0));
    memcpy(gpu.proj, f.proj, sizeof gpu.proj);
    gpu.size[0] = static_cast<float>(color.width);
    gpu.size[1] = static_cast<float>(color.height);
    gpu.size[2] = static_cast<float>(f.width > 0 ? f.width : (depth ? depth.width : color.width));
    gpu.size[3] = static_cast<float>(f.height > 0 ? f.height : (depth ? depth.height : color.height));
    gpu.d[0] = static_cast<float>(f.colorblind);
    gpu.d[1] = color.pixelFormat == MTLPixelFormatBGRA8Unorm_sRGB || color.pixelFormat == MTLPixelFormatRGBA8Unorm_sRGB ? 1.0f : 0.0f;
    id<MTLTexture> picture = CopyOfTarget(color);           // ends the game's pass
    id<MTLTexture> depthCopy = useDepth ? CopyOfDepth(depth) : g_noDepth;
    if (gpu.c[0] > 0)
    {
        const NSUInteger w = (color.width + 1) / 2, h = (color.height + 1) / 2;
        if (!g_aoTexture || g_aoTexture.width != w || g_aoTexture.height != h)
        {
            MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm width:w height:h mipmapped:NO];
            d.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
            d.storageMode = MTLStorageModePrivate;
            g_aoTexture = [g_device newTextureWithDescriptor:d];
        }
        if (!g_aoPipeline)
        {
            g_aoPipeline = FilterPipeline(@"ao_fragment", MTLPixelFormatR8Unorm);
        }
        if (g_aoPipeline)
        {
            MTLRenderPassDescriptor * d = [MTLRenderPassDescriptor renderPassDescriptor];
            d.colorAttachments[0].texture = g_aoTexture;
            d.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            d.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> pass = [Commands() renderCommandEncoderWithDescriptor:d];
            [pass setRenderPipelineState:g_aoPipeline];
            [pass setFragmentTexture:depthCopy atIndex:1];
            [pass setFragmentBytes:&gpu length:sizeof gpu atIndex:0];
            [pass drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            [pass endEncoding];
        }
        else
        {
            gpu.c[0] = 0;
        }
    }
    MTLRenderPassDescriptor * d = [MTLRenderPassDescriptor renderPassDescriptor];
    d.colorAttachments[0].texture = color;
    d.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    d.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> pass = [Commands() renderCommandEncoderWithDescriptor:d];
    [pass setRenderPipelineState:pipeline];
    [pass setFragmentTexture:picture atIndex:0];
    [pass setFragmentTexture:depthCopy atIndex:1];
    [pass setFragmentTexture:gpu.c[0] > 0 ? g_aoTexture : picture atIndex:2];
    [pass setFragmentBytes:&gpu length:sizeof gpu atIndex:0];
    [pass drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [pass endEncoding];
}

// MetalFX upscaling (the filters' "upscale"): the game's picture, HUD included, is scaled
// to the window's size by Apple's spatial upscaler instead of the present pass's bilinear
// stretch. Only when the window is larger than the picture.
std::atomic<int> g_upscale;
#if D3_METALFX
id<MTLFXSpatialScaler> g_scaler;
id<MTLTexture> g_upscaled;
#endif

id<MTLTexture> Upscaled(id<MTLTexture> source, NSUInteger width, NSUInteger height)
{
    if (!g_upscale || width <= source.width || height <= source.height)
    {
        return source;
    }
#if !D3_METALFX
    fprintf(stderr, "filters: MetalFX upscaling is not available here\n");
    g_upscale = 0;
    return source;
#else
    if (!g_scaler || g_scaler.inputWidth != source.width || g_scaler.inputHeight != source.height ||
        g_scaler.outputWidth != width || g_scaler.outputHeight != height || g_scaler.colorTextureFormat != source.pixelFormat)
    {
        MTLFXSpatialScalerDescriptor * d = [MTLFXSpatialScalerDescriptor new];
        d.inputWidth = source.width;
        d.inputHeight = source.height;
        d.outputWidth = width;
        d.outputHeight = height;
        d.colorTextureFormat = source.pixelFormat;
        d.outputTextureFormat = source.pixelFormat;
        d.colorProcessingMode = MTLFXSpatialScalerColorProcessingModePerceptual;
        g_scaler = [MTLFXSpatialScalerDescriptor supportsDevice:g_device] ? [d newSpatialScalerWithDevice:g_device] : nil;
        if (!g_scaler)
        {
            fprintf(stderr, "filters: MetalFX upscaling is not available on this Mac\n");
            g_upscale = 0;
            return source;
        }
        MTLTextureDescriptor * t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:source.pixelFormat width:width height:height mipmapped:NO];
        t.usage = g_scaler.outputTextureUsage | MTLTextureUsageShaderRead;
        t.storageMode = MTLStorageModePrivate;
        g_upscaled = [g_device newTextureWithDescriptor:t];
        fprintf(stderr, "filters: MetalFX upscaling %lux%lu to %lux%lu\n", static_cast<unsigned long>(source.width),
                static_cast<unsigned long>(source.height), static_cast<unsigned long>(width), static_cast<unsigned long>(height));
    }
    g_scaler.colorTexture = source;
    g_scaler.outputTexture = g_upscaled;
    g_scaler.inputContentWidth = source.width;
    g_scaler.inputContentHeight = source.height;
    [g_scaler encodeToCommandBuffer:Commands()];
    return g_upscaled;
#endif
}

// ---- temporal upscaling (the fsr3 setting): Apple's MetalFX temporal scaler ----
// src/mods/fsr3.cpp draws the 3D picture smaller, with the camera moved by a fraction of a
// pixel each frame, and calls d3_fsr3_upscale once the game has stretched it over the window
// texture. On Vulkan AMD's FSR 3 builds the full-size picture from it and the frames before;
// here MetalFX's temporal scaler does, from the same inputs. The motion vectors the game does
// not make come from the depth and the camera, as on Vulkan (src/gfx/vulkan/fsr3/inputs.comp,
// ported below): the ground and walls are right, the hero gets their own, and where neither the
// camera's guess nor "stayed still" fits the previous frame's depth the pixel is marked reactive
// (where this macOS's MetalFX takes a reactive mask).
//
// D3_METALFX_JITTER="<x>,<y>" and D3_METALFX_MOTION="<x>,<y>" scale the jitter and the motion
// vectors handed to MetalFX (1,1 by default; -1 flips one), for checking their signs.

const char * kTemporalInputsSource =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct C { float4x4 reproject; float4x4 hero; float4 a; float4 b; int4 c; float4 e; };\n"
    // a: jitter in clip units (x, y), near, far. b: the picture's width, height; the hero's move.
    // c: flags (1 previous frame there, 2 hero set). e: hero floor, mismatch threshold, most reactive.
    "static float Dist(float d, constant C & p) { float n = p.a.z, f = p.a.w; return n * f / max(f - d * (f - n), 1e-6); }\n"
    "kernel void temporal_inputs(depth2d<float, access::read> gameDepth [[texture(0)]],\n"
    "                            texture2d<float, access::read> previousDepth [[texture(1)]],\n"
    "                            texture2d<float, access::write> outDepth [[texture(2)]],\n"
    "                            texture2d<float, access::write> outMotion [[texture(3)]],\n"
    "                            texture2d<float, access::write> outReactive [[texture(4)]],\n"
    "                            constant C & p [[buffer(0)]], uint2 gid [[thread_position_in_grid]]) {\n"
    "    int2 size = int2(p.b.xy);\n"
    "    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;\n"
    "    float d = gameDepth.read(gid);\n"
    "    outDepth.write(float4(d), gid);\n"
    "    float2 uv = (float2(gid) + 0.5) / float2(size);\n"
    "    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0) - p.a.xy;\n"
    "    float2 here = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);\n"
    "    float4 prev = p.reproject * float4(ndc, d, 1.0);\n"
    "    float2 motion = float2(0.0);\n"
    "    float reactive = 0.0;\n"
    "    if (prev.w > 1e-6) {\n"
    "        float2 pn = prev.xy / prev.w;\n"
    "        float2 there = float2(pn.x * 0.5 + 0.5, 0.5 - pn.y * 0.5);\n"
    "        motion = there - here;\n"
    "        float z = Dist(d, p);\n"
    "        float4 h = p.hero * float4(ndc, d, 1.0);\n"
    "        float3 local = h.xyz / max(abs(h.w), 1e-6) * sign(h.w);\n"
    "        if ((p.c.x & 2) != 0 && d < 0.99999 && dot(local.xy, local.xy) <= 1.0 && local.z >= p.e.x && local.z <= 1.0) {\n"
    "            motion = p.b.zw;\n"
    "        } else if ((p.c.x & 1) != 0 && d < 0.99999) {\n"
    "            float expected = Dist(clamp(prev.z / prev.w, 0.0, 1.0), p);\n"
    "            uint2 at = uint2(clamp(int2(there * float2(size)), int2(0), size - 1));\n"
    "            float errCamera = abs(Dist(previousDepth.read(at).r, p) - expected) / max(expected, 1e-4);\n"
    "            float errStill = abs(Dist(previousDepth.read(gid).r, p) - z) / max(z, 1e-4);\n"
    "            float t = p.e.y;\n"
    "            float miss = smoothstep(t, 4.0 * t, errCamera);\n"
    "            if (errCamera > t && errStill <= t) { motion = float2(0.0); miss = 0.0; }\n"
    "            reactive = miss * p.e.z;\n"
    "        }\n"
    "    }\n"
    "    outMotion.write(float4(motion, 0.0, 0.0), gid);\n"
    "    outReactive.write(float4(reactive), gid);\n"
    "}\n"
    // MetalFX's colour and depth: the part of the game's targets the 3D picture was drawn in,
    // copied into textures of exactly the size MetalFX takes (its inputs must all be one size).
    "struct CopyV { float4 position [[position]]; };\n"
    "vertex CopyV copy_vertex(uint id [[vertex_id]]) {\n"
    "    float2 p = float2((id << 1) & 2, id & 2);\n"
    "    CopyV v; v.position = float4(p * 2.0 - 1.0, 0.0, 1.0); return v;\n"
    "}\n"
    "struct CopyOut { float4 color [[color(0)]]; float depth [[depth(any)]]; };\n"
    "fragment CopyOut copy_fragment(CopyV in [[stage_in]], texture2d<float, access::read> color [[texture(0)]],\n"
    "                               depth2d<float, access::read> depth [[texture(1)]]) {\n"
    "    uint2 at = uint2(in.position.xy);\n"
    "    CopyOut o; o.color = color.read(at); o.depth = depth.read(at); return o;\n"
    "}\n";

struct TemporalConstants {
    float reproject[16];
    float hero[16];
    float a[4], b[4];
    int32_t c[4];
    float e[4];
};

// Shared with src/mods/fsr3.cpp (keep the two in step).
struct D3Fsr3Frame
{
    const void * color;         // NVN textures: the 3D picture (drawn at 0, 0) and its depth
    const void * depth;
    int renderWidth, renderHeight;
    float jitter[2];            // render pixels, x right and y down
    float reproject[16];        // column-major: this frame's unjittered clip position to the last frame's
    float nearPlane, farPlane, fovY, deltaMs;
    int reset;
    int hero;
    float heroLocal[16];
    float heroFloor;
    float heroMotion[2];
    int maxRenderWidth, maxRenderHeight;
};

bool g_temporalPossible;        // this Mac's MetalFX has the temporal scaler (set at start)
#if D3_METALFX
id<MTLFXTemporalScaler> g_temporal API_AVAILABLE(macos(13.0), ios(16.0));
id<MTLComputePipelineState> g_temporalInputs;
id<MTLRenderPipelineState> g_temporalCopy;
id<MTLDepthStencilState> g_temporalCopyDepth;
id<MTLTexture> g_temporalMotion, g_temporalReactive, g_temporalDepth[2], g_temporalOut;
id<MTLTexture> g_temporalColorIn, g_temporalDepthIn;      // MetalFX's colour and depth, copied (copy_fragment)
int g_temporalParity;
bool g_temporalHavePrevious;
bool g_temporalReactiveOn;      // the scaler takes the reactive mask

void ReadPair(const char * name, float out[2])
{
    out[0] = out[1] = 1.0f;
    if (const char * v = getenv(name))
    {
        sscanf(v, "%f,%f", &out[0], &out[1]);
    }
}

id<MTLTexture> TemporalTexture(MTLPixelFormat format, NSUInteger w, NSUInteger h, MTLTextureUsage usage)
{
    MTLTextureDescriptor * d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:w height:h mipmapped:NO];
    d.usage = usage;
    d.storageMode = MTLStorageModePrivate;
    return [g_device newTextureWithDescriptor:d];
}

int TemporalUpscale(const D3Fsr3Frame & frame)
{
    if (@available(macOS 13.0, iOS 16.0, *))
    {
        id<MTLTexture> target = Metal(g_color);
        id<MTLTexture> color = Metal(static_cast<const TextureState *>(frame.color));
        id<MTLTexture> depth = Metal(static_cast<const TextureState *>(frame.depth));
        const bool depthOk = depth && (depth.pixelFormat == MTLPixelFormatDepth32Float || depth.pixelFormat == MTLPixelFormatDepth32Float_Stencil8 ||
                                       depth.pixelFormat == MTLPixelFormatDepth16Unorm);
        if (!g_temporalPossible || !target || !color || !depthOk || color == target || frame.renderWidth < 16 || frame.renderHeight < 16 ||
            static_cast<NSUInteger>(frame.maxRenderWidth) > color.width || static_cast<NSUInteger>(frame.maxRenderHeight) > color.height)
        {
            static bool s_logged;
            if (!s_logged)
            {
                s_logged = true;
                fprintf(stderr, "metalfx: nothing to upscale (target %p, colour %p, depth %p format %d)\n", (__bridge void *)target,
                        (__bridge void *)color, (__bridge void *)depth, depth ? static_cast<int>(depth.pixelFormat) : 0);
            }
            return 0;
        }
        const NSUInteger inW = static_cast<NSUInteger>(std::max(frame.maxRenderWidth, frame.renderWidth));
        const NSUInteger inH = static_cast<NSUInteger>(std::max(frame.maxRenderHeight, frame.renderHeight));
        const NSUInteger outW = target.width, outH = target.height;
        bool reset = frame.reset != 0;
        if (!g_temporal || g_temporal.inputWidth != inW || g_temporal.inputHeight != inH || g_temporal.outputWidth != outW ||
            g_temporal.outputHeight != outH || g_temporal.outputTextureFormat != target.pixelFormat)
        {
            g_temporal = nil;
            MTLFXTemporalScalerDescriptor * d = [MTLFXTemporalScalerDescriptor new];
            d.inputWidth = inW;
            d.inputHeight = inH;
            d.outputWidth = outW;
            d.outputHeight = outH;
            d.colorTextureFormat = MTLPixelFormatRGBA16Float;
            d.depthTextureFormat = MTLPixelFormatDepth32Float;
            d.motionTextureFormat = MTLPixelFormatRG16Float;
            d.outputTextureFormat = target.pixelFormat;
            d.autoExposureEnabled = NO;
            if (@available(macOS 14.0, iOS 17.0, *))
            {
                // Dynamic resolution moves the render size below its largest from frame to frame.
                d.inputContentPropertiesEnabled = YES;
                d.inputContentMinScale = std::max(1.0f, [MTLFXTemporalScalerDescriptor supportedInputContentMinScaleForDevice:g_device]);
                d.inputContentMaxScale = std::min(4.0f, [MTLFXTemporalScalerDescriptor supportedInputContentMaxScaleForDevice:g_device]);
            }
            g_temporalReactiveOn = false;
#if defined(__MAC_15_0) || defined(__IPHONE_18_0)
            if (@available(macOS 15.0, iOS 18.0, *))
            {
                d.reactiveMaskTextureEnabled = YES;
                d.reactiveMaskTextureFormat = MTLPixelFormatR8Unorm;
                g_temporalReactiveOn = true;
            }
#endif
            g_temporal = [d newTemporalScalerWithDevice:g_device];
            if (!g_temporal)
            {
                fprintf(stderr, "metalfx: no temporal scaler for %lux%lu to %lux%lu (colour format %d, depth format %d); the picture is stretched\n",
                        static_cast<unsigned long>(inW), static_cast<unsigned long>(inH), static_cast<unsigned long>(outW),
                        static_cast<unsigned long>(outH), static_cast<int>(color.pixelFormat), static_cast<int>(depth.pixelFormat));
                g_temporalPossible = false;
                return 0;
            }
            const MTLTextureUsage rw = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
            g_temporalMotion = TemporalTexture(MTLPixelFormatRG16Float, inW, inH, rw | g_temporal.motionTextureUsage);
            g_temporalReactive = TemporalTexture(MTLPixelFormatR8Unorm, inW, inH, rw);
            g_temporalDepth[0] = TemporalTexture(MTLPixelFormatR32Float, inW, inH, rw);
            g_temporalDepth[1] = TemporalTexture(MTLPixelFormatR32Float, inW, inH, rw);
            g_temporalOut = TemporalTexture(target.pixelFormat, outW, outH, g_temporal.outputTextureUsage | MTLTextureUsageShaderRead);
            g_temporalColorIn = TemporalTexture(MTLPixelFormatRGBA16Float, inW, inH,
                                                MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead | g_temporal.colorTextureUsage);
            g_temporalDepthIn = TemporalTexture(MTLPixelFormatDepth32Float, inW, inH,
                                                MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead | g_temporal.depthTextureUsage);
            g_temporalHavePrevious = false;
            reset = true;
            fprintf(stderr, "metalfx: temporal upscaling up to %lux%lu to %lux%lu (colour format %d, depth format %d%s)\n",
                    static_cast<unsigned long>(inW), static_cast<unsigned long>(inH), static_cast<unsigned long>(outW),
                    static_cast<unsigned long>(outH), static_cast<int>(color.pixelFormat), static_cast<int>(depth.pixelFormat),
                    g_temporalReactiveOn ? ", reactive mask" : "");
        }
        if (!g_temporalInputs)
        {
            NSError * error = nil;
            id<MTLLibrary> library = [g_device newLibraryWithSource:@(kTemporalInputsSource) options:nil error:&error];
            id<MTLFunction> fn = [library newFunctionWithName:@"temporal_inputs"];
            g_temporalInputs = fn ? [g_device newComputePipelineStateWithFunction:fn error:&error] : nil;
            MTLRenderPipelineDescriptor * cp = [MTLRenderPipelineDescriptor new];
            cp.vertexFunction = [library newFunctionWithName:@"copy_vertex"];
            cp.fragmentFunction = [library newFunctionWithName:@"copy_fragment"];
            cp.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
            cp.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
            g_temporalCopy = g_temporalInputs ? [g_device newRenderPipelineStateWithDescriptor:cp error:&error] : nil;
            MTLDepthStencilDescriptor * always = [MTLDepthStencilDescriptor new];
            always.depthCompareFunction = MTLCompareFunctionAlways;
            always.depthWriteEnabled = YES;
            g_temporalCopyDepth = [g_device newDepthStencilStateWithDescriptor:always];
            if (!g_temporalInputs || !g_temporalCopy)
            {
                fprintf(stderr, "metalfx: the motion vector pass did not build: %s\n", error.localizedDescription.UTF8String);
                g_temporalPossible = false;
                return 0;
            }
        }
        FlushClears();
        EndPass();
        if (reset)
        {
            g_temporalHavePrevious = false;
        }
        static float s_jitterSign[2], s_motionSign[2];
        static bool s_read;
        if (!s_read)
        {
            s_read = true;
            ReadPair("D3_METALFX_JITTER", s_jitterSign);
            ReadPair("D3_METALFX_MOTION", s_motionSign);
        }
        static float s_threshold = getenv("D3_FSR3_THRESHOLD") ? static_cast<float>(atof(getenv("D3_FSR3_THRESHOLD"))) : 0.02f;
        static float s_reactive = getenv("D3_FSR3_REACTIVE") ? static_cast<float>(atof(getenv("D3_FSR3_REACTIVE"))) : 0.8f;

        // The motion vectors, the reactive mask and a copy of the depth for the next frame.
        TemporalConstants k = {};
        memcpy(k.reproject, frame.reproject, sizeof k.reproject);
        memcpy(k.hero, frame.heroLocal, sizeof k.hero);
        k.a[0] = 2.0f * frame.jitter[0] / static_cast<float>(frame.renderWidth);
        k.a[1] = -2.0f * frame.jitter[1] / static_cast<float>(frame.renderHeight);
        k.a[2] = frame.nearPlane;
        k.a[3] = frame.farPlane;
        k.b[0] = static_cast<float>(frame.renderWidth);
        k.b[1] = static_cast<float>(frame.renderHeight);
        k.b[2] = frame.heroMotion[0];
        k.b[3] = frame.heroMotion[1];
        k.c[0] = (g_temporalHavePrevious ? 1 : 0) | (frame.hero ? 2 : 0);
        k.e[0] = frame.heroFloor;
        k.e[1] = s_threshold;
        k.e[2] = s_reactive;
        id<MTLTexture> previous = g_temporalDepth[g_temporalParity ^ 1];
        id<MTLTexture> current = g_temporalDepth[g_temporalParity];
        g_temporalParity ^= 1;
        id<MTLComputeCommandEncoder> compute = [Commands() computeCommandEncoder];
        [compute setComputePipelineState:g_temporalInputs];
        [compute setTexture:depth atIndex:0];
        [compute setTexture:previous atIndex:1];
        [compute setTexture:current atIndex:2];
        [compute setTexture:g_temporalMotion atIndex:3];
        [compute setTexture:g_temporalReactive atIndex:4];
        [compute setBytes:&k length:sizeof k atIndex:0];
        [compute dispatchThreadgroups:MTLSizeMake((static_cast<NSUInteger>(frame.renderWidth) + 7) / 8, (static_cast<NSUInteger>(frame.renderHeight) + 7) / 8, 1)
                threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
        [compute endEncoding];
        g_temporalHavePrevious = true;

        MTLRenderPassDescriptor * copy = [MTLRenderPassDescriptor renderPassDescriptor];
        copy.colorAttachments[0].texture = g_temporalColorIn;
        copy.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        copy.colorAttachments[0].storeAction = MTLStoreActionStore;
        copy.depthAttachment.texture = g_temporalDepthIn;
        copy.depthAttachment.loadAction = MTLLoadActionDontCare;
        copy.depthAttachment.storeAction = MTLStoreActionStore;
        id<MTLRenderCommandEncoder> copier = [Commands() renderCommandEncoderWithDescriptor:copy];
        [copier setViewport:(MTLViewport){0.0, 0.0, static_cast<double>(frame.renderWidth), static_cast<double>(frame.renderHeight), 0.0, 1.0}];
        [copier setRenderPipelineState:g_temporalCopy];
        [copier setDepthStencilState:g_temporalCopyDepth];
        [copier setFragmentTexture:color atIndex:0];
        [copier setFragmentTexture:depth atIndex:1];
        [copier drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [copier endEncoding];

        g_temporal.colorTexture = g_temporalColorIn;
        g_temporal.depthTexture = g_temporalDepthIn;
        g_temporal.motionTexture = g_temporalMotion;
        g_temporal.outputTexture = g_temporalOut;
        g_temporal.inputContentWidth = static_cast<NSUInteger>(frame.renderWidth);
        g_temporal.inputContentHeight = static_cast<NSUInteger>(frame.renderHeight);
        g_temporal.jitterOffsetX = frame.jitter[0] * s_jitterSign[0];
        g_temporal.jitterOffsetY = frame.jitter[1] * s_jitterSign[1];
        // inputs' motion is in units of the picture (0 to 1); MetalFX wants pixels.
        g_temporal.motionVectorScaleX = static_cast<float>(frame.renderWidth) * s_motionSign[0];
        g_temporal.motionVectorScaleY = static_cast<float>(frame.renderHeight) * s_motionSign[1];
        g_temporal.reset = reset;
        g_temporal.depthReversed = NO;
#if defined(__MAC_15_0) || defined(__IPHONE_18_0)
        if (@available(macOS 15.0, iOS 18.0, *))
        {
            if (g_temporalReactiveOn)
            {
                g_temporal.reactiveMaskTexture = g_temporalReactive;
            }
        }
#endif
        [g_temporal encodeToCommandBuffer:Commands()];
        // Held until the GPU has finished this frame: the scaler and its textures (made again
        // when the size changes), in case MetalFX's own commands don't hold them. MetalFX is never
        // given the game's own textures.
        std::vector<id> & keep = Cur().keep;
        keep.push_back(g_temporal);
        keep.push_back(g_temporalColorIn);
        keep.push_back(g_temporalDepthIn);
        keep.push_back(g_temporalMotion);
        keep.push_back(g_temporalReactive);
        keep.push_back(g_temporalOut);
        g_color->msaaFresh = false;     // the picture changes under any multisampled one
        id<MTLBlitCommandEncoder> blit = [Commands() blitCommandEncoder];
        [blit copyFromTexture:g_temporalOut sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
                   sourceSize:MTLSizeMake(outW, outH, 1)
                    toTexture:target destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
        [blit endEncoding];
        static int s_logged[4];
        const int now[4] = {frame.renderWidth, frame.renderHeight, static_cast<int>(outW), static_cast<int>(outH)};
        if (memcmp(now, s_logged, sizeof now) != 0)
        {
            memcpy(s_logged, now, sizeof now);
            fprintf(stderr, "metalfx: 3D picture %dx%d to %dx%d\n", now[0], now[1], now[2], now[3]);
        }
        return 1;
    }
    return 0;
}
#endif

// ---- presenting ----

const char * kPresentSource =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct V { float4 position [[position]]; float2 uv; };\n"
    "vertex V present_vertex(uint id [[vertex_id]]) {\n"
    "    float2 p = float2((id << 1) & 2, id & 2);\n"
    "    V v; v.position = float4(p * 2.0 - 1.0, 0.0, 1.0); v.uv = float2(p.x, 1.0 - p.y); return v;\n"
    "}\n"
    // The frame-rate counter (FpsOverlay below): a line of 3x5-pixel characters drawn
    // over a darkened box in the window's top-left corner. Each glyph is 15 bits, its top
    // row first; the order is "0123456789. FPSGUMC".
    "struct Overlay { uint count; uint scale; uint code[40]; float sharpen; uint ox; uint oy; };\n"
    "constant uint kGlyphs[19] = { 31599, 11415, 29671, 29647, 23497, 31183, 31215, 29257, 31727, 31695,\n"
    "                              2, 0, 31140, 31716, 31183, 31087, 23407, 24557, 31015 };\n"
    "fragment float4 present_fragment(V v [[stage_in]], texture2d<float> t [[texture(0)]],\n"
    "                                 constant Overlay & o [[buffer(0)]]) {\n"
    "    constexpr sampler s(filter::linear);\n"
    "    float3 c = t.sample(s, v.uv).rgb;\n"
    // The Graphics mod's Sharpen: an unsharp mask over the four nearest source pixels,
    // held within their range so edges get no bright or dark halo.
    "    if (o.sharpen > 0.0) {\n"
    "        float2 d = 1.0 / float2(t.get_width(), t.get_height());\n"
    "        float3 n = t.sample(s, v.uv + float2(0, -d.y)).rgb, so = t.sample(s, v.uv + float2(0, d.y)).rgb;\n"
    "        float3 e = t.sample(s, v.uv + float2(d.x, 0)).rgb, w = t.sample(s, v.uv + float2(-d.x, 0)).rgb;\n"
    "        float3 lo = min(c, min(min(n, so), min(e, w))), hi = max(c, max(max(n, so), max(e, w)));\n"
    "        c = clamp(c + o.sharpen * (4.0 * c - n - so - e - w) * 0.25, lo, hi);\n"
    "    }\n"
    "    if (o.count > 0) {\n"
    "        uint2 p = uint2(v.position.xy) - uint2(o.ox, o.oy);\n"
    "        uint pad = 2 * o.scale;\n"
    "        if (p.x < 2 * pad + o.count * 4 * o.scale && p.y < 2 * pad + 5 * o.scale) {\n"
    "            c *= 0.3;\n"
    "            if (p.x >= pad && p.y >= pad) {\n"
    "                uint gx = (p.x - pad) / o.scale, gy = (p.y - pad) / o.scale;\n"
    "                uint ch = gx / 4, col = gx % 4;\n"
    "                if (ch < o.count && col < 3 && gy < 5 && ((kGlyphs[o.code[ch]] >> (14 - (gy * 3 + col))) & 1))\n"
    "                    c = float3(1.0, 0.85, 0.3);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    return float4(c, 1.0);\n"
    "}\n";

// The on-screen controls (src/host/touch.cpp): translucent circles with 3x5-pixel labels,
// drawn over the whole drawable (black bars included) after the picture, blended.
// kTouchGlyphs is "ABXYLRZ+-^v<>" in the frame-rate counter's glyph format.
const char * kTouchSource =
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "struct V { float4 position [[position]]; };\n"
    "vertex V touch_vertex(uint id [[vertex_id]]) {\n"
    "    float2 p = float2((id << 1) & 2, id & 2);\n"
    "    V v; v.position = float4(p * 2.0 - 1.0, 0.0, 1.0); return v;\n"
    "}\n"
    "struct Circle { float x, y, r; uint label; uint pressed; uint kind; };\n"
    "struct Touch { uint count; float alpha; uint labels; float pad; Circle c[40]; };\n"
    "fragment float4 touch_fragment(V v [[stage_in]], constant Touch & t [[buffer(0)]],\n"
    "                               texture2d<float> font [[texture(0)]]) {\n"
    "    constexpr sampler linear(filter::linear, address::clamp_to_edge);\n"
    "    float2 p = v.position.xy;\n"
    "    float4 out = float4(0.0);\n"
    "    for (uint i = 0; i < t.count; i++) {\n"
    "        Circle c = t.c[i];\n"
    "        if (c.kind >= 3u) {\n"
    "            float l = c.kind == 3u ? abs(p.y - c.y) : abs(p.x - c.x);\n"
    "            float4 g = float4(0.4, 0.85, 1.0, 0.9 * clamp(1.5 - l, 0.0, 1.0));\n"
    "            out = g.a > out.a ? g : out;\n"
    "            continue;\n"
    "        }\n"
    "        float d = distance(p, float2(c.x, c.y));\n"
    "        if (d > c.r + 2.0) continue;\n"
    "        float edge = clamp(c.r - d + 0.5, 0.0, 1.0);\n"
    "        float width = max(c.r * 0.05, 1.5);\n"
    "        float ring = c.kind == 2u ? 0.0 : clamp(width * 0.5 + 0.5 - abs(d - (c.r - width * 0.5)), 0.0, 1.0);\n"
    "        float4 fill = c.kind == 2u ? float4(1.0, 1.0, 1.0, c.pressed != 0u ? 0.75 : 0.45)\n"
    "                    : c.kind == 1u ? (c.pressed != 0u ? float4(1.0, 1.0, 1.0, 0.25) : float4(0.0, 0.0, 0.0, 0.3))\n"
    "                    : (c.pressed != 0u ? float4(1.0, 1.0, 1.0, 0.6) : float4(0.0, 0.0, 0.0, 0.35));\n"
    "        float4 col = float4(fill.rgb, fill.a * edge);\n"
    "        col = mix(col, float4(1.0, 1.0, 1.0, 0.7), ring);\n"
    "        if (c.label != 0u && t.labels != 0u) {\n"
    "            float2 q = (p - float2(c.x, c.y)) / (c.r * 1.6) + 0.5;\n"
    "            if (all(q >= 0.0) && all(q <= 1.0)) {\n"
    "                float g = font.sample(linear, float2((float(c.label - 1u) + q.x) / float(t.labels), q.y)).r;\n"
    "                float3 ink = c.pressed != 0u ? float3(0.0) : float3(1.0);\n"
    "                col = mix(col, float4(ink, 0.95), g);\n"
    "            }\n"
    "        }\n"
    "        out = col.a > out.a ? col : out;\n"
    "    }\n"
    "    return float4(out.rgb, out.a * t.alpha);\n"
    "}\n";

struct TouchCircleGpu { float x, y, r; uint32_t label, pressed, kind; };
struct TouchGpu { uint32_t count; float alpha; uint32_t labels; float pad; TouchCircleGpu c[40]; };

// The controls' labels (D3_TOUCH_LABEL_*, in order), drawn once with the system's font into
// one row of square cells of a single-channel texture, which the shader samples smoothly.
id<MTLTexture> g_touchFont;
const int kTouchCell = 128;
void MakeTouchFont()
{
    static const char * const kLabels[D3_TOUCH_LABELS - 1] = {
        "A", "B", "X", "Y", "L", "R", "ZL", "ZR", "+", "\u2212", "\u25B2", "\u25BC", "\u25C0", "\u25B6",
        "\u2699\uFE0E", "Done", "Reset", "\u25D0",
        "Sens 1", "Sens 2", "Sens 3", "Sens 4", "Sens 5", "Dead 1", "Dead 2", "Dead 3", "Dead 4",
        "Undo"};
    const int count = D3_TOUCH_LABELS - 1, width = kTouchCell * count;
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * kTouchCell);
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef cg = CGBitmapContextCreate(pixels.data(), width, kTouchCell, 8, width, gray, kCGImageAlphaNone);
    CGColorSpaceRelease(gray);
    if (!cg)
    {
        return;
    }
    CGContextSetGrayFillColor(cg, 1.0, 1.0);
    for (int i = 0; i < count; i++)
    {
        NSString * text = [NSString stringWithUTF8String:kLabels[i]];
        const bool symbol = i >= 10 && i <= 14;
        // The size for the label, made smaller until it fits its cell.
        CTLineRef line = nullptr;
        CGRect bounds = CGRectZero;
        for (CGFloat size = symbol ? 60.0 : (text.length > 1 ? 56.0 : 70.0); size >= 12.0; size -= 4.0)
        {
            CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, size, nullptr);
            NSDictionary * attributes = @{(__bridge NSString *)kCTFontAttributeName: (__bridge id)font,
                                          (__bridge NSString *)kCTForegroundColorFromContextAttributeName: @YES};
            if (line)
            {
                CFRelease(line);
            }
            line = CTLineCreateWithAttributedString(
                (__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:text attributes:attributes]);
            CFRelease(font);
            bounds = CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds);
            if (bounds.size.width <= kTouchCell * 0.8)
            {
                break;
            }
        }
        CGContextSetTextPosition(cg, i * kTouchCell + (kTouchCell - bounds.size.width) * 0.5 - bounds.origin.x,
                                 (kTouchCell - bounds.size.height) * 0.5 - bounds.origin.y);
        CTLineDraw(line, cg);
        CFRelease(line);
    }
    CGContextRelease(cg);
    MTLTextureDescriptor * desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
                                                                                     width:width height:kTouchCell mipmapped:NO];
    g_touchFont = [g_device newTextureWithDescriptor:desc];
    [g_touchFont replaceRegion:MTLRegionMake2D(0, 0, width, kTouchCell) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:width];
}
id<MTLRenderPipelineState> g_touchPipeline;

// Draws the on-screen controls over the whole drawable, if they are shown.
void DrawTouch(id<MTLRenderCommandEncoder> pass, NSUInteger width, NSUInteger height)
{
    d3_touch_circle circles[40];
    float alpha = 0;
    const int n = d3_touch_overlay(circles, 40, &alpha);
    if (n <= 0 || !g_touchPipeline)
    {
        return;
    }
    TouchGpu t = {};
    t.count = static_cast<uint32_t>(n);
    t.alpha = alpha;
    t.labels = g_touchFont ? D3_TOUCH_LABELS - 1 : 0;
    for (int i = 0; i < n; i++)
    {
        t.c[i] = {circles[i].x * width, circles[i].y * height, circles[i].r * height, static_cast<uint32_t>(circles[i].label),
                  static_cast<uint32_t>(circles[i].pressed), static_cast<uint32_t>(circles[i].kind)};
    }
    [pass setViewport:(MTLViewport){0.0, 0.0, static_cast<double>(width), static_cast<double>(height), 0.0, 1.0}];
    [pass setRenderPipelineState:g_touchPipeline];
    [pass setFragmentBytes:&t length:sizeof t atIndex:0];
    [pass setFragmentTexture:g_touchFont atIndex:0];
    [pass drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
}

// The overlay menu (src/host/overlay.cpp), with Dear ImGui's Metal backend, set up the first
// time the menu opens; drawn last, over the whole drawable.
void DrawOverlay(MTLRenderPassDescriptor * d, id<MTLRenderCommandEncoder> pass, NSUInteger width, NSUInteger height)
{
#ifdef D3_OVERLAY
    static bool s_ready, s_failed;
    if (d3_overlay_is_open() && !s_ready && !s_failed)
    {
        d3_overlay_context();
        s_ready = ImGui_ImplMetal_Init(g_device);
        s_failed = !s_ready;
        fprintf(stderr, s_ready ? "metal: overlay menu ready (Dear ImGui %s)\n" : "metal: the overlay menu cannot be drawn (ImGui %s)\n",
                IMGUI_VERSION);
    }
    if (d3_overlay_is_open() && !s_ready)
    {
        d3_overlay_toggle();  // it cannot be drawn, so it must not hold the input either
    }
    if (!d3_overlay_is_open())
    {
        d3_overlay_frame(0, 0);  // lets go of held keys while closed
        return;
    }
    ImGui_ImplMetal_NewFrame(d);
    if (d3_overlay_frame(static_cast<int>(width), static_cast<int>(height)))
    {
        ImGui_ImplMetal_RenderDrawData(ImGui::GetDrawData(), Commands(), pass);
    }
#else
    (void)d, (void)pass, (void)width, (void)height;
#endif
}

// The fps setting (D3_MOD_FPS; D3_FPS=1 or 0 when starting the game overrides it): frames per second,
// the time per frame, and how much of it the game's own work (CPU) and the GPU took,
// averaged over half a second. Also printed every ten seconds.
struct FpsOverlay
{
    uint32_t count;
    uint32_t scale;
    uint32_t code[40];
    float sharpen;      // the Graphics mod's Sharpen strength; 0 for none
    uint32_t ox, oy;    // the picture's top-left corner in the drawable (letterboxing)
};

double NowSeconds()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

bool FpsShown()
{
    static const char * env = getenv("D3_FPS");
    return env ? atoi(env) != 0 : d3_mod_on("fps") != 0;
}

// Times one frame: called as the frame is presented (cpu: seconds since the last frame's
// present returned; gpu: the last frame's GPU time). Fills the overlay's text.
void FpsUpdate(FpsOverlay & overlay, double cpu, double gpu, unsigned height)
{
    static double windowStart = 0, frames = 0, cpuSum = 0, gpuSum = 0, lastLog = 0;
    static char text[41] = "";
    double now = NowSeconds();
    if (windowStart == 0)
    {
        windowStart = lastLog = now;
    }
    frames++;
    cpuSum += cpu;
    gpuSum += gpu;
    if (now - windowStart >= 0.5)
    {
        double span = now - windowStart;
        snprintf(text, sizeof text, "%.0f FPS %.1f MS CPU %.1f GPU %.1f", frames / span, 1000 * span / frames,
                 1000 * cpuSum / frames, 1000 * gpuSum / frames);
        if (now - lastLog >= 10)
        {
            fprintf(stderr, "fps: %s\n", text);
            lastLog = now;
        }
        windowStart = now;
        frames = cpuSum = gpuSum = 0;
    }
    static const char kOrder[] = "0123456789. FPSGUMC";
    overlay.count = 0;
    for (const char * c = text; *c && overlay.count < 40; c++)
    {
        const char * at = strchr(kOrder, *c);
        overlay.code[overlay.count++] = at ? static_cast<uint32_t>(at - kOrder) : 11;
    }
    overlay.scale = height / 300 > 2 ? height / 300 : 2;
}

void EncodePng(NSData * data, NSUInteger w, NSUInteger h, const char * path, unsigned frame);

void SaveScreenshot(id<MTLTexture> texture, const char * path, bool background = false)
{
    NSUInteger w = texture.width, h = texture.height;
    NSMutableData * data = [NSMutableData dataWithLength:w * h * 4];
    [texture getBytes:data.mutableBytes bytesPerRow:w * 4 fromRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0];
    if (texture.pixelFormat == MTLPixelFormatBGRA8Unorm || texture.pixelFormat == MTLPixelFormatBGRA8Unorm_sRGB)
    {
        uint8_t * p = static_cast<uint8_t *>(data.mutableBytes);
        for (NSUInteger i = 0; i < w * h; i++)
        {
            uint8_t b = p[i * 4];
            p[i * 4] = p[i * 4 + 2];
            p[i * 4 + 2] = b;
        }
    }
    if (background)
    {
        // A run of frames (D3_SCREENSHOT_FRAME listing many) is encoded off the render
        // thread, so the game keeps its pace while they are saved.
        std::string copy = path;
        unsigned frame = g_frame;
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
            EncodePng(data, w, h, copy.c_str(), frame);
        });
        return;
    }
    EncodePng(data, w, h, path, g_frame);
}

void EncodePng(NSData * data, NSUInteger w, NSUInteger h, const char * path, unsigned frame)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    CGImageRef image = CGImageCreate(w, h, 8, 32, w * 4, space, kCGImageAlphaNoneSkipLast | kCGBitmapByteOrderDefault, provider, nullptr,
                                     false, kCGRenderingIntentDefault);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8 *>(path), strlen(path), false);
    CGImageDestinationRef dest = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
    if (dest)
    {
        CGImageDestinationAddImage(dest, image, nullptr);
        CGImageDestinationFinalize(dest);
        CFRelease(dest);
        fprintf(stderr, "metal: frame %u saved to %s (%lux%lu)\n", frame, path, static_cast<unsigned long>(w), static_cast<unsigned long>(h));
    }
    CFRelease(url);
    CGImageRelease(image);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
}

// Whether D3_SCREENSHOT_FRAME lists the frame being presented (it is then waited for).
bool ScreenshotDue()
{
    static const char * frames = getenv("D3_SCREENSHOT_FRAME") ? getenv("D3_SCREENSHOT_FRAME") : "300";
    for (const char * p = frames; *p;)
    {
        char * end;
        unsigned long at = strtoul(p, &end, 10);
        if (end == p)
        {
            break;
        }
        if (at == g_frame)
        {
            return true;
        }
        p = *end == ',' ? end + 1 : end;
    }
    return false;
}

// D3_SCREENSHOT=<file.png> saves the frame presented at D3_SCREENSHOT_FRAME (default
// 300). Several frames can be listed, separated by commas; each is then saved as
// <file>-<frame>.png.
void MaybeScreenshot(id<MTLTexture> texture)
{
    static const char * path = getenv("D3_SCREENSHOT");
    static const char * frames = getenv("D3_SCREENSHOT_FRAME") ? getenv("D3_SCREENSHOT_FRAME") : "300";
    if (!path || texture.storageMode == MTLStorageModePrivate)
    {
        return;
    }
    bool many = strchr(frames, ',') != nullptr;
    for (const char * p = frames; *p;)
    {
        char * end;
        unsigned long at = strtoul(p, &end, 10);
        if (end == p)
        {
            break;
        }
        if (at == g_frame)
        {
            char name[1100];
            const char * dot = strrchr(path, '.');
            if (many && dot)
            {
                snprintf(name, sizeof name, "%.*s-%lu%s", static_cast<int>(dot - path), path, at, dot);
            }
            else
            {
                snprintf(name, sizeof name, "%s", path);
            }
            SaveScreenshot(texture, name, many);
        }
        p = *end == ',' ? end + 1 : end;
    }
}

// Photo mode (the developer tools' free camera, src/mods/dev.cpp) asks for the next image
// the game presents to be saved (d3_capture_next), waits until it has been
// (d3_captures_done), and stitches saved images into one (d3_image_stitch).
std::mutex g_captureLock;
std::string g_capturePath;
std::atomic<unsigned> g_capturesDone;

extern "C" void d3_capture_next(const char * path)
{
    std::lock_guard<std::mutex> lock(g_captureLock);
    g_capturePath = path;
}

extern "C" unsigned d3_captures_done(void)
{
    return g_capturesDone.load();
}

extern "C" unsigned d3_frames_presented(void)
{
    return __atomic_load_n(&g_frame, __ATOMIC_RELAXED);
}

bool CapturePending()
{
    std::lock_guard<std::mutex> lock(g_captureLock);
    return !g_capturePath.empty();
}

void MaybeCapture(id<MTLTexture> texture)
{
    std::string path;
    {
        std::lock_guard<std::mutex> lock(g_captureLock);
        path.swap(g_capturePath);
    }
    if (!path.empty())
    {
        SaveScreenshot(texture, path.c_str());
        g_capturesDone++;
    }
}

// Draws tiles[row * cols + col] (PNG files, row 0 at the top) side by side into one PNG of
// outWidth by outHeight pixels, each tile scaled to its share, then each colour raised to
// the power gamma (1 leaves it alone; below 1 brightens the darks). Returns nonzero on success.
extern "C" int d3_image_stitch(const char * out, const char * const * tiles, int cols, int rows, int outWidth, int outHeight, float gamma)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGContextRef context = CGBitmapContextCreate(nullptr, outWidth, outHeight, 8, 0, space, kCGImageAlphaNoneSkipLast);
    CGColorSpaceRelease(space);
    if (!context)
    {
        return 0;
    }
    CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
    for (int row = 0; row < rows; row++)
    {
        for (int col = 0; col < cols; col++)
        {
            const char * tile = tiles[row * cols + col];
            CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8 *>(tile), strlen(tile), false);
            CGImageSourceRef source = CGImageSourceCreateWithURL(url, nullptr);
            CFRelease(url);
            CGImageRef image = source ? CGImageSourceCreateImageAtIndex(source, 0, nullptr) : nullptr;
            if (image)
            {
                // Core Graphics counts rows from the bottom; tile edges are rounded so
                // neighbours meet without a gap.
                double x0 = static_cast<double>(outWidth) * col / cols, x1 = static_cast<double>(outWidth) * (col + 1) / cols;
                double y0 = static_cast<double>(outHeight) * (rows - 1 - row) / rows, y1 = static_cast<double>(outHeight) * (rows - row) / rows;
                CGContextDrawImage(context, CGRectMake(floor(x0), floor(y0), ceil(x1) - floor(x0), ceil(y1) - floor(y0)), image);
                CGImageRelease(image);
            }
            if (source)
            {
                CFRelease(source);
            }
        }
    }
    if (gamma > 0.0f && gamma != 1.0f)
    {
        uint8_t curve[256];
        for (int i = 0; i < 256; i++)
        {
            curve[i] = static_cast<uint8_t>(lround(255.0 * pow(i / 255.0, gamma)));
        }
        uint8_t * row = static_cast<uint8_t *>(CGBitmapContextGetData(context));
        size_t stride = CGBitmapContextGetBytesPerRow(context);
        for (int y = 0; y < outHeight && row; y++, row += stride)
        {
            for (int x = 0; x < outWidth * 4; x++)
            {
                row[x] = curve[row[x]];
            }
        }
    }
    CGImageRef result = CGBitmapContextCreateImage(context);
    CGContextRelease(context);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8 *>(out), strlen(out), false);
    CGImageDestinationRef dest = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
    CFRelease(url);
    bool ok = false;
    if (dest && result)
    {
        CGImageDestinationAddImage(dest, result, nullptr);
        ok = CGImageDestinationFinalize(dest);
    }
    if (dest)
    {
        CFRelease(dest);
    }
    if (result)
    {
        CGImageRelease(result);
    }
    fprintf(stderr, "metal: %s %s (%dx%d from %d tiles)\n", ok ? "stitched" : "could not stitch", out, outWidth, outHeight, cols * rows);
    return ok;
}

// The size of the last image presented: the game's own pixel grid, which the window
// shows as large as fits with its shape kept, black bars filling the rest (d3_fit_picture,
// src/host/window.cpp). The Mouse mod maps window positions onto it.
int g_presentWidth, g_presentHeight;

void PresentTexture(void * queue, WindowDesc * window, int index)
{
    (void)queue;
    d3_nvn_called("nvnQueuePresentTexture");
    static double lastPresentDone = 0, lastGpu = 0;
    double presentStart = NowSeconds();
    @autoreleasepool
    {
        FlushClears();
        g_color = g_depth = nullptr;
        g_frame++;
        g_drawsLastFrame = g_drawIndex;
        g_drawIndex = 0;
        if (getenv("D3_DRAW_LOG") && g_frame == static_cast<unsigned>(atoi(getenv("D3_DRAW_LOG"))) + 1)
        {
            fprintf(stderr, "scratch: %lu bytes used by that frame\n",
                    static_cast<unsigned long>(g_scratchUsed + static_cast<NSUInteger>(g_scratchChunk) * kScratchSize));
        }
        if (g_frame % 300 == 0 && getenv("D3_METAL_STATS"))
        {
            fprintf(stderr, "metal: frame %u, %u shaders without a translation; last 300 frames:", g_frame, g_missingShaders);
            for (int i = 0; i < kStatCount; i++)
            {
                if (g_stats[i])
                {
                    fprintf(stderr, " [%s: %u]", kStatNames[i], g_stats[i]);
                }
                g_stats[i] = 0;
            }
            fputc('\n', stderr);
        }
        id<MTLTexture> source = index >= 0 && index < window->count ? Metal(window->textures[index]) : nil;
        if (source)
        {
            g_presentWidth = static_cast<int>(source.width);
            g_presentHeight = static_cast<int>(source.height);
            g_sceneWidth = g_presentWidth;      // the scene's targets are this size (MSAA)
            g_sceneHeight = g_presentHeight;
        }
        MsaaSetting();
        id<CAMetalDrawable> drawable = source ? [g_layer nextDrawable] : nil;
        if (drawable)
        {
            int fx, fy, fw, fh;
            d3_fit_picture(static_cast<int>(source.width), static_cast<int>(source.height), static_cast<int>(drawable.texture.width),
                           static_cast<int>(drawable.texture.height), &fx, &fy, &fw, &fh);
            id<MTLTexture> shown = Upscaled(source, fw, fh);
            // The size the game draws at, and what the window shows it at (#9), whenever
            // either changes.
            static int s_logged[5];
            const int now[5] = {static_cast<int>(source.width), static_cast<int>(source.height), fw, fh, shown != source};
            if (memcmp(now, s_logged, sizeof now) != 0)
            {
                memcpy(s_logged, now, sizeof now);
                fprintf(stderr, "render: drawing at %dx%d, shown at %dx%d in a %dx%d drawable (%s)\n", now[0], now[1], fw, fh,
                        static_cast<int>(drawable.texture.width), static_cast<int>(drawable.texture.height),
                        shown != source ? "MetalFX upscaling" : fw == now[0] && fh == now[1] ? "not scaled" : "scaled");
            }
            MTLRenderPassDescriptor * d = [MTLRenderPassDescriptor renderPassDescriptor];
            d.colorAttachments[0].texture = drawable.texture;
            d.colorAttachments[0].loadAction = MTLLoadActionClear;
            d.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 1);
            d.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> pass = [Commands() renderCommandEncoderWithDescriptor:d];
            [pass setViewport:(MTLViewport){static_cast<double>(fx), static_cast<double>(fy), static_cast<double>(fw), static_cast<double>(fh), 0.0, 1.0}];
            [pass setRenderPipelineState:g_presentPipeline];
            [pass setFragmentTexture:shown atIndex:0];
            // The vsync setting can change while the game runs.
            static BOOL s_bSync = LayerSync(g_layer);
            if ((d3_vsync() ? YES : NO) != s_bSync)
            {
                s_bSync = d3_vsync() ? YES : NO;
                SetLayerSync(g_layer, s_bSync);
                fprintf(stderr, "metal: vsync %s\n", s_bSync ? "on" : "off");
            }
            FpsOverlay overlay = {};
            if (FpsShown())
            {
                FpsUpdate(overlay, lastPresentDone ? presentStart - lastPresentDone : 0, lastGpu, static_cast<unsigned>(fh));
            }
            overlay.sharpen = D3_MOD_GFX_SHARPEN;
            overlay.ox = static_cast<uint32_t>(fx);
            overlay.oy = static_cast<uint32_t>(fy);
            [pass setFragmentBytes:&overlay length:sizeof overlay atIndex:0];
            [pass drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            DrawTouch(pass, drawable.texture.width, drawable.texture.height);
            DrawOverlay(d, pass, drawable.texture.width, drawable.texture.height);
            [pass endEncoding];
            [Commands() presentDrawable:drawable];
            d3_startup_frame();
        }
        id<MTLCommandBuffer> done = g_commands;
        g_commands = nil;
        if (done)
        {
            [done commit];
        }
        // The frame is waited for here unless it may stay on the GPU while the next one is
        // recorded (NextSlot): the game writes the next frame's vertices into the same memory
        // the GPU reads from, which is safe only for a frame whose every draw read copies.
        g_gameSeconds = lastPresentDone ? presentStart - lastPresentDone : 0;
        const bool readback = source && (CapturePending() || (getenv("D3_SCREENSHOT") && ScreenshotDue()));
        NextSlot(readback);
        lastGpu = g_gpuFrameSeconds;
        if (readback)
        {
            MaybeCapture(source);
            if (getenv("D3_SCREENSHOT"))
            {
                // D3_SCREENSHOT_WINDOW=1 saves what the window shows (with the frame-rate
                // counter) instead of the game's own image.
                MaybeScreenshot(getenv("D3_SCREENSHOT_WINDOW") && drawable ? drawable.texture : source);
            }
        }
    }
    d3_present_pace();
    // The frame-pacing log, when it is on (src/host/frame_log.cpp).
    const double presentDone = NowSeconds();
    d3_frame_log_frame("Metal", g_presentWidth, g_presentHeight, lastPresentDone ? presentStart - lastPresentDone : 0, lastGpu);
    lastPresentDone = presentDone;
}

}  // namespace

extern "C" void d3_scene_filters(const D3SceneFilters * filters)
{
    @autoreleasepool
    {
        SceneFilters(*filters);
    }
}

// No loading screen yet (host/startup.h): the window stays as it is until the first frame.
extern "C" void d3_loading_frame(double) {}

extern "C" void d3_set_upscale(int on)
{
    g_upscale = on;
}

// The picture filters, Sharpen and MetalFX are this renderer's: the Options menu shows them.
// 8: temporal upscaling (the fsr3 setting, MetalFX here) where this Mac's MetalFX has it.
// 32: MSAA.
extern "C" int d3_renderer_filters(void) { return 1 | 2 | (g_temporalPossible ? 8 : 0) | 16 | 32; }  // 16: d3_gpu_frame_us below

// The GPU's time for the last finished frame in microseconds, or -1 before the first: the
// game's dynamic resolution goes by it (src/mods/dynamic_res.cpp).
extern "C" int d3_gpu_frame_us(void)
{
    const double seconds = g_gpuFrameSeconds;
    return seconds > 0 ? static_cast<int>(seconds * 1e6) : -1;
}  // the filters, and MetalFX and Sharpen (src/mods/mod_rows.h)
// The 3D picture's texture mip bias while it is drawn smaller for temporal upscaling
// (src/mods/fsr3.cpp), so textures keep the detail of the full size (see WithLodBias).
extern "C" void d3_scene_lod_bias(float bias)
{
    g_sceneLodBias = bias;
}

// Temporal upscaling (src/mods/fsr3.cpp calls this once the game has stretched its 3D picture
// into the window texture, the current colour target): MetalFX's temporal scaler builds the
// full-size picture over the stretched one. 0 when it could not.
extern "C" int d3_fsr3_upscale(const D3Fsr3Frame * frame)
{
#if D3_METALFX
    @autoreleasepool
    {
        return frame ? TemporalUpscale(*frame) : 0;
    }
#else
    (void)frame;
    return 0;
#endif
}

extern "C" void d3_present_size(int * width, int * height)
{
    *width = g_presentWidth;
    *height = g_presentHeight;
}

extern "C" const d3_nvn_entry d3_nvn_metal_overrides[] = {
    {"nvnDeviceInitialize", (d3_nvn_function)DeviceInitialize},
    {"nvnTextureBuilderSetDefaults", (d3_nvn_function)TextureBuilderSetDefaults},
    {"nvnTextureBuilderSetSize3D", (d3_nvn_function)TextureBuilderSetSize3D},
    {"nvnTextureBuilderSetFormat", (d3_nvn_function)TextureBuilderSetFormat},
    {"nvnTextureBuilderSetTarget", (d3_nvn_function)TextureBuilderSetTarget},
    {"nvnTextureBuilderSetFlags", (d3_nvn_function)TextureBuilderSetFlags},
    {"nvnTextureBuilderSetLevels", (d3_nvn_function)TextureBuilderSetLevels},
    {"nvnTextureBuilderSetStorage", (d3_nvn_function)TextureBuilderSetStorage},
    {"nvnTextureBuilderSetStride", (d3_nvn_function)TextureBuilderSetStride},
    {"nvnTextureGetStride", (d3_nvn_function)TextureGetStride},
    {"nvnTextureBuilderSetSwizzle", (d3_nvn_function)TextureBuilderSetSwizzle},
    {"nvnTextureBuilderGetStorageSize", (d3_nvn_function)TextureBuilderGetStorageSize},
    {"nvnTextureBuilderGetStorageAlignment", (d3_nvn_function)TextureBuilderGetStorageAlignment},
    {"nvnTextureInitialize", (d3_nvn_function)TextureInitialize},
    {"nvnTextureFinalize", (d3_nvn_function)TextureFinalize},
    {"nvnTextureGetWidth", (d3_nvn_function)TextureGetWidth},
    {"nvnTextureGetHeight", (d3_nvn_function)TextureGetHeight},
    {"nvnTextureGetFormat", (d3_nvn_function)TextureGetFormat},
    {"nvnTextureFlushTexels", (d3_nvn_function)TextureFlushTexels},
    {"nvnMemoryPoolInitialize", (d3_nvn_function)PoolInitialize},
    {"nvnMemoryPoolFinalize", (d3_nvn_function)PoolFinalize},
    {"nvnSamplerBuilderSetDefaults", (d3_nvn_function)SamplerBuilderSetDefaults},
    {"nvnSamplerBuilderSetMinMagFilter", (d3_nvn_function)SamplerBuilderSetMinMagFilter},
    {"nvnSamplerBuilderSetWrapMode", (d3_nvn_function)SamplerBuilderSetWrapMode},
    {"nvnSamplerInitialize", (d3_nvn_function)SamplerInitialize},
    {"nvnTexturePoolRegisterTexture", (d3_nvn_function)TexturePoolRegisterTexture},
    {"nvnSamplerPoolRegisterSampler", (d3_nvn_function)SamplerPoolRegisterSampler},
    {"nvnDeviceGetTextureHandle", (d3_nvn_function)DeviceGetTextureHandle},
    {"nvnCommandBufferBindTexture", (d3_nvn_function)BindTexture},
    {"nvnVertexAttribStateSetDefaults", (d3_nvn_function)AttribSetDefaults},
    {"nvnVertexAttribStateSetFormat", (d3_nvn_function)AttribSetFormat},
    {"nvnVertexAttribStateSetStreamIndex", (d3_nvn_function)AttribSetStreamIndex},
    {"nvnVertexStreamStateSetDefaults", (d3_nvn_function)StreamSetDefaults},
    {"nvnVertexStreamStateSetStride", (d3_nvn_function)StreamSetStride},
    {"nvnBlendStateSetDefaults", (d3_nvn_function)BlendSetDefaults},
    {"nvnBlendStateSetBlendFunc", (d3_nvn_function)BlendSetBlendFunc},
    {"nvnBlendStateSetBlendEquation", (d3_nvn_function)BlendSetBlendEquation},
    {"nvnColorStateSetDefaults", (d3_nvn_function)ColorSetDefaults},
    {"nvnColorStateSetBlendEnable", (d3_nvn_function)ColorSetBlendEnable},
    {"nvnChannelMaskStateSetDefaults", (d3_nvn_function)MaskSetDefaults},
    {"nvnChannelMaskStateSetChannelMask", (d3_nvn_function)MaskSetChannelMask},
    {"nvnPolygonStateSetDefaults", (d3_nvn_function)PolygonSetDefaults},
    {"nvnPolygonStateSetCullFace", (d3_nvn_function)PolygonSetCullFace},
    {"nvnPolygonStateSetFrontFace", (d3_nvn_function)PolygonSetFrontFace},
    {"nvnPolygonStateSetPolygonMode", (d3_nvn_function)PolygonSetPolygonMode},
    {"nvnDepthStencilStateSetDefaults", (d3_nvn_function)DepthSetDefaults},
    {"nvnDepthStencilStateSetDepthTestEnable", (d3_nvn_function)DepthSetDepthTestEnable},
    {"nvnDepthStencilStateSetDepthWriteEnable", (d3_nvn_function)DepthSetDepthWriteEnable},
    {"nvnDepthStencilStateSetDepthFunc", (d3_nvn_function)DepthSetDepthFunc},
    {"nvnDepthStencilStateSetStencilTestEnable", (d3_nvn_function)DepthSetStencilTestEnable},
    {"nvnDepthStencilStateSetStencilFunc", (d3_nvn_function)DepthSetStencilFunc},
    {"nvnDepthStencilStateSetStencilOp", (d3_nvn_function)DepthSetStencilOp},
    {"nvnCommandBufferBindVertexAttribState", (d3_nvn_function)BindVertexAttribState},
    {"nvnCommandBufferBindVertexStreamState", (d3_nvn_function)BindVertexStreamState},
    {"nvnCommandBufferBindVertexBuffers", (d3_nvn_function)BindVertexBuffers},
    {"nvnCommandBufferBindUniformBuffer", (d3_nvn_function)BindUniformBuffer},
    {"nvnCommandBufferUpdateUniformBuffer", (d3_nvn_function)UpdateUniformBuffer},
    {"nvnCommandBufferBindBlendState", (d3_nvn_function)BindBlendState},
    {"nvnCommandBufferBindColorState", (d3_nvn_function)BindColorState},
    {"nvnCommandBufferBindChannelMaskState", (d3_nvn_function)BindChannelMaskState},
    {"nvnCommandBufferBindPolygonState", (d3_nvn_function)BindPolygonState},
    {"nvnCommandBufferBindDepthStencilState", (d3_nvn_function)BindDepthStencilState},
    {"nvnCommandBufferSetBlendColor", (d3_nvn_function)SetBlendColor},
    {"nvnCommandBufferSetStencilRef", (d3_nvn_function)SetStencilRef},
    {"nvnCommandBufferSetDepthRange", (d3_nvn_function)SetDepthRange},
    {"nvnCommandBufferSetViewport", (d3_nvn_function)SetViewport},
    {"nvnProgramInitialize", (d3_nvn_function)ProgramInitialize},
    {"nvnProgramSetShaders", (d3_nvn_function)ProgramSetShaders},
    {"nvnCommandBufferBindProgram", (d3_nvn_function)BindProgram},
    {"nvnCommandBufferDrawElementsBaseVertex", (d3_nvn_function)DrawElementsBaseVertex},
    {"nvnCommandBufferDrawArrays", (d3_nvn_function)DrawArrays},
    {"nvnCommandBufferResetCounter", (d3_nvn_function)ResetCounter},
    {"nvnCommandBufferReportCounter", (d3_nvn_function)ReportCounter},
    {"nvnWindowBuilderSetDefaults", (d3_nvn_function)WindowBuilderSetDefaults},
    {"nvnWindowBuilderSetPresentInterval", (d3_nvn_function)WindowBuilderSetPresentInterval},
    {"nvnWindowBuilderSetTextures", (d3_nvn_function)WindowBuilderSetTextures},
    {"nvnWindowInitialize", (d3_nvn_function)WindowInitialize},
    {"nvnCommandBufferSetRenderTargets", (d3_nvn_function)SetRenderTargets},
    {"nvnCommandBufferClearColor", (d3_nvn_function)ClearColor},
    {"nvnCommandBufferClearDepthStencil", (d3_nvn_function)ClearDepthStencil},
    {"nvnQueuePresentTexture", (d3_nvn_function)PresentTexture},
    {"nvnQueueFinish", (d3_nvn_function)QueueFinish},
    {"nvnQueueFlush", (d3_nvn_function)QueueFinish},
    {nullptr, nullptr},
};

extern "C" void d3_gfx_shader_pass(const void * vertex, const void * fragment, const void * attribs, int attribCount,
                                   const void * streams, int streamCount, const void * blend, const void * color, const void * mask)
{
    if (!g_device || !AheadOn() || attribCount > 16 || streamCount > 16)
    {
        return;
    }
    ShaderPass pass = {};
    pass.vertex = static_cast<const ProgramState *>(vertex)->hash;
    pass.fragment = static_cast<const ProgramState *>(fragment)->hash;
    memcpy(pass.attribs, attribs, attribCount * sizeof(AttribState));
    pass.attribCount = attribCount;
    memcpy(pass.streams, streams, streamCount * sizeof(StreamState));
    memcpy(&pass.blend, blend, sizeof pass.blend);
    memcpy(&pass.color, color, sizeof pass.color);
    memcpy(&pass.mask, mask, sizeof pass.mask);
    if (!pass.vertex || !pass.fragment)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(g_aheadLock);
    if (g_aheadBegan == 0)
    {
        g_aheadBegan = d3_startup_seconds();
        d3_at_quit(AheadReport);
    }
    pass.samples = 1;
    g_passes.push_back(pass);
    g_allPasses.push_back(pass);
    if (g_msaa > 1)
    {
        for (int noDepth = 0; noDepth < 2; noDepth++)
        {
            ShaderPass msaa = pass;
            msaa.samples = g_msaa;
            msaa.noDepth = noDepth != 0;
            g_passes.push_back(msaa);
        }
    }
    StartAheadWorkers();
}

namespace {
// MSAA was turned on: the pipelines for multisampled passes are made ahead as well, as the
// first draws would otherwise make them (8 to 16 ms each, a hitch in a fight).
void QueueMsaaAhead(int samples)
{
    if (!g_device || !AheadOn())
    {
        return;
    }
    std::lock_guard<std::mutex> lock(g_aheadLock);
    for (const ShaderPass & pass : g_allPasses)
    {
        for (int noDepth = 0; noDepth < 2; noDepth++)
        {
            ShaderPass msaa = pass;
            msaa.samples = samples;
            msaa.noDepth = noDepth != 0;
            g_passes.push_back(msaa);
        }
    }
    if (!g_passes.empty())
    {
        fprintf(stderr, "metal: making the %zu MSAA %dx pipelines ahead\n", g_passes.size(), samples);
    }
    StartAheadWorkers();
}
}  // namespace

// Sets Metal up on the host window's layer. False when there is no window (headless
// runs), in which case the do-nothing driver handles everything.
extern "C" int d3_nvn_metal_start(void)
{
    @autoreleasepool
    {
        void * layer = d3_window_metal_layer();
        if (!layer)
        {
            return 0;
        }
        g_device = MTLCreateSystemDefaultDevice();
        if (!g_device)
        {
            fprintf(stderr, "metal: no Metal device; nothing will be drawn\n");
            return 0;
        }
#ifdef D3_BC_DECODE
        // The iOS Simulator's Metal says it supports BC formats but rejects BC textures.
        g_decodeBC = (getenv("D3_METAL_DECODE_BC") && atoi(getenv("D3_METAL_DECODE_BC"))) || !g_device.supportsBCTextureCompression ||
                     TARGET_OS_SIMULATOR;
        if (g_decodeBC)
        {
            fprintf(stderr, "metal: BC textures are decoded on the CPU\n");
        }
#endif
        g_queue = [g_device newCommandQueue];
        PrepareShaders();
        for (FrameSlot & f : g_slots)
        {
            f.visibility = [g_device newBufferWithLength:kQueryCount * sizeof(uint64_t) options:MTLResourceStorageModeShared];
        }
        if (const char * inFlight = getenv("D3_FRAMES_IN_FLIGHT"); inFlight && *inFlight)
        {
            g_framesInFlight = std::min(std::max(atoi(inFlight), 1), kMaxFramesInFlight);
            g_framesInFlightAsked = true;
        }
#if D3_METALFX
        if (@available(macOS 13.0, iOS 16.0, *))
        {
            g_temporalPossible = [MTLFXTemporalScalerDescriptor supportsDevice:g_device];
        }
#endif
        fprintf(stderr, "metal: up to %d frames in flight%s\n", g_framesInFlight,
                g_framesInFlightAsked ? " (D3_FRAMES_IN_FLIGHT)" : ", the second while the GPU sets the pace");
        g_layer = (__bridge CAMetalLayer *)layer;
        g_layer.device = g_device;
        g_layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        // The game's picture is standard sRGB, as the console sends to a TV (#164). With no
        // colour space the layer's values go to the screen as they are, so a wide-colour
        // (Display P3) Mac screen showed reds and oranges too strong; tagged sRGB, the system
        // converts them, as it does for the Vulkan renderer's window (MoltenVK tags it so).
        if (CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB))
        {
            g_layer.colorspace = srgb;
            CGColorSpaceRelease(srgb);
        }
        g_layer.framebufferOnly = getenv("D3_SCREENSHOT_WINDOW") ? NO : YES;  // the window's image can be read back
        // Presenting is paced by d3_present_pace (nvn_null.cpp), as the Switch's display does,
        // or with vsync on by the display itself.
        SetLayerSync(g_layer, d3_vsync() ? YES : NO);
        fprintf(stderr, "metal: vsync %s; the display refreshes up to %ld times a second\n", d3_vsync() ? "on" : "off",
                DisplayMaxFps());

        NSError * error = nil;
        id<MTLLibrary> library = [g_device newLibraryWithSource:@(kPresentSource) options:nil error:&error];
        MTLRenderPipelineDescriptor * p = [MTLRenderPipelineDescriptor new];
        p.vertexFunction = [library newFunctionWithName:@"present_vertex"];
        p.fragmentFunction = [library newFunctionWithName:@"present_fragment"];
        p.colorAttachments[0].pixelFormat = g_layer.pixelFormat;
        g_presentPipeline = library ? [g_device newRenderPipelineStateWithDescriptor:p error:&error] : nil;
        if (!g_presentPipeline)
        {
            fprintf(stderr, "metal: could not build the present pipeline: %s\n", error.localizedDescription.UTF8String);
            return 0;
        }
        if (d3_touch_enabled())
        {
            id<MTLLibrary> touch = [g_device newLibraryWithSource:@(kTouchSource) options:nil error:&error];
            MTLRenderPipelineDescriptor * tp = [MTLRenderPipelineDescriptor new];
            tp.vertexFunction = [touch newFunctionWithName:@"touch_vertex"];
            tp.fragmentFunction = [touch newFunctionWithName:@"touch_fragment"];
            tp.colorAttachments[0].pixelFormat = g_layer.pixelFormat;
            tp.colorAttachments[0].blendingEnabled = YES;
            tp.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
            tp.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
            tp.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
            tp.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
            g_touchPipeline = touch ? [g_device newRenderPipelineStateWithDescriptor:tp error:&error] : nil;
            if (!g_touchPipeline)
            {
                fprintf(stderr, "metal: no on-screen controls: %s\n", error.localizedDescription.UTF8String);
            }
            else
            {
                MakeTouchFont();
            }
        }
        return 1;
    }
}
