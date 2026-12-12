// The Switch's graphics driver interface (NVN), implemented on Vulkan: the renderer on
// Windows and Linux. It follows the Metal driver (../metal/nvn_metal.mm) closely; read
// that file's notes for why things are done as they are. In short:
//
// Commands take effect as they are recorded, into one command buffer per frame, which is
// submitted at present (or when the game asks the queue to finish). Everything the GPU reads
// from the game's memory is copied as it is recorded, so the game may reuse its memory at
// once, as on the Switch, and the next frame is recorded while the GPU draws this one
// ("frames in flight", below); finishing the queue waits for all of them.
//
// Shaders: tools/shader_translate.py --cache <folder> --glsl turns the game's GPU code into
// GLSL and SPIR-V. This file looks each shader up by a hash of its code (<hash>.spv, with
// its interface on the first line of <hash>.glsl) and writes <hash>.code when there is no
// translation yet. A draw whose shaders are not translated is skipped and counted.
//
// Simplifications for now: every image lives in the GENERAL layout, with a full barrier
// between render passes; vertices, indices and constants are copied for each draw into
// mapped upload buffers; texture uploads go through a separate command buffer that is
// submitted ahead of the frame. D3_VULKAN_STATS=1 prints what was drawn and skipped.
//
// The entry points keep the Metal driver's names (d3_nvn_metal_overrides, ..._start),
// which the do-nothing driver (../null/nvn_null.cpp) looks for.
#include "compat/d3_host_malloc.h"
#include "compat/d3_mod_settings.h"
#include "../null/nvn_null.h"
#include "../block_linear.h"
#include "host/startup.h"
#include "host/frame_log.h"
#include "host/window.h"
#include "vk_fsr3.h"
#include "vk_post.h"

#define VK_NO_PROTOTYPES
#ifdef __APPLE__
#define VK_ENABLE_BETA_EXTENSIONS   // VK_KHR_portability_subset, for MoltenVK (D3_MAC_VULKAN)
#endif
#include <filesystem>
#include <vulkan/vulkan.h>
#ifdef D3_OVERLAY
#define IMGUI_IMPL_VULKAN_NO_PROTOTYPES
#include "imgui.h"
#include "imgui_impl_vulkan.h"
#include "host/overlay.h"
#endif
#include <SDL.h>
#include <SDL_vulkan.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>
#include <utility>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <tuple>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef D3_BC_DECODE
// BC texture decoding on the CPU, for GPUs without BC formats (most phones'): bcdec, by
// Sergii Kudlai (MIT or the Unlicense), downloaded at configure time (CMakeLists.txt).
#define BCDEC_IMPLEMENTATION
#define BCDEC_STATIC
#include "bcdec.h"
#endif

#ifndef D3_DEFAULT_SHADER_CACHE
#define D3_DEFAULT_SHADER_CACHE "cache/shaders"
#endif
#ifndef D3_DEFAULT_PS4_SHADERS
#define D3_DEFAULT_PS4_SHADERS ""
#endif

// ---- Vulkan functions, loaded through SDL ----

#define D3_VK_GLOBAL(X) X(vkCreateInstance) X(vkEnumerateInstanceExtensionProperties)
#define D3_VK_INSTANCE(X)                                                                                          \
    X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties)                           \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties)                             \
    X(vkGetPhysicalDeviceFeatures) X(vkGetPhysicalDeviceFeatures2) X(vkGetPhysicalDeviceFormatProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr) \
    X(vkEnumerateDeviceExtensionProperties) X(vkGetPhysicalDeviceSurfaceSupportKHR)                               \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR)                         \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)
#define D3_VK_DEVICE(X)                                                                                            \
    X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkCreateCommandPool)            \
    X(vkResetCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer)                \
    X(vkCreateSemaphore) X(vkCreateFence) X(vkWaitForFences) X(vkResetFences)                                     \
    X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR)          \
    X(vkQueuePresentKHR) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory)  \
    X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkCreateSampler)                  \
    X(vkCreateShaderModule) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout)                             \
    X(vkCreateGraphicsPipelines) X(vkCreateDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets)  \
    X(vkUpdateDescriptorSets) X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdCopyImage)                \
    X(vkCmdBlitImage) X(vkCmdBeginRendering) X(vkCmdEndRendering) X(vkCmdBindPipeline)                           \
    X(vkCmdBindDescriptorSets) X(vkCmdBindVertexBuffers) X(vkCmdBindIndexBuffer) X(vkCmdDrawIndexed) X(vkCmdDraw)             \
    X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetBlendConstants) X(vkCmdSetStencilReference)                 \
    X(vkCmdSetCullMode) X(vkCmdSetFrontFace) X(vkCmdSetDepthTestEnable) X(vkCmdSetDepthWriteEnable)              \
    X(vkCmdSetDepthCompareOp) X(vkCmdSetStencilTestEnable) X(vkCmdSetStencilOp) X(vkCmdSetStencilCompareMask)    \
    X(vkCmdSetStencilWriteMask) X(vkCmdClearColorImage) X(vkCmdClearDepthStencilImage) X(vkCmdPushConstants) \
    X(vkCreateQueryPool) X(vkCmdResetQueryPool) X(vkCmdBeginQuery) X(vkCmdEndQuery) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) \
    X(vkCreatePipelineCache) X(vkGetPipelineCacheData) X(vkDestroyShaderModule) X(vkDestroyPipeline)

#define D3_VK_DECLARE(name) static PFN_##name name;
D3_VK_GLOBAL(D3_VK_DECLARE)
D3_VK_INSTANCE(D3_VK_DECLARE)
D3_VK_DEVICE(D3_VK_DECLARE)
static PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;

// src/host/window.cpp: where the picture goes in the window, its shape kept.
extern "C" void d3_fit_picture(int pictureWidth, int pictureHeight, int width, int height, int * x, int * y, int * w, int * h);

namespace {

// ---- statistics (D3_VULKAN_STATS=1) ----

enum Stat { kDrawn, kNoShader, kNoPipeline, kNoBuffer, kNoDescriptor, kNoTexture, kNoTarget, kUnsupported, kDrawnPs4, kStatCount };
unsigned g_stats[kStatCount];
const char * const kStatNames[kStatCount] = {"drawn", "skipped: shader not translated", "skipped: pipeline rejected",
                                             "skipped: no room for its data", "skipped: no descriptor set",
                                             "drawn with a blank texture where none was bound", "skipped: no render target",
                                             "skipped: primitive or index type not supported", "drawn with PS4 shaders"};

// ---- formats ----

struct FormatInfo {
    VkFormat vk;
    int bytes;          // per pixel, or per 4x4 block when `block` is set
    bool block;
    bool depth;
    bool stencil;
};

VkFormat g_depthStencilFormat = VK_FORMAT_D24_UNORM_S8_UINT;   // D32_SFLOAT_S8_UINT where D24S8 is missing

// A GPU without BC formats (textureCompressionBC: phones, some emulators) gets BC textures
// decoded on upload, into the format DecodedFormat names (D3_BC_DECODE builds; set
// D3_VULKAN_DECODE_BC=1 to decode on any GPU, to test it).
bool g_decodeBC = false;
// With BC decoded on the CPU, each texture takes 4 to 8 times its BC size, and a phone ran at
// over 5 GB with under 1 GB of the phone's memory left (#41). D3_VULKAN_TEXTURE_HALF=1 makes
// decoded textures 512 texels or more on a side that have mipmaps skip their largest level and
// keep the next one, a quarter of their memory. Off by default: in a test it saved only about
// 8% (most of the memory is in large one-level textures it can't shrink) and made heroes
// visibly softer up close; it is for a phone that runs out of memory.
bool g_halfDecoded = false;

VkFormat DecodedFormat(VkFormat bc)
{
    switch (bc)
    {
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK: case VK_FORMAT_BC2_SRGB_BLOCK: case VK_FORMAT_BC3_SRGB_BLOCK:
    case VK_FORMAT_BC7_SRGB_BLOCK:
        return VK_FORMAT_R8G8B8A8_SRGB;
    case VK_FORMAT_BC4_UNORM_BLOCK: return VK_FORMAT_R8_UNORM;
    case VK_FORMAT_BC5_UNORM_BLOCK: return VK_FORMAT_R8G8_UNORM;
    default: return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

FormatInfo Format(int nvn)
{
    switch (nvn)
    {
    case 1: return {VK_FORMAT_R8_UNORM, 1};
    case 5: return {VK_FORMAT_R16_SFLOAT, 2};
    case 6: return {VK_FORMAT_R16_UNORM, 2};
    case 10: return {VK_FORMAT_R32_SFLOAT, 4};
    case 13: return {VK_FORMAT_R8G8_UNORM, 2};
    case 17: return {VK_FORMAT_R16G16_SFLOAT, 4};
    case 22: return {VK_FORMAT_R32G32_SFLOAT, 8};
    case 37: case 109: return {VK_FORMAT_R8G8B8A8_UNORM, 4};
    case 38: return {VK_FORMAT_R8G8B8A8_SNORM, 4};
    case 39: return {VK_FORMAT_R8G8B8A8_UINT, 4};
    case 41: return {VK_FORMAT_R16G16B16A16_SFLOAT, 8};
    case 42: return {VK_FORMAT_R16G16B16A16_UNORM, 8};
    case 43: return {VK_FORMAT_R16G16B16A16_SNORM, 8};
    case 46: return {VK_FORMAT_R32G32B32A32_SFLOAT, 16};
    case 50: return {VK_FORMAT_D16_UNORM, 2, false, true};
    case 51: case 52: return {VK_FORMAT_D32_SFLOAT, 4, false, true};
    case 53: case 54: return {g_depthStencilFormat, 4, false, true, true};
    case 55: case 56: return {VK_FORMAT_R8G8B8A8_SRGB, 4};
    case 59: return {VK_FORMAT_A1R5G5B5_UNORM_PACK16, 2};
    case 60: return {VK_FORMAT_B5G6R5_UNORM_PACK16, 2};
    case 61: return {VK_FORMAT_A2B10G10R10_UNORM_PACK32, 4};
    case 63: return {VK_FORMAT_B10G11R11_UFLOAT_PACK32, 4};
    case 65: case 66: return {VK_FORMAT_BC1_RGBA_UNORM_BLOCK, 8, true};
    case 67: return {VK_FORMAT_BC2_UNORM_BLOCK, 16, true};
    case 68: return {VK_FORMAT_BC3_UNORM_BLOCK, 16, true};
    case 69: case 70: return {VK_FORMAT_BC1_RGBA_SRGB_BLOCK, 8, true};
    case 71: return {VK_FORMAT_BC2_SRGB_BLOCK, 16, true};
    case 72: return {VK_FORMAT_BC3_SRGB_BLOCK, 16, true};
    case 73: return {VK_FORMAT_BC4_UNORM_BLOCK, 8, true};
    case 75: return {VK_FORMAT_BC5_UNORM_BLOCK, 16, true};
    case 77: return {VK_FORMAT_BC7_UNORM_BLOCK, 16, true};
    case 78: return {VK_FORMAT_BC7_SRGB_BLOCK, 16, true};
    case 153: case 154: return {VK_FORMAT_B8G8R8A8_UNORM, 4};
    case 155: case 156: return {VK_FORMAT_B8G8R8A8_SRGB, 4};
    default: return {VK_FORMAT_UNDEFINED, 4};
    }
}

// ---- object state, kept at the start of the game's own objects (sizes as in the Metal driver) ----

struct PoolState {
    void * memory;
    size_t size;
};

struct Image;

struct TextureDesc {                // TextureBuilder is 0x80 bytes
    int width, height, depth;
    int format, target, flags, levels;
    uint8_t swizzle[4];             // which source channel each of r, g, b, a reads: 0 zero, 1 one, 2 r, 3 g, 4 b, 5 a
    PoolState * pool;
    ptrdiff_t offset;
    ptrdiff_t stride;
};

struct TextureState {               // Texture is 0xc0 bytes
    TextureDesc desc;
    Image * image;
    bool cleared;
    float clearColor[4];
    float clearDepth;
    int clearStencil;
    bool clearDepthPending, clearStencilPending;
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
    VkSampler vk;
};

struct AttribState { uint32_t format : 8, stream : 5, offset : 18, set : 1; };
struct StreamState { int32_t stride; int32_t divisor; };
struct BlendDesc { uint8_t srcColor, dstColor, srcAlpha, dstAlpha, opColor, opAlpha, target, pad; };
struct ColorDesc { uint32_t blendEnable; };
struct MaskDesc { uint32_t mask; };
struct PolygonDesc { uint32_t cull : 2, frontFace : 1, mode : 2; };
struct DepthDesc {
    uint64_t depthTest : 1, depthWrite : 1, depthFunc : 4, stencilTest : 1;
    uint64_t frontFunc : 4, frontFail : 4, frontDepthFail : 4, frontPass : 4;
    uint64_t backFunc : 4, backFail : 4, backDepthFail : 4, backPass : 4;
};
static_assert(sizeof(AttribState) == 4 && sizeof(StreamState) == 8 && sizeof(BlendDesc) == 8 && sizeof(DepthDesc) == 8 &&
              sizeof(PolygonDesc) == 4, "packed state sizes");

struct Shader;

struct ProgramState {               // Program is 0xc0 bytes
    Shader * shader;                // null if the shader has no translation
    int stage;                      // 0 vertex, 1 fragment
    const void * literals;          // the shader's pool of literal constants (its c[1])
    uint32_t literalSize;
    uint64_t hash;
    Shader * ps4;                   // the PS4 shader for it, or null (see Ps4ShaderOf)
    int ps4Looked;                  // ps4 has been looked for (on the first draw that could use it)
};
static_assert(sizeof(ProgramState) <= 0xc0, "program state must fit the game's object");

struct UniformBinding { uint64_t address; size_t size; };
struct TextureBinding { TextureState * texture; SamplerDesc * sampler; };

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

std::recursive_mutex g_lock;       // NVN calls come from the render thread and from loader threads
VkInstance g_instance;
VkPhysicalDevice g_gpu;
VkDevice g_device;
VkQueue g_queue;
uint32_t g_queueFamily;
VkSurfaceKHR g_surface;
VkPhysicalDeviceMemoryProperties g_memory;
VkPhysicalDeviceProperties g_gpuProps;
bool g_frameOpen, g_uploadOpen;
bool g_fillNonSolid;
bool g_gpl;     // VK_EXT_graphics_pipeline_library: shaders compiled on their own, ahead (below)
static bool g_gplOldNvidia;   // pre-Turing NVIDIA: libraries off unless vulkan_gpl 1 (issue 169)

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    int block = -1;                             // its memory is part of a shared block (ImageMemory), at:
    VkDeviceSize blockOffset = 0, blockSize = 0;
    VkImageView view = VK_NULL_HANDLE;          // for sampling (swizzled; depth aspect only)
    VkImageView attachView = VK_NULL_HANDLE;    // for drawing into
    VkImageView arrayView = VK_NULL_HANDLE;     // a cube map's six faces as a 2D array (see ArrayViewOf)
    VkFormat format = VK_FORMAT_UNDEFINED;
    int width = 0, height = 0, depth = 1, levels = 1, layers = 1;
    int skip = 0;                               // the game's levels below this aren't kept (g_halfDecoded)
    bool isDepth = false, hasStencil = false;
    VkImageViewType viewType = VK_IMAGE_VIEW_TYPE_2D;
    // MSAA (setting msaa): the multisampled image the scene's passes draw into in this one's
    // place, resolved into it as each pass ends; msaaFresh while it holds what this one holds.
    Image * msaa = nullptr;
    int msaaSamples = 1;
    bool msaaFresh = false;
};

uint32_t MemoryType(uint32_t bits, VkMemoryPropertyFlags want)
{
    for (uint32_t i = 0; i < g_memory.memoryTypeCount; i++)
    {
        if ((bits & (1u << i)) && (g_memory.memoryTypes[i].propertyFlags & want) == want)
        {
            return i;
        }
    }
    return UINT32_MAX;
}

// A mapped, host-visible buffer.
struct HostBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint8_t * mapped = nullptr;
    VkDeviceSize size = 0;
};

bool MakeHostBuffer(HostBuffer & b, VkDeviceSize size, VkBufferUsageFlags usage)
{
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(g_device, &bi, nullptr, &b.buffer) != VK_SUCCESS)
    {
        return false;
    }
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(g_device, b.buffer, &req);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(g_device, &ai, nullptr, &b.memory) != VK_SUCCESS)
    {
        return false;
    }
    vkBindBufferMemory(g_device, b.buffer, b.memory, 0);
    vkMapMemory(g_device, b.memory, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void **>(&b.mapped));
    b.size = size;
    return true;
}

// Per-frame data (constants, vertices, indices, texture uploads) is copied into chunks of
// mapped memory that are reused once the frame has finished on the GPU.
struct Ring {
    VkBufferUsageFlags usage;
    VkDeviceSize chunkSize;
    std::vector<HostBuffer> chunks;
    size_t chunk = 0;
    VkDeviceSize used = 0;

    // Room for `size` bytes at `align`: the buffer, its offset, and where to write.
    uint8_t * Take(VkDeviceSize size, VkDeviceSize align, VkBuffer * buffer, VkDeviceSize * offset)
    {
        VkDeviceSize at = (used + align - 1) / align * align;
        if (chunk < chunks.size() && at + size > chunks[chunk].size)
        {
            chunk++;
            at = 0;
        }
        if (chunk >= chunks.size())
        {
            HostBuffer b;
            if (!MakeHostBuffer(b, size > chunkSize ? size : chunkSize, usage))
            {
                return nullptr;
            }
            chunks.push_back(b);
            at = 0;
        }
        used = at + size;
        *buffer = chunks[chunk].buffer;
        *offset = at;
        return chunks[chunk].mapped + at;
    }
    void Reset() { chunk = 0; used = 0; }
};


// ---- occlusion queries ----
// The game counts the samples that pass while it draws an actor's occlusion test
// (nvnCommandBufferResetCounter, the draws, nvnCommandBufferReportCounter) and draws the
// actor as a silhouette when walls hide it. Each draw made while a count is open gets an
// occlusion query of its own; a report adds them up once the GPU has finished
// (ResolveCounters) and the sum reaches the game at its next draw or count
// (FlushCounterWrites).
constexpr uint32_t kQueryCount = 4096;
VkQueryControlFlags g_queryFlags;       // precise counts where the GPU has them
bool g_counting;
uint32_t g_countFirst;                  // the open count's first query
bool g_countIncomplete;                 // it ran out of queries, or lost some to a reset
struct CounterReport {
    uint64_t address;
    uint32_t first, count;
    bool incomplete;
};
std::vector<std::pair<uint64_t, uint64_t>> g_counterWrites;    // address, samples: see FlushCounterWrites

// ---- frames in flight ----
// The CPU records the next frame while the GPU still draws the last one or two. Everything
// a frame's commands read that the CPU writes again each frame (the command buffers, the
// descriptor sets, the copies of vertices, indices, constants and texels, the occlusion
// queries) has a copy for each frame in flight, a "slot", reused only once its fence says
// the GPU has finished the frame that last used it (Recycle). Images the game lets go of
// are destroyed then too. By default there are 2, and the second is used only while the GPU
// sets the pace or game and GPU one after the other miss the frame (GpuSetsThePace). D3_FRAMES_IN_FLIGHT=1 waits for each frame as before, 2 or 3
// always use them.
constexpr int kMaxFramesInFlight = 3;
struct FrameSlot {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer frameCmd = VK_NULL_HANDLE, uploadCmd = VK_NULL_HANDLE;
    VkDescriptorPool descriptors = VK_NULL_HANDLE;
    Ring frameRing = {VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                          VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      32 << 20};
    Ring uploadRing = {VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 64 << 20};
    VkQueryPool queries = VK_NULL_HANDLE;
    uint32_t queriesUsed = 0;                 // since the pool was last reset
    std::vector<CounterReport> reports;
    uint8_t querySamples[kQueryCount];        // each query's samples a pixel (MSAA): counts are of pixels, as on the Switch
    std::vector<Image *> dying;               // destroyed once the GPU has finished with this slot's frame
    VkFence fence = VK_NULL_HANDLE;
    bool submitted = false;                   // the fence will be signalled
    VkSemaphore acquired = VK_NULL_HANDLE;    // the window's image is free to draw into
    VkQueryPool timestamps = VK_NULL_HANDLE;  // the frame's start and end on the GPU (the frame counter's GPU time)
    bool timed = false;
};
FrameSlot g_slots[kMaxFramesInFlight];
static_assert(kMaxFramesInFlight <= d3post::kSlots && kMaxFramesInFlight <= d3fsr3::kSlots, "the passes keep a part for each slot");
int g_slot;                                 // the slot being recorded
int g_framesInFlight = 2;
uint32_t g_timestampBits;                   // the queue's timestamps' valid bits (0: none)
double g_gpuSeconds;                        // the GPU's time for the last finished frame
FrameSlot & Cur() { return g_slots[g_slot]; }

VkCommandBuffer NewCommandBuffer()
{
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = Cur().pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cb = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(g_device, &ai, &cb);
    return cb;
}

void Begin(VkCommandBuffer cb)
{
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &bi);
}

// Every earlier command, everywhere, before every later one: the simple, safe barrier.
void FullBarrier(VkCommandBuffer cb)
{
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, nullptr, 0,
                         nullptr);
}

VkCommandBuffer UploadCmd()
{
    if (!g_uploadOpen)
    {
        Begin(Cur().uploadCmd);
        // After the frames still on the GPU: they may read images these copies write.
        FullBarrier(Cur().uploadCmd);
        g_uploadOpen = true;
    }
    return Cur().uploadCmd;
}

VkCommandBuffer FrameCmd()
{
    if (!g_frameOpen)
    {
        FrameSlot & f = Cur();
        Begin(f.frameCmd);
        if (f.queries)
        {
            vkCmdResetQueryPool(f.frameCmd, f.queries, 0, kQueryCount);
        }
        if (f.timestamps)
        {
            vkCmdResetQueryPool(f.frameCmd, f.timestamps, 0, 2);
            vkCmdWriteTimestamp(f.frameCmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, f.timestamps, 0);
        }
        f.timed = false;
        FullBarrier(f.frameCmd);        // after this frame's uploads, submitted just before it, and the frames before
        g_frameOpen = true;
    }
    return Cur().frameCmd;
}

void ImageToGeneral(VkCommandBuffer cb, const Image & im)
{
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = 0;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im.image;
    b.subresourceRange.aspectMask = im.isDepth ? (VK_IMAGE_ASPECT_DEPTH_BIT | (im.hasStencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0))
                                               : VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
    b.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &b);
}

// Textures' memory, from shared blocks: a memory allocation of its own for each texture is a
// call into the driver, slow and serialised, and so was freeing it: a new area made and freed
// thousands of them, which held the render thread for hundreds of milliseconds (game start,
// waypoints). Blocks hold only optimally tiled images, so no granularity rule applies between
// them. Empty blocks beyond two are given back. Render targets keep allocations of their own.
const VkDeviceSize kImageBlockSize = VkDeviceSize(128) << 20;
const VkDeviceSize kImageBlockLargest = VkDeviceSize(16) << 20;   // bigger images get their own memory

struct ImageBlock {
    VkDeviceMemory memory;
    uint32_t type;
    std::map<VkDeviceSize, VkDeviceSize> free;     // offset -> size of each free range
};
std::mutex g_imageBlockLock;
std::vector<ImageBlock> g_imageBlocks;

// Memory for an image from a block of memory type <type>: its block, offset and the size taken,
// or -1 when there is none (the caller then allocates as before).
int ImageMemoryTake(uint32_t type, VkDeviceSize size, VkDeviceSize alignment, VkDeviceSize * offset, VkDeviceSize * taken)
{
    if (size > kImageBlockLargest || (getenv("D3_VULKAN_IMAGE_BLOCKS") && strcmp(getenv("D3_VULKAN_IMAGE_BLOCKS"), "0") == 0))
    {
        return -1;
    }
    alignment = alignment ? alignment : 1;
    std::lock_guard<std::mutex> lock(g_imageBlockLock);
    for (int pass = 0; pass < 2; pass++)
    {
        for (size_t b = 0; b < g_imageBlocks.size(); b++)
        {
            ImageBlock & block = g_imageBlocks[b];
            if (block.type != type || !block.memory)
            {
                continue;
            }
            for (auto it = block.free.begin(); it != block.free.end(); ++it)
            {
                VkDeviceSize start = (it->first + alignment - 1) / alignment * alignment;
                VkDeviceSize end = it->first + it->second;
                if (start + size > end)
                {
                    continue;
                }
                VkDeviceSize rangeStart = it->first;
                block.free.erase(it);
                if (start > rangeStart)
                {
                    block.free[rangeStart] = start - rangeStart;
                }
                if (start + size < end)
                {
                    block.free[start + size] = end - (start + size);
                }
                *offset = start;
                *taken = size;
                return static_cast<int>(b);
            }
        }
        if (pass == 0)
        {
            VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = kImageBlockSize;
            ai.memoryTypeIndex = type;
            ImageBlock block;
            block.type = type;
            if (vkAllocateMemory(g_device, &ai, nullptr, &block.memory) != VK_SUCCESS)
            {
                return -1;
            }
            block.free[0] = kImageBlockSize;
            size_t slot = 0;
            while (slot < g_imageBlocks.size() && g_imageBlocks[slot].memory)
            {
                slot++;
            }
            if (slot == g_imageBlocks.size())
            {
                g_imageBlocks.push_back(block);
            }
            else
            {
                g_imageBlocks[slot] = block;
            }
        }
    }
    return -1;
}

void ImageMemoryFree(int b, VkDeviceSize offset, VkDeviceSize size)
{
    std::lock_guard<std::mutex> lock(g_imageBlockLock);
    std::map<VkDeviceSize, VkDeviceSize> & free = g_imageBlocks[b].free;
    auto next = free.lower_bound(offset);
    if (next != free.end() && offset + size == next->first)
    {
        size += next->second;
        next = free.erase(next);
    }
    bool joined = false;
    if (next != free.begin())
    {
        auto prev = std::prev(next);
        if (prev->first + prev->second == offset)
        {
            prev->second += size;
            joined = true;
        }
    }
    if (!joined)
    {
        free[offset] = size;
    }
    // A block left empty is given back, keeping two empty ones of its type for the next area.
    if (free.size() == 1 && free.begin()->second == kImageBlockSize)
    {
        int empty = 0;
        for (const ImageBlock & other : g_imageBlocks)
        {
            empty += other.memory && other.type == g_imageBlocks[b].type && other.free.size() == 1 &&
                     other.free.begin()->second == kImageBlockSize;
        }
        if (empty > 2)
        {
            vkFreeMemory(g_device, g_imageBlocks[b].memory, nullptr);
            g_imageBlocks[b].memory = VK_NULL_HANDLE;
            g_imageBlocks[b].free.clear();
        }
    }
}

