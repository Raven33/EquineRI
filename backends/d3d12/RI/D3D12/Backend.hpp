#pragma once

// The D3D12 backend's structs and functions, namespace RI::D3D12 (P83), found
// as RI:: through RI.hpp (P90). No native types here (P84): native objects are
// kept as pointers in `internal`, and native access goes through
// <RI/D3D12/Native.hpp>. Every declaration matches
// backends/vulkan/RI/Vk/Backend.hpp (checked by tests/conformance).

#include <RI/Abi.hpp>
#include <RI/Commands.hpp>
#include <RI/Device.hpp>
#include <RI/Resources.hpp>
#include <RI/RayTracing.hpp>
#include <RI/Textures.hpp>
#include <RI/Window.hpp>

#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

namespace RI::inline EQUINE_RI_ABI::D3D12 {

struct DeviceState; // backend-private: native objects, tracking

// ── Device and queue (P60, P92, P37, P20) ────────────────────────────────────

// The graphics (DIRECT) queue (P37). Submissions return timeline points (P20).
struct Queue {
    struct {
        DeviceState *device = nullptr;
    } internal;
};

// A thin value (P81): copies refer to the same device. The device owns its
// DXGI factory (P92).
struct Device {
    Gpu gpu;
    DeviceLimits limits;
    Queue graphicsQueue;
    struct {
        DeviceState *state = nullptr;
    } internal;
};

// The GPUs that can run RI (feature level 12_0, shader model 6.6, resource
// binding tier 3, resource heap tier 2, enhanced barriers), in DXGI's order.
// Checking them creates a short-lived device per adapter. Picking one
// automatically is a helper (P60).
std::vector<Gpu> listGpus();

Device createDevice(const DeviceDesc &desc);
// Every destroy and free function below destroys at once: the GPU must no
// longer use the object (wait for the timeline point of the last submission
// that used it, P20).
void destroyDevice(Device &device);

// ── Memory and buffers (P31, P32, P33, P58, P61) ─────────────────────────────

struct Memory {
    MemoryKind kind = MemoryKind::eGPU;
    uint64 size = 0;
    void *mapped = nullptr; // CPU address for every kind except eGPU (P33)
    struct {
        void *heap = nullptr;      // ID3D12Heap
        void *mapBuffer = nullptr; // ID3D12Resource over the whole heap, for mapping (CPU kinds)
        bool imported = false;     // P77: RI holds no reference
        uint64 id = 0;             // validation builds: use-after-free tracking (P91)
    } internal;
};

// With `forResource`, the memory suits that resource: Vulkan picks a native
// type of `kind` the resource allows (some drivers allow only some types, e.g.
// RADV for indirect scratch). Without it, the kind's default type.
Memory allocateMemory(Device &device, MemoryKind kind, uint64 size, const MemoryRequirements *forResource = nullptr,
                      std::string_view name = {});
void freeMemory(Device &device, Memory &memory);

MemoryRequirements bufferRequirements(Device &device, const BufferDesc &desc);

// A buffer placed in user memory at `offset` (P31). It owns no memory.
struct Buffer {
    uint64 size = 0;
    BufferUsage usage = BufferUsage::eNone;
    uint64 gpuAddress = 0;  // always available (P61)
    void *mapped = nullptr; // memory.mapped + offset, or nullptr for eGPU memory
    struct {
        void *resource = nullptr; // ID3D12Resource
        bool imported = false;    // P77: RI holds no reference
        uint64 id = 0;
    } internal;
};

Buffer createBuffer(Device &device, const Memory &memory, uint64 offset, const BufferDesc &desc);
void destroyBuffer(Device &device, Buffer &buffer);

// ── Textures and views (P58, P69, P73, P74, P95) ────────────────────────────

// Part of a texture (P73), created explicitly with createView; every texture
// also has a ready-made whole-texture view.
struct TextureView {
    Format format = Format::eUndefined;
    uint32 width = 0;  // of the view's first mip
    uint32 height = 0;
    uint32 samples = 1;
    struct {
        void *resource = nullptr;  // ID3D12Resource of the texture
        uint64 rtv = 0;            // D3D12_CPU_DESCRIPTOR_HANDLE in RI's RTV heap, 0 if none
        uint64 dsv = 0;            // ... in RI's DSV heap (writable), 0 if none
        uint64 dsvReadOnly = 0;    // read-only depth (and stencil) DSV (P75)
        uint32 rtvSlot = ~0u, dsvSlot = ~0u, dsvReadOnlySlot = ~0u;
        uint32 dxgiFormat = 0;     // DXGI_FORMAT of the view
        uint32 baseMip = 0, mipCount = 1, baseLayer = 0, layerCount = 1; // 3D: slices
        TextureShape shape = TextureShape::e2D; // of the texture (P102)
        bool cube = false;         // reads as TextureCube(Array): whole cubes
        uint32 planes = 1;         // bitmask of planes: 1 color/depth, 2 stencil
        uint32 restingLayout = 0;  // D3D12_BARRIER_LAYOUT the texture rests in (L1)
        uint32 textureMips = 1, textureLayers = 1;
        TextureUsage textureUsage = TextureUsage::eNone; // checked by copies (P47)
        uint64 textureId = 0;      // validation builds (P91)
    } internal;
};

// A texture placed in user memory at `offset` (P31). It owns no memory. Its
// image layouts are RI's business (P16, L1).
struct Texture {
    TextureShape shape = TextureShape::e2D;
    uint32 width = 0;
    uint32 height = 0;
    uint32 depth = 1; // 3D textures
    uint32 layers = 1;
    uint32 mips = 1;
    uint32 samples = 1;
    Format format = Format::eUndefined;
    TextureUsage usage = TextureUsage::eNone;
    TextureView view; // the whole texture, in its own format
    struct {
        void *resource = nullptr; // ID3D12Resource
        bool imported = false;    // P77: RI holds no reference
        uint32 restingLayout = 0;
        uint64 viewFormats = 0;   // bit per RI::Format a view may use (P74)
        uint64 id = 0;
    } internal;
};

// Whether the GPU supports `format` for every usage in `usage` at this sample
// count (P58 (2)); e.g. AMD Vulkan has no eD24UnormS8Uint.
bool formatSupported(Device &device, Format format, TextureUsage usage, uint32 samples = 1);

MemoryRequirements textureRequirements(Device &device, const TextureDesc &desc);

// Creates the texture and resets it (contents undefined, ready for use), as a
// discard would (P69, R16). The reset is submitted on the graphics queue at once.
Texture createTexture(Device &device, const Memory &memory, uint64 offset, const TextureDesc &desc);
void destroyTexture(Device &device, Texture &texture);

// The view's format is the texture's or one of its desc.viewFormats; any
// other is an error in every build (P74).
TextureView createView(Device &device, const Texture &texture, const TextureViewDesc &desc);
void destroyView(Device &device, TextureView &view);

// ── Acceleration structures (P49) ─────────────────────────────────────────────

// A bottom- or top-level acceleration structure placed in user memory (P31).
struct AccelerationStructure {
    uint64 size = 0;
    uint64 gpuAddress = 0; // the address TLAS instances name (AccelerationStructureInstance::blasAddress)
    bool topLevel = false;
    struct {
        void *resource = nullptr; // ID3D12Resource: the buffer holding it, placed in the memory
        uint64 id = 0;
    } internal;
};

// Sizes for building `desc` (P49): the structure, and scratch for builds and updates.
AccelerationStructureSizes blasSizes(Device &device, const BlasDesc &desc);
AccelerationStructureSizes tlasSizes(Device &device, const TlasDesc &desc);
// Placement of a structure of `size` bytes: alignment and memory kinds.
MemoryRequirements accelerationStructureRequirements(Device &device, uint64 size);
AccelerationStructure createAccelerationStructure(Device &device, const Memory &memory, uint64 offset, uint64 size,
                                                  bool topLevel, std::string_view name = {});
void destroyAccelerationStructure(Device &device, AccelerationStructure &structure);

// ── Descriptors (P42, P59, P87, P94) ─────────────────────────────────────────

// A resource heap and a sampler heap, written by slot (P42). Writes take effect
// at once; never overwrite a slot that in-flight GPU work may read (P59).
struct DescriptorHeap {
    uint32 resourceCount = 0;
    uint32 samplerCount = 0;
    struct {
        void *resourceHeap = nullptr; // ID3D12DescriptorHeap, CBV_SRV_UAV, shader-visible
        void *samplerHeap = nullptr;  // ID3D12DescriptorHeap, SAMPLER, shader-visible
        uint64 id = 0;
    } internal;
};

DescriptorHeap createDescriptorHeap(Device &device, const DescriptorHeapDesc &desc);
void destroyDescriptorHeap(Device &device, DescriptorHeap &heap);

// Views (P87). A read or read-write view names either a texture view or a
// buffer range. Buffer ranges: `stride` 0 is a raw view (ByteAddressBuffer);
// otherwise the element size of a StructuredBuffer. `size` kWholeSize: to the end.
struct ReadView {
    TextureView texture; // a texture view (Texture2D), or
    Buffer buffer;
    uint64 offset = 0;
    uint64 size = kWholeSize;
    uint32 stride = 0;
};
struct ReadWriteView {
    TextureView texture; // a texture view (RWTexture2D), or
    Buffer buffer;
    uint64 offset = 0;
    uint64 size = kWholeSize;
    uint32 stride = 0;
};
struct ConstantBufferView {
    Buffer buffer;
    uint64 offset = 0;
    uint64 size = kWholeSize;
};
// A top-level acceleration structure for RayQuery (RaytracingAccelerationStructure, P49).
struct AccelerationStructureView {
    AccelerationStructure tlas;
};

using Descriptor = std::variant<ReadView, ReadWriteView, ConstantBufferView, AccelerationStructureView>;

struct DescriptorWrite {
    uint32 slot = 0;
    Descriptor descriptor;
};

// Writes descriptors into heap slots (D1, P94): one native call per write on D3D12.
void writeDescriptors(Device &device, DescriptorHeap &heap, std::span<const DescriptorWrite> writes);
void writeDescriptors(Device &device, DescriptorHeap &heap, std::initializer_list<DescriptorWrite> writes);
// Writes sampler descriptions into sampler-heap slots (P87). Vulkan keeps one
// sampler per distinct description, until the device is destroyed.
void writeSamplers(Device &device, DescriptorHeap &heap, std::span<const SamplerWrite> writes);
void writeSamplers(Device &device, DescriptorHeap &heap, std::initializer_list<SamplerWrite> writes);

// ── Queries (P51, P71) ───────────────────────────────────────────────────────

struct QueryPool {
    QueryType type = QueryType::eTimestamp;
    uint32 count = 0;
    struct {
        DeviceState *device = nullptr;
        void *heap = nullptr; // ID3D12QueryHeap
        uint64 id = 0;
    } internal;
};

// Created reset (P71 (1)).
QueryPool createQueryPool(Device &device, const QueryPoolDesc &desc);
void destroyQueryPool(Device &device, QueryPool &pool);
// Resets queries on the CPU, after their results were read (P71 (1)). No GPU cost.
void resetQueries(Device &device, QueryPool &pool, uint32 first, uint32 count);
// Where each counter is in a result of the counter query `type` (P71 (2),
// P105); every counter is kNoCounter for timestamp and occlusion queries.
PipelineStatisticsLayout pipelineStatisticsLayout(Device &device, QueryType type = QueryType::ePipelineStatistics);

// ── Rendering (P40, P52, P75) ────────────────────────────────────────────────

struct ColorAttachment {
    TextureView view;
    LoadOp load = LoadOp::eLoad;
    StoreOp store = StoreOp::eStore;
    ClearValue clear;
    // Resolve into this single-sampled view at cmdEndRendering (P52); a view
    // with format eUndefined (the default): no resolve.
    TextureView resolveTo;
    ResolveMode resolveMode = ResolveMode::eAverage;
};

struct DepthAttachment {
    TextureView view;
    LoadOp load = LoadOp::eLoad;
    StoreOp store = StoreOp::eStore;
    LoadOp stencilLoad = LoadOp::eLoad;
    StoreOp stencilStore = StoreOp::eStore;
    ClearValue clear; // depth and stencil
    bool depthReadOnly = false;   // shaders may sample it during the section if it has eReadOnlyDepthSampling (P75, P97)
    bool stencilReadOnly = false;
    // Resolve into this single-sampled view at cmdEndRendering (P52, P76),
    // depth and stencil with the same mode; format eUndefined: no resolve.
    TextureView resolveTo;
    ResolveMode resolveMode = ResolveMode::eMin;
};

// A rendering section. The viewport and scissor cover the attachments until
// cmdSetViewport or cmdSetScissor changes them (P103).
struct RenderingDesc {
    std::vector<ColorAttachment> colors;
    std::optional<DepthAttachment> depth;
};

// ── Pipelines (P38, P45, P67) ────────────────────────────────────────────────

struct Pipeline {
    uint32 rootDataSize = 0;    // bytes, from the shader (P44, P45)
    uint32 constantBuffers = 0; // EQ_CONSTANT_BUFFER slots the shaders declare, as a bitmask (P112)
    struct {
        uint32 constantBufferSizes[kMaxConstantBuffers] = {}; // each slot's block, rounded to 16 bytes
        void *pipelineState = nullptr; // ID3D12PipelineState
        void *rootSignature = nullptr; // ID3D12RootSignature, built by RI (P67)
        bool graphics = false;
        bool depthWrite = false; // checked against read-only depth sections (P75)
        uint32 topology = 0;     // D3D_PRIMITIVE_TOPOLOGY
        bool imported = false;   // P77: RI holds no reference
        uint8 stencilReference = 0; // set by cmdSetPipeline (P104)
        uint64 id = 0;
    } internal;
};

Pipeline createComputePipeline(Device &device, const ComputePipelineDesc &desc);
Pipeline createGraphicsPipeline(Device &device, const GraphicsPipelineDesc &desc);
void destroyPipeline(Device &device, Pipeline &pipeline);

// ── Command lists and submission (P34, P56, P20, P36, P47) ───────────────────

// One command list with its own allocator (P56). Record, submit once, wait for
// its timeline point, then reset and reuse.
struct CommandList {
    struct {
        DeviceState *device = nullptr;
        void *list = nullptr;      // ID3D12GraphicsCommandList7
        void *allocator = nullptr; // ID3D12CommandAllocator
        void *rootSignature[2] = {nullptr, nullptr}; // bound per bind point (compute, graphics)
        bool graphics = false;                       // bind point of the current pipeline
        bool heapSet = false;
        void *heaps[2] = {nullptr, nullptr}; // the user's heaps, set again after RI's UAV clears (P65)
        uint32 rootDataSize = 0;
        uint32 graphMaxInputRecords = 0; // the bound work graph's promise (P111), 0: none
        uint32 graphMaxNodeInputs = 0;
        // EQ_CONSTANT_BUFFER slots (P112) of the pipeline or work graph set
        // last: declared, set since, their sizes, and the addresses endNative
        // sets again (P70).
        uint32 constantBuffersDeclared = 0;
        uint32 constantBuffersSet = 0;
        uint32 constantBufferSizes[kMaxConstantBuffers] = {};
        uint64 constantBufferAddresses[kMaxConstantBuffers] = {};
        uint64 lastSubmitted = 0;
        // The open rendering section: its attachments go back to rest at cmdEndRendering.
        bool rendering = false;
        bool depthReadOnly = false;
        uint32 colorCount = 0;
        TextureView colors[8];
        TextureView depth;
        TextureView resolves[8]; // resolve targets of the open section (P52)
        ResolveMode resolveModes[8] = {};
        TextureView depthResolve;
        ResolveMode depthResolveMode = ResolveMode::eMin;
        uint32 depthLayout = 0; // D3D12_BARRIER_LAYOUT used during the section
        uint32 markerDepth = 0; // open cmdBeginMarker regions
        uint32 openStatistics = 0; // open ePipelineStatistics/eMeshPipelineStatistics queries (P105)
        // Restored by endNative (P70): the last pipeline per bind point, the
        // last root data, the topology and the open section's viewport and
        // scissor (P103).
        void *pipelineState[2] = {nullptr, nullptr};
        uint32 topology = 0;
        uint8 rootData[kMaxRootDataSize] = {};
        uint32 rootDataBytes = 0;
        bool rootDataGraphics = false;
        uint32 renderWidth = 0, renderHeight = 0;
        Viewport viewport;
        Rect scissor;
        uint8 stencilReference = 0; // the current one (P104)
        bool stencilOverride = false; // set by cmdSetStencilReference in the open section
        bool native = false;
        uint64 id = 0;
    } internal;
};

CommandList createCommandList(Device &device, std::string_view name = {});
void destroyCommandList(Device &device, CommandList &cmd);
// Only once the list's last submission is reached (P56).
void resetCommandList(CommandList &cmd);

void cmdBegin(CommandList &cmd);
// After cmdEnd's submission is reached, CPU reads see the GPU's writes (P94 (6)).
void cmdEnd(CommandList &cmd);
// Before the first cmdSetPipeline of the list (P94 (10)).
void cmdSetHeap(CommandList &cmd, const DescriptorHeap &heap);
void cmdSetPipeline(CommandList &cmd, const Pipeline &pipeline);
// `data` is the pipeline's rootDataSize bytes (checked in validation builds,
// P24). Kept across draws and dispatches until set again. Typed values:
// RI::Helpers::cmdSetRootData (P107).
void cmdSetRootData(CommandList &cmd, std::span<const std::byte> data);
// Binds `buffer` at `offset` (a multiple of kConstantBufferAlignment) to
// EQ_CONSTANT_BUFFER slot `slot` of the pipeline or work graph set last. A
// pipeline change forgets every slot (P112).
void cmdSetConstantBuffer(CommandList &cmd, uint32 slot, const Buffer &buffer, uint64 offset);
// Outside rendering sections.
void cmdDispatch(CommandList &cmd, uint32 x, uint32 y, uint32 z);
// Every write made by `before` stages becomes visible to every access of
// `after` stages; names no resource (P36).
void cmdBarrier(CommandList &cmd, Stage before, Stage after);
// Counts as Stage::eCopy.
void cmdCopyBuffer(CommandList &cmd, const Buffer &src, uint64 srcOffset, const Buffer &dst, uint64 dstOffset,
                   uint64 size);

// Rendering sections (P40). RI switches attachment layouts around the section
// when its backend needs to (A', P68); user code is the same everywhere (P16).
void cmdBeginRendering(CommandList &cmd, const RenderingDesc &desc);
// A section without attachments (P105): rasterization covers `size`, pixel
// shaders write only storage, and pipelines have no color or depth format and
// one sample.
void cmdBeginRendering(CommandList &cmd, RenderingSize size);
void cmdEndRendering(CommandList &cmd);
// Inside a rendering section, until it ends or the next call (P103).
void cmdSetViewport(CommandList &cmd, const Viewport &viewport);
void cmdSetScissor(CommandList &cmd, const Rect &scissor);
// The stencil reference for the rest of the rendering section, over the one
// each pipeline brings (P104).
void cmdSetStencilReference(CommandList &cmd, uint8 reference);
void cmdDraw(CommandList &cmd, uint32 vertexCount, uint32 instanceCount = 1, uint32 firstVertex = 0,
             uint32 firstInstance = 0);
// Indexed draws (P39): indices come from an index buffer; vertices are still
// pulled by the shader. SV_VertexID is the index value alone, and counts from
// 0 in cmdDraw: firstVertex and vertexOffset are left out on every backend
// (P117); shader model 6.8 reads them as SV_StartVertexLocation.
void cmdSetIndexBuffer(CommandList &cmd, const Buffer &buffer, uint64 offset, IndexFormat format);
void cmdDrawIndexed(CommandList &cmd, uint32 indexCount, uint32 instanceCount = 1, uint32 firstIndex = 0,
                    int32 vertexOffset = 0, uint32 firstInstance = 0);
// Mesh pipelines (P39): launches x * y * z task shader groups, or mesh shader
// groups when the pipeline has no task shader.
void cmdDrawMesh(CommandList &cmd, uint32 x, uint32 y, uint32 z);
// Indirect execution (P48). Level 1: `maxCount` records of indirectStride(kind)
// bytes at `offset` in `args`, with the count read from `count` at `countOffset`
// when given (at most maxCount). Dispatches take one record and no count.
// Buffers need BufferUsage::eIndirect; the GPU reads them at Stage::eIndirect.
void cmdExecuteIndirect(CommandList &cmd, IndirectKind kind, const Buffer &args, uint64 offset, uint32 maxCount,
                        const Buffer *count = nullptr, uint64 countOffset = 0);
// Level 2 (DeviceLimits::indirectRootData): each record starts with the root
// data of the pipeline set (its rootDataSize, rounded up to 4), followed by the
// arguments; stride indirectStride(kind, rootDataSize). Set root data again
// before later direct draws. `scratch` (BufferUsage::eIndirectScratch) holds
// indirectScratchRequirements(...).size bytes at `scratchOffset`; it may be
// null when that size is 0 (always, on D3D12). Calls not separated by a
// barrier on Stage::eIndirect must use separate scratch ranges.
MemoryRequirements indirectScratchRequirements(Device &device, const Pipeline &pipeline, IndirectKind kind,
                                               uint32 maxCount);
void cmdExecuteIndirectWithRootData(CommandList &cmd, IndirectKind kind, const Buffer &records, uint64 offset,
                                    uint32 maxCount, const Buffer *scratch, uint64 scratchOffset,
                                    const Buffer *count = nullptr, uint64 countOffset = 0);


// Copies (P47). A texture view covers one mip (and one aspect of a depth
// format); the buffer side follows copyLayout(). Copies count as Stage::eCopy.
// `region` selects texels in each layer of the view (P108); the default, width
// and height 0, is the whole mip. Depth, stencil and multisampled views copy
// whole (D3D12 copies their subresources only whole).
CopyLayout copyLayout(Device &device, const TextureView &view, Rect region = {});
void cmdCopyBufferToTexture(CommandList &cmd, const Buffer &src, uint64 srcOffset, const TextureView &dst,
                            Rect region = {});
void cmdCopyTextureToBuffer(CommandList &cmd, const TextureView &src, const Buffer &dst, uint64 dstOffset,
                            Rect region = {});
// `region` of `src` lands at `dstOffset` in `dst`, in every layer. Same layer
// count, sample count and texel size.
void cmdCopyTexture(CommandList &cmd, const TextureView &src, const TextureView &dst, Rect region = {},
                    Offset dstOffset = {});

// Resolves a multisampled view into a single-sampled one (P52, P76), outside
// rendering sections. Counts as Stage::eRenderTarget (color) or
// Stage::eDepthStencil (depth) for barriers.
void cmdResolve(CommandList &cmd, const TextureView &src, const TextureView &dst, ResolveMode mode);

// Acceleration structure builds (P49): `update` refits a structure built with
// eAllowUpdate from the same geometry. Scratch at `scratchOffset` (a multiple of
// DeviceLimits::accelerationStructureScratchAlignment) of a buffer with
// eReadWrite. Builds count as Stage::eAccelerationStructure.
void cmdBuildBlas(CommandList &cmd, const AccelerationStructure &dst, const BlasDesc &desc, const Buffer &scratch,
                  uint64 scratchOffset, bool update = false);
void cmdBuildTlas(CommandList &cmd, const AccelerationStructure &dst, const TlasDesc &desc, const Buffer &scratch,
                  uint64 scratchOffset, bool update = false);

// Required before first use of a texture whose memory held another resource
// (P69). A full-scope barrier.
void cmdDiscard(CommandList &cmd, const TextureView &view);

// Clears outside rendering sections (P65); they count as Stage::eCopy. Buffers
// need eCopyDst.
void cmdClearTexture(CommandList &cmd, const TextureView &view, const ClearValue &value);
// `offset` and `size` are multiples of 4 (P107); kWholeSize clears to the end.
void cmdClearBuffer(CommandList &cmd, const Buffer &buffer, uint32 value, uint64 offset = 0, uint64 size = kWholeSize);
// A few values only (counters, flags, indices), recorded into the command list
// itself; larger data goes through an upload buffer and cmdCopyBuffer (P107).
// `offset` and data.size() are multiples of 4, data.size() at most
// kMaxSmallWriteSize. Outside rendering sections; counts as Stage::eCopy; the
// buffer needs eCopyDst. Typed values: RI::Helpers::cmdWriteSmallData.
void cmdWriteSmallData(CommandList &cmd, const Buffer &buffer, uint64 offset, std::span<const std::byte> data);

// Timestamps (P51, P71): written once all earlier work has finished.
void cmdWriteTimestamp(CommandList &cmd, const QueryPool &pool, uint32 index);
void cmdResetQueries(CommandList &cmd, const QueryPool &pool, uint32 first, uint32 count);
// Occlusion and pipeline-statistics queries (P71): begin and end around the
// commands to measure, in the same command list.
void cmdBeginQuery(CommandList &cmd, const QueryPool &pool, uint32 index);
void cmdEndQuery(CommandList &cmd, const QueryPool &pool, uint32 index);
// Copies `count` results to `buffer` at `offset` (a multiple of 8): one
// 64-bit value per timestamp or occlusion query, pipelineStatisticsLayout(device,
// type).size bytes per query of a counter type (P105).
void cmdResolveQueries(CommandList &cmd, const QueryPool &pool, uint32 first, uint32 count, const Buffer &buffer,
                       uint64 offset);

// ── Debugging (P53) ──────────────────────────────────────────────────────────

// Names shown by debuggers, captures (RenderDoc, PIX, Nsight) and validation
// messages. Always on, in every build.
void setName(Device &device, const Memory &memory, std::string_view name);
void setName(Device &device, const Buffer &buffer, std::string_view name);
void setName(Device &device, const Texture &texture, std::string_view name);
void setName(Device &device, const TextureView &view, std::string_view name);
void setName(Device &device, const DescriptorHeap &heap, std::string_view name);
void setName(Device &device, const QueryPool &pool, std::string_view name);
void setName(Device &device, const Pipeline &pipeline, std::string_view name);
void setName(Device &device, const CommandList &cmd, std::string_view name);

// A named region of commands in captures; regions nest and close in the same
// command list.
void cmdBeginMarker(CommandList &cmd, std::string_view name);
void cmdEndMarker(CommandList &cmd);

// The list must be ended. Returns the point reached when its work is done (P20).
TimelinePoint submit(Queue &queue, CommandList &cmd);
// Blocks the CPU until `point` is reached; isReached only asks.
void wait(Queue &queue, TimelinePoint point);
bool isReached(Queue &queue, TimelinePoint point);

// ── Swapchains (P43, P63, P64) ───────────────────────────────────────────────

struct SwapchainState; // backend-private: surface, images, semaphores

// A window's swapchain. The screen texture of each frame comes from acquire();
// swapchain image cycling is not frames in flight (P43).
struct Swapchain {
    uint32 width = 0;
    uint32 height = 0;
    SurfaceFormat format;
    PresentMode presentMode = PresentMode::eFifo;
    uint32 imageCount = 0;
    struct {
        SwapchainState *state = nullptr;
        uint64 id = 0;
    } internal;
};

// The (format, color space) pairs the window can show (P64 (1)).
std::vector<SurfaceFormat> surfaceFormats(Device &device, const Window &window);
bool presentModeSupported(Device &device, const Window &window, PresentMode mode);
// Whether compute may write the screen texture in this format (P64 (5)).
bool screenStorageSupported(Device &device, const Window &window, Format format);

Swapchain createSwapchain(Device &device, const SwapchainDesc &desc);
// Waits for the GPU, then recreates the images at the new size (P43: the user
// decides when, e.g. after a window resize or an out-of-date report).
void resizeSwapchain(Device &device, Swapchain &swapchain, uint32 width, uint32 height);
void destroySwapchain(Device &device, Swapchain &swapchain);

// The screen texture to draw into this frame (P63 (2)): usage eRenderTarget |
// eCopyDst (and eStorage if asked). Blocks while no image is free. Its
// contents are undefined after acquire.
Texture acquire(Device &device, Swapchain &swapchain);
// Shows the acquired texture once the work submitted before it has finished.
void present(Queue &queue, Swapchain &swapchain);

// ── Work graphs (P50, P62) ────────────────────────────────────────────────────
// D3D12 only (DeviceLimits::workGraphs); on Vulkan every call is unsupported.

struct WorkGraph {
    uint32 rootDataSize = 0;
    uint32 constantBuffers = 0; // from WorkGraphDesc (P112)
    WorkGraphMemory backing; // what the graph needs
    struct {
        void *stateObject = nullptr;   // ID3D12StateObject
        void *rootSignature = nullptr; // ID3D12RootSignature (global), built by RI
        uint64 programId[4] = {};      // D3D12_PROGRAM_IDENTIFIER
        uint32 graphIndex = 0;
        uint64 backingAddress = 0; // bound by bindWorkGraphMemory
        uint64 backingSize = 0;
        uint32 maxInputRecords = 0; // the creation promise (P111), 0: none
        uint32 maxNodeInputs = 0;
        uint64 id = 0;
    } internal;
};

WorkGraph createWorkGraph(Device &device, const WorkGraphDesc &desc);
void destroyWorkGraph(Device &device, WorkGraph &graph);
// The index of an entry node, for GraphInput::entry.
uint32 workGraphEntry(const WorkGraph &graph, std::string_view node, uint32 arrayIndex = 0);

// Gives the graph its backing memory (a range of an eReadWrite buffer, at
// least backing.minSize bytes). The range belongs to the graph until it is
// bound again or the graph is destroyed: place nothing else over it. RI
// initializes it at once, with an internal submission that waits (P62).
void bindWorkGraphMemory(Device &device, WorkGraph &graph, const Buffer &backing, uint64 offset, uint64 size);
// Sets the graph (with its bound memory): later cmdSetRootData calls feed
// its nodes.
void cmdSetWorkGraph(CommandList &cmd, const WorkGraph &graph);
// Launches the graph with CPU records: one entry node, or several (P62).
void cmdDispatchGraph(CommandList &cmd, std::span<const GraphInput> inputs);
// Launches the graph with GPU-written input at `inputAddress`: D3D12's
// D3D12_NODE_GPU_INPUT layout, or D3D12_MULTI_NODE_GPU_INPUT when `multiNode`.
void cmdDispatchGraphIndirect(CommandList &cmd, uint64 inputAddress, bool multiNode);

} // namespace RI::D3D12
