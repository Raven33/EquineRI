#pragma once

// Portable GPU and device descriptions (CONTEXT.md P60, P92). The device itself
// is a per-backend struct (P83): RI::Vk::Device, RI::D3D12::Device.

#include <RI/Abi.hpp>
#include <types.hpp>

#include <array>
#include <string>

namespace RI::inline EQUINE_RI_ABI {

enum class GpuVendor : uint8 {
    eOther,
    eNvidia,
    eAMD,
    eIntel,
};

enum class GpuKind : uint8 {
    eOther,
    eDiscrete,
    eIntegrated, // shares system memory (laptops, APUs)
    eSoftware,   // a CPU implementation (llvmpipe, WARP)
};

// One GPU as listed by listGpus(): plain facts, no native object. createDevice
// finds the same GPU again through `id`. Lists follow the native API, so they
// can differ between backends: D3D12 also lists WARP (eSoftware), and DXGI may
// list one physical GPU twice under two LUIDs (seen with an RTX 3080 on Windows).
struct Gpu {
    std::string name;
    GpuVendor vendor = GpuVendor::eOther;
    GpuKind kind = GpuKind::eOther;
    uint32 vendorId = 0; // PCI vendor ID
    uint32 deviceId = 0; // PCI device ID
    // Bytes of GPU memory. Discrete GPUs: the VRAM. Integrated GPUs: the system
    // memory the GPU may use, as each API reports it (Vulkan: the largest
    // device-local heap; D3D12: shared system memory), so the backends differ.
    uint64 memory = 0;
    // Stable within the process: Vulkan deviceUUID, D3D12 adapter LUID (first 8 bytes).
    std::array<uint8, 16> id{};
};

struct DeviceDesc {
    Gpu gpu;
};

// Limits RI reports for the device (P59, P44).
struct DeviceLimits {
    uint32 maxResourceDescriptors = 0; // per descriptor heap
    uint32 maxSamplerDescriptors = 0;  // per descriptor heap
    uint32 maxRootDataSize = 0;        // bytes of root data a pipeline may declare, at most kMaxRootDataSize (P107)
    // Bytes of one buffer view (P106), besides kMaxBufferViewElements. Read and
    // read-write views: Vulkan maxStorageBufferRange; D3D12 has only the element
    // limit. Constant views: at most 64 KiB (D3D12), lower where Vulkan's
    // maxUniformBufferRange is.
    uint64 maxBufferViewSize = 0;
    uint32 maxConstantViewSize = 0;
    bool gpuUploadMemory = false;      // MemoryKind::eGPUUpload is available (P32)
    uint64 timestampFrequency = 0;     // timestamp ticks per second (P71 (3))
    bool meshShaders = false;          // task and mesh shaders, cmdDrawMesh (P39)
    bool geometryShaders = false;      // GraphicsPipelineDesc::geometry (P102)
    bool tessellation = false;         // GraphicsPipelineDesc::hull and domain (P102)
    bool indirectRootData = false;     // indirect Level 2: cmdExecuteIndirectWithRootData (P48)
    bool constantBuffers = false;      // EQ_CONSTANT_BUFFER and cmdSetConstantBuffer (P112)
    bool rayTracing = false;           // acceleration structures and RayQuery (P49)
    bool workGraphs = false;           // work graphs, D3D12 only (P50)
    bool samplerMinMax = false;        // Reduction::eMin and eMax samplers
    bool int64BufferAtomics = false;   // 64-bit integer atomics on buffers reached through the heap (P105)
    bool int64SharedAtomics = false;   // 64-bit integer atomics on groupshared memory (P105)
    bool int64RawBufferAtomics = false;               // the same on RWByteAddressBuffer, Interlocked*64 (P121)
    bool barycentrics = false;                        // SV_Barycentrics in pixel shaders (P122)
    bool computeDerivatives = false;                  // ddx, ddy and implicit-LOD sampling in compute shaders (P123)
    bool signedRemainder = false;                     // % on int is C's remainder for negative operands too (P124)
    bool maximalReconvergence = false;                // lanes rejoin after a branch as the source shows (P127)
    uint32 accelerationStructureScratchAlignment = 0; // scratch buffer offsets (P49)
    // Depth and stencil resolve modes (P76): resolveModeBit(mode) per mode.
    uint32 depthResolveModes = 0;
    uint32 stencilResolveModes = 0;
};

} // namespace RI