Image * MakeImage(VkFormat format, int w, int h, int d, int levels, int layers, VkImageViewType viewType, bool isDepth,
                  bool hasStencil, const VkComponentMapping & swizzle, bool renderable)
{
    Image * im = new Image;
    im->format = format;
    im->width = w;
    im->height = h;
    im->depth = d;
    im->levels = levels;
    im->layers = layers;
    im->isDepth = isDepth;
    im->hasStencil = hasStencil;
    im->viewType = viewType;
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = viewType == VK_IMAGE_VIEW_TYPE_3D ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    ci.format = format;
    ci.extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<uint32_t>(d)};
    ci.mipLevels = levels;
    ci.arrayLayers = layers;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (renderable)
    {
        ci.usage |= isDepth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }
    ci.flags = viewType == VK_IMAGE_VIEW_TYPE_CUBE ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(g_device, &ci, nullptr, &im->image) != VK_SUCCESS)
    {
        delete im;
        return nullptr;
    }
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(g_device, im->image, &req);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX)
    {
        vkDestroyImage(g_device, im->image, nullptr);
        delete im;
        return nullptr;
    }
    if (!renderable)
    {
        im->block = ImageMemoryTake(ai.memoryTypeIndex, req.size, req.alignment, &im->blockOffset, &im->blockSize);
    }
    if (im->block >= 0)
    {
        VkDeviceMemory blockMemory;
        {
            std::lock_guard<std::mutex> lock(g_imageBlockLock);
            blockMemory = g_imageBlocks[im->block].memory;
        }
        vkBindImageMemory(g_device, im->image, blockMemory, im->blockOffset);
    }
    else if (vkAllocateMemory(g_device, &ai, nullptr, &im->memory) != VK_SUCCESS)
    {
        vkDestroyImage(g_device, im->image, nullptr);
        delete im;
        return nullptr;
    }
    else
    {
        vkBindImageMemory(g_device, im->image, im->memory, 0);
    }
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = im->image;
    vi.viewType = viewType;
    vi.format = format;
    vi.components = swizzle;
    vi.subresourceRange.aspectMask = isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = levels;
    vi.subresourceRange.layerCount = layers;
    vkCreateImageView(g_device, &vi, nullptr, &im->view);
    if (renderable)
    {
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.components = VkComponentMapping{};
        vi.subresourceRange.aspectMask =
            isDepth ? (VK_IMAGE_ASPECT_DEPTH_BIT | (hasStencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) : VK_IMAGE_ASPECT_COLOR_BIT;
        vi.subresourceRange.levelCount = 1;
        vi.subresourceRange.layerCount = 1;
        vkCreateImageView(g_device, &vi, nullptr, &im->attachView);
    }
    ImageToGeneral(UploadCmd(), *im);
    return im;
}

// Images that a submitted frame may still use are destroyed after it has finished.
std::vector<Image *> g_msaaHolders;     // images with a multisampled one (MSAA)
Image * g_lastDepth;                    // the last depth target drawn with (the picture filters read it)

void DestroyImage(Image * im)
{
    if (!im)
    {
        return;
    }
    if (im->msaa)
    {
        g_msaaHolders.erase(std::remove(g_msaaHolders.begin(), g_msaaHolders.end(), im), g_msaaHolders.end());
        DestroyImage(im->msaa);
    }
    if (g_lastDepth == im)
    {
        g_lastDepth = nullptr;
    }
    if (im->attachView) vkDestroyImageView(g_device, im->attachView, nullptr);
    if (im->arrayView) vkDestroyImageView(g_device, im->arrayView, nullptr);
    if (im->view) vkDestroyImageView(g_device, im->view, nullptr);
    if (im->image) vkDestroyImage(g_device, im->image, nullptr);
    if (im->block >= 0)
    {
        ImageMemoryFree(im->block, im->blockOffset, im->blockSize);
    }
    else if (im->memory)
    {
        vkFreeMemory(g_device, im->memory, nullptr);
    }
    delete im;
}

// ---- the frame: render passes, clears, submission ----

TextureState * g_color;
TextureState * g_depth;
bool g_rendering;
unsigned g_frame;
unsigned g_drawIndex;

// A troubleshooting setting: the environment variable (D3_...) when set, else the mod
// setting of that name (--set name=value on the command line, which needs no Command
// Prompt syntax). Leading and trailing spaces are dropped (cmd's "set X=0 " keeps one).
std::string Troubleshooting(const char * env, const char * setting)
{
    const char * v = getenv(env);
    if (!v || !*v)
    {
        v = d3_mod_str(setting);
    }
    std::string s = v ? v : "";
    const size_t a = s.find_first_not_of(" \t\"'"), b = s.find_last_not_of(" \t\"'");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// ---- when the GPU stops (issue 169) ----
// A draw that runs too long on the GPU makes Windows reset the graphics card after 2 s
// (TDR); the device is then lost and nothing can be drawn again. Unnoticed, the last
// picture stays on screen while the game and its sound go on. Every wait and submission
// below checks for it: the first one logs it and closes the game the normal way (it saves).
// With gpu_checkpoints on (--set gpu_checkpoints=1, or D3_VULKAN_CHECKPOINTS=1) and
// VK_NV_device_diagnostic_checkpoints (NVIDIA), each draw leaves a marker on the GPU and
// the log names the shaders of the last draws the GPU reached.
PFN_vkCmdSetCheckpointNV g_setCheckpoint;
PFN_vkGetQueueCheckpointDataNV g_getCheckpoints;
struct CheckpointMark {
    unsigned frame, draw;
    uint64_t vertex, fragment;  // the shaders' hashes (0: none)
    const char * what;          // a pass of ours, or null for a game draw
};
constexpr uint32_t kCheckpointMarks = 1u << 16;
std::vector<CheckpointMark> g_checkpointMarks;
uint32_t g_checkpointNext;
std::atomic<bool> g_deviceLost;

void Checkpoint(VkCommandBuffer cb, const char * what, uint64_t vertex = 0, uint64_t fragment = 0)
{
    if (!g_setCheckpoint || !cb)
    {
        return;
    }
    const uint32_t i = g_checkpointNext++;
    g_checkpointMarks[i % kCheckpointMarks] = {g_frame, g_drawIndex, vertex, fragment, what};
    g_setCheckpoint(cb, reinterpret_cast<void *>(static_cast<uintptr_t>(i) + 1));
}

const char * StageName(VkPipelineStageFlagBits stage)
{
    switch (stage)
    {
    case VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT: return "started";
    case VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT: return "finished";
    default: return "running";
    }
}

// Whether `r` says the device is lost; the first time, logs where and closes the game.
bool DeviceLost(VkResult r, const char * where)
{
    if (r != VK_ERROR_DEVICE_LOST)
    {
        return g_deviceLost.load(std::memory_order_relaxed);
    }
    if (g_deviceLost.exchange(true))
    {
        return true;
    }
    fprintf(stderr, "vulkan: the graphics card stopped responding (device lost, at %s, frame %u): a draw took too long or "
                    "failed on the GPU, so Windows reset it. Nothing more can be drawn; the game closes.\n",
            where, g_frame);
    if (g_getCheckpoints)
    {
        uint32_t count = 0;
        g_getCheckpoints(g_queue, &count, nullptr);
        std::vector<VkCheckpointDataNV> data(count, {VK_STRUCTURE_TYPE_CHECKPOINT_DATA_NV});
        g_getCheckpoints(g_queue, &count, data.data());
        data.resize(count);
        for (const VkCheckpointDataNV & c : data)
        {
            const uint32_t i = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(c.pCheckpointMarker)) - 1;
            if (i >= g_checkpointNext || g_checkpointNext - i > kCheckpointMarks)
            {
                continue;
            }
            const CheckpointMark & m = g_checkpointMarks[i % kCheckpointMarks];
            if (m.what)
            {
                fprintf(stderr, "vulkan: last on the GPU (%s): frame %u, %s\n", StageName(c.stage), m.frame, m.what);
            }
            else
            {
                fprintf(stderr, "vulkan: last on the GPU (%s): frame %u, draw %u, shaders %016llx (vertex) %016llx (fragment)\n",
                        StageName(c.stage), m.frame, m.draw, static_cast<unsigned long long>(m.vertex),
                        static_cast<unsigned long long>(m.fragment));
            }
        }
        if (data.empty())
        {
            fprintf(stderr, "vulkan: the GPU left no checkpoints\n");
        }
    }
    else
    {
        fprintf(stderr, "vulkan: to find the draw, start the game with --set gpu_checkpoints=1 (NVIDIA cards) and send d3.log\n");
    }
    fflush(stderr);
    SDL_Event quit = {};
    quit.type = SDL_QUIT;
    SDL_PushEvent(&quit);       // as if the window were closed: the game saves and ends (src/host/window.cpp)
    return true;
}

Image * ImageOf(const TextureState * t)
{
    return t ? t->image : nullptr;
}

void EndPass()
{
    if (g_rendering)
    {
        vkCmdEndRendering(Cur().frameCmd);
        FullBarrier(Cur().frameCmd);
        g_rendering = false;
    }
}

// ---- MSAA (setting msaa: 1, 2 or 4) ----
// The game draws its 3D scene with one sample a pixel, as on the Switch. With MSAA on, the
// passes that draw the scene (its colour and depth targets, at the size of the picture the
// window shows) draw into multisampled images instead, which each pass resolves into the
// game's own as it ends (dynamic rendering's resolve attachments: the colour averaged, depth
// and stencil from the first sample). Everything that reads those targets afterwards, the
// game's post effects included, sees the smoothed picture.
//
// A multisampled image holds the scene only while nothing else has written its game image:
// a pass with one sample, or an upload, leaves it stale (msaaFresh false), and the next pass
// on it then also draws with one sample, until a clear starts the picture again. So a frame
// is drawn with MSAA from its clears for as long as the game keeps to its scene targets, and
// is always drawn correctly. Colour-only passes continue an MSAA picture but do not start one,
// which keeps the full-screen post passes (no depth) at one sample.
int g_msaa = 1;                         // the setting, as allowed by the GPU
int g_sceneWidth, g_sceneHeight;        // the size of the picture the window shows
VkSampleCountFlagBits g_passSamples = VK_SAMPLE_COUNT_1_BIT;

bool MsaaFormat(VkFormat f)
{
    switch (f)
    {
    case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_B8G8R8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_B8G8R8A8_SRGB:
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_A2R10G10B10_UNORM_PACK32: case VK_FORMAT_R16G16B16A16_SFLOAT:
    case VK_FORMAT_B10G11R11_UFLOAT_PACK32: case VK_FORMAT_R16G16_SFLOAT: case VK_FORMAT_R32_SFLOAT: case VK_FORMAT_R16_SFLOAT:
    case VK_FORMAT_R8_UNORM: case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R5G6B5_UNORM_PACK16: case VK_FORMAT_B5G6R5_UNORM_PACK16:
    case VK_FORMAT_D24_UNORM_S8_UINT: case VK_FORMAT_D32_SFLOAT_S8_UINT: case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D16_UNORM:
        return true;
    default:
        return false;
    }
}

// Whether `im`'s multisampled image can carry on from where it is: fresh, at the samples wanted.
bool MsaaCurrent(const Image * im)
{
    return im->msaa && im->msaaFresh && im->msaaSamples == g_msaa;
}

// The samples the pass on the current targets draws with (the one open, or the next).
VkSampleCountFlagBits PassSamples()
{
    if (g_rendering)
    {
        return g_passSamples;
    }
    if (g_msaa <= 1)
    {
        return VK_SAMPLE_COUNT_1_BIT;
    }
    Image * color = ImageOf(g_color);
    Image * depth = ImageOf(g_depth);
    const bool hasColor = color && color->attachView, hasDepth = depth && depth->attachView;
    if (!hasColor && !hasDepth)
    {
        return VK_SAMPLE_COUNT_1_BIT;
    }
    const Image * size = hasColor ? color : depth;
    if (size->width != g_sceneWidth || size->height != g_sceneHeight || size->levels != 1 || size->layers != 1 ||
        size->viewType != VK_IMAGE_VIEW_TYPE_2D)
    {
        return VK_SAMPLE_COUNT_1_BIT;
    }
    if (hasColor && (!MsaaFormat(color->format) || (hasDepth && (depth->width != color->width || depth->height != color->height))))
    {
        return VK_SAMPLE_COUNT_1_BIT;
    }
    if (hasColor && !g_color->cleared && !MsaaCurrent(color))
    {
        return VK_SAMPLE_COUNT_1_BIT;
    }
    if (!hasDepth && !MsaaCurrent(color))
    {
        return VK_SAMPLE_COUNT_1_BIT;     // a colour-only pass continues an MSAA picture, never starts one
    }
    if (hasDepth)
    {
        const bool clearing = g_depth->clearDepthPending && (!depth->hasStencil || g_depth->clearStencilPending);
        if (!MsaaFormat(depth->format) || (!clearing && !MsaaCurrent(depth)))
        {
            return VK_SAMPLE_COUNT_1_BIT;
        }
    }
    return static_cast<VkSampleCountFlagBits>(g_msaa);
}

// `im`'s multisampled image at `samples`, made when missing (false when it cannot be).
bool MakeMsaa(Image * im, VkSampleCountFlagBits samples)
{
    if (im->msaa && im->msaaSamples == samples)
    {
        return true;
    }
    if (im->msaa)
    {
        Cur().dying.push_back(im->msaa);
        im->msaa = nullptr;
    }
    Image * m = new Image;
    m->format = im->format;
    m->width = im->width;
    m->height = im->height;
    m->isDepth = im->isDepth;
    m->hasStencil = im->hasStencil;
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = im->format;
    ci.extent = {static_cast<uint32_t>(im->width), static_cast<uint32_t>(im->height), 1};
    ci.mipLevels = ci.arrayLayers = 1;
    ci.samples = samples;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = im->isDepth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkMemoryRequirements req;
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    if (vkCreateImage(g_device, &ci, nullptr, &m->image) != VK_SUCCESS)
    {
        m->image = VK_NULL_HANDLE;
        DestroyImage(m);
        return false;
    }
    vkGetImageMemoryRequirements(g_device, m->image, &req);
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(g_device, &ai, nullptr, &m->memory) != VK_SUCCESS)
    {
        m->memory = VK_NULL_HANDLE;
        DestroyImage(m);
        return false;
    }
    vkBindImageMemory(g_device, m->image, m->memory, 0);
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = m->image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = m->format;
    vi.subresourceRange.aspectMask =
        m->isDepth ? (VK_IMAGE_ASPECT_DEPTH_BIT | (m->hasStencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) : VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    if (vkCreateImageView(g_device, &vi, nullptr, &m->attachView) != VK_SUCCESS)
    {
        m->attachView = VK_NULL_HANDLE;
        DestroyImage(m);
        return false;
    }
    // Into GENERAL in the frame's own commands (the pass that uses it comes next).
    ImageToGeneral(FrameCmd(), *m);
    im->msaa = m;
    im->msaaSamples = samples;
    im->msaaFresh = false;
    if (std::find(g_msaaHolders.begin(), g_msaaHolders.end(), im) == g_msaaHolders.end())
    {
        g_msaaHolders.push_back(im);
    }
    static bool s_told;
    if (!s_told)
    {
        s_told = true;
        fprintf(stderr, "vulkan: MSAA %dx at %dx%d\n", static_cast<int>(samples), im->width, im->height);
    }
    return true;
}

// The msaa setting, read at the start of each frame; the multisampled images go when it changes.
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
    const VkSampleCountFlags allowed = g_gpuProps.limits.framebufferColorSampleCounts & g_gpuProps.limits.framebufferDepthSampleCounts &
                                       g_gpuProps.limits.framebufferStencilSampleCounts;
    while (want > 1 && !(allowed & static_cast<VkSampleCountFlags>(want)))
    {
        want /= 2;
    }
    if (want == g_msaa)
    {
        return;
    }
    fprintf(stderr, "vulkan: MSAA %s\n", want > 1 ? (want == 2 ? "2x" : want == 4 ? "4x" : "8x") : "off");
    g_msaa = want;
    for (Image * im : g_msaaHolders)
    {
        Cur().dying.push_back(im->msaa);
        im->msaa = nullptr;
        im->msaaFresh = false;
    }
    g_msaaHolders.clear();
}

// Starts a render pass on the current targets if none is open; clears asked for since the
// last pass are applied as it begins.
bool Pass()
{
    if (g_rendering)
    {
        return true;
    }
    Image * color = ImageOf(g_color);
    Image * depth = ImageOf(g_depth);
    if ((!color || !color->attachView) && (!depth || !depth->attachView))
    {
        return false;
    }
    g_passSamples = PassSamples();
    if (g_passSamples > 1 && ((color && color->attachView && !MakeMsaa(color, g_passSamples)) ||
                              (depth && depth->attachView && !MakeMsaa(depth, g_passSamples))))
    {
        fprintf(stderr, "vulkan: no memory for MSAA; turned off\n");
        g_msaa = 1;
        g_passSamples = VK_SAMPLE_COUNT_1_BIT;
    }
    const bool multisampled = g_passSamples > 1;
    VkCommandBuffer cb = FrameCmd();
    VkRenderingAttachmentInfo ca = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingAttachmentInfo da = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingAttachmentInfo sa = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    int w = 0, h = 0;
    if (color && color->attachView)
    {
        ca.imageView = multisampled ? color->msaa->attachView : color->attachView;
        ca.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        if (multisampled)
        {
            ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            ca.resolveImageView = color->attachView;
            ca.resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL;
        }
        if (color->msaa)
        {
            color->msaaFresh = multisampled;
        }
        ca.loadOp = g_color->cleared ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        memcpy(ca.clearValue.color.float32, g_color->clearColor, sizeof(float) * 4);
        g_color->cleared = false;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &ca;
        w = color->width;
        h = color->height;
    }
    if (depth && depth->attachView)
    {
        da.imageView = multisampled ? depth->msaa->attachView : depth->attachView;
        da.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        if (multisampled)
        {
            da.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
            da.resolveImageView = depth->attachView;
            da.resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL;
        }
        if (depth->msaa)
        {
            depth->msaaFresh = multisampled;
        }
        g_lastDepth = depth;
        da.loadOp = g_depth->clearDepthPending ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        da.clearValue.depthStencil.depth = g_depth->clearDepth;
        ri.pDepthAttachment = &da;
        if (depth->hasStencil)
        {
            sa = da;
            sa.loadOp = g_depth->clearStencilPending ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            sa.clearValue.depthStencil.stencil = static_cast<uint32_t>(g_depth->clearStencil);
            ri.pStencilAttachment = &sa;
        }
        g_depth->clearDepthPending = g_depth->clearStencilPending = false;
        if (!w || depth->width < w) w = depth->width;
        if (!h || depth->height < h) h = depth->height;
    }
    ri.renderArea.extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
    ri.layerCount = 1;
    vkCmdBeginRendering(cb, &ri);
    g_rendering = true;
    return true;
}

void FlushClears()
{
    bool pending = (g_color && g_color->cleared) || (g_depth && (g_depth->clearDepthPending || g_depth->clearStencilPending));
    if (pending && !g_rendering)
    {
        Pass();
    }
    EndPass();
}

extern "C" void d3_nvn_write_counter(uint64_t address, uint64_t counter);     // src/gfx/null/nvn_null.cpp

// Reads the sample counts a slot's frame reported, once the GPU has finished it; the pool
// is reset before the slot's next frame's commands. The counts reach the game in
// FlushCounterWrites.
void ResolveCounters(FrameSlot & f)
{
    static std::vector<uint64_t> results;
    results.assign(f.queriesUsed, 0);
    if (f.queriesUsed && !f.reports.empty())
    {
        vkGetQueryPoolResults(g_device, f.queries, 0, f.queriesUsed, results.size() * sizeof(uint64_t), results.data(), sizeof(uint64_t),
                              VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
    }
    for (const CounterReport & r : f.reports)
    {
        if (!r.address)
        {
            continue;       // reported again in a later frame, whose count is the one wanted
        }
        uint64_t samples = 0;
        for (uint32_t i = r.first; i < r.first + r.count && i < f.queriesUsed; i++)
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

// Waits for the GPU to finish the frame that last used slot `i`, then frees what it used:
// the slot can be recorded into again.
void Recycle(int i)
{
    FrameSlot & f = g_slots[i];
    if (f.submitted)
    {
        DeviceLost(vkWaitForFences(g_device, 1, &f.fence, VK_TRUE, UINT64_MAX), "a frame's end");
        vkResetFences(g_device, 1, &f.fence);
        f.submitted = false;
        uint64_t stamps[2] = {};
        if (f.timed && vkGetQueryPoolResults(g_device, f.timestamps, 0, 2, sizeof stamps, stamps, sizeof(uint64_t),
                                             VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && stamps[1] >= stamps[0])
        {
            g_gpuSeconds = static_cast<double>(stamps[1] - stamps[0]) * g_gpuProps.limits.timestampPeriod * 1e-9;
        }
    }
    f.timed = false;
    ResolveCounters(f);
    // Both command buffers are free again; so is everything they read.
    vkResetCommandPool(g_device, f.pool, 0);
    vkResetDescriptorPool(g_device, f.descriptors, 0);
    d3post::FrameDone(i);
    d3fsr3::FrameDone(i);
    f.frameRing.Reset();
    f.uploadRing.Reset();
    for (Image * im : f.dying)
    {
        DestroyImage(im);
    }
    f.dying.clear();
}

// Submits the slot's command buffers; its fence is signalled when the GPU has finished them.
void SubmitSlot(VkSubmitInfo & si)
{
    FrameSlot & f = Cur();
    DeviceLost(vkQueueSubmit(g_queue, 1, &si, f.fence), "a frame's submission");
    f.submitted = true;
}

// After a frame is submitted and shown: the next slot, once the GPU has finished the frame
// that used it before (with one frame in flight, the frame just submitted).
// Whether the next frame should be recorded while the GPU still draws this one. It helps when
// the GPU sets the pace (its work takes most of the time between frames), and when the game's
// CPU work and the GPU's one after the other miss the frame's budget though either alone would
// nearly fit (issue #162: a Steam Deck at 1080p took game 11 ms + GPU 13 ms = 25 ms a frame
// waited for, and held 60 with the two overlapped). Otherwise (the game, a frame cap or the
// display sets the pace with time to spare) a frame recorded ahead waits for the display anyway,
// and frames go short-long-short-long, which the game's movement shows as judder: then each
// frame is waited for as it is shown, as with one frame in flight (unless D3_FRAMES_IN_FLIGHT
// asks). The game's time and the GPU's are measured apart from the waiting, so overlapping them
// doesn't hide the need for it.
bool g_framesInFlightAsked;
double g_gameSeconds;                       // the CPU's time for the last frame, outside presenting
bool GpuSetsThePace()
{
    static bool bound = false, missed = false;
    static double ratio = 0, last = 0, game = 0, gpu = 0;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const double interval = last > 0 ? now - last : 0;
    last = now;
    if (interval > 0 && interval < 0.25 && g_gpuSeconds > 0)
    {
        ratio += (std::min(g_gpuSeconds / interval, 1.0) - ratio) * 0.1;
        game += (std::min(g_gameSeconds, 0.25) - game) * 0.1;
        gpu += (std::min(g_gpuSeconds, 0.25) - gpu) * 0.1;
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
        // Only worth it when the GPU's part is a real share of the frame.
        const bool helps = gpu > 0.2 * budget && game > 0.1 * budget;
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
            fprintf(stderr, "vulkan: %s (game %.1f ms, GPU %.1f ms a frame)\n",
                    !on ? "the GPU keeps up: each frame is waited for as it is shown"
                    : bound ? "the GPU sets the pace: the next frame is drawn while it works"
                            : "game and GPU one after the other miss the frame: the next frame is drawn while the GPU works",
                    game * 1000, gpu * 1000);
        }
    }
    return bound || missed;
}

void NextSlot()
{
    const int shown = g_slot;
    g_slot = (g_slot + 1) % g_framesInFlight;
    Recycle(g_slot);
    if (g_framesInFlight > 1 && !g_framesInFlightAsked && !GpuSetsThePace() && g_slots[shown].submitted)
    {
        DeviceLost(vkWaitForFences(g_device, 1, &g_slots[shown].fence, VK_TRUE, UINT64_MAX), "the frame shown");   // Recycle resets it later
    }
    CountsRestart();
}

// Submits the uploads and the frame recorded so far and waits for them and every frame
// before, then frees what they used (the game asked the queue to finish, or nothing was
// shown). The same slot is recorded into next.
void SubmitAndWait()
{
    FlushClears();
    VkCommandBuffer cbs[2];
    uint32_t n = 0;
    if (g_uploadOpen)
    {
        vkEndCommandBuffer(Cur().uploadCmd);
        cbs[n++] = Cur().uploadCmd;
        g_uploadOpen = false;
    }
    if (g_frameOpen)
    {
        vkEndCommandBuffer(Cur().frameCmd);
        cbs[n++] = Cur().frameCmd;
        g_frameOpen = false;
    }
    if (n)
    {
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = n;
        si.pCommandBuffers = cbs;
        SubmitSlot(si);
    }
    // Oldest first, so that a count reported in two frames ends with the later one.
    for (int k = 1; k <= g_framesInFlight; k++)
    {
        Recycle((g_slot + k) % g_framesInFlight);
    }
    CountsRestart();
}

// ---- memory pools ----
// Nothing is wrapped: the GPU reads copies taken at each draw.

int PoolInitialize(PoolState * pool, const PoolState * builder)
{
    pool->memory = builder->memory;
    pool->size = builder->size;
    return 1;
}

void PoolFinalize(PoolState * pool)
{
    (void)pool;
}

// ---- device ----

int DeviceInitialize(void * device, const void * builder)
{
    (void)device;
    (void)builder;
    return 1;
}

// ---- textures (layout as in the Metal driver) ----

void TextureBuilderSetDefaults(TextureDesc * b)
{
    memset(b, 0, sizeof(*b));
    b->width = b->height = b->depth = 1;
    b->target = 1;
    b->levels = 1;
    b->swizzle[0] = 2; b->swizzle[1] = 3; b->swizzle[2] = 4; b->swizzle[3] = 5;
}
void TextureBuilderSetSwizzle(TextureDesc * b, int r, int g, int bl, int a)
{
    b->swizzle[0] = r; b->swizzle[1] = g; b->swizzle[2] = bl; b->swizzle[3] = a;
}
void TextureBuilderSetSize3D(TextureDesc * b, int w, int h, int d) { b->width = w; b->height = h; b->depth = d; }
void TextureBuilderSetFormat(TextureDesc * b, int format) { b->format = format; }
void TextureBuilderSetTarget(TextureDesc * b, int target) { b->target = target; }
void TextureBuilderSetFlags(TextureDesc * b, int flags) { b->flags = flags; }
void TextureBuilderSetLevels(TextureDesc * b, int levels) { b->levels = levels < 1 ? 1 : levels; }
void TextureBuilderSetStorage(TextureDesc * b, PoolState * pool, ptrdiff_t offset) { b->pool = pool; b->offset = offset; }
void TextureBuilderSetStride(TextureDesc * b, ptrdiff_t stride) { b->stride = stride; }

VkComponentSwizzle Swizzle(int s)
{
    switch (s)
    {
    case 0: return VK_COMPONENT_SWIZZLE_ZERO;
    case 1: return VK_COMPONENT_SWIZZLE_ONE;
    case 3: return VK_COMPONENT_SWIZZLE_G;
    case 4: return VK_COMPONENT_SWIZZLE_B;
    case 5: return VK_COMPONENT_SWIZZLE_A;
    default: return VK_COMPONENT_SWIZZLE_R;
    }
}

size_t AlignUp(size_t v, size_t a) { return (v + a - 1) / a * a; }
const int kTextureFlagLinear = 0x10;

size_t RowStride(const TextureDesc & d)
{
    return d.stride > 0 ? static_cast<size_t>(d.stride) : static_cast<size_t>(d.width) * Format(d.format).bytes;
}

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
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    memset(t, 0, sizeof(*t));
    t->desc = *b;
    FormatInfo f = Format(b->format);
    if (f.vk == VK_FORMAT_UNDEFINED)
    {
        fprintf(stderr, "vulkan: texture format %d is not mapped yet; the texture is left empty\n", b->format);
        return 1;
    }
    VkComponentMapping swizzle = {Swizzle(b->swizzle[0]), Swizzle(b->swizzle[1]), Swizzle(b->swizzle[2]), Swizzle(b->swizzle[3])};
    if (b->format == 59)
    {
        // NVN's RGB5A1 has red in the low bits, as its RGB565; the Vulkan format every GPU has
        // (A1R5G5B5) has blue there, so red and blue change places (issue #120).
        for (VkComponentSwizzle * c : {&swizzle.r, &swizzle.g, &swizzle.b, &swizzle.a})
        {
            *c = *c == VK_COMPONENT_SWIZZLE_R ? VK_COMPONENT_SWIZZLE_B : *c == VK_COMPONENT_SWIZZLE_B ? VK_COMPONENT_SWIZZLE_R : *c;
        }
    }
    bool identity = b->swizzle[0] == 2 && b->swizzle[1] == 3 && b->swizzle[2] == 4 && b->swizzle[3] == 5;
    VkImageViewType type = b->target == 8 ? VK_IMAGE_VIEW_TYPE_CUBE : b->target == 2 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
    bool renderable = !f.block && identity && type == VK_IMAGE_VIEW_TYPE_2D;
    const int skip = f.block && g_decodeBC && g_halfDecoded && type != VK_IMAGE_VIEW_TYPE_3D && b->levels > 1 &&
                             (b->width >= 512 || b->height >= 512) ? 1 : 0;
    t->image = MakeImage(f.block && g_decodeBC ? DecodedFormat(f.vk) : f.vk, std::max(b->width >> skip, 1), std::max(b->height >> skip, 1),
                         type == VK_IMAGE_VIEW_TYPE_3D ? b->depth : 1, b->levels - skip,
                         type == VK_IMAGE_VIEW_TYPE_CUBE ? 6 : 1, type, f.depth, f.stencil, swizzle, renderable);
    if (t->image)
    {
        t->image->skip = skip;
    }
    if (!t->image)
    {
        fprintf(stderr, "vulkan: could not create a %dx%d texture of format %d\n", b->width, b->height, b->format);
    }
    return 1;
}

void TextureFinalize(TextureState * t)
{
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (!t->image)
    {
        return;
    }
    if (g_color == t || g_depth == t)
    {
        EndPass();
        g_color = g_color == t ? nullptr : g_color;
        g_depth = g_depth == t ? nullptr : g_depth;
    }
    Cur().dying.push_back(t->image);
    t->image = nullptr;
}

ptrdiff_t TextureGetStride(const TextureState * t) { return static_cast<ptrdiff_t>(RowStride(t->desc)); }
int TextureGetWidth(const TextureState * t) { return t->desc.width; }
int TextureGetHeight(const TextureState * t) { return t->desc.height; }
int TextureGetFormat(const TextureState * t) { return t->desc.format; }

// The Switch GPU's block-linear layout (see the Metal driver).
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

void Deswizzle3D(const uint8_t * src, uint8_t * dst, size_t rowBytes, size_t rows, size_t slices)
{
    size_t blockHeight = 1, blockDepth = 16;
    while (blockDepth > 1 && slices <= blockDepth / 2)
    {
        blockDepth /= 2;
    }
    size_t tilesAcross = AlignUp(rowBytes, 64) / 64;
    size_t blocksDown = AlignUp(rows, 8 * blockHeight) / (8 * blockHeight);
    size_t sliceBytes = 512 * blockHeight;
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

// Copies plain rows into one level (and layer) of an image, through the upload ring.
void UploadLevel(Image * im, int level, int layer, int w, int h, int d, const void * plain, size_t bytes, size_t rowBytes,
                 size_t rows, const FormatInfo & f);

#ifdef D3_BC_DECODE
// Decodes rows of BC blocks into texels of DecodedFormat (4x4 per block, the last blocks'
// spare texels included), then uploads those.
void UploadDecoded(Image * im, int level, int layer, int w, int h, const uint8_t * blocks, size_t rowBytes, size_t rows,
                   const FormatInfo & f)
{
    const size_t across = rowBytes / f.bytes;
    const int texel = f.vk == VK_FORMAT_BC4_UNORM_BLOCK ? 1 : f.vk == VK_FORMAT_BC5_UNORM_BLOCK ? 2 : 4;
    const size_t pitch = across * 4 * texel;
    static thread_local std::vector<uint8_t> out;
    out.resize(pitch * rows * 4);
    for (size_t by = 0; by < rows; by++)
    {
        for (size_t bx = 0; bx < across; bx++)
        {
            const uint8_t * block = blocks + by * rowBytes + bx * f.bytes;
            uint8_t * dst = out.data() + by * 4 * pitch + bx * 4 * texel;
            switch (f.vk)
            {
            case VK_FORMAT_BC1_RGBA_UNORM_BLOCK: case VK_FORMAT_BC1_RGBA_SRGB_BLOCK: bcdec_bc1(block, dst, static_cast<int>(pitch)); break;
            case VK_FORMAT_BC2_UNORM_BLOCK: case VK_FORMAT_BC2_SRGB_BLOCK: bcdec_bc2(block, dst, static_cast<int>(pitch)); break;
            case VK_FORMAT_BC3_UNORM_BLOCK: case VK_FORMAT_BC3_SRGB_BLOCK: bcdec_bc3(block, dst, static_cast<int>(pitch)); break;
            case VK_FORMAT_BC4_UNORM_BLOCK: bcdec_bc4(block, dst, static_cast<int>(pitch)); break;
            case VK_FORMAT_BC5_UNORM_BLOCK: bcdec_bc5(block, dst, static_cast<int>(pitch)); break;
            default: bcdec_bc7(block, dst, static_cast<int>(pitch)); break;
            }
        }
    }
    FormatInfo plain = {DecodedFormat(f.vk), texel};
    UploadLevel(im, level, layer, w, h, 1, out.data(), out.size(), pitch, rows * 4, plain);
}
#endif

void UploadLevel(Image * im, int level, int layer, int w, int h, int d, const void * plain, size_t bytes, size_t rowBytes,
                 size_t rows, const FormatInfo & f)
{
#ifdef D3_BC_DECODE
    if (f.block && g_decodeBC)
    {
        if (level < im->skip)
        {
            return;     // a level not kept (g_halfDecoded): not even decoded
        }
        UploadDecoded(im, level - im->skip, layer, w, h, static_cast<const uint8_t *>(plain), rowBytes, rows, f);
        return;
    }
#endif
    VkBuffer buffer;
    VkDeviceSize offset;
    uint8_t * at = Cur().uploadRing.Take(bytes, 16, &buffer, &offset);
    if (!at)
    {
        return;
    }
    memcpy(at, plain, bytes);
    VkBufferImageCopy c = {};
    c.bufferOffset = offset;
    // Rows given in texels (or block columns times 4 for compressed formats).
    c.bufferRowLength = f.block ? static_cast<uint32_t>(rowBytes / f.bytes * 4) : static_cast<uint32_t>(rowBytes / f.bytes);
    c.bufferImageHeight = f.block ? static_cast<uint32_t>(rows * 4) : static_cast<uint32_t>(rows);
    c.imageSubresource.aspectMask = im->isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    c.imageSubresource.mipLevel = level;
    c.imageSubresource.baseArrayLayer = layer;
    c.imageSubresource.layerCount = 1;
    c.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<uint32_t>(d)};
    VkCommandBuffer cb = UploadCmd();
    FullBarrier(cb);
    vkCmdCopyBufferToImage(cb, buffer, im->image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    FullBarrier(cb);
}

void TextureFlushTexels(TextureState * t, const void * view, const void * region)
{
    (void)view;
    (void)region;
    d3_nvn_called("nvnTextureFlushTexels");
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Image * im = ImageOf(t);
    if (!im || !t->desc.pool || !t->desc.pool->memory || im->isDepth)
    {
        return;
    }
    im->msaaFresh = false;
    FormatInfo f = Format(t->desc.format);
    const uint8_t * src = static_cast<const uint8_t *>(t->desc.pool->memory) + t->desc.offset;
    if (t->desc.target == 2)
    {
        size_t rowBytes = static_cast<size_t>(t->desc.width) * f.bytes;
        std::vector<uint8_t> plain(rowBytes * t->desc.height * t->desc.depth);
        Deswizzle3D(src, plain.data(), rowBytes, t->desc.height, t->desc.depth);
        UploadLevel(im, 0, 0, t->desc.width, t->desc.height, t->desc.depth, plain.data(), plain.size(), rowBytes, t->desc.height, f);
        return;
    }
    if (t->desc.flags & kTextureFlagLinear)
    {
        size_t stride = RowStride(t->desc);
        size_t rowBytes = static_cast<size_t>(t->desc.width) * f.bytes;
        std::vector<uint8_t> plain(rowBytes * t->desc.height);
        for (int y = 0; y < t->desc.height; y++)
        {
            memcpy(plain.data() + y * rowBytes, src + y * stride, rowBytes);
        }
        UploadLevel(im, 0, 0, t->desc.width, t->desc.height, 1, plain.data(), plain.size(), rowBytes, t->desc.height, f);
        return;
    }
    int faces = t->desc.target == 8 ? 6 : 1;
    std::vector<uint8_t> plain;
    for (int face = 0; face < faces; face++)
    {
        for (int level = 0; level < t->desc.levels; level++)
        {
            int w = t->desc.width >> level ? t->desc.width >> level : 1;
            int h = t->desc.height >> level ? t->desc.height >> level : 1;
            size_t rowBytes = f.block ? (static_cast<size_t>(w) + 3) / 4 * f.bytes : static_cast<size_t>(w) * f.bytes;
            size_t rows = f.block ? (static_cast<size_t>(h) + 3) / 4 : static_cast<size_t>(h);
            plain.resize(rowBytes * rows);
            Deswizzle(src, plain.data(), rowBytes, rows, f.block ? (static_cast<size_t>(t->desc.height) + 3) / 4 : static_cast<size_t>(t->desc.height));
            UploadLevel(im, level, face, w, h, 1, plain.data(), plain.size(), rowBytes, rows, f);
            src += LevelSize(f, w, h, 1, t->desc.height);
        }
    }
}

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
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    TextureState * color = numColors > 0 && colors ? colors[0] : nullptr;
    if (color == g_color && depth == g_depth)
    {
        return;
    }
    FlushClears();
    g_color = color;
    g_depth = depth;
}

void ClearColor(void * cb, int index, const float * color, int mask)
{
    (void)cb;
    (void)mask;
    d3_nvn_called("nvnCommandBufferClearColor");
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (index != 0 || !g_color)
    {
        return;
    }
    EndPass();
    memcpy(g_color->clearColor, color, sizeof(g_color->clearColor));
    g_color->cleared = true;
}

void ClearDepthStencil(void * cb, float depth, uint8_t depthMask, int stencil, int stencilMask)  // NVNboolean depthMask
{
    (void)cb;
    d3_nvn_called("nvnCommandBufferClearDepthStencil");
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (!g_depth)
    {
        return;
    }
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

// ---- counters ----
// Sample counts (counter type 1, SAMPLES_PASSED) come from occlusion queries; see
// ResolveCounters. Other counters, such as timestamps, are answered as the do-nothing
// driver answers them.

void ResetCounter(void * cb, int type)
{
    (void)cb;
    d3_nvn_called("nvnCommandBufferResetCounter");
    std::lock_guard<std::recursive_mutex> lock(g_lock);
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
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (type != 1 || !Cur().queries)
    {
        d3_nvn_write_counter(address, 0);
        return;
    }
    if (address)
    {
        // Not finished until ResolveCounters writes it (the game looks for either field
        // to be set).
        memset(reinterpret_cast<void *>(address), 0, 16);
        for (auto & w : g_counterWrites)
        {
            if (w.first == address)
            {
                w.first = 0;        // that query has been used again; its old count is not wanted
            }
        }
        for (FrameSlot & f : g_slots)
        {
            for (CounterReport & r : f.reports)
            {
                if (r.address == address)
                {
                    r.address = 0;  // the same, for a frame still on the GPU
                }
            }
        }
        Cur().reports.push_back({address, g_countFirst, Cur().queriesUsed - g_countFirst, g_countIncomplete || !g_counting});
    }
}

// ---- samplers and the tables that number textures and samplers ----

// The Graphics mod's choices as the game started (the graphics setting).
#define D3_MOD_GFX_ANISOTROPY (d3_mod_start_has("graphics", "Anisotropic") ? 16 : 0)
#define D3_MOD_GFX_MIP_BIAS (d3_mod_start_has("graphics", "TextureDetail") ? -0.5f : 0.0f)

void SamplerBuilderSetDefaults(SamplerDesc * b)
{
    memset(b, 0, sizeof(*b));
    b->wrap[0] = b->wrap[1] = b->wrap[2] = 7;
}
void SamplerBuilderSetMinMagFilter(SamplerDesc * b, int minFilter, int magFilter) { b->minFilter = minFilter; b->magFilter = magFilter; }
void SamplerBuilderSetWrapMode(SamplerDesc * b, int s, int t, int r) { b->wrap[0] = s; b->wrap[1] = t; b->wrap[2] = r; }

VkSamplerAddressMode Wrap(int mode)
{
    switch (mode)
    {
    case 1: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    case 6: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case 2: case 3: return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
    case 5: case 4: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    default: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    }
}

VkSampler MakeSampler(const SamplerDesc * builder, float extraBias);

int SamplerInitialize(SamplerDesc * sampler, const SamplerDesc * builder)
{
    *sampler = *builder;
    sampler->vk = MakeSampler(builder, 0.0f);
    return 1;
}

// The texture mip bias for the 3D picture's draws while FSR 3 renders it smaller
// (d3_scene_lod_bias, from src/mods/fsr3.cpp), 0 otherwise. Its samplers are made once each
// (BiasedSampler).
float g_sceneLodBias;
std::mutex g_biasedLock;
std::map<std::tuple<int, int, int, int, int, int>, VkSampler> g_biasedSamplers;

extern "C" void d3_scene_lod_bias(float bias)
{
    // In eighths, so a size moving with dynamic resolution makes a handful of samplers, not one a frame.
    g_sceneLodBias = roundf(bias * 8.0f) / 8.0f;
}

VkSampler BiasedSampler(const SamplerDesc * d, float bias)
{
    std::lock_guard<std::mutex> lock(g_biasedLock);
    const auto key = std::make_tuple(d->minFilter, d->magFilter, d->wrap[0], d->wrap[1], d->wrap[2],
                                     static_cast<int>(roundf(bias * 8.0f)));
    auto it = g_biasedSamplers.find(key);
    if (it != g_biasedSamplers.end())
    {
        return it->second;
    }
    VkSampler made = MakeSampler(d, bias);
    g_biasedSamplers[key] = made;
    return made;
}

VkSampler MakeSampler(const SamplerDesc * builder, float extraBias)
{
    VkSamplerCreateInfo ci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    bool minLinear = !(builder->minFilter == 0 || builder->minFilter == 2 || builder->minFilter == 4);
    ci.minFilter = minLinear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    ci.magFilter = builder->magFilter == 0 ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    bool mipmapped = builder->minFilter >= 2;
    ci.mipmapMode = builder->minFilter < 4 ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
    ci.maxLod = mipmapped ? VK_LOD_CLAMP_NONE : 0.25f;
    ci.mipLodBias = D3_MOD_GFX_MIP_BIAS + extraBias;
    if (ci.mipLodBias < -g_gpuProps.limits.maxSamplerLodBias)
    {
        ci.mipLodBias = -g_gpuProps.limits.maxSamplerLodBias;
    }
    ci.addressModeU = Wrap(builder->wrap[0]);
    ci.addressModeV = Wrap(builder->wrap[1]);
    ci.addressModeW = Wrap(builder->wrap[2]);
    ci.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    if (D3_MOD_GFX_ANISOTROPY > 1 && minLinear && mipmapped)
    {
        ci.anisotropyEnable = VK_TRUE;
        ci.maxAnisotropy = D3_MOD_GFX_ANISOTROPY;
    }
    VkSampler made = VK_NULL_HANDLE;
    vkCreateSampler(g_device, &ci, nullptr, &made);
    return made;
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

// ---- small state objects (as in the Metal driver) ----

void AttribSetDefaults(AttribState * a) { memset(a, 0, sizeof(*a)); }
void AttribSetFormat(AttribState * a, int format, ptrdiff_t offset) { a->format = format; a->offset = static_cast<uint32_t>(offset); a->set = 1; }
void AttribSetStreamIndex(AttribState * a, int stream) { a->stream = stream; }
void StreamSetDefaults(StreamState * s) { s->stride = 0; s->divisor = 0; }
void StreamSetStride(StreamState * s, ptrdiff_t stride) { s->stride = static_cast<int32_t>(stride); }
void BlendSetDefaults(BlendDesc * b) { *b = BlendDesc{2, 1, 2, 1, 1, 1, 0, 0}; }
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
    d->depthFunc = 2;
    d->frontFunc = d->backFunc = 8;
    d->frontFail = d->frontDepthFail = d->frontPass = 1;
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

struct Shader {
    VkShaderModule module = VK_NULL_HANDLE;
    int stage = 0;
    uint32_t inputs = 0, integerInputs = 0;    // bit L: the shader reads vertex input L (as integers)
    uint32_t signedInputs = 0;                  // bit L: ...as signed integers (PS4 shaders)
    uint32_t cbufs = 0;                         // bit N: constant block c[N]
    uint32_t textures = 0;                      // bit B: texture binding B
    uint8_t textureKind[16] = {};               // 0 2D, 1 3D, 2 cube, 3 a cube map read as a 2D array (PS4)
    uint64_t hash = 0;
    // PS4 shaders (tools/ps4shader, see Ps4ShaderFor) take separate images and samplers, and say more:
    bool ps4 = false;
    uint32_t ubufs = 0;                         // bit N: c[N] is a uniform buffer (else a storage buffer)
    uint32_t samplers = 0;                      // bit U: the sampler of texture unit U
    uint32_t linear = 0;                        // bit U: ...is a linear, clamped one of the renderer's
    uint32_t push = 0;                          // the size of its push constants (which it does not read)
    uint32_t lights = 0;                        // bit N: c[N] is CBLights, in the PS4's layout (LightsPs4)
    uint16_t stubs = 0;                         // bit U: texture unit U gets a stand-in
    uint8_t stubKind[16] = {};                  // its kind, a StubKind
    std::vector<uint8_t> data;                  // the bytes of c[kPs4DataBuffer], if it reads it
    // Its descriptor set: set 0 for a vertex shader, set 1 for a fragment shader (MakeShader).
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    // Its pipeline library (g_gpl, ShaderLibrary): the shader compiled on its own; a vertex
    // shader's second one draws lines instead of filled triangles.
    std::mutex libLock;
    VkPipeline lib[2] = {};
    bool libTried[2] = {};
};

std::unordered_map<uint64_t, Shader *> g_shaders;   // null when there is no translation
unsigned g_missingShaders;
std::mutex g_shaderMapLock;     // g_shaders and g_ps4Shaders: the render, warm-up and library threads look shaders up

std::string CacheFolder()
{
    static std::string folder;
    if (folder.empty())
    {
        const char * env = getenv("D3_SHADER_CACHE");
        folder = env ? env : D3_DEFAULT_SHADER_CACHE;
        std::error_code ignored;
        std::filesystem::create_directories(folder, ignored);  // with the folders above it
    }
    return folder;
}

bool ReadFile(const std::string & path, std::vector<char> & out)
{
    FILE * f = fopen(path.c_str(), "rb");
    if (!f)
    {
        return false;
    }
    fseek(f, 0, SEEK_END);
    long long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? static_cast<size_t>(n) : 0);
    size_t got = n > 0 ? fread(out.data(), 1, out.size(), f) : 0;
    fclose(f);
    return got == out.size();
}

// Shader modules and pipelines are made on the first draw that needs them, so many in
// the first seconds: each is timed for the startup log, and the window is kept answering
// Windows meanwhile (host/startup.h).
double SecondsSince(std::chrono::steady_clock::time_point began)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
}

VkResult MakeShaderModule(const VkShaderModuleCreateInfo * ci, VkShaderModule * out)
{
    d3_startup_keepalive();
    const auto began = std::chrono::steady_clock::now();
    VkResult r = vkCreateShaderModule(g_device, ci, nullptr, out);
    d3_startup_add(D3_STARTUP_SHADERS, SecondsSince(began), 0);
    return r;
}

// The pipelines' cache (pipeline_cache.cpp's part, below): what the driver compiled, kept
// between runs. Null when the driver gives none.
VkPipelineCache g_pipelineCache = VK_NULL_HANDLE;

VkResult MakePipeline(const VkGraphicsPipelineCreateInfo * gp, VkPipeline * out)
{
    d3_startup_keepalive();
    const auto began = std::chrono::steady_clock::now();
    VkResult r = vkCreateGraphicsPipelines(g_device, g_pipelineCache, 1, gp, nullptr, out);
    d3_startup_add(D3_STARTUP_PIPELINES, SecondsSince(began), 0);
    return r;
}

void ParsePs4(const std::vector<char> & vk, Shader * s);

// "// d3: stage=v inputs=0f,1i cbufs=1,3 textures=0:2d" (tools/shader_translate.py)
void ParseInterface(const std::vector<char> & glsl, Shader * s)
{
    std::string text(glsl.begin(), glsl.end());
    size_t at = text.find("// d3:");
    if (at == std::string::npos)
    {
        return;
    }
    std::string line = text.substr(at, text.find('\n', at) - at);
    auto field = [&](const char * name) {
        size_t p = line.find(name);
        if (p == std::string::npos)
        {
            return std::string();
        }
        p += strlen(name);
        return line.substr(p, line.find(' ', p) - p);
    };
    std::string inputs = field("inputs="), cbufs = field("cbufs="), textures = field("textures=");
    for (size_t p = 0; p < inputs.size();)
    {
        int loc = atoi(inputs.c_str() + p);
        while (p < inputs.size() && isdigit(static_cast<unsigned char>(inputs[p]))) p++;
        if (loc >= 0 && loc < 32)
        {
            s->inputs |= 1u << loc;
            if (p < inputs.size() && (inputs[p] == 'i' || inputs[p] == 's')) s->integerInputs |= 1u << loc;
            if (p < inputs.size() && inputs[p] == 's') s->signedInputs |= 1u << loc;
        }
        while (p < inputs.size() && inputs[p] != ',') p++;
        if (p < inputs.size()) p++;
    }
    for (size_t p = 0; p < cbufs.size();)
    {
        int n = atoi(cbufs.c_str() + p);
        if (n >= 0 && n < 24) s->cbufs |= 1u << n;
        while (p < cbufs.size() && cbufs[p] != ',') p++;
        if (p < cbufs.size()) p++;
    }
    for (size_t p = 0; p < textures.size();)
    {
        int b = atoi(textures.c_str() + p);
        size_t colon = textures.find(':', p), comma = textures.find(',', p);
        if (b >= 0 && b < 16)
        {
            s->textures |= 1u << b;
            if (colon != std::string::npos && (comma == std::string::npos || colon < comma))
            {
                s->textureKind[b] = textures.compare(colon + 1, 2, "3d") == 0        ? 1
                                    : textures.compare(colon + 1, 4, "cube") == 0    ? 2
                                    : textures.compare(colon + 1, 7, "2darray") == 0 ? 3
                                                                                     : 0;
            }
        }
        while (p < textures.size() && textures[p] != ',') p++;
        if (p < textures.size()) p++;
    }
}

// A shader's resources go in descriptor set 0 for a vertex shader and set 1 for a fragment one, so
// that each can be compiled without knowing the other (pipeline libraries, below). The
// translations (tools/shader_translate.py, tools/ps4shader) all use set 0: a fragment shader's
// SPIR-V is changed to set 1 as it loads.
void FragmentSet(std::vector<char> & spv)
{
    size_t words = spv.size() / 4;
    std::vector<uint32_t> w(words);
    memcpy(w.data(), spv.data(), words * 4);
    if (words < 5 || w[0] != 0x07230203u)
    {
        return;
    }
    for (size_t i = 5; i < words;)
    {
        uint32_t op = w[i] & 0xffff, length = w[i] >> 16;
        if (!length || i + length > words)
        {
            break;
        }
        if (op == 71 && length == 4 && w[i + 2] == 34)     // OpDecorate <id> DescriptorSet <n>
        {
            w[i + 3] = 1;
        }
        i += length;
    }
    memcpy(spv.data(), w.data(), words * 4);
}

void MakeSetLayout(Shader * s);

// A shader from its translation: `meta` is its .glsl (Switch) or .vk (PS4). `timed` counts the
// work in the startup totals (the render thread's loads).
Shader * MakeShader(std::vector<char> & spv, const std::vector<char> & meta, uint64_t hash, int stage, bool ps4, bool timed)
{
    Shader * s = new Shader;
    s->stage = stage;
    s->hash = hash;
    s->ps4 = ps4;
    if (ps4)
    {
        ParsePs4(meta, s);
    }
    else
    {
        ParseInterface(meta, s);
    }
    if (stage == 1)
    {
        FragmentSet(spv);
    }
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = spv.size();
    ci.pCode = reinterpret_cast<const uint32_t *>(spv.data());
    VkResult r = timed ? MakeShaderModule(&ci, &s->module) : vkCreateShaderModule(g_device, &ci, nullptr, &s->module);
    if (r != VK_SUCCESS)
    {
        delete s;
        return nullptr;
    }
    MakeSetLayout(s);
    return s;
}

// Keeps a shader just loaded in its map, unless another thread loaded the same one meanwhile.
Shader * Remember(std::unordered_map<uint64_t, Shader *> & map, uint64_t hash, Shader * s)
{
    std::lock_guard<std::mutex> lock(g_shaderMapLock);
    auto known = map.find(hash);
    if (known != map.end() && known->second)
    {
        if (s)
        {
            vkDestroyShaderModule(g_device, s->module, nullptr);
            delete s;       // (its set layout stays: this is rare)
        }
        return known->second;
    }
    map[hash] = s;
    return s;
}

Shader * ShaderFor(const void * code, size_t size, size_t instructionBytes, int * stage, uint64_t * hashOut)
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
    {
        std::lock_guard<std::mutex> lock(g_shaderMapLock);
        auto known = g_shaders.find(hash);
        if (known != g_shaders.end())
        {
            return known->second;
        }
    }
    char name[32];
    snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(hash));
    std::string base = CacheFolder() + "/" + name;
    static const std::string skipList = Troubleshooting("D3_SHADER_SKIP", "shader_skip");
    const char * skip = skipList.empty() ? nullptr : skipList.c_str();
    Shader * s = nullptr;
    std::vector<char> spv, glsl;
    if (!(skip && strstr(skip, name)) && ReadFile(base + ".spv", spv) && spv.size() >= 4 && ReadFile(base + ".glsl", glsl))
    {
        s = MakeShader(spv, glsl, hash, *stage, false, true);
        if (!s)
        {
            fprintf(stderr, "vulkan: shader %s does not load\n", name);
        }
    }
    else if (!(skip && strstr(skip, name)))
    {
        struct stat st;
        std::string codePath = base + ".code";
        if (stat(codePath.c_str(), &st) != 0)
        {
            if (FILE * f = fopen(codePath.c_str(), "wb"))
            {
                fwrite(code, 1, instructionBytes, f);
                fclose(f);
            }
        }
        g_missingShaders++;
    }
    return Remember(g_shaders, hash, s);
}

// PS4 shaders (tools/ps4shader, as in the Metal driver): the PS4 version of a Switch shader, or
// a PS4 program the game loaded from a converted shader file (tools/ps4shader/direct.py),
// named by its hash in D3_PS4_SHADERS: <hash>.spv, and <hash>.vk saying what to bind (its
// format is in tools/ps4shader/main.cpp). Varyings only match between two PS4 shaders, so a
// draw uses them when both of its shaders have one (UsePs4).
std::unordered_map<uint64_t, Shader *> g_ps4Shaders;     // null when there is none

// Stand-ins for textures only the PS4 build has, so its shader draws as the Switch one does.
enum StubKind : uint8_t { kStubWhite, kStubFlatNormal, kStubKinds };
// The constant block of a table a PS4 program reads from its own address (main.cpp's
// kVkInlineBuffer), and of the clip planes it is given but never reads (kVkClipPlanes).
constexpr int kPs4DataBuffer = 21;     // (22, the clip planes, gets zeros like any block with no data)

void ParsePs4(const std::vector<char> & vk, Shader * s)
{
    ParseInterface(vk, s);
    std::string text(vk.begin(), vk.end());
    size_t start = 0;
    while (start < text.size())
    {
        size_t end = text.find('\n', start);
        std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        start = end == std::string::npos ? text.size() : end + 1;
        char kind[16] = {};
        int n = 0;
        auto field = [&](const char * name) {
            size_t p = line.find(name);
            return p == std::string::npos ? std::string() : line.substr(p + strlen(name), line.find(' ', p) - p - strlen(name));
        };
        if (line.compare(0, 6, "// d3:") == 0)
        {
            for (const char * name : {"ubufs=", "samplers=", "linear="})
            {
                uint32_t & bits = name[0] == 'u' ? s->ubufs : name[0] == 's' ? s->samplers : s->linear;
                std::string list = field(name);
                for (size_t p = 0; p < list.size();)
                {
                    int v = atoi(list.c_str() + p);
                    if (v >= 0 && v < 32) bits |= 1u << v;
                    while (p < list.size() && list[p] != ',') p++;
                    if (p < list.size()) p++;
                }
            }
            s->push = static_cast<uint32_t>(atoi(field("push=").c_str()));
        }
        else if (sscanf(line.c_str(), "// d3-ps4 lights %d", &n) == 1 && n >= 0 && n < 24)
        {
            s->lights |= 1u << n;
        }
        else if (sscanf(line.c_str(), "// d3-ps4 stub %d %15s", &n, kind) == 2 && n >= 0 && n < 16)
        {
            s->stubs |= 1u << n;
            s->stubKind[n] = strcmp(kind, "flatnormal") == 0 ? kStubFlatNormal : kStubWhite;
        }
        else if (line.compare(0, 15, "// d3-ps4 data ") == 0)
        {
            size_t at = line.find(' ', 15);
            if (atoi(line.c_str() + 15) != kPs4DataBuffer || at == std::string::npos)
            {
                break;
            }
            for (size_t i = at + 1; i + 1 < line.size(); i += 2)
            {
                char byte[3] = {line[i], line[i + 1], 0};
                s->data.push_back(static_cast<uint8_t>(strtoul(byte, nullptr, 16)));
            }
        }
        else if (!line.empty())
        {
            break;
        }
    }
}

// Where the PS4 shaders' translations are (D3_PS4_SHADERS), or empty.
const std::string & Ps4Folder()
{
    static std::string folder;
    static bool looked;
    if (!looked)
    {
        looked = true;
        const char * env = getenv("D3_PS4_SHADERS");
        folder = env ? env : D3_DEFAULT_PS4_SHADERS;
        if (!folder.empty())
        {
            fprintf(stderr, "vulkan: PS4 shaders from %s\n", folder.c_str());
        }
    }
    return folder;
}

Shader * Ps4ShaderFor(uint64_t hash, int stage)
{
    const std::string & folder = Ps4Folder();
    if (folder.empty())
    {
        return nullptr;
    }
    {
        std::lock_guard<std::mutex> lock(g_shaderMapLock);
        auto known = g_ps4Shaders.find(hash);
        if (known != g_ps4Shaders.end())
        {
            return known->second;
        }
    }
    char name[32];
    snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(hash));
    std::string base = folder + "/" + name;
    Shader * s = nullptr;
    std::vector<char> spv, vk;
    if (!ReadFile(base + ".spv", spv) || spv.size() < 4 || !ReadFile(base + ".vk", vk))
    {
        // The hand-written gamma and FXAA shaders are compiled by the setup step (ps4pack
        // with glslang); without them those passes are not drawn.
        fprintf(stderr, "vulkan: no PS4 shader %s.spv/.vk in %s; its draws are left out\n", name, folder.c_str());
    }
    else
    {
        s = MakeShader(spv, vk, hash, stage, true, true);
        if (!s)
        {
            fprintf(stderr, "vulkan: PS4 shader %s does not load\n", name);
        }
    }
    return Remember(g_ps4Shaders, hash, s);
}

// Loaded on the first draw that could use it, as in the Metal driver.
Shader * Ps4ShaderOf(ProgramState * p)
{
    if (!p->ps4Looked)
    {
        p->ps4Looked = 1;
        p->ps4 = Ps4ShaderFor(p->hash, p->stage);
    }
    return p->ps4;
}

bool g_usePs4;      // this draw's shaders are the PS4 pair

bool UsePs4()
{
    return g_draw.program[0] && g_draw.program[1] && Ps4ShaderOf(g_draw.program[0]) && Ps4ShaderOf(g_draw.program[1]);
}

Shader * ActiveShader(int stage)
{
    return g_usePs4 ? g_draw.program[stage]->ps4 : g_draw.program[stage]->shader;
}

// CBLights holds 16 lights of each kind on the PS4 and 1 directional, 1 point, 4 spot,
// 1 cylindrical and 16 point-linear on the Switch; the members of each light are the same.
// Builds the PS4 buffer from the Switch one, the PS4's spare lights zero (as the Metal driver).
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

int ProgramInitialize(ProgramState * p, void * device)
{
    (void)device;
    memset(p, 0, sizeof(*p));
    return 1;
}

void QueueLibraries(uint64_t hash, int stage, bool ps4Only);   // the library thread, below

int ProgramSetShaders(ProgramState * p, int count, const ShaderData * shaders)
{
    d3_nvn_called("nvnProgramSetShaders");
    if (count < 1 || !shaders[0].data)
    {
        return 1;
    }
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    const void * code = reinterpret_cast<const void *>(shaders[0].data);
    void * last = nullptr;
    size_t size = 0;
    d3_nvn_last_buffer(&last, &size);
    if (last != code || size < 0x80)
    {
        return 1;
    }
    p->ps4 = nullptr;
    p->ps4Looked = 0;
    p->literals = nullptr;
    p->literalSize = 0;
    // A PS4 program in a shader file tools/ps4shader/direct.py converted: its header names its
    // translation, which Ps4ShaderOf loads on the first draw.
    if (size >= 0x20 && memcmp(code, "D3PS4GNM", 8) == 0)
    {
        uint32_t stage;
        memcpy(&stage, static_cast<const uint8_t *>(code) + 8, 4);
        memcpy(&p->hash, static_cast<const uint8_t *>(code) + 16, 8);
        p->stage = stage ? 1 : 0;
        p->shader = nullptr;
        QueueLibraries(p->hash, p->stage, true);
        return 1;
    }
    size_t instructionBytes = size;
    if (shaders[0].control)
    {
        uint32_t end;
        memcpy(&end, static_cast<const uint8_t *>(shaders[0].control) + 0x6f8, 4);
        if (end >= 0x50 && end + 0x30 <= size)
        {
            instructionBytes = end + 0x30;
        }
    }
    p->shader = ShaderFor(code, size, instructionBytes, &p->stage, &p->hash);
    QueueLibraries(p->hash, p->stage, false);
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

VkFormat VertexFormat(int nvn, bool integer)
{
    switch (nvn)
    {
    case 10: return VK_FORMAT_R32_SFLOAT;
    case 22: return VK_FORMAT_R32G32_SFLOAT;
    case 34: return VK_FORMAT_R32G32B32_SFLOAT;
    case 46: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case 5: return VK_FORMAT_R16_SFLOAT;
    case 17: return VK_FORMAT_R16G16_SFLOAT;
    case 41: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case 37: return integer ? VK_FORMAT_R8G8B8A8_UINT : VK_FORMAT_R8G8B8A8_UNORM;
    case 39: return integer ? VK_FORMAT_R8G8B8A8_UINT : VK_FORMAT_R8G8B8A8_USCALED;
    case 38: return VK_FORMAT_R8G8B8A8_SNORM;
    case 42: return integer ? VK_FORMAT_R16G16B16A16_UINT : VK_FORMAT_R16G16B16A16_UNORM;
    case 43: return VK_FORMAT_R16G16B16A16_SNORM;
    case 44: return integer ? VK_FORMAT_R16G16B16A16_UINT : VK_FORMAT_R16G16B16A16_USCALED;
    case 45: return integer ? VK_FORMAT_R16G16B16A16_UINT : VK_FORMAT_R16G16B16A16_SSCALED;
    case 61: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    case 13: return VK_FORMAT_R8G8_UNORM;
    case 18: return VK_FORMAT_R16G16_UNORM;
    default: return VK_FORMAT_UNDEFINED;
    }
}

// A PS4 shader's integer input is four bytes or four 16-bit values whatever the Switch format
// calls them (two shorts of texture coordinates arrive as four bytes the shader puts back
// together), so the same bytes are read that way (as in the Metal driver).
VkFormat Ps4IntegerFormat(int nvn, bool isSigned)
{
    switch (nvn)
    {
    case 10: case 17: case 37: case 38: case 39: case 61: case 18:
        return isSigned ? VK_FORMAT_R8G8B8A8_SINT : VK_FORMAT_R8G8B8A8_UINT;
    case 22: case 41: case 42: case 43: case 44: case 45:
        return isSigned ? VK_FORMAT_R16G16B16A16_SINT : VK_FORMAT_R16G16B16A16_UINT;
    default:
        return VertexFormat(nvn, true);
    }
}

// Attributes 29 and 30 of a PS4 vertex shader are the tangent and binormal the Switch meshes
// do not have (tools/ps4shader/prepare.py only asks for them where a flat normal map makes
// their direction irrelevant): one constant pair of packed byte vectors, from binding 16.
constexpr int kStubAttribFirst = 29, kStubAttribBinding = 16;
const uint8_t kStubAttribs[8] = {255, 128, 128, 255, 128, 255, 128, 255};

VkBlendFactor BlendFactor(int f)
{
    switch (f)
    {
    case 1: return VK_BLEND_FACTOR_ZERO;
    case 2: return VK_BLEND_FACTOR_ONE;
    case 3: return VK_BLEND_FACTOR_SRC_COLOR;
    case 4: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case 5: return VK_BLEND_FACTOR_SRC_ALPHA;
    case 6: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 7: return VK_BLEND_FACTOR_DST_ALPHA;
    case 8: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case 9: return VK_BLEND_FACTOR_DST_COLOR;
    case 10: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case 11: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    case 97: return VK_BLEND_FACTOR_CONSTANT_COLOR;
    case 98: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
    case 99: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
    case 100: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
    default: return VK_BLEND_FACTOR_ONE;
    }
}

VkBlendOp BlendOp(int op)
{
    switch (op)
    {
    case 2: return VK_BLEND_OP_SUBTRACT;
    case 3: return VK_BLEND_OP_REVERSE_SUBTRACT;
    case 4: return VK_BLEND_OP_MIN;
    case 5: return VK_BLEND_OP_MAX;
    default: return VK_BLEND_OP_ADD;
    }
}

VkCompareOp Compare(int f)
{
    switch (f)
    {
    case 1: return VK_COMPARE_OP_NEVER;
    case 2: return VK_COMPARE_OP_LESS;
    case 3: return VK_COMPARE_OP_EQUAL;
    case 4: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case 5: return VK_COMPARE_OP_GREATER;
    case 6: return VK_COMPARE_OP_NOT_EQUAL;
    case 7: return VK_COMPARE_OP_GREATER_OR_EQUAL;
    default: return VK_COMPARE_OP_ALWAYS;
    }
}

VkStencilOp StencilOp(int op)
{
    switch (op)
    {
    case 2: return VK_STENCIL_OP_ZERO;
    case 3: return VK_STENCIL_OP_REPLACE;
    case 4: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case 5: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case 6: return VK_STENCIL_OP_INVERT;
    case 7: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case 8: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    default: return VK_STENCIL_OP_KEEP;
    }
}

// Descriptor bindings, as tools/shader_translate.py writes them.
int CbufBinding(int stage, int n) { return stage * 24 + n; }
int TextureBindingOf(int stage, int b) { return 48 + stage * 16 + b; }
// A PS4 shader's samplers (tools/ps4shader/main.cpp), apart from its textures.
int SamplerBindingOf(int stage, int u) { return 80 + stage * 16 + u; }

struct Pipeline {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayouts[2] = {};   // the vertex shader's (set 0) and the fragment shader's (set 1)
    uint32_t push = 0;                  // the push constants' size (PS4 shaders)
};

// A shader's descriptor set (set 0 or 1, by its stage): its constant blocks (c[1] is the
// literal pool, c[3..16] the game's) and textures; a PS4 shader's samplers apart from its textures.
void MakeSetLayout(Shader * s)
{
    std::vector<VkDescriptorSetLayoutBinding> binds;
    int stage = s->stage;
    VkShaderStageFlags flag = stage ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
    for (int n = 0; n < 24; n++)
    {
        if (s->cbufs & (1u << n))
        {
            VkDescriptorType type = (s->ubufs >> n) & 1 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            binds.push_back({static_cast<uint32_t>(CbufBinding(stage, n)), type, 1, flag, nullptr});
        }
    }
    for (int b = 0; b < 16; b++)
    {
        if (s->textures & (1u << b))
        {
            VkDescriptorType type = s->ps4 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            binds.push_back({static_cast<uint32_t>(TextureBindingOf(stage, b)), type, 1, flag, nullptr});
        }
        if (s->samplers & (1u << b))
        {
            binds.push_back({static_cast<uint32_t>(SamplerBindingOf(stage, b)), VK_DESCRIPTOR_TYPE_SAMPLER, 1, flag, nullptr});
        }
    }
    VkDescriptorSetLayoutCreateInfo sl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sl.bindingCount = static_cast<uint32_t>(binds.size());
    sl.pBindings = binds.data();
    vkCreateDescriptorSetLayout(g_device, &sl, nullptr, &s->setLayout);
}

// Every layout has the same push constants: a PS4 shader declares some (shadPS4's), which these
// programs never read, and they are filled with zeros at each draw. One size for all lets a
// shader be compiled without knowing the other.
uint32_t PushBytes()
{
    uint32_t limit = g_gpuProps.limits.maxPushConstantsSize;
    return limit < 256 ? limit : 256;
}

// The layout for two descriptor sets (either may be null for a library); `independent` for the
// pipeline libraries (VK_PIPELINE_LAYOUT_CREATE_INDEPENDENT_SETS_BIT_EXT).
VkPipelineLayout LayoutOf(VkDescriptorSetLayout vertexSet, VkDescriptorSetLayout fragmentSet, bool independent)
{
    static std::mutex lock;
    static std::map<std::tuple<VkDescriptorSetLayout, VkDescriptorSetLayout, bool>, VkPipelineLayout> made;
    std::lock_guard<std::mutex> hold(lock);
    auto key = std::make_tuple(vertexSet, fragmentSet, independent);
    auto known = made.find(key);
    if (known != made.end())
    {
        return known->second;
    }
    VkDescriptorSetLayout sets[2] = {vertexSet, fragmentSet};
    VkPushConstantRange range = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, PushBytes()};
    VkPipelineLayoutCreateInfo pl = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.flags = independent ? VK_PIPELINE_LAYOUT_CREATE_INDEPENDENT_SETS_BIT_EXT : 0;
    pl.setLayoutCount = 2;
    pl.pSetLayouts = sets;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    vkCreatePipelineLayout(g_device, &pl, nullptr, &layout);
    return made[key] = layout;
}

struct PipelineKey {
    Shader * vertex;
    Shader * fragment;
    AttribState attribs[16];
    int32_t strides[16];
    BlendDesc blend;
    uint32_t blendEnable, mask;
    uint32_t colorFormat, depthFormat;
    uint32_t topology, polygonMode;
    uint32_t samples;
    uint32_t stencilFormat;
};

// A pipeline as it is kept between runs (pipelines.bin, below): the key with each shader named
// by its hash and whether it is a PS4 one, instead of by its address.
struct SavedPipeline {
    uint64_t vertex, fragment;
    uint32_t ps4;                       // bit 0: the vertex shader is a PS4 one, bit 1: the fragment
    AttribState attribs[16];
    int32_t strides[16];
    BlendDesc blend;
    uint32_t blendEnable, mask;
    uint32_t colorFormat, depthFormat;
    uint32_t topology, polygonMode;
    uint32_t samples;
    uint32_t stencilFormat;
};

SavedPipeline Saved(const PipelineKey & key)
{
    SavedPipeline s;
    memset(&s, 0, sizeof s);
    s.vertex = key.vertex->hash;
    s.fragment = key.fragment->hash;
    s.ps4 = (key.vertex->ps4 ? 1u : 0u) | (key.fragment->ps4 ? 2u : 0u);
    memcpy(s.attribs, key.attribs, sizeof s.attribs);
    memcpy(s.strides, key.strides, sizeof s.strides);
    s.blend = key.blend;
    s.blendEnable = key.blendEnable;
    s.mask = key.mask;
    s.colorFormat = key.colorFormat;
    s.depthFormat = key.depthFormat;
    s.topology = key.topology;
    s.polygonMode = key.polygonMode;
    s.samples = key.samples;
    s.stencilFormat = key.stencilFormat;
    return s;
}

std::string Bytes(const SavedPipeline & s) { return std::string(reinterpret_cast<const char *>(&s), sizeof s); }

// The pipelines made ahead (the warm-up thread, below), by Bytes(SavedPipeline), for the first
// draw that needs each; and the pipelines made since this run started, for pipelines.bin.
std::mutex g_warmLock;
std::unordered_map<std::string, Pipeline *> g_warm;
std::vector<SavedPipeline> g_madeSince;
std::unordered_map<std::string, bool> g_madeHere;          // every pipeline a draw made itself
std::atomic<int> g_warmedUsed{0};

Pipeline * MakePipelineFor(const PipelineKey & key, bool ahead);

struct KeyHash {
    size_t operator()(const std::string & k) const { return std::hash<std::string>()(k); }
};
std::unordered_map<std::string, Pipeline *> g_pipelines;     // null when rejected

VkPrimitiveTopology Topology(int primitive, bool * ok)
{
    *ok = true;
    switch (primitive)
    {
    case 1: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case 3: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
    case 4: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    case 5: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    default: *ok = false; return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;   // points would need gl_PointSize
    }
}

Pipeline * PipelineFor(VkPrimitiveTopology topology)
{
    Shader * vs = ActiveShader(0);
    Shader * fs = ActiveShader(1);
    Image * color = ImageOf(g_color);
    Image * depth = ImageOf(g_depth);
    PipelineKey key;
    memset(&key, 0, sizeof(key));
    key.vertex = vs;
    key.fragment = fs;
    for (int i = 0; i < 16 && i < g_draw.attribCount; i++)
    {
        if (vs->inputs & (1u << i))
        {
            key.attribs[i] = g_draw.attribs[i];
            key.strides[g_draw.attribs[i].stream] = g_draw.streams[g_draw.attribs[i].stream].stride;
        }
    }
    key.blend = g_draw.blend;
    key.blendEnable = g_draw.color.blendEnable & 1;
    key.mask = g_draw.mask.mask & 15;
    key.colorFormat = color && color->attachView ? color->format : 0;
    key.depthFormat = depth && depth->attachView ? depth->format : 0;
    key.topology = topology;
    key.polygonMode = g_draw.polygon.mode == 1 && g_fillNonSolid ? 1 : 0;
    key.samples = PassSamples();
    key.stencilFormat = depth && depth->attachView && depth->hasStencil ? depth->format : VK_FORMAT_UNDEFINED;
    std::string k(reinterpret_cast<const char *>(&key), sizeof(key));
    auto known = g_pipelines.find(k);
    if (known != g_pipelines.end())
    {
        return known->second;
    }
    // Made ahead by the warm-up thread, from an earlier run's list?
    SavedPipeline saved = Saved(key);
    Pipeline * p = nullptr;
    bool warmed = false;
    {
        std::lock_guard<std::mutex> lock(g_warmLock);
        auto ahead = g_warm.find(Bytes(saved));
        if (ahead != g_warm.end())
        {
            p = ahead->second;
            g_warm.erase(ahead);
            warmed = true;
            g_warmedUsed++;
        }
    }
    if (!warmed)
    {
        p = MakePipelineFor(key, false);
        if (p)
        {
            std::lock_guard<std::mutex> lock(g_warmLock);
            g_madeSince.push_back(saved);
            g_madeHere[Bytes(saved)] = true;
        }
        // Each pipeline made in play, with its shaders (D3_VULKAN_PIPELINES=1, or --set
        // vulkan_pipelines=1 where setting a variable is awkward, as from RecompLauncher).
        static const bool listPipelines = !Troubleshooting("D3_VULKAN_PIPELINES", "vulkan_pipelines").empty() &&
                                          Troubleshooting("D3_VULKAN_PIPELINES", "vulkan_pipelines") != "0";
        if (listPipelines)
        {
            fprintf(stderr, "vulkan: pipeline vs %016llx fs %016llx -> %dx%d format %d blend %d%s\n",
                    static_cast<unsigned long long>(vs->hash), static_cast<unsigned long long>(fs->hash), color ? color->width : 0,
                    color ? color->height : 0, g_color ? g_color->desc.format : 0, static_cast<int>(key.blendEnable),
                    p ? "" : "  REJECTED");
        }
    }
    g_pipelines[k] = p;
    return p;
}

// ---- pipeline parts and libraries ----
// The state of a pipeline other than its shaders, from its key (the vertex input already worked
// out): for a whole pipeline, or split among the four libraries.
const VkDynamicState kDynamicStates[] = {
    VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS,
    VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
    VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE, VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
    VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
    VK_DYNAMIC_STATE_STENCIL_OP};

struct PipelineParts {
    VkPipelineVertexInputStateCreateInfo vertexInput = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo assembly = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    VkPipelineViewportStateCreateInfo viewport = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    VkPipelineRasterizationStateCreateInfo raster = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    VkPipelineMultisampleStateCreateInfo multisample = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    VkPipelineDepthStencilStateCreateInfo depthStencil = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState attachment = {};
    VkPipelineColorBlendStateCreateInfo blend = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    VkPipelineDynamicStateCreateInfo dynamic = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    VkPipelineRenderingCreateInfo rendering = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};

    PipelineParts(const PipelineKey & key, const VkVertexInputBindingDescription * binds, uint32_t nBinds,
                  const VkVertexInputAttributeDescription * attrs, uint32_t nAttrs)
    {
        vertexInput.vertexBindingDescriptionCount = nBinds;
        vertexInput.pVertexBindingDescriptions = binds;
        vertexInput.vertexAttributeDescriptionCount = nAttrs;
        vertexInput.pVertexAttributeDescriptions = attrs;
        assembly.topology = static_cast<VkPrimitiveTopology>(key.topology);
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;
        raster.polygonMode = key.polygonMode ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
        raster.lineWidth = 1.0f;
        multisample.rasterizationSamples = static_cast<VkSampleCountFlagBits>(key.samples ? key.samples : 1);
        attachment.blendEnable = key.blendEnable ? VK_TRUE : VK_FALSE;
        attachment.srcColorBlendFactor = BlendFactor(key.blend.srcColor);
        attachment.dstColorBlendFactor = BlendFactor(key.blend.dstColor);
        attachment.srcAlphaBlendFactor = BlendFactor(key.blend.srcAlpha);
        attachment.dstAlphaBlendFactor = BlendFactor(key.blend.dstAlpha);
        attachment.colorBlendOp = BlendOp(key.blend.opColor);
        attachment.alphaBlendOp = BlendOp(key.blend.opAlpha);
        attachment.colorWriteMask = key.mask;
        blend.attachmentCount = key.colorFormat ? 1 : 0;
        blend.pAttachments = &attachment;
        dynamic.dynamicStateCount = sizeof(kDynamicStates) / sizeof(kDynamicStates[0]);
        dynamic.pDynamicStates = kDynamicStates;
        colorFormat = static_cast<VkFormat>(key.colorFormat);
        rendering.colorAttachmentCount = key.colorFormat ? 1 : 0;
        rendering.pColorAttachmentFormats = &colorFormat;
        rendering.depthAttachmentFormat = static_cast<VkFormat>(key.depthFormat);
        rendering.stencilAttachmentFormat = static_cast<VkFormat>(key.stencilFormat);
    }
};

// Pipelines are made on the render thread for a draw (timed for the startup totals, MakePipeline)
// or ahead on another thread.
VkResult CreatePipeline(const VkGraphicsPipelineCreateInfo * gp, VkPipeline * out, bool ahead)
{
    return ahead ? vkCreateGraphicsPipelines(g_device, g_pipelineCache, 1, gp, nullptr, out) : MakePipeline(gp, out);
}

// Pipeline libraries (VK_EXT_graphics_pipeline_library), where the driver has them. A Vulkan
// pipeline bakes the two shaders together with the draw's settings, and the game only shows
// which go together when it draws, so the driver compiled the shaders then: the hitch the first
// time an area or an effect is seen. With libraries, each shader is compiled on its own, on the
// library thread, as the game loads it (ProgramSetShaders, in loading screens), into a library
// that needs nothing of the other shader: set 0 for a vertex shader, set 1 for a fragment one,
// and the same push constants everywhere. A draw then joins four libraries, which compiles
// nothing: its two shaders', and two small ones for its vertex layout and its blending and
// formats (made on the spot, and kept). D3_VULKAN_GPL=0 turns this off.
std::atomic<int> g_linked{0}, g_unlinked{0}, g_libraries{0}, g_libraryFailures{0};
std::atomic<int> g_shaderLibraries{0};
std::atomic<long long> g_shaderLibraryMicros{0}, g_linkMicros{0};
std::atomic<int> g_linkedInPlay{0};

// Troubleshooting for issue 169 (GTX 10-series cards reset on joined pipelines), to find which
// part of joining the driver gets wrong. gpl_optimize 1: join with link-time optimisation (the
// driver compiles the joined pipeline properly) instead of the quick link. gpl_whole <hashes>:
// pipelines that use any listed shader are made whole, the others still joined.
bool GplOptimize()
{
    static const bool on = Troubleshooting("D3_VULKAN_GPL_OPTIMIZE", "gpl_optimize") == "1";
    return on;
}

bool GplWhole(const Shader * vs, const Shader * fs)
{
    static const std::string list = Troubleshooting("D3_VULKAN_GPL_WHOLE", "gpl_whole");
    if (list.empty())
    {
        return false;
    }
    for (const Shader * s : {vs, fs})
    {
        char name[32];
        snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(s->hash));
        if (strstr(list.c_str(), name))
        {
            return true;
        }
    }
    return false;
}

VkResult MakeLibrary(VkGraphicsPipelineCreateInfo & gp, VkGraphicsPipelineLibraryFlagsEXT part, VkPipeline * out, bool timed)
{
    if (GplOptimize())
    {
        gp.flags |= VK_PIPELINE_CREATE_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT;
    }
    VkGraphicsPipelineLibraryCreateInfoEXT li = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT};
    li.pNext = gp.pNext;
    li.flags = part;
    gp.pNext = &li;
    gp.flags |= VK_PIPELINE_CREATE_LIBRARY_BIT_KHR;
    VkResult r = CreatePipeline(&gp, out, !timed);
    if (r == VK_SUCCESS)
    {
        g_libraries++;
    }
    else
    {
        *out = VK_NULL_HANDLE;
        g_libraryFailures++;
    }
    return r;
}

// A shader's library: its vertex shader with the rasterizer's settings (variant 1 draws lines),
// or its fragment shader with the depth and stencil tests (all dynamic). Made once.
VkPipeline ShaderLibrary(Shader * s, int variant, bool timed)
{
    std::lock_guard<std::mutex> lock(s->libLock);
    if (s->libTried[variant])
    {
        return s->lib[variant];
    }
    s->libTried[variant] = true;
    const auto began = std::chrono::steady_clock::now();
    VkPipelineShaderStageCreateInfo stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stage.stage = s->stage ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
    stage.module = s->module;
    stage.pName = "main";
    PipelineKey key;
    memset(&key, 0, sizeof key);
    key.polygonMode = static_cast<uint32_t>(variant);
    PipelineParts parts(key, nullptr, 0, nullptr, 0);
    VkPipelineRenderingCreateInfo rendering = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};   // (only its view mask)
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rendering;
    gp.stageCount = 1;
    gp.pStages = &stage;
    gp.pDynamicState = &parts.dynamic;
    if (s->stage == 0)
    {
        gp.pViewportState = &parts.viewport;
        gp.pRasterizationState = &parts.raster;
        gp.layout = LayoutOf(s->setLayout, VK_NULL_HANDLE, true);
        MakeLibrary(gp, VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT, &s->lib[variant], timed);
    }
    else
    {
        gp.pDepthStencilState = &parts.depthStencil;
        gp.layout = LayoutOf(VK_NULL_HANDLE, s->setLayout, true);
        MakeLibrary(gp, VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT, &s->lib[variant], timed);
    }
    if (s->lib[variant])
    {
        g_shaderLibraries++;
        g_shaderLibraryMicros += static_cast<long long>(SecondsSince(began) * 1e6);
    }
    return s->lib[variant];
}

struct PipelineLibraries {
    VkPipeline all[4];      // vertex input, vertex shader, fragment shader, fragment output
};

// The four libraries of a pipeline: false when one could not be made (the pipeline is then
// made whole, as without libraries).
bool Libraries(const PipelineKey & key, const VkVertexInputBindingDescription * binds, uint32_t nBinds,
               const VkVertexInputAttributeDescription * attrs, uint32_t nAttrs, PipelineLibraries & out)
{
    static std::mutex lock;
    static std::unordered_map<std::string, VkPipeline> inputs, outputs;
    PipelineParts parts(key, binds, nBinds, attrs, nAttrs);
    std::string inputKey(reinterpret_cast<const char *>(&key.topology), sizeof key.topology);
    inputKey.append(reinterpret_cast<const char *>(binds), nBinds * sizeof *binds);
    inputKey.append(reinterpret_cast<const char *>(attrs), nAttrs * sizeof *attrs);
    std::string outputKey(reinterpret_cast<const char *>(&key.blend), sizeof key.blend);
    for (uint32_t v : {key.blendEnable, key.mask, key.colorFormat, key.depthFormat, key.stencilFormat, key.samples})
    {
        outputKey.append(reinterpret_cast<const char *>(&v), sizeof v);
    }
    {
        std::lock_guard<std::mutex> hold(lock);
        auto in = inputs.find(inputKey);
        if (in == inputs.end())
        {
            VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            gp.pVertexInputState = &parts.vertexInput;
            gp.pInputAssemblyState = &parts.assembly;
            gp.pDynamicState = &parts.dynamic;
            VkPipeline made = VK_NULL_HANDLE;
            MakeLibrary(gp, VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT, &made, false);
            in = inputs.emplace(inputKey, made).first;
        }
        auto outLib = outputs.find(outputKey);
        if (outLib == outputs.end())
        {
            VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            gp.pNext = &parts.rendering;
            gp.pColorBlendState = &parts.blend;
            gp.pMultisampleState = &parts.multisample;
            gp.pDynamicState = &parts.dynamic;
            VkPipeline made = VK_NULL_HANDLE;
            MakeLibrary(gp, VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT, &made, false);
            outLib = outputs.emplace(outputKey, made).first;
        }
        out.all[0] = in->second;
        out.all[3] = outLib->second;
    }
    out.all[1] = ShaderLibrary(key.vertex, key.polygonMode ? 1 : 0, false);
    out.all[2] = ShaderLibrary(key.fragment, 0, false);
    return out.all[0] && out.all[1] && out.all[2] && out.all[3];
}

// ---- the library thread ----
// Shaders the game loaded, waiting to be compiled into their libraries.
struct LibraryWork { uint64_t hash; int stage; bool ps4; };
std::mutex g_libraryLock;
std::condition_variable g_libraryWake;
std::deque<LibraryWork> g_libraryQueue;
std::thread * g_libraryThread;
bool g_libraryStop;

Shader * WarmShader(uint64_t hash, bool ps4, int stage);

void LibraryThread()
{
    int reported = 0;
    for (;;)
    {
        LibraryWork work;
        {
            std::unique_lock<std::mutex> lock(g_libraryLock);
            if (g_libraryQueue.empty() && g_shaderLibraries > reported)
            {
                reported = g_shaderLibraries;
                fprintf(stderr, "vulkan: pipelines: %d shaders compiled ahead so far (%.1f s of compiling)\n", reported,
                        g_shaderLibraryMicros.load() / 1e6);
            }
            g_libraryWake.wait(lock, [] { return g_libraryStop || !g_libraryQueue.empty(); });
            if (g_libraryStop)
            {
                return;
            }
            work = g_libraryQueue.front();
            g_libraryQueue.pop_front();
        }
        if (Shader * s = WarmShader(work.hash, work.ps4, work.stage))
        {
            ShaderLibrary(s, 0, false);
        }
    }
}

// A program the game loaded (ProgramSetShaders): its shader, and its PS4 version if there is one.
void QueueLibraries(uint64_t hash, int stage, bool ps4Only)
{
    if (!g_gpl || !g_libraryThread)
    {
        return;
    }
    std::lock_guard<std::mutex> lock(g_libraryLock);
    if (!ps4Only)
    {
        g_libraryQueue.push_back({hash, stage, false});
    }
    if (!Ps4Folder().empty())
    {
        g_libraryQueue.push_back({hash, stage, true});
    }
    g_libraryWake.notify_one();
}

// The pipeline for a key, made from the key alone (and its shaders): on the render thread for a
// draw, or ahead on the warm-up thread (`ahead`), which counts nothing in the startup totals.
Pipeline * MakePipelineFor(const PipelineKey & key, bool ahead)
{
    Shader * vs = key.vertex;
    Shader * fs = key.fragment;
    if (!vs->setLayout || !fs->setLayout)
    {
        return nullptr;
    }

    // Vertex inputs.
    VkVertexInputAttributeDescription attrs[32];
    VkVertexInputBindingDescription binds[17];
    uint32_t nAttrs = 0, nBinds = 0;
    uint32_t streamsUsed = 0;
    bool ok = true;
    for (int i = 0; i < 32; i++)
    {
        if (!(vs->inputs & (1u << i)))
        {
            continue;
        }
        if (vs->ps4 && i >= kStubAttribFirst && i < kStubAttribFirst + 2)
        {
            bool isSigned = (vs->signedInputs >> i) & 1;
            attrs[nAttrs++] = {static_cast<uint32_t>(i), kStubAttribBinding,
                               isSigned ? VK_FORMAT_R8G8B8A8_SINT : VK_FORMAT_R8G8B8A8_UINT,
                               static_cast<uint32_t>((i - kStubAttribFirst) * 4)};
            if (!(streamsUsed & (1u << kStubAttribBinding)))
            {
                streamsUsed |= 1u << kStubAttribBinding;
                binds[nBinds++] = {kStubAttribBinding, 0, VK_VERTEX_INPUT_RATE_VERTEX};     // stride 0: the same for every vertex
            }
            continue;
        }
        // (key.attribs holds the draw's description of each input the shader reads, and
        // nothing past the ones the game described.)
        if (i >= 16 || !key.attribs[i].set)
        {
            ok = false;     // the shader reads an input the game did not describe
            break;
        }
        bool integer = (vs->integerInputs >> i) & 1;
        VkFormat format = vs->ps4 && integer ? Ps4IntegerFormat(key.attribs[i].format, (vs->signedInputs >> i) & 1)
                                             : VertexFormat(key.attribs[i].format, integer);
        if (format == VK_FORMAT_UNDEFINED)
        {
            fprintf(stderr, "vulkan: vertex format %d is not mapped yet\n", key.attribs[i].format);
            ok = false;
            break;
        }
        int stream = key.attribs[i].stream;
        attrs[nAttrs++] = {static_cast<uint32_t>(i), static_cast<uint32_t>(stream), format, key.attribs[i].offset};
        if (!(streamsUsed & (1u << stream)))
        {
            streamsUsed |= 1u << stream;
            binds[nBinds++] = {static_cast<uint32_t>(stream), static_cast<uint32_t>(key.strides[stream]),
                               VK_VERTEX_INPUT_RATE_VERTEX};
        }
    }
    if (!ok)
    {
        return nullptr;
    }

    Pipeline * p = new Pipeline;
    p->setLayouts[0] = vs->setLayout;
    p->setLayouts[1] = fs->setLayout;
    p->push = PushBytes();
    if (g_gpl && !GplWhole(vs, fs))
    {
        // From the shaders' libraries, compiled ahead: joining them takes well under a millisecond.
        PipelineLibraries libs = {};
        if (Libraries(key, binds, nBinds, attrs, nAttrs, libs))
        {
            VkPipelineLibraryCreateInfoKHR link = {VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR};
            link.libraryCount = 4;
            link.pLibraries = libs.all;
            VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            gp.pNext = &link;
            gp.flags = GplOptimize() ? VK_PIPELINE_CREATE_LINK_TIME_OPTIMIZATION_BIT_EXT : 0;
            gp.layout = p->layout = LayoutOf(vs->setLayout, fs->setLayout, true);
            const auto began = std::chrono::steady_clock::now();
            if (CreatePipeline(&gp, &p->pipeline, ahead) == VK_SUCCESS)
            {
                g_linked++;
                if (!ahead)
                {
                    g_linkedInPlay++;
                    g_linkMicros += static_cast<long long>(SecondsSince(began) * 1e6);
                }
                return p;
            }
        }
        g_unlinked++;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs->module;
    stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs->module;
    stages[1].pName = "main";
    PipelineParts parts(key, binds, nBinds, attrs, nAttrs);
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &parts.rendering;
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &parts.vertexInput;
    gp.pInputAssemblyState = &parts.assembly;
    gp.pViewportState = &parts.viewport;
    gp.pRasterizationState = &parts.raster;
    gp.pMultisampleState = &parts.multisample;
    gp.pDepthStencilState = &parts.depthStencil;
    gp.pColorBlendState = &parts.blend;
    gp.pDynamicState = &parts.dynamic;
    gp.layout = p->layout = LayoutOf(vs->setLayout, fs->setLayout, false);
    if (CreatePipeline(&gp, &p->pipeline, ahead) != VK_SUCCESS)
    {
        static std::atomic<int> shown{0};
        if (shown++ < 12)
        {
            fprintf(stderr, "vulkan: pipeline rejected: vs %016llx fs %016llx\n", static_cast<unsigned long long>(vs->hash),
                    static_cast<unsigned long long>(fs->hash));
        }
        delete p;
        p = nullptr;
    }
    return p;
}

// ---- pipelines kept between runs ----
// A pipeline is made on the first draw that needs it (PipelineFor), and the driver compiles its
// shaders then: tens of milliseconds, which shows as a hitch the first time an area, a monster
// or an effect is seen, again in every run. Two files in the shader cache folder keep that work:
//
//   pipeline-cache.bin   the driver's compiled pipelines (a VkPipelineCache), read as the device
//                        opens and written when pipelines were made: at most every 30 s, and
//                        at exit;
//   pipelines.bin        every pipeline made (SavedPipeline records), so that the next run makes
//                        them all ahead, on the warm-up thread, as the game starts: a draw then
//                        finds its pipeline made, and the driver's work comes from its cache.
//
// D3_VULKAN_WARM=0 makes none ahead (the files are still kept). The log says how many were made
// ahead and how many of those draws used ("vulkan: pipelines: ...").

const uint32_t kSavedMagic = 0x4c503344;      // "D3PL"
const uint32_t kSavedVersion = 1;

std::thread * g_warmThread;
std::atomic<bool> g_warmStop{false};
std::atomic<int> g_warmMade{0};
std::unordered_map<std::string, bool> g_savedKnown;     // the records pipelines.bin holds (warm-up thread only)

std::string PipelineListPath() { return CacheFolder() + "/pipelines.bin"; }
std::string PipelineCachePath() { return CacheFolder() + "/pipeline-cache.bin"; }

// The cache's data from an earlier run, when its header says this GPU and driver wrote it
// (drivers should refuse other data themselves, but not all do).
std::vector<char> ReadPipelineCache()
{
    std::vector<char> data;
    if (!ReadFile(PipelineCachePath(), data) || data.size() < 32)
    {
        return {};
    }
    uint32_t length, version, vendor, device;
    memcpy(&length, data.data(), 4);
    memcpy(&version, data.data() + 4, 4);
    memcpy(&vendor, data.data() + 8, 4);
    memcpy(&device, data.data() + 12, 4);
    if (length < 32 || version != VK_PIPELINE_CACHE_HEADER_VERSION_ONE || vendor != g_gpuProps.vendorID ||
        device != g_gpuProps.deviceID || memcmp(data.data() + 16, g_gpuProps.pipelineCacheUUID, VK_UUID_SIZE) != 0)
    {
        fprintf(stderr, "vulkan: the saved pipeline cache is from another GPU or driver; starting a new one\n");
        return {};
    }
    return data;
}

void WritePipelineCache()
{
    if (!g_pipelineCache)
    {
        return;
    }
    size_t size = 0;
    if (vkGetPipelineCacheData(g_device, g_pipelineCache, &size, nullptr) != VK_SUCCESS || !size)
    {
        return;
    }
    // On the host's heap: this is tens of megabytes, and the game ends itself when its own heap,
    // which operator new is here, has no such piece left.
    std::unique_ptr<void, void (*)(void *)> data(d3_host_malloc(size), [](void * p) { d3_host_free(p); });
    if (!data || vkGetPipelineCacheData(g_device, g_pipelineCache, &size, data.get()) != VK_SUCCESS)
    {
        return;
    }
    std::string path = PipelineCachePath(), part = path + ".part";
    FILE * f = fopen(part.c_str(), "wb");
    if (!f)
    {
        return;
    }
    bool ok = fwrite(data.get(), 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    std::error_code ignored;
    if (ok)
    {
        std::filesystem::rename(part, path, ignored);
    }
    else
    {
        std::filesystem::remove(part, ignored);
    }
}

// The records of pipelines.bin, each once; none when it is missing or from another layout.
std::vector<SavedPipeline> ReadPipelineList()
{
    std::vector<char> data;
    std::vector<SavedPipeline> out;
    if (!ReadFile(PipelineListPath(), data) || data.size() < 12)
    {
        return out;
    }
    uint32_t head[3];
    memcpy(head, data.data(), sizeof head);
    if (head[0] != kSavedMagic || head[1] != kSavedVersion || head[2] != sizeof(SavedPipeline))
    {
        return out;
    }
    for (size_t at = 12; at + sizeof(SavedPipeline) <= data.size(); at += sizeof(SavedPipeline))
    {
        SavedPipeline s;
        memcpy(&s, data.data() + at, sizeof s);
        if (g_savedKnown.emplace(Bytes(s), true).second)
        {
            out.push_back(s);
        }
    }
    return out;
}

// The pipelines made since the last call, added to pipelines.bin (each once). True if any were.
bool AppendPipelineList()
{
    std::vector<SavedPipeline> made;
    {
        std::lock_guard<std::mutex> lock(g_warmLock);
        made.swap(g_madeSince);
    }
    std::vector<SavedPipeline> fresh;
    for (const SavedPipeline & s : made)
    {
        if (g_savedKnown.emplace(Bytes(s), true).second)
        {
            fresh.push_back(s);
        }
    }
    if (fresh.empty())
    {
        return false;
    }
    std::string path = PipelineListPath();
    struct stat st;
    bool start = stat(path.c_str(), &st) != 0 || st.st_size < 12;
    FILE * f = fopen(path.c_str(), start ? "wb" : "ab");
    if (!f)
    {
        return false;
    }
    if (start)
    {
        uint32_t head[3] = {kSavedMagic, kSavedVersion, sizeof(SavedPipeline)};
        fwrite(head, sizeof head, 1, f);
    }
    fwrite(fresh.data(), sizeof(SavedPipeline), fresh.size(), f);
    fclose(f);
    return true;
}

// A shader for the warm-up thread, from the translation PipelineFor's draw would load
// (ShaderFor, Ps4ShaderFor), without touching their tables. Null when it is not there.
// A shader for the warm-up and library threads: the one the game's draws use (g_shaders,
// g_ps4Shaders), loaded now when no draw has needed it yet. Null when it has no translation.
Shader * WarmShader(uint64_t hash, bool ps4, int stage)
{
    std::unordered_map<uint64_t, Shader *> & map = ps4 ? g_ps4Shaders : g_shaders;
    {
        std::lock_guard<std::mutex> lock(g_shaderMapLock);
        auto known = map.find(hash);
        if (known != map.end())
        {
            return known->second;
        }
    }
    char name[32];
    snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(hash));
    std::string base = (ps4 ? Ps4Folder() : CacheFolder()) + "/" + name;
    static const std::string skip = Troubleshooting("D3_SHADER_SKIP", "shader_skip");  // a skipped shader is never made ahead
    if (!ps4 && !skip.empty() && strstr(skip.c_str(), name))
    {
        return nullptr;
    }
    std::vector<char> spv, meta;
    if (!ReadFile(base + ".spv", spv) || spv.size() < 4 || !ReadFile(base + (ps4 ? ".vk" : ".glsl"), meta))
    {
        return nullptr;     // (left for the draw that needs it to say so)
    }
    Shader * s = MakeShader(spv, meta, hash, stage, ps4, false);
    return s ? Remember(map, hash, s) : nullptr;
}

void WarmUp(std::vector<SavedPipeline> list)
{
    const auto began = std::chrono::steady_clock::now();
    std::unordered_map<std::string, Shader *> shaders;
    auto shader = [&](uint64_t hash, bool ps4, int stage) {
        std::string k = std::to_string(hash) + (ps4 ? "p" : "s") + std::to_string(stage);
        auto known = shaders.find(k);
        if (known != shaders.end())
        {
            return known->second;
        }
        return shaders[k] = WarmShader(hash, ps4, stage);
    };
    int skipped = 0;
    for (const SavedPipeline & saved : list)
    {
        if (g_warmStop)
        {
            break;
        }
        {
            std::lock_guard<std::mutex> lock(g_warmLock);
            if (g_madeHere.count(Bytes(saved)))
            {
                continue;       // a draw needed it before the thread came to it
            }
        }
        PipelineKey key;
        memset(&key, 0, sizeof key);
        key.vertex = shader(saved.vertex, saved.ps4 & 1, 0);
        key.fragment = shader(saved.fragment, (saved.ps4 & 2) != 0, 1);
        if (!key.vertex || !key.fragment)
        {
            skipped++;      // a translation gone since (a new release's)
            continue;
        }
        memcpy(key.attribs, saved.attribs, sizeof key.attribs);
        memcpy(key.strides, saved.strides, sizeof key.strides);
        key.blend = saved.blend;
        key.blendEnable = saved.blendEnable;
        key.mask = saved.mask;
        key.colorFormat = saved.colorFormat;
        key.depthFormat = saved.depthFormat;
        key.topology = saved.topology;
        key.polygonMode = saved.polygonMode;
        key.samples = saved.samples;
        key.stencilFormat = saved.stencilFormat;
        Pipeline * p = MakePipelineFor(key, true);
        if (!p)
        {
            skipped++;
            continue;
        }
        std::lock_guard<std::mutex> lock(g_warmLock);
        g_warm.emplace(Bytes(saved), p);
        g_warmMade++;
    }
    // (The shaders are the draws' own, kept.)
    fprintf(stderr, "vulkan: pipelines: %d of %zu made ahead in %.1f s%s\n", g_warmMade.load(), list.size(),
            SecondsSince(began), skipped ? " (some had no translation any more)" : "");
}

// The warm-up thread: the saved pipelines made ahead, then the new ones written down (with the
// cache) every 30 s while there are any.
void WarmThread(std::vector<SavedPipeline> list)
{
    if (!list.empty())
    {
        WarmUp(std::move(list));
        WritePipelineCache();
    }
    auto last = std::chrono::steady_clock::now();
    while (!g_warmStop)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if (SecondsSince(last) >= 30)
        {
            last = std::chrono::steady_clock::now();
            if (AppendPipelineList())
            {
                WritePipelineCache();
            }
        }
    }
}

extern "C" void d3_at_quit(void (*handler)(void));   // src/nn/oe/oe.cpp

void StopWarmThread()
{
    if (g_libraryThread)
    {
        {
            std::lock_guard<std::mutex> lock(g_libraryLock);
            g_libraryStop = true;
        }
        g_libraryWake.notify_one();
        g_libraryThread->join();
        g_libraryThread = nullptr;
        fprintf(stderr, "vulkan: pipelines: libraries: %d shaders compiled ahead (%.1f s), %d pipelines joined while playing "
                        "(%.1f ms in all), %d made whole instead, %d libraries failed\n",
                g_shaderLibraries.load(), g_shaderLibraryMicros.load() / 1e6, g_linkedInPlay.load(), g_linkMicros.load() / 1e3,
                g_unlinked.load(), g_libraryFailures.load());
    }
    if (!g_warmThread)
    {
        return;
    }
    g_warmStop = true;
    g_warmThread->join();
    g_warmThread = nullptr;     // (not deleted: this runs as the program exits)
    if (AppendPipelineList())
    {
        WritePipelineCache();
    }
    fprintf(stderr, "vulkan: pipelines: %d made ahead were used\n", g_warmedUsed.load());
}

// As the device opens: the cache from the last run, and the warm-up thread.
void StartPipelineCache()
{
    std::vector<char> data = ReadPipelineCache();
    VkPipelineCacheCreateInfo ci = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    ci.initialDataSize = data.size();
    ci.pInitialData = data.empty() ? nullptr : data.data();
    if (vkCreatePipelineCache(g_device, &ci, nullptr, &g_pipelineCache) != VK_SUCCESS)
    {
        ci.initialDataSize = 0;
        ci.pInitialData = nullptr;
        if (vkCreatePipelineCache(g_device, &ci, nullptr, &g_pipelineCache) != VK_SUCCESS)
        {
            g_pipelineCache = VK_NULL_HANDLE;
        }
    }
    Ps4Folder();        // both folders are found here, before the thread reads them
    CacheFolder();
    const char * warm = getenv("D3_VULKAN_WARM");
    std::vector<SavedPipeline> list = ReadPipelineList();
    if (warm && strcmp(warm, "0") == 0)
    {
        list.clear();
    }
    fprintf(stderr, "vulkan: pipelines: cache %s (%zu KB), %zu saved to make ahead\n",
            g_pipelineCache ? (data.empty() ? "new" : "read") : "not available", data.size() / 1024, list.size());
    fprintf(stderr, "vulkan: pipelines: libraries %s\n",
            g_gpl ? "on: each shader is compiled ahead as the game loads it"
                  : Troubleshooting("D3_VULKAN_GPL", "vulkan_gpl") == "0"
                      ? "off (D3_VULKAN_GPL=0 or vulkan_gpl 0)"
                  : g_gplOldNvidia ? "off (NVIDIA card older than Turing; vulkan_gpl 1 turns them on)"
                                   : "off (the driver has no VK_EXT_graphics_pipeline_library)");
    if (g_gpl && GplOptimize())
    {
        fprintf(stderr, "vulkan: pipelines: libraries joined with link-time optimisation (gpl_optimize 1)\n");
    }
    if (g_gpl && !Troubleshooting("D3_VULKAN_GPL_WHOLE", "gpl_whole").empty())
    {
        fprintf(stderr, "vulkan: pipelines: made whole when they use %s (gpl_whole)\n",
                Troubleshooting("D3_VULKAN_GPL_WHOLE", "gpl_whole").c_str());
    }
    if (g_gpl)
    {
        g_libraryThread = new std::thread(LibraryThread);
    }
    g_warmThread = new std::thread(WarmThread, std::move(list));
    d3_at_quit(StopWarmThread);     // the game's own close (src/nn/oe/oe.cpp) skips atexit
    atexit(StopWarmThread);
}

// ---- drawing ----

// What a shader reads where the game bound no texture: black, of the kind the shader
// declares (Metal gives zeros for an empty slot).
Image * g_blank[3];
VkSampler g_blankSampler;
// PS4 shaders: stand-in textures (StubKind), and the linear, clamped sampler a hand-written
// one asks for (Shader::linear).
Image * g_stub[kStubKinds];
VkSampler g_linearSampler;

// shadPS4 samples cube maps as six-layer 2D arrays: a view of a cube map that way.
VkImageView ArrayViewOf(Image * im)
{
    if (!im->arrayView)
    {
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = im->image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        vi.format = im->format;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vi.subresourceRange.levelCount = im->levels;
        vi.subresourceRange.layerCount = 6;
        vkCreateImageView(g_device, &vi, nullptr, &im->arrayView);
    }
    return im->arrayView;
}

void MakeBlanks()
{
    VkComponentMapping identity = {};
    g_blank[0] = MakeImage(VK_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, 1, 1, VK_IMAGE_VIEW_TYPE_2D, false, false, identity, false);
    g_blank[1] = MakeImage(VK_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, 1, 1, VK_IMAGE_VIEW_TYPE_3D, false, false, identity, false);
    g_blank[2] = MakeImage(VK_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, 1, 6, VK_IMAGE_VIEW_TYPE_CUBE, false, false, identity, false);
    for (Image *& im : g_stub)
    {
        im = MakeImage(VK_FORMAT_R8G8B8A8_UNORM, 1, 1, 1, 1, 1, VK_IMAGE_VIEW_TYPE_2D, false, false, identity, false);
    }
    VkCommandBuffer cb = UploadCmd();
    VkClearColorValue black = {};
    VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
    FullBarrier(cb);
    for (Image * im : g_blank)
    {
        if (im)
        {
            vkCmdClearColorImage(cb, im->image, VK_IMAGE_LAYOUT_GENERAL, &black, 1, &all);
        }
    }
    const VkClearColorValue stubColor[kStubKinds] = {{{1.0f, 1.0f, 1.0f, 1.0f}}, {{128 / 255.0f, 128 / 255.0f, 1.0f, 128 / 255.0f}}};
    for (int kind = 0; kind < kStubKinds; kind++)
    {
        if (g_stub[kind])
        {
            vkCmdClearColorImage(cb, g_stub[kind]->image, VK_IMAGE_LAYOUT_GENERAL, &stubColor[kind], 1, &all);
        }
    }
    FullBarrier(cb);
    VkSamplerCreateInfo ci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    ci.addressModeU = ci.addressModeV = ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(g_device, &ci, nullptr, &g_blankSampler);
    ci.magFilter = ci.minFilter = VK_FILTER_LINEAR;
    vkCreateSampler(g_device, &ci, nullptr, &g_linearSampler);
}

// A draw that samples its own colour target (the gamma pass) or the depth buffer it is
// tested against (soft particles) reads from a copy taken just before (see the Metal driver).
Image * g_feedbackCopy;
Image * g_depthCopy;
Image * g_depthCopyOf;

Image * CopyOf(Image * src, Image *& copy)
{
    if (!copy || copy->width != src->width || copy->height != src->height || copy->format != src->format)
    {
        if (copy)
        {
            Cur().dying.push_back(copy);
        }
        copy = MakeImage(src->format, src->width, src->height, 1, 1, 1, VK_IMAGE_VIEW_TYPE_2D, src->isDepth, src->hasStencil,
                         VkComponentMapping{}, false);
        if (!copy)
        {
            return nullptr;
        }
        // The new image's layout change is in the upload buffer; make it happen first.
        SubmitAndWait();
    }
    EndPass();
    VkCommandBuffer cb = FrameCmd();
    VkImageCopy c = {};
    c.srcSubresource.aspectMask = src->isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    c.srcSubresource.layerCount = 1;
    c.dstSubresource = c.srcSubresource;
    c.extent = {static_cast<uint32_t>(src->width), static_cast<uint32_t>(src->height), 1};
    vkCmdCopyImage(cb, src->image, VK_IMAGE_LAYOUT_GENERAL, copy->image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    FullBarrier(cb);
    return copy;
}

void DrawElementsBaseVertex(void * cb, int primitive, int indexType, int count, uint64_t indices, int baseVertex)
{
    (void)cb;
    d3_nvn_called("nvnCommandBufferDrawElementsBaseVertex");
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (!g_counterWrites.empty())
    {
        FlushCounterWrites();
    }
    g_drawIndex++;
    g_usePs4 = UsePs4();
    if (!g_draw.program[0] || !g_draw.program[1] || !ActiveShader(0) || !ActiveShader(1))
    {
        g_stats[kNoShader]++;
        return;
    }
    bool topologyOk;
    VkPrimitiveTopology topology = Topology(primitive, &topologyOk);
    if (!topologyOk || (indexType != 1 && indexType != 2) || count <= 0)
    {
        g_stats[kUnsupported]++;
        return;
    }
    Image * color = ImageOf(g_color);
    Image * depth = ImageOf(g_depth);
    if ((!color || !color->attachView) && (!depth || !depth->attachView))
    {
        g_stats[kNoTarget]++;
        return;
    }
    Pipeline * pipeline = PipelineFor(topology);
    if (!pipeline)
    {
        g_stats[kNoPipeline]++;
        return;
    }
    Shader * vs = ActiveShader(0);

    // Copies for draws that read their own targets.
    Image * selfCopy = nullptr;
    Image * depthCopy = nullptr;
    for (int stage = 0; stage < 2; stage++)
    {
        for (int i = 0; i < 16; i++)
        {
            Image * bound = ImageOf(g_draw.textures[stage][i].texture);
            if (bound && bound == color && !selfCopy)
            {
                selfCopy = CopyOf(color, g_feedbackCopy);
            }
            if (bound && bound == depth && !depthCopy)
            {
                depthCopy = g_depthCopyOf == depth && g_depthCopy ? g_depthCopy : CopyOf(depth, g_depthCopy);
                g_depthCopyOf = depth;
            }
        }
    }
    if (depth == g_depthCopyOf && g_draw.depth.depthTest && g_draw.depth.depthWrite)
    {
        g_depthCopyOf = nullptr;
    }

    // Indices and the vertices they reach, copied now: the game rewrites its per-frame
    // geometry later in the frame, before the GPU has read it.
    size_t indexSize = indexType == 1 ? 2 : 4;
    uint32_t minIndex = ~0u, maxIndex = 0;
    for (int k = 0; k < count; k++)
    {
        uint32_t idx = indexType == 1 ? reinterpret_cast<const uint16_t *>(indices)[k] : reinterpret_cast<const uint32_t *>(indices)[k];
        minIndex = idx < minIndex ? idx : minIndex;
        maxIndex = idx > maxIndex ? idx : maxIndex;
    }
    VkBuffer indexBuffer;
    VkDeviceSize indexOffset;
    uint8_t * at = Cur().frameRing.Take(count * indexSize, 4, &indexBuffer, &indexOffset);
    if (!at)
    {
        g_stats[kNoBuffer]++;
        return;
    }
    memcpy(at, reinterpret_cast<const void *>(indices), count * indexSize);
    VkBuffer vbufs[17];
    VkDeviceSize voffs[17];
    uint32_t streamsUsed = 0;
    if (vs->ps4 && (vs->inputs >> kStubAttribFirst & 3))
    {
        uint8_t * v = Cur().frameRing.Take(sizeof(kStubAttribs), 16, &vbufs[kStubAttribBinding], &voffs[kStubAttribBinding]);
        if (!v)
        {
            g_stats[kNoBuffer]++;
            return;
        }
        memcpy(v, kStubAttribs, sizeof(kStubAttribs));
        streamsUsed |= 1u << kStubAttribBinding;
    }
    for (int i = 0; i < 16; i++)
    {
        if (!(vs->inputs & (1u << i)) || i >= g_draw.attribCount)
        {
            continue;
        }
        int stream = g_draw.attribs[i].stream;
        if (streamsUsed & (1u << stream))
        {
            continue;
        }
        streamsUsed |= 1u << stream;
        size_t stride = static_cast<size_t>(g_draw.streams[stream].stride);
        size_t bytes = stride * (static_cast<size_t>(maxIndex - minIndex) + 1);
        if (!g_draw.vertexBuffers[stream].address || !stride)
        {
            bytes = 16;     // nothing to read; any memory will do
        }
        uint8_t * v = Cur().frameRing.Take(bytes, 16, &vbufs[stream], &voffs[stream]);
        if (!v)
        {
            g_stats[kNoBuffer]++;
            return;
        }
        if (g_draw.vertexBuffers[stream].address && stride)
        {
            const uint8_t * first = reinterpret_cast<const uint8_t *>(g_draw.vertexBuffers[stream].address) +
                                    stride * (static_cast<int64_t>(baseVertex) + minIndex);
            memcpy(v, first, bytes);
        }
    }

    // The descriptor sets, one for each shader: constant blocks (copied), literal pools, textures.
    VkDescriptorSet sets[2];
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool = Cur().descriptors;
    dai.descriptorSetCount = 2;
    dai.pSetLayouts = pipeline->setLayouts;
    if (vkAllocateDescriptorSets(g_device, &dai, sets) != VK_SUCCESS)
    {
        g_stats[kNoDescriptor]++;
        return;
    }
    VkDescriptorBufferInfo bufInfo[48];
    VkDescriptorImageInfo imgInfo[64];
    VkWriteDescriptorSet writes[112];
    int nb = 0, ni = 0, nw = 0;
    static uint8_t zeros[256];
    for (int stage = 0; stage < 2; stage++)
    {
        Shader * s = ActiveShader(stage);
        const ProgramState * p = g_draw.program[stage];
        VkDescriptorSet set = sets[stage];
        for (int n = 0; n < 24; n++)
        {
            if (!(s->cbufs & (1u << n)))
            {
                continue;
            }
            const void * data = zeros;
            size_t size = sizeof(zeros);
            uint8_t lights[kLightsPs4Size];
            if (n == 1 && p->literals && !s->ps4)
            {
                data = p->literals;
                size = p->literalSize;
            }
            else if (n >= 3 && n < 17 && g_draw.uniforms[stage][n - 3].address && g_draw.uniforms[stage][n - 3].size)
            {
                data = reinterpret_cast<const void *>(g_draw.uniforms[stage][n - 3].address);
                size = g_draw.uniforms[stage][n - 3].size;
                if (s->ps4 && (s->lights >> n & 1))
                {
                    LightsPs4(static_cast<const uint8_t *>(data), size, lights);
                    data = lights;
                    size = sizeof(lights);
                }
            }
            else if (s->ps4 && n == kPs4DataBuffer && !s->data.empty())
            {
                data = s->data.data();
                size = s->data.size();
            }
            bool uniform = (s->ubufs >> n) & 1;
            if (uniform && size > g_gpuProps.limits.maxUniformBufferRange)
            {
                size = g_gpuProps.limits.maxUniformBufferRange;
            }
            VkDeviceSize align = uniform ? g_gpuProps.limits.minUniformBufferOffsetAlignment
                                         : g_gpuProps.limits.minStorageBufferOffsetAlignment;
            VkBuffer buffer;
            VkDeviceSize offset;
            uint8_t * c = Cur().frameRing.Take(size, align, &buffer, &offset);
            if (!c)
            {
                g_stats[kNoBuffer]++;
                return;
            }
            memcpy(c, data, size);
            bufInfo[nb] = {buffer, offset, size};
            VkWriteDescriptorSet & w = writes[nw++];
            w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = set;
            w.dstBinding = CbufBinding(stage, n);
            w.descriptorCount = 1;
            w.descriptorType = uniform ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w.pBufferInfo = &bufInfo[nb++];
        }
        for (int b = 0; b < 16; b++)
        {
            const TextureBinding & t = g_draw.textures[stage][b];
            bool stub = s->ps4 && (s->stubs >> b & 1);
            VkSampler sampler = t.sampler && t.sampler->vk ? t.sampler->vk : g_blankSampler;
            if (g_sceneLodBias != 0.0f && t.sampler && t.sampler->vk && t.sampler->minFilter >= 2)
            {
                sampler = BiasedSampler(t.sampler, g_sceneLodBias);    // mipmapped: FSR 3's mip bias
            }
            if (stub)
            {
                sampler = g_blankSampler;
            }
            else if (s->linear >> b & 1)
            {
                sampler = g_linearSampler;
            }
            if (s->samplers & (1u << b))
            {
                imgInfo[ni] = {sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
                VkWriteDescriptorSet & w = writes[nw++];
                w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                w.dstSet = set;
                w.dstBinding = SamplerBindingOf(stage, b);
                w.descriptorCount = 1;
                w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
                w.pImageInfo = &imgInfo[ni++];
            }
            if (!(s->textures & (1u << b)))
            {
                continue;
            }
            Image * im = ImageOf(t.texture);
            if (im == color && selfCopy)
            {
                im = selfCopy;
            }
            else if (im == depth && depthCopy)
            {
                im = depthCopy;
            }
            // Kind 3 (PS4): a cube map, read through its 2D-array view.
            int kind = s->textureKind[b];
            VkImageViewType want = kind == 1 ? VK_IMAGE_VIEW_TYPE_3D : kind >= 2 ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
            if (stub && g_stub[s->stubKind[b]])
            {
                im = g_stub[s->stubKind[b]];
            }
            else if (!im || im->viewType != want)
            {
                im = g_blank[kind >= 2 ? 2 : kind];
                g_stats[kNoTexture]++;
            }
            VkImageView view = kind == 3 ? ArrayViewOf(im) : im->view;
            imgInfo[ni] = {s->ps4 ? VK_NULL_HANDLE : sampler, view, VK_IMAGE_LAYOUT_GENERAL};
            VkWriteDescriptorSet & w = writes[nw++];
            w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = set;
            w.dstBinding = TextureBindingOf(stage, b);
            w.descriptorCount = 1;
            w.descriptorType = s->ps4 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &imgInfo[ni++];
        }
    }
    vkUpdateDescriptorSets(g_device, nw, writes, 0, nullptr);

    if (!Pass())
    {
        g_stats[kNoTarget]++;
        return;
    }
    VkCommandBuffer cmd = Cur().frameCmd;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->layout, 0, 2, sets, 0, nullptr);
    if (pipeline->push)
    {
        static const uint8_t noPush[256] = {};
        vkCmdPushConstants(cmd, pipeline->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           pipeline->push < sizeof(noPush) ? pipeline->push : sizeof(noPush), noPush);
    }
    for (int stream = 0; stream < 17; stream++)
    {
        if (streamsUsed & (1u << stream))
        {
            vkCmdBindVertexBuffers(cmd, stream, 1, &vbufs[stream], &voffs[stream]);
        }
    }
    vkCmdBindIndexBuffer(cmd, indexBuffer, indexOffset, indexType == 1 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);

    // The Switch's (and Metal's) clip space has y pointing up; a viewport of negative
    // height gives Vulkan the same.
    int tw = color && color->attachView ? color->width : depth->width;
    int th = color && color->attachView ? color->height : depth->height;
    float vx = 0, vy = 0, vw = static_cast<float>(tw), vh = static_cast<float>(th);
    if (g_draw.viewportSet)
    {
        vx = static_cast<float>(g_draw.viewport[0]);
        vy = static_cast<float>(g_draw.viewport[1]);
        vw = static_cast<float>(g_draw.viewport[2]);
        vh = static_cast<float>(g_draw.viewport[3]);
    }
    VkViewport viewport = {vx, vy + vh, vw, -vh, g_draw.depthRange[0],
                           g_draw.depthRange[1] > g_draw.depthRange[0] ? g_draw.depthRange[1] : 1.0f};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor = {{0, 0}, {static_cast<uint32_t>(tw), static_cast<uint32_t>(th)}};
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdSetBlendConstants(cmd, g_draw.blendColor);
    vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, static_cast<uint32_t>(g_draw.stencilRef));
    vkCmdSetStencilCompareMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, 0xff);
    vkCmdSetStencilWriteMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, 0xff);
    vkCmdSetCullMode(cmd, g_draw.polygon.cull == 1 ? VK_CULL_MODE_FRONT_BIT : g_draw.polygon.cull == 2 ? VK_CULL_MODE_BACK_BIT
                                                                                                          : VK_CULL_MODE_NONE);
    vkCmdSetFrontFace(cmd, g_draw.polygon.frontFace ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE);
    const DepthDesc & d = g_draw.depth;
    bool hasDepth = depth && depth->attachView;
    vkCmdSetDepthTestEnable(cmd, hasDepth && d.depthTest ? VK_TRUE : VK_FALSE);
    vkCmdSetDepthWriteEnable(cmd, hasDepth && d.depthTest && d.depthWrite ? VK_TRUE : VK_FALSE);
    vkCmdSetDepthCompareOp(cmd, Compare(d.depthFunc));
    bool stencil = hasDepth && depth->hasStencil && d.stencilTest;
    vkCmdSetStencilTestEnable(cmd, stencil ? VK_TRUE : VK_FALSE);
    vkCmdSetStencilOp(cmd, VK_STENCIL_FACE_FRONT_BIT, StencilOp(d.frontFail), StencilOp(d.frontPass), StencilOp(d.frontDepthFail),
                      Compare(d.frontFunc));
    vkCmdSetStencilOp(cmd, VK_STENCIL_FACE_BACK_BIT, StencilOp(d.backFail), StencilOp(d.backPass), StencilOp(d.backDepthFail),
                      Compare(d.backFunc));
    bool query = g_counting && Cur().queries;
    if (query && Cur().queriesUsed == kQueryCount)
    {
        g_countIncomplete = true;
        query = false;
    }
    const uint32_t queryIndex = query ? Cur().queriesUsed++ : 0;
    if (query)
    {
        Cur().querySamples[queryIndex] = static_cast<uint8_t>(g_passSamples);
        vkCmdBeginQuery(cmd, Cur().queries, queryIndex, g_queryFlags);
    }
    Checkpoint(cmd, nullptr, g_draw.program[0] ? g_draw.program[0]->hash : 0, g_draw.program[1] ? g_draw.program[1]->hash : 0);
    vkCmdDrawIndexed(cmd, static_cast<uint32_t>(count), 1, 0, -static_cast<int32_t>(minIndex), 0);
    if (query)
    {
        vkCmdEndQuery(cmd, Cur().queries, queryIndex);
    }
    g_stats[kDrawn]++;
    if (g_usePs4)
    {
        g_stats[kDrawnPs4]++;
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
    {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        for (uint32_t i = static_cast<uint32_t>(sequence.size()); i < static_cast<uint32_t>(count); i++)
        {
            sequence.push_back(i);
        }
        DrawElementsBaseVertex(cb, primitive, 2, count, reinterpret_cast<uint64_t>(sequence.data()), first);
    }
}

// ---- finishing early ----

void QueueFinish(void * queue)
{
    (void)queue;
    d3_nvn_called("nvnQueueFinish");
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    TextureState * color = g_color;
    TextureState * depth = g_depth;
    SubmitAndWait();
    g_color = color;
    g_depth = depth;
}

// ---- presenting ----

// FSR 3 (vk_fsr3.cpp): whether the GPU has what it needs, and whether its passes could be made.
bool g_fsr3Possible, g_fsr3;

// The passes of vk_post.cpp: whether they could be made, and their settings (fsr: FSR 1
// upscaling; sharpen: RCAS, 0 to 1), read again when the settings change.
bool g_post;
struct PostSettings {
    bool fsr = false;
    float sharpen = 0;
};
const PostSettings & CurrentPostSettings()
{
    static PostSettings s_settings;
    static unsigned s_generation = ~0u;
    const unsigned generation = d3_mod_generation();
    if (generation != s_generation)
    {
        s_generation = generation;
        s_settings.fsr = d3_mod_on("fsr") != 0;
        const float sharpen = d3_mod_float("sharpen", 0.0f);
        s_settings.sharpen = sharpen < 0 ? 0 : sharpen > 1 ? 1 : sharpen;
        fprintf(stderr, "render: FSR 1 %s, sharpening %.2f\n", s_settings.fsr ? "on" : "off", s_settings.sharpen);
    }
    return s_settings;
}

VkSwapchainKHR g_swapchain;
VkFormat g_swapFormat;
VkExtent2D g_swapExtent;
std::vector<VkImage> g_swapImages;
// Counts new swap chains. The touch controls and the overlay menu keep views of the swap
// chain's images by VkImage; a new swap chain's images can have the old ones' handles (the
// driver reuses them), so those views are dropped whenever this changes, not only when an
// image is missing. Drawing through a view of a bigger, gone image lost the device when the
// window shrank from full screen with the overlay open.
uint32_t g_swapGeneration;
std::vector<VkSemaphore> g_rendered;   // one for each of the window's images: its frame is drawn
VkPresentModeKHR g_presentMode = VK_PRESENT_MODE_FIFO_KHR;
// The present mode follows the Vsync setting. Without this, toggling Vsync in Options changes
// the setting and the pacing, but keeps the mode chosen at start-up (immediate, which tears).
static void SetPresentMode()
{
    g_presentMode = VK_PRESENT_MODE_FIFO_KHR;
    if (!d3_vsync())
    {
        uint32_t pm = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(g_gpu, g_surface, &pm, nullptr);
        std::vector<VkPresentModeKHR> modes(pm);
        vkGetPhysicalDeviceSurfacePresentModesKHR(g_gpu, g_surface, &pm, modes.data());
        for (VkPresentModeKHR m : modes)
        {
            if (m == VK_PRESENT_MODE_IMMEDIATE_KHR || (m == VK_PRESENT_MODE_MAILBOX_KHR && g_presentMode != VK_PRESENT_MODE_IMMEDIATE_KHR))
            {
                g_presentMode = m;
            }
        }
    }
    fprintf(stderr, "vulkan: present mode %s\n", g_presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate"
                                                  : g_presentMode == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox"
                                                                                                 : "fifo (vsync)");
}
int g_presentWidth = 1280, g_presentHeight = 720;
unsigned g_framesPresented;

// A swap chain that could not be made is not tried again every frame (#15): only once the
// window's size has changed, or a second later, and said once until one is made again.
struct SwapchainFailure {
    bool failed = false;
    VkExtent2D extent = {};
    std::chrono::steady_clock::time_point at;
} g_swapFailure;

// Android reports a phone's surface in the screen's own (portrait) shape, with a 90 or 270
// degree currentTransform, even while the game is shown in landscape. A swap chain made at
// that size with that transform expects every picture drawn already turned, so the game's
// unturned picture came out sideways and squeezed into a portrait strip (#41, Mali phone).
// Instead the swap chain takes the window's (landscape) size with no transform, and the system's
// compositor turns it. Desktops report the identity transform and are unchanged.
bool SurfaceTurned(const VkSurfaceCapabilitiesKHR & caps)
{
    const VkSurfaceTransformFlagsKHR quarter = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR |
                                               VK_SURFACE_TRANSFORM_HORIZONTAL_MIRROR_ROTATE_90_BIT_KHR |
                                               VK_SURFACE_TRANSFORM_HORIZONTAL_MIRROR_ROTATE_270_BIT_KHR;
    return (caps.currentTransform & quarter) != 0 && (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) != 0;
}

void UnturnSurface(VkSurfaceCapabilitiesKHR & caps)
{
    if (!SurfaceTurned(caps))
    {
        return;
    }
    // Drivers disagree on whether that size is already turned: the Mali phone in #41 said
    // 1280x2772 (portrait), the Android emulator says 1920x1200 (already landscape). So the
    // sizes are swapped only when their shape, tall or wide, differs from the window's.
    int w = 0, h = 0;
    SDL_Vulkan_GetDrawableSize(static_cast<SDL_Window *>(d3_window_sdl()), &w, &h);
    const bool known = caps.currentExtent.width != UINT32_MAX;
    if (known && w > 0 && h > 0 && w != h && (w > h) != (caps.currentExtent.width > caps.currentExtent.height))
    {
        std::swap(caps.currentExtent.width, caps.currentExtent.height);
        std::swap(caps.minImageExtent.width, caps.minImageExtent.height);
        std::swap(caps.maxImageExtent.width, caps.maxImageExtent.height);
    }
    caps.currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    static bool s_told;
    if (!s_told)
    {
        s_told = true;
        fprintf(stderr, "vulkan: the screen is turned; the swap chain is made in landscape and the system turns it\n");
    }
}

// The swap chain's size when the system leaves it to us (Wayland gives no current size): the
// window's drawable size, within what the surface takes. False when the system gives its own
// size, or the window has none (minimised).
bool UndefinedSurfaceSize(const VkSurfaceCapabilitiesKHR & caps, VkExtent2D & size)
{
    if (caps.currentExtent.width != UINT32_MAX)
    {
        return false;
    }
    int w = 0, h = 0;
    SDL_Vulkan_GetDrawableSize(static_cast<SDL_Window *>(d3_window_sdl()), &w, &h);
    if (w <= 0 || h <= 0)
    {
        return false;
    }
    size.width = std::max(caps.minImageExtent.width, std::min(caps.maxImageExtent.width, static_cast<uint32_t>(w)));
    size.height = std::max(caps.minImageExtent.height, std::min(caps.maxImageExtent.height, static_cast<uint32_t>(h)));
    return true;
}

// The window's size changed under a swap chain the system doesn't size (#256). On Wayland the
// surface has no current size and a present rarely says the swap chain is out of date, so a
// window that went full screen after the swap chain was made kept its old size, which the
// compositor then stretched over the screen. Checked once a frame; cheap (SDL keeps the size).
bool g_swapSizeOurs;   // the last swap chain was sized from the window, not the surface

bool WindowOutgrewSwapchain()
{
    if (!g_swapchain || !g_swapSizeOurs)
    {
        return false;
    }
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_gpu, g_surface, &caps) != VK_SUCCESS)
    {
        return false;
    }
    UnturnSurface(caps);
    VkExtent2D size;
    return UndefinedSurfaceSize(caps, size) && (size.width != g_swapExtent.width || size.height != g_swapExtent.height);
}

// VK_SUBOPTIMAL_KHR from a present. Android says it on every frame while the swap chain's
// transform differs from the screen's, which ours does on purpose (UnturnSurface), so a new
// swap chain is made only when the size it would have has changed.
bool SwapchainStale()
{
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_gpu, g_surface, &caps) != VK_SUCCESS)
    {
        return true;
    }
    UnturnSurface(caps);
    VkExtent2D size;
    if (UndefinedSurfaceSize(caps, size))
    {
        return size.width != g_swapExtent.width || size.height != g_swapExtent.height;
    }
    return caps.currentExtent.width != UINT32_MAX &&
           (caps.currentExtent.width != g_swapExtent.width || caps.currentExtent.height != g_swapExtent.height);
}

bool MakeSwapchain()
{
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_gpu, g_surface, &caps);
    UnturnSurface(caps);
    if (caps.currentExtent.width == 0 || caps.currentExtent.height == 0)
    {
        return false;       // minimised
    }
    if (g_swapFailure.failed && caps.currentExtent.width == g_swapFailure.extent.width &&
        caps.currentExtent.height == g_swapFailure.extent.height &&
        std::chrono::steady_clock::now() - g_swapFailure.at < std::chrono::seconds(1))
    {
        return false;
    }
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(g_gpu, g_surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(g_gpu, g_surface, &n, formats.data());
    VkSurfaceFormatKHR chosen = formats.empty() ? VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}
                                                : formats[0];
    // An 8-bit UNORM image in the standard (sRGB) colour space: the game's picture is
    // already gamma-encoded, and the present copies it across unchanged. A driver may list
    // the same format again in another colour space (HDR or extended linear, with Windows
    // HDR on), which would show the picture with the wrong curve.
    for (const VkSurfaceFormatKHR & f : formats)
    {
        if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        {
            chosen = f;
            break;
        }
    }
    static bool s_told;
    if (!s_told)
    {
        s_told = true;
        fprintf(stderr, "vulkan: window image format %d, colour space %d (of %u offered)\n", static_cast<int>(chosen.format),
                static_cast<int>(chosen.colorSpace), n);
    }
    g_swapFormat = chosen.format;
    g_swapExtent = caps.currentExtent;
    g_swapSizeOurs = g_swapExtent.width == UINT32_MAX;
    if (g_swapSizeOurs)
    {
        int w = 1280, h = 720;
        SDL_Vulkan_GetDrawableSize(static_cast<SDL_Window *>(d3_window_sdl()), &w, &h);
        if (w <= 0 || h <= 0)
        {
            w = 1280;
            h = 720;
        }
        g_swapExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
        static bool s_told;
        if (!s_told)
        {
            s_told = true;
            fprintf(stderr, "vulkan: the system gives the window no size (Wayland); the swap chain follows the window's\n");
        }
    }
    g_swapExtent.width = std::max(caps.minImageExtent.width, std::min(caps.maxImageExtent.width, g_swapExtent.width));
    g_swapExtent.height = std::max(caps.minImageExtent.height, std::min(caps.maxImageExtent.height, g_swapExtent.height));
    VkSwapchainCreateInfoKHR ci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = g_surface;
    ci.minImageCount = caps.minImageCount + 1;
    if (caps.maxImageCount && ci.minImageCount > caps.maxImageCount)
    {
        ci.minImageCount = caps.maxImageCount;
    }
    ci.imageFormat = chosen.format;
    ci.imageColorSpace = chosen.colorSpace;
    ci.imageExtent = g_swapExtent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    ci.presentMode = g_presentMode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = g_swapchain;
    VkSwapchainKHR made;
    const VkResult result = vkCreateSwapchainKHR(g_device, &ci, nullptr, &made);
    if (result != VK_SUCCESS)
    {
        if (!g_swapFailure.failed)
        {
            fprintf(stderr, "vulkan: could not create a %ux%u swap chain (%d); trying again when the window's size changes\n",
                    g_swapExtent.width, g_swapExtent.height, static_cast<int>(result));
        }
        g_swapFailure.failed = true;
        g_swapFailure.extent = caps.currentExtent;
        g_swapFailure.at = std::chrono::steady_clock::now();
        // The old swap chain is retired even so: it can show nothing more, and the next
        // attempt starts without it.
        if (g_swapchain)
        {
            vkDeviceWaitIdle(g_device);
            d3post::SwapchainChanged();
            g_swapGeneration++;
            vkDestroySwapchainKHR(g_device, g_swapchain, nullptr);
            g_swapchain = VK_NULL_HANDLE;
            g_swapImages.clear();
        }
        return false;
    }
    if (g_swapFailure.failed)
    {
        fprintf(stderr, "vulkan: swap chain made again at %ux%u\n", g_swapExtent.width, g_swapExtent.height);
        g_swapFailure.failed = false;
    }
    if (g_swapchain)
    {
        vkDeviceWaitIdle(g_device);
        d3post::SwapchainChanged();
        g_swapGeneration++;
        vkDestroySwapchainKHR(g_device, g_swapchain, nullptr);
    }
    g_swapchain = made;
    vkGetSwapchainImagesKHR(g_device, g_swapchain, &n, nullptr);
    g_swapImages.resize(n);
    vkGetSwapchainImagesKHR(g_device, g_swapchain, &n, g_swapImages.data());
    return true;
}

void SwapBarrier(VkCommandBuffer cb, VkImage image, VkImageLayout from, VkImageLayout to)
{
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

// ---- the frame-rate counter ----

// The fps setting (D3_MOD_FPS; D3_FPS=1 or 0 when starting the game overrides it), as the
// Metal renderer shows it: frames per second, the time per frame, and how much of it the
// game's own work (CPU) and the GPU took, averaged over half a second, in a line of
// 3x5-pixel characters on a dark box at the picture's top-left corner. Also printed every
// ten seconds. Here the box is copied into the window's image, so it needs no shader.
bool FpsShown()
{
    static const char * env = getenv("D3_FPS");
    return env ? atoi(env) != 0 : d3_mod_on("fps") != 0;
}

double NowSeconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// cpu: seconds from the last present's return to this one; gpu: the last frame's wait for
// the GPU. Returns the text, updated every half second.
const char * FpsUpdate(double cpu, double gpu)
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
    return text;
}

// Draws the text at (x, y) of the window's image, which is in TRANSFER_DST_OPTIMAL.
void FpsDraw(VkCommandBuffer cb, VkImage target, int x, int y, const char * text)
{
    // Each glyph is 15 bits, its top row first, in the order "0123456789. FPSGUMC" (as Metal's).
    static const char kOrder[] = "0123456789. FPSGUMC";
    static const uint16_t kGlyphs[19] = {31599, 11415, 29671, 29647, 23497, 31183, 31215, 29257, 31727, 31695,
                                         2,     0,     31140, 31716, 31183, 31087, 23407, 24557, 31015};
    int count = static_cast<int>(strlen(text));
    if (count == 0)
    {
        return;
    }
    int scale = static_cast<int>(g_swapExtent.height) / 300 > 2 ? static_cast<int>(g_swapExtent.height) / 300 : 2;
    int pad = 2 * scale;
    int w = std::min(2 * pad + count * 4 * scale, static_cast<int>(g_swapExtent.width) - x);
    int h = std::min(2 * pad + 5 * scale, static_cast<int>(g_swapExtent.height) - y);
    if (w <= 0 || h <= 0)
    {
        return;
    }
    VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * h * 4;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    uint8_t * pixels = Cur().frameRing.Take(bytes, 16, &buffer, &offset);
    if (!pixels)
    {
        return;
    }
    // The pixels go in this frame's own copy space (frames in flight read theirs).
    const bool bgra = g_swapFormat == VK_FORMAT_B8G8R8A8_UNORM;
    const uint8_t box[4] = {24, 24, 24, 255}, ink[4] = {bgra ? uint8_t(77) : uint8_t(255), 217, bgra ? uint8_t(255) : uint8_t(77), 255};
    for (int py = 0; py < h; py++)
    {
        for (int px = 0; px < w; px++)
        {
            const uint8_t * c = box;
            if (px >= pad && py >= pad)
            {
                int gx = (px - pad) / scale, gy = (py - pad) / scale;
                int ch = gx / 4, col = gx % 4;
                if (ch < count && col < 3 && gy < 5)
                {
                    const char * at = strchr(kOrder, text[ch]);
                    uint16_t glyph = kGlyphs[at ? at - kOrder : 11];
                    if ((glyph >> (14 - (gy * 3 + col))) & 1)
                    {
                        c = ink;
                    }
                }
            }
            memcpy(pixels + (static_cast<size_t>(py) * w + px) * 4, c, 4);
        }
    }
    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);  // after the picture
    VkBufferImageCopy c = {};
    c.bufferOffset = offset;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageOffset = {x, y, 0};
    c.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    vkCmdCopyBufferToImage(cb, buffer, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
}

// ---- the on-screen controls ----

// The on-screen controls for touch screens (src/host/touch.cpp; on by default on Android), as
// the Metal renderer draws them: translucent circles with labels, blended over the window's
// image (black bars included) after the picture, by a small pipeline of its own
// (src/gfx/vulkan/touch/, compiled by tools/touch_shaders.py).
#include "touch/touch_spirv.inc"

// The labels (D3_TOUCH_LABEL_*, in order) in one row of square cells of a single-channel
// image: letters from a 5x7 pixel font, the d-pad's arrows, the edit gear and the fade
// button's half-filled circle drawn as shapes, each smoothed by 4x4 samples a pixel.
const int kTouchCell = 128;
bool TouchLabelInk(int label, float x, float y)     // x, y: 0..1 across the cell, y down
{
    static const struct { char c; uint8_t rows[7]; } kFont[] = {
        {'A', {14, 17, 17, 31, 17, 17, 17}}, {'B', {30, 17, 17, 30, 17, 17, 30}}, {'X', {17, 17, 10, 4, 10, 17, 17}},
        {'Y', {17, 17, 10, 4, 4, 4, 4}},     {'L', {16, 16, 16, 16, 16, 16, 31}}, {'R', {30, 17, 17, 30, 20, 18, 17}},
        {'Z', {31, 1, 2, 4, 8, 16, 31}},     {'D', {28, 18, 17, 17, 17, 18, 28}}, {'O', {14, 17, 17, 17, 17, 17, 14}},
        {'N', {17, 25, 21, 19, 17, 17, 17}}, {'E', {31, 16, 16, 30, 16, 16, 31}}, {'S', {15, 16, 16, 14, 1, 1, 30}},
        {'T', {31, 4, 4, 4, 4, 4, 4}},       {'1', {4, 12, 4, 4, 4, 4, 14}},      {'2', {14, 17, 1, 2, 4, 8, 31}},
        {'3', {31, 2, 4, 2, 1, 17, 14}},     {'4', {2, 6, 10, 18, 31, 2, 2}},     {'5', {31, 16, 30, 1, 1, 17, 14}},
        {'U', {17, 17, 17, 17, 17, 17, 14}}};
    static const char * const kText[D3_TOUCH_LABELS] = {"", "A", "B", "X", "Y", "L", "R", "ZL", "ZR", "", "", "", "", "",
                                                        "", "", "DONE", "RESET", "", "SENS 1", "SENS 2", "SENS 3",
                                                        "SENS 4", "SENS 5", "DEAD 1", "DEAD 2", "DEAD 3", "DEAD 4", "UNDO"};
    const float cx = x - 0.5f, cy = y - 0.5f;
    switch (label)
    {
    case D3_TOUCH_LABEL_PLUS:
        return (fabsf(cx) < 0.26f && fabsf(cy) < 0.06f) || (fabsf(cy) < 0.26f && fabsf(cx) < 0.06f);
    case D3_TOUCH_LABEL_MINUS:
        return fabsf(cx) < 0.26f && fabsf(cy) < 0.06f;
    case D3_TOUCH_LABEL_UP:
    case D3_TOUCH_LABEL_DOWN:
    case D3_TOUCH_LABEL_LEFT:
    case D3_TOUCH_LABEL_RIGHT:
    {
        // A triangle pointing along -v (up) after turning the point into the arrow's frame.
        float u = cx, v = cy;
        if (label == D3_TOUCH_LABEL_DOWN) v = -cy;
        if (label == D3_TOUCH_LABEL_LEFT) { u = cy; v = cx; }
        if (label == D3_TOUCH_LABEL_RIGHT) { u = cy; v = -cx; }
        return v > -0.24f && v < 0.2f && fabsf(u) < (v + 0.24f) * 0.62f;
    }
    case D3_TOUCH_LABEL_EDIT:
    {
        const float d = sqrtf(cx * cx + cy * cy), a = atan2f(cy, cx);
        const bool tooth = cosf(a * 8.0f) > 0.2f;
        return d > 0.12f && d < (tooth ? 0.36f : 0.28f);
    }
    case D3_TOUCH_LABEL_FADE:
    {
        const float d = sqrtf(cx * cx + cy * cy);
        return (d > 0.27f && d < 0.33f) || (d <= 0.27f && cx < 0);
    }
    default:
        break;
    }
    const char * text = label > 0 && label < D3_TOUCH_LABELS ? kText[label] : "";
    // A space starts a second line ("SENS 3": SENS over 3).
    const char * space = strchr(text, ' ');
    const int lines = space ? 2 : 1;
    const int first = space ? static_cast<int>(space - text) : static_cast<int>(strlen(text));
    const int second = space ? static_cast<int>(strlen(space + 1)) : 0;
    const int widest = first > second ? first : second;
    if (!widest)
    {
        return false;
    }
    // Font units: each letter 5 wide with 1 between, 7 high with 2 between lines; as large as
    // fits 80% of the cell's width and 55% of its height.
    const int tall = 9 * lines - 2;
    const float unit = fminf(0.8f / (6 * widest - 1), 0.55f / tall);
    float gy = (y - 0.5f) / unit + tall * 0.5f;
    int line = 0;
    if (gy >= 9)
    {
        line = 1;
        gy -= 9;
    }
    const int n = line ? second : first;
    const char * chars = line ? space + 1 : text;
    const float gx = (x - 0.5f) / unit + (6 * n - 1) * 0.5f;
    if (gx < 0 || gy < 0 || gy >= 7 || line >= lines)
    {
        return false;
    }
    const int col = static_cast<int>(gx), row = static_cast<int>(gy), ch = col / 6, bit = col % 6;
    if (ch >= n || bit >= 5)
    {
        return false;
    }
    for (const auto & g : kFont)
    {
        if (g.c == chars[ch])
        {
            return (g.rows[row] >> (4 - bit)) & 1;
        }
    }
    return false;
}

struct TouchUniforms {
    uint32_t head[4];
    float circle[40][4];
    uint32_t info[40][4];
};
struct TouchRenderer {
    bool tried = false;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkDescriptorSet set[kMaxFramesInFlight] = {};     // one for each frame in flight, each with its own uniforms
    HostBuffer uniforms[kMaxFramesInFlight];
    VkFormat format = VK_FORMAT_UNDEFINED;
    std::vector<std::pair<VkImage, VkImageView>> views;
    uint32_t viewsGeneration = 0;
} g_touch;

// The pipeline, the label image and the uniform buffer, made at the first frame with the
// controls shown. False (and not tried again) when any cannot be made.
bool TouchStart(VkCommandBuffer cb)
{
    TouchRenderer & t = g_touch;
    if (t.pipeline && t.format == g_swapFormat)
    {
        return true;
    }
    if (t.tried && !t.pipeline)
    {
        return false;
    }
    if (!t.tried)
    {
        t.tried = true;
        // The labels, uploaded through a buffer kept for the program's life (it is tiny).
        const int width = kTouchCell * (D3_TOUCH_LABELS - 1);
        static HostBuffer s_pixels;
        bool made = MakeHostBuffer(s_pixels, static_cast<VkDeviceSize>(width) * kTouchCell, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        for (int i = 0; i < g_framesInFlight && made; i++)
        {
            made = MakeHostBuffer(t.uniforms[i], sizeof(TouchUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        }
        if (!made)
        {
            fprintf(stderr, "vulkan: no memory for the on-screen controls\n");
            return false;
        }
        for (int py = 0; py < kTouchCell; py++)
        {
            for (int px = 0; px < width; px++)
            {
                const int label = px / kTouchCell + 1;
                int ink = 0;
                for (int s = 0; s < 16; s++)
                {
                    ink += TouchLabelInk(label, ((px % kTouchCell) + (s % 4 + 0.5f) / 4) / kTouchCell, (py + (s / 4 + 0.5f) / 4) / kTouchCell);
                }
                s_pixels.mapped[static_cast<size_t>(py) * width + px] = static_cast<uint8_t>(ink * 255 / 16);
            }
        }
        VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = VK_FORMAT_R8_UNORM;
        ii.extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(kTouchCell), 1};
        ii.mipLevels = ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImage font = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        if (vkCreateImage(g_device, &ii, nullptr, &font) != VK_SUCCESS)
        {
            return false;
        }
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(g_device, font, &req);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = MemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(g_device, &ai, nullptr, &memory) != VK_SUCCESS)
        {
            return false;
        }
        vkBindImageMemory(g_device, font, memory, 0);
        SwapBarrier(cb, font, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy copy = {};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = ii.extent;
        vkCmdCopyBufferToImage(cb, s_pixels.buffer, font, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        SwapBarrier(cb, font, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = font;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = VK_FORMAT_R8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCreateImageView(g_device, &vi, nullptr, &view);

        VkDescriptorSetLayoutBinding bindings[2] = {};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo sl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        sl.bindingCount = 2;
        sl.pBindings = bindings;
        VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
        vkCreateDescriptorSetLayout(g_device, &sl, nullptr, &setLayout);
        VkPipelineLayoutCreateInfo pl = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        vkCreatePipelineLayout(g_device, &pl, nullptr, &t.layout);
        const uint32_t sets = static_cast<uint32_t>(g_framesInFlight);
        VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sets}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets}};
        VkDescriptorPoolCreateInfo dp = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = sets;
        dp.poolSizeCount = 2;
        dp.pPoolSizes = sizes;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        vkCreateDescriptorPool(g_device, &dp, nullptr, &pool);
        VkDescriptorSetLayout setLayouts[kMaxFramesInFlight] = {setLayout, setLayout, setLayout};
        VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        da.descriptorPool = pool;
        da.descriptorSetCount = sets;
        da.pSetLayouts = setLayouts;
        if (!pool || vkAllocateDescriptorSets(g_device, &da, t.set) != VK_SUCCESS)
        {
            return false;
        }
        for (int i = 0; i < g_framesInFlight; i++)
        {
            VkDescriptorBufferInfo bi = {t.uniforms[i].buffer, 0, sizeof(TouchUniforms)};
            VkDescriptorImageInfo ti = {g_linearSampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
            w[0].dstSet = w[1].dstSet = t.set[i];
            w[0].dstBinding = 0;
            w[0].descriptorCount = 1;
            w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            w[0].pBufferInfo = &bi;
            w[1].dstBinding = 1;
            w[1].descriptorCount = 1;
            w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w[1].pImageInfo = &ti;
            vkUpdateDescriptorSets(g_device, 2, w, 0, nullptr);
        }
    }

    // The pipeline, for the window's image format (made again if a new swap chain changes it).
    VkShaderModule modules[2] = {};
    VkShaderModuleCreateInfo mi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = sizeof kTouchVertexSpirv;
    mi.pCode = kTouchVertexSpirv;
    vkCreateShaderModule(g_device, &mi, nullptr, &modules[0]);
    mi.codeSize = sizeof kTouchFragmentSpirv;
    mi.pCode = kTouchFragmentSpirv;
    vkCreateShaderModule(g_device, &mi, nullptr, &modules[1]);
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = modules[0];
    stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = modules[1];
    stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vin = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState blend = {};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cbs = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = 1;
    cbs.pAttachments = &blend;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    ds.dynamicStateCount = 2;
    ds.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &g_swapFormat;
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &ri;
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &vin;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cbs;
    gp.pDynamicState = &ds;
    gp.layout = t.layout;
    t.pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(g_device, VK_NULL_HANDLE, 1, &gp, nullptr, &t.pipeline) != VK_SUCCESS)
    {
        t.pipeline = VK_NULL_HANDLE;
        fprintf(stderr, "vulkan: the on-screen controls cannot be drawn (no pipeline)\n");
        return false;
    }
    t.format = g_swapFormat;
    fprintf(stderr, "vulkan: on-screen controls ready\n");
    return true;
}

// Draws the controls over the window's image, which is in TRANSFER_DST_OPTIMAL and stays so.
void TouchDraw(VkCommandBuffer cb, VkImage target)
{
    d3_touch_circle circles[40];
    float alpha = 0;
    const int n = d3_touch_overlay(circles, 40, &alpha);
    if (n <= 0 || !TouchStart(cb))
    {
        return;
    }
    TouchRenderer & t = g_touch;
    VkImageView view = VK_NULL_HANDLE;
    if (t.viewsGeneration != g_swapGeneration)
    {
        for (const auto & v : t.views)
        {
            vkDestroyImageView(g_device, v.second, nullptr);   // the device waited when the swap chain changed
        }
        t.views.clear();
        t.viewsGeneration = g_swapGeneration;
    }
    for (const auto & v : t.views)
    {
        if (v.first == target)
        {
            view = v.second;
        }
    }
    if (!view)
    {
        // The swap chain's images change with it; views of images no longer in it are let go.
        for (size_t i = 0; i < t.views.size();)
        {
            if (std::find(g_swapImages.begin(), g_swapImages.end(), t.views[i].first) == g_swapImages.end())
            {
                vkDestroyImageView(g_device, t.views[i].second, nullptr);
                t.views.erase(t.views.begin() + static_cast<long>(i));
            }
            else
            {
                i++;
            }
        }
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = target;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = g_swapFormat;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(g_device, &vi, nullptr, &view) != VK_SUCCESS)
        {
            return;
        }
        t.views.push_back({target, view});
    }
    // This frame's own uniforms: the frames still on the GPU read theirs.
    TouchUniforms u = {};
    float alphaBits = alpha;
    u.head[0] = static_cast<uint32_t>(n);
    memcpy(&u.head[1], &alphaBits, 4);
    u.head[2] = D3_TOUCH_LABELS - 1;
    const float width = static_cast<float>(g_swapExtent.width), height = static_cast<float>(g_swapExtent.height);
    for (int i = 0; i < n; i++)
    {
        u.circle[i][0] = circles[i].x * width;
        u.circle[i][1] = circles[i].y * height;
        u.circle[i][2] = circles[i].r * height;
        u.info[i][0] = static_cast<uint32_t>(circles[i].label);
        u.info[i][1] = static_cast<uint32_t>(circles[i].pressed);
        u.info[i][2] = static_cast<uint32_t>(circles[i].kind);
    }
    memcpy(t.uniforms[g_slot].mapped, &u, sizeof u);

    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo ca = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, g_swapExtent};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cb, &ri);
    VkViewport viewport = {0, 0, width, height, 0, 1};
    VkRect2D scissor = {{0, 0}, g_swapExtent};
    vkCmdSetViewport(cb, 0, 1, &viewport);
    vkCmdSetScissor(cb, 0, 1, &scissor);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, t.pipeline);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, t.layout, 0, 1, &t.set[g_slot], 0, nullptr);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdEndRendering(cb);
    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
}

// ---- the overlay menu (src/host/overlay.cpp) ----

#ifdef D3_OVERLAY
// Dear ImGui's Vulkan backend, drawing into the window's image with dynamic rendering, as
// the on-screen controls do. It is set up the first time the menu opens, and again when a new
// swap chain changes the image format.
struct OverlayRenderer
{
    bool ready, failed;
    VkFormat format;
    std::vector<std::pair<VkImage, VkImageView>> views;
    uint32_t viewsGeneration;
};
OverlayRenderer g_overlay;

PFN_vkVoidFunction OverlayFunction(const char * name, void *)
{
    PFN_vkVoidFunction f = g_device ? vkGetDeviceProcAddr(g_device, name) : nullptr;
    return f ? f : vkGetInstanceProcAddr(g_instance, name);
}

bool OverlayStart()
{
    OverlayRenderer & o = g_overlay;
    if (o.ready && o.format == g_swapFormat)
    {
        return true;
    }
    if (o.failed)
    {
        return false;
    }
    d3_overlay_context();
    static bool s_loaded;
    if (!s_loaded && !(s_loaded = ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_3, OverlayFunction)))
    {
        o.failed = true;
        fprintf(stderr, "vulkan: the overlay menu cannot be drawn (Vulkan functions missing)\n");
        return false;
    }
    if (o.ready)
    {
        vkDeviceWaitIdle(g_device);
        ImGui_ImplVulkan_Shutdown();
        o.ready = false;
    }
    o.format = g_swapFormat;
    ImGui_ImplVulkan_InitInfo info = {};
    info.ApiVersion = VK_API_VERSION_1_3;
    info.Instance = g_instance;
    info.PhysicalDevice = g_gpu;
    info.Device = g_device;
    info.QueueFamily = g_queueFamily;
    info.Queue = g_queue;
    info.DescriptorPoolSize = 32;
    info.MinImageCount = 2;
    // Its vertex buffers go round ImageCount frames: at least one for each frame in flight.
    info.ImageCount = std::max<uint32_t>(kMaxFramesInFlight, static_cast<uint32_t>(g_swapImages.size()));
    info.UseDynamicRendering = true;
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    info.PipelineInfoMain.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    info.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    info.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &o.format;
    if (!ImGui_ImplVulkan_Init(&info))
    {
        o.failed = true;
        fprintf(stderr, "vulkan: the overlay menu cannot be drawn (ImGui's Vulkan backend did not start)\n");
        return false;
    }
    o.ready = true;
    fprintf(stderr, "vulkan: overlay menu ready (Dear ImGui %s)\n", IMGUI_VERSION);
    return true;
}

// Draws the menu over the window's image, which is in TRANSFER_DST_OPTIMAL and stays so.
void OverlayDraw(VkCommandBuffer cb, VkImage target)
{
    if (d3_overlay_is_open() && !OverlayStart())
    {
        d3_overlay_toggle();  // it cannot be drawn, so it must not hold the input either
    }
    if (!d3_overlay_is_open())
    {
        d3_overlay_frame(0, 0);  // lets go of held keys while closed
        return;
    }
    ImGui_ImplVulkan_NewFrame();
    if (!d3_overlay_frame(static_cast<int>(g_swapExtent.width), static_cast<int>(g_swapExtent.height)))
    {
        return;
    }
    OverlayRenderer & o = g_overlay;
    VkImageView view = VK_NULL_HANDLE;
    if (o.viewsGeneration != g_swapGeneration)
    {
        for (const auto & v : o.views)
        {
            vkDestroyImageView(g_device, v.second, nullptr);   // the device waited when the swap chain changed
        }
        o.views.clear();
        o.viewsGeneration = g_swapGeneration;
    }
    for (const auto & v : o.views)
    {
        if (v.first == target)
        {
            view = v.second;
        }
    }
    if (!view)
    {
        for (size_t i = 0; i < o.views.size();)
        {
            if (std::find(g_swapImages.begin(), g_swapImages.end(), o.views[i].first) == g_swapImages.end())
            {
                vkDestroyImageView(g_device, o.views[i].second, nullptr);
                o.views.erase(o.views.begin() + static_cast<long>(i));
            }
            else
            {
                i++;
            }
        }
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = target;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = g_swapFormat;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(g_device, &vi, nullptr, &view) != VK_SUCCESS)
        {
            return;
        }
        o.views.push_back({target, view});
    }
    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo ca = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, g_swapExtent};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cb, &ri);
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cb);
    vkCmdEndRendering(cb);
    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
}
#else
void OverlayDraw(VkCommandBuffer, VkImage) {}
#endif

// ---- the loading screen ----

// Until the game shows its first frame (some seconds; longer on a first start), the window
// shows a dark screen with a bar whose bright part sweeps across it, so that it is plain
// the game is starting. The host calls d3_loading_frame from the main thread while the
// game is busy (host/startup.h). Like the frame-rate counter it is copied into the
// window's image, so it needs no shader. It has its own command buffer and semaphores, and
// is skipped while the render thread holds the driver.
void LoadingFrame(double seconds)
{
    std::unique_lock<std::recursive_mutex> lock(g_lock, std::try_to_lock);
    if (!lock.owns_lock() || !g_device || !g_swapchain || g_framesPresented)
    {
        return;
    }
    static VkCommandBuffer s_cmd;
    static VkSemaphore s_acquired, s_rendered;
    static HostBuffer s_buffer;
    if (!s_cmd)
    {
        s_cmd = NewCommandBuffer();
        VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(g_device, &sci, nullptr, &s_acquired);
        vkCreateSemaphore(g_device, &sci, nullptr, &s_rendered);
    }
    // The bar: a quarter of the window wide, low in the middle; a dim track with a thin
    // edge, and a bright part a quarter of its length that crosses it every two seconds.
    const int width = static_cast<int>(g_swapExtent.width), height = static_cast<int>(g_swapExtent.height);
    const int w = std::max(width / 4, 16), h = std::max(height / 160, 4);
    const int x = (width - w) / 2, y = height * 4 / 5;
    const bool bgra = g_swapFormat == VK_FORMAT_B8G8R8A8_UNORM || g_swapFormat == VK_FORMAT_B8G8R8A8_SRGB;
    const uint8_t edge[4] = {70, 70, 70, 255}, track[4] = {28, 28, 28, 255},
                  bright[4] = {bgra ? uint8_t(60) : uint8_t(214), 150, bgra ? uint8_t(214) : uint8_t(60), 255};
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * h * 4;
    if (y + h > height || (s_buffer.size < bytes && !MakeHostBuffer(s_buffer, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT)))
    {
        return;
    }
    const int part = w / 4;
    const int from = static_cast<int>(fmod(seconds / 2.0, 1.0) * (w + part)) - part;
    for (int py = 0; py < h; py++)
    {
        for (int px = 0; px < w; px++)
        {
            const bool border = px == 0 || py == 0 || px == w - 1 || py == h - 1;
            const uint8_t * c = border ? edge : (px >= from && px < from + part) ? bright : track;
            memcpy(s_buffer.mapped + (static_cast<size_t>(py) * w + px) * 4, c, 4);
        }
    }
    if (WindowOutgrewSwapchain())
    {
        MakeSwapchain();    // the window was resized or went full screen (#256)
        return;
    }
    uint32_t imageIndex = 0;
    VkResult r = vkAcquireNextImageKHR(g_device, g_swapchain, 0, s_acquired, VK_NULL_HANDLE, &imageIndex);
    if (r == VK_ERROR_OUT_OF_DATE_KHR)
    {
        vkDeviceWaitIdle(g_device);
        MakeSwapchain();
        return;
    }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR)
    {
        return;     // no image free yet (VK_NOT_READY): next time
    }
    VkCommandBuffer cb = s_cmd;
    Begin(cb);
    VkImage target = g_swapImages[imageIndex];
    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue black = {};
    VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &all);
    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy c = {};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageOffset = {x, y, 0};
    c.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    vkCmdCopyBufferToImage(cb, s_buffer.buffer, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    SwapBarrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    vkEndCommandBuffer(cb);
    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &s_acquired;
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &s_rendered;
    vkQueueSubmit(g_queue, 1, &si, VK_NULL_HANDLE);
    VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &s_rendered;
    pi.swapchainCount = 1;
    pi.pSwapchains = &g_swapchain;
    pi.pImageIndices = &imageIndex;
    r = vkQueuePresentKHR(g_queue, &pi);
    DeviceLost(vkQueueWaitIdle(g_queue), "the loading bar");       // the command buffer and the bar's buffer are reused
    if (r == VK_ERROR_OUT_OF_DATE_KHR || (r == VK_SUBOPTIMAL_KHR && SwapchainStale()))
    {
        MakeSwapchain();
    }
}

void PresentTexture(void * queue, WindowDesc * window, int index)
{
    static double s_lastPresented = 0;
    const double started = NowSeconds();
    (void)queue;
    d3_nvn_called("nvnQueuePresentTexture");
    {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        FlushClears();
        g_color = g_depth = nullptr;
        g_frame++;
        g_drawIndex = 0;
        if (g_frame % 300 == 0 && getenv("D3_VULKAN_STATS"))
        {
            fprintf(stderr, "vulkan: frame %u, %u shaders without a translation; last 300 frames:", g_frame, g_missingShaders);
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
        Image * source = index >= 0 && index < window->count ? ImageOf(window->textures[index]) : nullptr;
        uint32_t imageIndex = 0;
        bool acquired = false;
        if (source && !g_swapchain)
        {
            MakeSwapchain();        // after a failed one (#15); does nothing until it may try again
        }
        else if (source && WindowOutgrewSwapchain())
        {
            MakeSwapchain();        // the window was resized or went full screen (#256)
        }
        static bool s_lastVsync = d3_vsync();
        if (d3_vsync() != s_lastVsync)
        {
            s_lastVsync = d3_vsync();
            SetPresentMode();
            if (g_swapchain)
            {
                MakeSwapchain();
            }
        }
        MsaaSetting();
        if (source)
        {
            g_sceneWidth = source->width;
            g_sceneHeight = source->height;
        }
        if (source && g_swapchain)
        {
            g_presentWidth = source->width;
            g_presentHeight = source->height;
            VkResult r = vkAcquireNextImageKHR(g_device, g_swapchain, UINT64_MAX, Cur().acquired, VK_NULL_HANDLE, &imageIndex);
            DeviceLost(r, "the window's next image");
            if (r == VK_ERROR_OUT_OF_DATE_KHR)
            {
                vkDeviceWaitIdle(g_device);
                MakeSwapchain();
            }
            else if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)
            {
                acquired = true;
            }
        }
        if (acquired)
        {
            VkCommandBuffer cb = FrameCmd();
            VkImage target = g_swapImages[imageIndex];
            SwapBarrier(cb, target, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            // As large as fits with the picture's shape kept, on black (d3_fit_picture,
            // src/host/window.cpp, which maps the mouse the same way).
            VkClearColorValue black = {};
            VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &all);
            SwapBarrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);  // then the copy
            int fx, fy, fw, fh;
            d3_fit_picture(source->width, source->height, static_cast<int>(g_swapExtent.width), static_cast<int>(g_swapExtent.height),
                           &fx, &fy, &fw, &fh);
            // FSR 1 and RCAS (src/gfx/vulkan/vk_post.cpp) when they are chosen and apply;
            // otherwise a plain stretch.
            const PostSettings & post = CurrentPostSettings();
            const d3post::Source shown = {source->image, source->attachView ? source->attachView : source->view, source->format,
                                          source->width, source->height};
            Checkpoint(cb, "showing the picture (FSR 1, sharpening)");
            const bool passes = g_post && d3post::Present(cb, shown, target, g_swapFormat, fx, fy, fw, fh, post.fsr, post.sharpen);
            // The size the game draws at, and what the window shows it at (#9), whenever
            // either changes.
            static int s_logged[6];
            const bool fsr = passes && post.fsr && (fw > source->width || fh > source->height);
            const int now[6] = {static_cast<int>(source->width), static_cast<int>(source->height), fw, fh, fsr ? 1 : 0,
                                passes && post.sharpen > 0 ? 1 : 0};
            if (memcmp(now, s_logged, sizeof now) != 0)
            {
                memcpy(s_logged, now, sizeof now);
                fprintf(stderr, "render: drawing at %dx%d, shown at %dx%d in a %ux%u swap chain (%s%s)\n", now[0], now[1], fw, fh,
                        g_swapExtent.width, g_swapExtent.height,
                        fsr ? "FSR 1" : fw == now[0] && fh == now[1] ? "not scaled" : "scaled", now[5] ? ", sharpened" : "");
            }
            if (!passes)
            {
                VkImageBlit blit = {};
                blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                blit.srcOffsets[1] = {source->width, source->height, 1};
                blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                blit.dstOffsets[0] = {fx, fy, 0};
                blit.dstOffsets[1] = {fx + fw, fy + fh, 1};
                vkCmdBlitImage(cb, source->image, VK_IMAGE_LAYOUT_GENERAL, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                               VK_FILTER_LINEAR);
            }
            if (FpsShown())
            {
                FpsDraw(cb, target, fx, fy, FpsUpdate(s_lastPresented > 0 ? started - s_lastPresented : 0, g_gpuSeconds));
            }
            TouchDraw(cb, target);   // the on-screen controls, over everything (src/host/touch.cpp)
            OverlayDraw(cb, target);  // the overlay menu, when open (src/host/overlay.cpp)
            SwapBarrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
            if (Cur().timestamps)
            {
                vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, Cur().timestamps, 1);
                Cur().timed = true;
            }
            vkEndCommandBuffer(cb);
            g_frameOpen = false;
            while (g_rendered.size() <= imageIndex)
            {
                VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
                VkSemaphore made = VK_NULL_HANDLE;
                vkCreateSemaphore(g_device, &sci, nullptr, &made);
                g_rendered.push_back(made);
            }
            VkCommandBuffer cbs[2];
            uint32_t n = 0;
            if (g_uploadOpen)
            {
                vkEndCommandBuffer(Cur().uploadCmd);
                g_uploadOpen = false;
                cbs[n++] = Cur().uploadCmd;
            }
            cbs[n++] = cb;
            VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
            VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
            si.waitSemaphoreCount = 1;
            si.pWaitSemaphores = &Cur().acquired;
            si.pWaitDstStageMask = &waitStage;
            si.commandBufferCount = n;
            si.pCommandBuffers = cbs;
            si.signalSemaphoreCount = 1;
            si.pSignalSemaphores = &g_rendered[imageIndex];
            SubmitSlot(si);
            VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            pi.waitSemaphoreCount = 1;
            pi.pWaitSemaphores = &g_rendered[imageIndex];
            pi.swapchainCount = 1;
            pi.pSwapchains = &g_swapchain;
            pi.pImageIndices = &imageIndex;
            VkResult r = vkQueuePresentKHR(g_queue, &pi);
            DeviceLost(r, "showing the frame");
            // No wait for the GPU here: the next frame is recorded into the next slot while
            // this one is drawn (the game's data was copied as each command was recorded).
            if (r == VK_ERROR_OUT_OF_DATE_KHR || (r == VK_SUBOPTIMAL_KHR && SwapchainStale()))
            {
                MakeSwapchain();
            }
            g_framesPresented++;
            d3_startup_frame();
            g_gameSeconds = s_lastPresented > 0 ? started - s_lastPresented : 0;
            NextSlot();
        }
        else
        {
            SubmitAndWait();    // the whole frame, when nothing was shown
        }
    }
    // With vsync and no fps_cap this does nothing (the display paces); a cap is still kept,
    // which a variable-refresh display needs to stay below its top rate.
    d3_present_pace();
    const double presented = NowSeconds();
    // The frame-pacing log, when it is on (src/host/frame_log.cpp).
    d3_frame_log_frame("Vulkan", g_presentWidth, g_presentHeight, s_lastPresented > 0 ? started - s_lastPresented : 0, g_gpuSeconds);
    s_lastPresented = presented;
}

// ---- start-up ----

bool HasExtension(const std::vector<VkExtensionProperties> & list, const char * name)
{
    for (const VkExtensionProperties & e : list)
    {
        if (strcmp(e.extensionName, name) == 0)
        {
            return true;
        }
    }
    return false;
}

bool Start()
{
    SDL_Window * window = static_cast<SDL_Window *>(d3_window_sdl());
    if (!window)
    {
        return false;
    }
    vkGetInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    if (!vkGetInstanceProcAddr)
    {
        fprintf(stderr, "vulkan: no Vulkan loader (%s); nothing will be drawn\n", SDL_GetError());
        return false;
    }
#define D3_VK_LOAD_GLOBAL(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(VK_NULL_HANDLE, #name));
    D3_VK_GLOBAL(D3_VK_LOAD_GLOBAL)
    unsigned n = 0;
    SDL_Vulkan_GetInstanceExtensions(window, &n, nullptr);
    std::vector<const char *> extensions(n);
    SDL_Vulkan_GetInstanceExtensions(window, &n, extensions.data());
#ifdef __APPLE__
    // MoltenVK honours an image view's channel swizzle (which the game's formats need) only
    // when told to.
    setenv("MVK_CONFIG_FULL_IMAGE_VIEW_SWIZZLE", "1", 0);
#endif
    // A driver over another API (MoltenVK on macOS) is listed only when asked for.
    uint32_t available = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &available, nullptr);
    std::vector<VkExtensionProperties> instanceExtensions(available);
    vkEnumerateInstanceExtensionProperties(nullptr, &available, instanceExtensions.data());
    bool portability = HasExtension(instanceExtensions, "VK_KHR_portability_enumeration");
    if (portability)
    {
        extensions.push_back("VK_KHR_portability_enumeration");
    }
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "NSD3Recomp";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    ici.ppEnabledExtensionNames = extensions.data();
    ici.flags = portability ? 0x00000001 : 0;   // VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR
    const char * validation = "VK_LAYER_KHRONOS_validation";
    if (getenv("D3_VULKAN_VALIDATION"))
    {
        ici.enabledLayerCount = 1;
        ici.ppEnabledLayerNames = &validation;
    }
    if (vkCreateInstance(&ici, nullptr, &g_instance) != VK_SUCCESS)
    {
        fprintf(stderr, "vulkan: no Vulkan 1.3 instance; nothing will be drawn\n");
        return false;
    }
#define D3_VK_LOAD_INSTANCE(name) name = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr(g_instance, #name));
    D3_VK_INSTANCE(D3_VK_LOAD_INSTANCE)
    if (!SDL_Vulkan_CreateSurface(window, g_instance, &g_surface))
    {
        fprintf(stderr, "vulkan: no surface for the window: %s\n", SDL_GetError());
        return false;
    }
    // A GPU with Vulkan 1.3 and a queue that draws and presents; discrete ones first.
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(g_instance, &count, nullptr);
    std::vector<VkPhysicalDevice> gpus(count);
    vkEnumeratePhysicalDevices(g_instance, &count, gpus.data());
    int best = -1;
    for (uint32_t i = 0; i < count; i++)
    {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(gpus[i], &props);
        if (props.apiVersion < VK_API_VERSION_1_3)
        {
            continue;
        }
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpus[i], &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qs(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(gpus[i], &qn, qs.data());
        for (uint32_t q = 0; q < qn; q++)
        {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(gpus[i], q, g_surface, &present);
            if ((qs[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present)
            {
                int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1;
                if (best < score)
                {
                    best = score;
                    g_gpu = gpus[i];
                    g_queueFamily = q;
                    g_timestampBits = qs[q].timestampValidBits;
                }
                break;
            }
        }
    }
    if (!g_gpu)
    {
        fprintf(stderr, "vulkan: no GPU with Vulkan 1.3 that can draw to the window; nothing will be drawn\n");
        return false;
    }
    vkGetPhysicalDeviceProperties(g_gpu, &g_gpuProps);
    vkGetPhysicalDeviceMemoryProperties(g_gpu, &g_memory);
    VkPhysicalDeviceFeatures have;
    vkGetPhysicalDeviceFeatures(g_gpu, &have);
    VkPhysicalDeviceFeatures want = {};
    want.samplerAnisotropy = have.samplerAnisotropy;
    want.fillModeNonSolid = have.fillModeNonSolid;
    want.textureCompressionBC = have.textureCompressionBC;
#ifdef D3_BC_DECODE
    g_decodeBC = !have.textureCompressionBC || (getenv("D3_VULKAN_DECODE_BC") && atoi(getenv("D3_VULKAN_DECODE_BC")) != 0);
#endif
    g_halfDecoded = g_decodeBC && getenv("D3_VULKAN_TEXTURE_HALF") && atoi(getenv("D3_VULKAN_TEXTURE_HALF")) != 0;
    fprintf(stderr, "vulkan: BC textures %s%s\n",
            g_decodeBC ? "decoded on the CPU" : have.textureCompressionBC ? "on the GPU" : "not supported; they stay blank",
            g_halfDecoded ? ", those 512 or larger with mipmaps kept from their second level (D3_VULKAN_TEXTURE_HALF)" : "");
    want.occlusionQueryPrecise = have.occlusionQueryPrecise;
    g_queryFlags = have.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0;
    // FSR 3 (vk_fsr3.cpp) writes images from compute shaders in formats beyond the basic ones,
    // and its output without naming a format.
    g_fsr3Possible = d3fsr3::Supported(have);
    want.shaderStorageImageWriteWithoutFormat = have.shaderStorageImageWriteWithoutFormat;
    want.shaderStorageImageExtendedFormats = have.shaderStorageImageExtendedFormats;
    g_fillNonSolid = have.fillModeNonSolid;
    // What the PS4 shaders (tools/ps4shader) use, where the GPU has it: 8-, 16- and 64-bit
    // integers, 8- and 16-bit storage access, draw parameters, gathers with offsets and
    // demote-to-helper. Desktop GPUs have them all.
    VkPhysicalDeviceVulkan11Features has11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceVulkan12Features has12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan13Features has13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceFeatures2 has2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    has2.pNext = &has11;
    has11.pNext = &has12;
    has12.pNext = &has13;
    // Pipeline libraries (g_gpl), where the driver has them.
    uint32_t deviceAvailable = 0;
    vkEnumerateDeviceExtensionProperties(g_gpu, nullptr, &deviceAvailable, nullptr);
    std::vector<VkExtensionProperties> deviceList(deviceAvailable);
    vkEnumerateDeviceExtensionProperties(g_gpu, nullptr, &deviceAvailable, deviceList.data());
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT hasGpl = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
    bool gplListed = HasExtension(deviceList, VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME) &&
                     HasExtension(deviceList, VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME);
    if (gplListed)
    {
        has13.pNext = &hasGpl;
    }
    vkGetPhysicalDeviceFeatures2(g_gpu, &has2);
    // NVIDIA cards older than Turing (GTX 10-series Pascal and before) reset ("device lost")
    // with pipeline libraries on, on ordinary level-geometry draws, and run fine with them off
    // (issue 169). Turing and later list mesh shaders, which those older cards lack. vulkan_gpl 1
    // turns libraries back on there; vulkan_gpl 0 turns them off anywhere.
    const std::string gplSetting = Troubleshooting("D3_VULKAN_GPL", "vulkan_gpl");
    g_gplOldNvidia = g_gpuProps.vendorID == 0x10DE && !HasExtension(deviceList, VK_NV_MESH_SHADER_EXTENSION_NAME) &&
                     !HasExtension(deviceList, VK_EXT_MESH_SHADER_EXTENSION_NAME);
    const bool gplOff = gplSetting == "0" || (g_gplOldNvidia && gplSetting != "1");
    g_gpl = gplListed && hasGpl.graphicsPipelineLibrary && !gplOff;
    want.shaderInt16 = have.shaderInt16;
    want.shaderInt64 = have.shaderInt64;
    want.shaderImageGatherExtended = have.shaderImageGatherExtended;
    VkPhysicalDeviceVulkan11Features v11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    v11.storageBuffer16BitAccess = has11.storageBuffer16BitAccess;
    v11.shaderDrawParameters = has11.shaderDrawParameters;
    VkPhysicalDeviceVulkan12Features v12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    v12.shaderInt8 = has12.shaderInt8;
    v12.storageBuffer8BitAccess = has12.storageBuffer8BitAccess;
    v11.pNext = &v12;
    VkPhysicalDeviceVulkan13Features v13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    v13.dynamicRendering = VK_TRUE;
    v13.shaderDemoteToHelperInvocation = has13.shaderDemoteToHelperInvocation;
    v12.pNext = &v13;
    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = g_queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    // Such a driver's device must have its portability subset enabled.
    std::vector<const char *> deviceExtensions = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    bool portabilitySubset = HasExtension(deviceList, "VK_KHR_portability_subset");
    if (portabilitySubset)
    {
        deviceExtensions.push_back("VK_KHR_portability_subset");
    }
    // GPU checkpoints (issue 169): which draw the GPU was on when it stopped.
    const char * checkpointSetting = getenv("D3_VULKAN_CHECKPOINTS");
    const bool checkpointsAsked = checkpointSetting && *checkpointSetting ? atoi(checkpointSetting) != 0 : d3_mod_on("gpu_checkpoints") != 0;
    const bool checkpoints = checkpointsAsked && HasExtension(deviceList, VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME);
    if (checkpoints)
    {
        deviceExtensions.push_back(VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME);
    }
    else if (checkpointsAsked)
    {
        fprintf(stderr, "vulkan: GPU checkpoints asked for, but this driver doesn't offer them (NVIDIA cards only)\n");
    }
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT gpl = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
    if (g_gpl)
    {
        deviceExtensions.push_back(VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME);
        deviceExtensions.push_back(VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME);
        gpl.graphicsPipelineLibrary = VK_TRUE;
        v13.pNext = &gpl;
    }
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &v11;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
#ifdef __APPLE__
    // MoltenVK: the game's formats need image views' channel swizzles.
    VkPhysicalDevicePortabilitySubsetFeaturesKHR portabilityFeatures = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR};
    if (portabilitySubset)
    {
        portabilityFeatures.imageViewFormatSwizzle = VK_TRUE;
        portabilityFeatures.pNext = v13.pNext;
        v13.pNext = &portabilityFeatures;
    }
#endif
    dci.ppEnabledExtensionNames = deviceExtensions.data();
    dci.pEnabledFeatures = &want;
    if (vkCreateDevice(g_gpu, &dci, nullptr, &g_device) != VK_SUCCESS)
    {
        fprintf(stderr, "vulkan: could not open the GPU; nothing will be drawn\n");
        return false;
    }
#define D3_VK_LOAD_DEVICE(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(g_device, #name));
    D3_VK_DEVICE(D3_VK_LOAD_DEVICE)
    vkGetDeviceQueue(g_device, g_queueFamily, 0, &g_queue);
    if (checkpoints)
    {
        g_setCheckpoint = reinterpret_cast<PFN_vkCmdSetCheckpointNV>(vkGetDeviceProcAddr(g_device, "vkCmdSetCheckpointNV"));
        g_getCheckpoints = reinterpret_cast<PFN_vkGetQueueCheckpointDataNV>(vkGetDeviceProcAddr(g_device, "vkGetQueueCheckpointDataNV"));
        if (!g_setCheckpoint || !g_getCheckpoints)
        {
            g_setCheckpoint = nullptr;
            g_getCheckpoints = nullptr;
        }
        else
        {
            g_checkpointMarks.resize(kCheckpointMarks);
            fprintf(stderr, "vulkan: GPU checkpoints on: if the graphics card stops, d3.log names the last draws\n");
        }
    }

    // 24-bit depth with stencil where the GPU has it (AMD and Apple lack it), 32-bit
    // otherwise; D3_VULKAN_DEPTH=32 asks for 32-bit everywhere.
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(g_gpu, VK_FORMAT_D24_UNORM_S8_UINT, &fp);
    const char * depthBits = getenv("D3_VULKAN_DEPTH");
    g_depthStencilFormat = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) && !(depthBits && atoi(depthBits) == 32)
                               ? VK_FORMAT_D24_UNORM_S8_UINT
                               : VK_FORMAT_D32_SFLOAT_S8_UINT;
    fprintf(stderr, "vulkan: depth %s\n", g_depthStencilFormat == VK_FORMAT_D24_UNORM_S8_UINT ? "24-bit" : "32-bit float");

    VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpi.queueFamilyIndex = g_queueFamily;
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;   // command buffers are begun again without a pool reset
    const std::string inFlight = Troubleshooting("D3_FRAMES_IN_FLIGHT", "frames_in_flight");
    if (!inFlight.empty())
    {
        g_framesInFlight = std::min(std::max(atoi(inFlight.c_str()), 1), kMaxFramesInFlight);
        g_framesInFlightAsked = true;
    }
    VkQueryPoolCreateInfo qpi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qpi.queryType = VK_QUERY_TYPE_OCCLUSION;
    qpi.queryCount = kQueryCount;
    VkQueryPoolCreateInfo tpi = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    tpi.queryType = VK_QUERY_TYPE_TIMESTAMP;
    tpi.queryCount = 2;
    VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 65536}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 65536},
                                    {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4096}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 65536},
                                    {VK_DESCRIPTOR_TYPE_SAMPLER, 65536}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 32768;        // two for each draw (a set for each shader)
    dpi.poolSizeCount = sizeof(sizes) / sizeof(sizes[0]);
    dpi.pPoolSizes = sizes;
    VkSemaphoreCreateInfo sci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fci = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    for (int i = 0; i < g_framesInFlight; i++)
    {
        FrameSlot & f = g_slots[i];
        vkCreateCommandPool(g_device, &cpi, nullptr, &f.pool);
        g_slot = i;     // NewCommandBuffer takes from the slot's pool
        f.frameCmd = NewCommandBuffer();
        f.uploadCmd = NewCommandBuffer();
        if (vkCreateQueryPool(g_device, &qpi, nullptr, &f.queries) != VK_SUCCESS)
        {
            f.queries = VK_NULL_HANDLE;     // every count then reads as no samples, as before
        }
        if (!g_timestampBits || vkCreateQueryPool(g_device, &tpi, nullptr, &f.timestamps) != VK_SUCCESS)
        {
            f.timestamps = VK_NULL_HANDLE;  // the frame counter shows no GPU time
        }
        vkCreateDescriptorPool(g_device, &dpi, nullptr, &f.descriptors);
        vkCreateSemaphore(g_device, &sci, nullptr, &f.acquired);
        vkCreateFence(g_device, &fci, nullptr, &f.fence);
    }
    g_slot = 0;
    fprintf(stderr, "vulkan: %d frame%s in flight\n", g_framesInFlight, g_framesInFlight == 1 ? "" : "s");

    // Presenting waits for the display with vsync (D3_MOD_VSYNC, D3_VSYNC); otherwise the
    // driver's own pacing holds the Switch's 60 frames a second (d3_present_pace).
    SetPresentMode();
    MakeSwapchain();
    MakeBlanks();
    g_post = d3post::Start(vkGetInstanceProcAddr, g_instance, g_gpu, g_device);
    if (!g_post)
    {
        fprintf(stderr, "vulkan: FSR, sharpening and the picture filters are not available\n");
    }
    g_fsr3 = g_fsr3Possible && d3fsr3::Start(vkGetInstanceProcAddr, g_instance, g_gpu, g_device);
    if (!g_fsr3)
    {
        fprintf(stderr, "vulkan: FSR 3 is not available\n");
    }
    fprintf(stderr, "vulkan: %s (Vulkan %u.%u), vsync %s, shader cache %s\n", g_gpuProps.deviceName,
            VK_API_VERSION_MAJOR(g_gpuProps.apiVersion), VK_API_VERSION_MINOR(g_gpuProps.apiVersion), d3_vsync() ? "on" : "off",
            CacheFolder().c_str());
    StartPipelineCache();
    d3_startup_mark("the Vulkan device is ready");
    return true;
}

}  // namespace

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

// Sets Vulkan up on the host window. False when there is no window (headless runs) or no
// usable GPU, in which case the do-nothing driver handles everything.
extern "C" int d3_nvn_metal_start(void)
{
    return Start() ? 1 : 0;
}

// Screenshots and frame counting (src/mods/dev.cpp, mouse.cpp): not done on Vulkan yet, apart
// from the counts.
extern "C" void d3_capture_next(const char *) {}
extern "C" unsigned d3_captures_done(void) { return 0; }
extern "C" unsigned d3_frames_presented(void) { return g_framesPresented; }
extern "C" int d3_image_stitch(const char *, const char * const *, int, int, int, int, float) { return 0; }

// The picture filters (src/mods/filters.cpp, which calls this once the 3D picture is in the
// game's window texture and before the HUD is drawn): drawn by vk_post.cpp over the current
// colour target, with the last depth target the game drew with (the scene's; the HUD pass
// clears it only later).
extern "C" void d3_scene_filters(const void * filters)
{
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Image * color = ImageOf(g_color);
    if (!g_post || !filters || !color || !color->attachView || color->isDepth)
    {
        return;
    }
    FlushClears();
    Image * depth = ImageOf(g_depth) && ImageOf(g_depth)->isDepth ? ImageOf(g_depth) : g_lastDepth;
    static bool s_logged;
    if (!s_logged)
    {
        s_logged = true;
        fprintf(stderr, "filters: picture %dx%d format %d, depth %dx%d format %d\n", color->width, color->height,
                static_cast<int>(color->format), depth ? depth->width : 0, depth ? depth->height : 0,
                depth ? static_cast<int>(depth->format) : 0);
    }
    static const char * debug = getenv("D3_FILTER_DEBUG");
    const int debugMode = debug && strcmp(debug, "ao") == 0 ? 1 : debug && strcmp(debug, "depth") == 0 ? 2 : 0;
    const d3post::Source picture = {color->image, color->attachView, color->format, color->width, color->height};
    const d3post::Source scene = {depth ? depth->image : VK_NULL_HANDLE, depth ? depth->view : VK_NULL_HANDLE,
                                  depth ? depth->format : VK_FORMAT_UNDEFINED, depth ? depth->width : 0, depth ? depth->height : 0};
    Checkpoint(FrameCmd(), "the picture filters (look, grain, outline, AO)");
    if (d3post::SceneFilters(FrameCmd(), picture, color->attachView, depth ? &scene : nullptr,
                             *static_cast<const d3post::Filters *>(filters), static_cast<float>(NowSeconds()), debugMode))
    {
        color->msaaFresh = false;       // the game's picture changed under any multisampled one
    }
}
extern "C" void d3_set_upscale(int) {}      // MetalFX's setting; FSR 1 has its own (fsr)
// What the Options menu offers with this renderer (src/mods/mod_rows.h): the picture filters
// (1) and the Vulkan passes, FSR 1, RCAS and MSAA (4); not MetalFX or the Metal sharpen (2).
// 8: FSR 3 (src/mods/fsr3.cpp draws the 3D picture smaller and calls d3_fsr3_upscale).
extern "C" int d3_renderer_filters(void) { return (g_post ? 1 | 4 : 0) | (g_fsr3 ? 8 : 0) | 16; }  // 16: d3_gpu_frame_us

// The GPU's time for the last finished frame in microseconds (from the frame's timestamp
// queries), or -1 before the first or where the GPU has no timestamps: the game's dynamic
// resolution goes by it (src/mods/dynamic_res.cpp).
extern "C" int d3_gpu_frame_us(void)
{
    const double seconds = g_gpuSeconds;
    return seconds > 0 ? static_cast<int>(seconds * 1e6) : -1;
}

// FSR 3 (src/mods/fsr3.cpp, which calls this once the game has stretched its 3D picture into the
// window texture, the current colour target): builds the full-size picture from the 3D picture
// (`source`, an NVN texture, drawn at 0, 0 at the render size) and its depth, over the stretched
// one. Shared with src/mods/fsr3.cpp (keep the two in step). 0 when it could not.
struct D3Fsr3Frame
{
    const void * color;         // NVN textures
    const void * depth;
    int renderWidth, renderHeight;
    float jitter[2];
    float reproject[16];
    float nearPlane, farPlane, fovY, deltaMs;
    int reset;
    int hero;                   // the hero's part below is set
    float heroLocal[16];        // column-major: this frame's unjittered clip position to the hero's cylinder
                                // (x, y within 1 inside it, z 0 at the feet and 1 at the top)
    float heroFloor;            // the z above which a pixel inside counts as the hero, not the ground
    float heroMotion[2];        // the hero's move on screen since the last frame (last minus now, 0 to 1 units)
    int maxRenderWidth, maxRenderHeight;    // the largest renderWidth/Height can be (dynamic resolution)
};
extern "C" int d3_fsr3_upscale(const D3Fsr3Frame * frame)
{
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Image * target = ImageOf(g_color);
    Image * color = ImageOf(static_cast<const TextureState *>(frame ? frame->color : nullptr));
    Image * depth = ImageOf(static_cast<const TextureState *>(frame ? frame->depth : nullptr));
    if (!g_fsr3 || !frame || !target || !color || !depth || target->isDepth || color->isDepth || !depth->isDepth ||
        color == target)
    {
        static bool s_logged;
        if (!s_logged)
        {
            s_logged = true;
            fprintf(stderr, "fsr3: nothing to upscale (target %p, colour %p, depth %p)\n", static_cast<void *>(target),
                    static_cast<void *>(color), static_cast<void *>(depth));
        }
        return 0;
    }
    FlushClears();
    EndPass();
    d3fsr3::Frame f = {};
    f.color = {color->image, color->view, color->format, color->width, color->height};
    f.depth = {depth->image, depth->view, depth->format, depth->width, depth->height};
    f.target = target->image;
    f.targetFormat = target->format;
    f.targetWidth = target->width;
    f.targetHeight = target->height;
    f.renderWidth = frame->renderWidth;
    f.renderHeight = frame->renderHeight;
    f.maxRenderWidth = frame->maxRenderWidth;
    f.maxRenderHeight = frame->maxRenderHeight;
    memcpy(f.jitter, frame->jitter, sizeof f.jitter);
    memcpy(f.reproject, frame->reproject, sizeof f.reproject);
    f.nearPlane = frame->nearPlane;
    f.farPlane = frame->farPlane;
    f.fovY = frame->fovY;
    f.deltaMs = frame->deltaMs;
    f.reset = frame->reset != 0;
    f.hero = frame->hero != 0;
    memcpy(f.heroLocal, frame->heroLocal, sizeof f.heroLocal);
    f.heroFloor = frame->heroFloor;
    memcpy(f.heroMotion, frame->heroMotion, sizeof f.heroMotion);
    static int s_logged[4];
    const int now[4] = {f.renderWidth, f.renderHeight, f.targetWidth, f.targetHeight};
    if (memcmp(now, s_logged, sizeof now) != 0)
    {
        memcpy(s_logged, now, sizeof now);
        fprintf(stderr, "fsr3: 3D picture %dx%d (of %dx%d, format %d; depth %dx%d format %d) to %dx%d (format %d)\n",
                f.renderWidth, f.renderHeight, color->width, color->height, static_cast<int>(color->format), depth->width,
                depth->height, static_cast<int>(depth->format), f.targetWidth, f.targetHeight, static_cast<int>(target->format));
    }
    Checkpoint(FrameCmd(), "FSR 3");
    if (!d3fsr3::Upscale(FrameCmd(), f))
    {
        return 0;
    }
    target->msaaFresh = false;
    return 1;
}
extern "C" void d3_loading_frame(double seconds) { LoadingFrame(seconds); }
extern "C" void d3_present_size(int * width, int * height)
{
    if (width)
        *width = g_presentWidth;
    if (height)
        *height = g_presentHeight;
}
