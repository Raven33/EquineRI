// Pipelines on Vulkan (P38, P39, P44, P45, P67, P94, P112).
//
// Owns: compute, graphics and mesh pipelines. The pipeline layout comes from
// the shaders (SPIRV-Reflect): the device's two heap set layouts, a cached
// push-descriptor set layout at set 2 for the EQ_CONSTANT_BUFFER slots, and
// one push-constant range of exactly the root data size. Rendering formats come
// from the description (dynamic rendering).
//
// Watch out: the stencil reference is dynamic state that cmdSetPipeline sets
// from the description (P104); root data must agree between stages. In validation builds the
// pixel shader's inputs are matched to the outputs of the stage before it
// (geometry, domain, vertex or mesh) by DXC's interface names and locations
// (P101). Mesh pipelines: pixel inputs read from per-primitive outputs are
// decorated PerPrimitiveEXT here (P101 (5)).
//
// D3D12 counterpart: backends/d3d12/Pipeline.cpp.

#include "DeviceState.hpp"
#include "VkCheck.hpp"

#include <RI/Error.hpp>
#include <RI/Validation/Checks.hpp>
#include <RI/Vk/Native.hpp>

#include <spirv_reflect.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <format>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace RI::inline EQUINE_RI_ABI::Vk {

VkPipelineLayout createPipelineLayout(DeviceState &state, uint32 rootDataSize, uint32 constantBuffers) {
    VkDescriptorSetLayout setLayouts[] = {state.resourceSetLayout, state.samplerSetLayout, VK_NULL_HANDLE};
    uint32 setCount = 2;
    if (constantBuffers != 0) {
        const std::lock_guard<std::mutex> lock(state.constantBufferSetLayoutsMutex);
        auto found = state.constantBufferSetLayouts.find(constantBuffers);
        if (found == state.constantBufferSetLayouts.end()) {
            std::vector<VkDescriptorSetLayoutBinding> bindings;
            for (uint32 slot = 0; slot < kMaxConstantBuffers; ++slot) {
                if ((constantBuffers & (1u << slot)) != 0) {
                    bindings.push_back({.binding = slot,
                                        .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                                        .descriptorCount = 1,
                                        .stageFlags = VK_SHADER_STAGE_ALL});
                }
            }
            const VkDescriptorSetLayoutCreateInfo info{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                                       .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT,
                                                       .bindingCount = static_cast<uint32>(bindings.size()),
                                                       .pBindings = bindings.data()};
            VkDescriptorSetLayout layout = VK_NULL_HANDLE;
            checkVk(state.functions.vkCreateDescriptorSetLayout(state.device, &info, nullptr, &layout),
                    "vkCreateDescriptorSetLayout (constant buffers)");
            found = state.constantBufferSetLayouts.emplace(constantBuffers, layout).first;
        }
        setLayouts[kConstantBufferSet] = found->second;
        setCount = 3;
    }
    const VkPushConstantRange range{.stageFlags = VK_SHADER_STAGE_ALL, .offset = 0, .size = rootDataSize};
    const VkPipelineLayoutCreateInfo layoutInfo{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = setCount,
        .pSetLayouts = setLayouts,
        .pushConstantRangeCount = rootDataSize > 0 ? 1u : 0u,
        .pPushConstantRanges = &range,
    };
    VkPipelineLayout layout = VK_NULL_HANDLE;
    checkVk(state.functions.vkCreatePipelineLayout(state.device, &layoutInfo, nullptr, &layout), "vkCreatePipelineLayout");
    return layout;
}

void destroyConstantBufferSetLayouts(DeviceState &state) {
    for (const auto &[mask, layout] : state.constantBufferSetLayouts) {
        state.functions.vkDestroyDescriptorSetLayout(state.device, layout, nullptr);
    }
    state.constantBufferSetLayouts.clear();
}

namespace {

struct ShaderInfo {
    uint32 rootDataSize = 0;
    bool hasRootData = false;
    Validation::ConstantBufferSlots constantBuffers; // set 2 (P112)
    // The values passed between stages (P101), in validation builds.
    std::vector<Validation::StageValue> inputs;
    std::vector<Validation::StageValue> outputs;
    bool untypedPointers = false; // declares UntypedPointersKHR (P121), in validation builds
    bool barycentric = false;     // declares FragmentBarycentricKHR (P122), in validation builds
    bool derivativeQuads = false; // declares ComputeDerivativeGroupQuadsKHR (P123), in validation builds
    bool derivativeLinear = false; // declares ComputeDerivativeGroupLinearKHR (P123), in validation builds
};

#if EQUINE_VALIDATION
// DXC names a stage's interface variables "in.var.<semantic>" and
// "out.var.<semantic>", and numbers their locations in declaration order.
// Built-ins (SV_Position) have no location; variables without such a name
// (another compiler, stripped names) cannot be matched and are skipped.
std::vector<Validation::StageValue> stageValues(SpvReflectInterfaceVariable *const *variables, uint32 count,
                                                std::string_view prefix) {
    std::vector<Validation::StageValue> values;
    for (uint32 i = 0; i < count; ++i) {
        const SpvReflectInterfaceVariable &v = *variables[i];
        const std::string_view name = v.name != nullptr ? v.name : "";
        if (v.built_in != -1 || !name.starts_with(prefix) || name.size() == prefix.size()) {
            continue;
        }
        values.push_back({.semantic = Validation::stageSemantic(name.substr(prefix.size())),
                          .slot = v.location,
                          // UINT32_MAX without a Component decoration (DXC writes none).
                          .component = v.component == UINT32_MAX ? 0 : v.component});
    }
    return values;
}

// Root data layout (P54): RI compiles SPIR-V with -fvk-use-dx-layout, but DXC
// packs push constants tightly anyway, while D3D12's root constants follow the
// constant-buffer rules (no vector across a 16-byte row; arrays, matrices and
// structs start a row, array elements and matrix vectors one row each). One C++
// struct fits both only where the two agree, so a member placed differently is
// reported here, on the backend that can see the offsets. Members wider or
// narrower than 32 bits are not modelled and stop the check. Only SPIR-V that
// DXC generated is checked: other front ends (GLSL through glslang, ...) never
// produce the D3D12 side, so their layout is theirs (P54, amended 2026-12-16).
struct DxLayout {
    std::string problem;
    bool unknown = false;
};

uint32 alignRow(uint32 offset) {
    return (offset + 15) / 16 * 16;
}

uint32 dxStructSize(const SpvReflectBlockVariable *members, uint32 count, std::string_view path, DxLayout &out);

// The D3D12 size of one element of `m` (arrays stripped), checking its own
// members and matrix stride on the way.
uint32 dxElementSize(const SpvReflectBlockVariable &m, std::string_view path, DxLayout &out) {
    const SpvReflectTypeFlags flags = m.type_description != nullptr ? m.type_description->type_flags : 0;
    if ((flags & SPV_REFLECT_TYPE_FLAG_STRUCT) != 0) {
        return dxStructSize(m.members, m.member_count, path, out);
    }
    if (m.numeric.scalar.width != 32) {
        out.unknown = true;
        return 0;
    }
    if ((flags & SPV_REFLECT_TYPE_FLAG_MATRIX) != 0) {
        const bool rowMajor = (m.decoration_flags & SPV_REFLECT_DECORATION_ROW_MAJOR) != 0;
        const uint32 vectors = rowMajor ? m.numeric.matrix.row_count : m.numeric.matrix.column_count;
        const uint32 components = rowMajor ? m.numeric.matrix.column_count : m.numeric.matrix.row_count;
        if (vectors > 1 && m.numeric.matrix.stride != 16 && out.problem.empty()) {
            out.problem = std::format("root data matrix '{}' has {}-byte rows on Vulkan but 16 on D3D12: use a "
                                      "float4x4 or a matrix of 4-component vectors",
                                      path, m.numeric.matrix.stride);
        }
        return 16 * (vectors - 1) + 4 * components;
    }
    const uint32 components = (flags & SPV_REFLECT_TYPE_FLAG_VECTOR) != 0 ? m.numeric.vector.component_count : 1;
    return 4 * components;
}

uint32 dxStructSize(const SpvReflectBlockVariable *members, uint32 count, std::string_view path, DxLayout &out) {
    uint32 offset = 0;
    for (uint32 i = 0; i < count && out.problem.empty() && !out.unknown; ++i) {
        const SpvReflectBlockVariable &m = members[i];
        const std::string name = path.empty() ? std::string(m.name != nullptr ? m.name : "?")
                                              : std::format("{}.{}", path, m.name != nullptr ? m.name : "?");
        const SpvReflectTypeFlags flags = m.type_description != nullptr ? m.type_description->type_flags : 0;
        const bool array = (flags & SPV_REFLECT_TYPE_FLAG_ARRAY) != 0 && m.array.dims_count > 0;
        uint32 elements = 1;
        for (uint32 d = 0; array && d < m.array.dims_count; ++d) {
            elements *= m.array.dims[d];
        }
        const uint32 element = dxElementSize(m, name, out);
        if (out.unknown || !out.problem.empty()) {
            break;
        }
        const bool startsRow = array || (flags & (SPV_REFLECT_TYPE_FLAG_STRUCT | SPV_REFLECT_TYPE_FLAG_MATRIX)) != 0;
        const uint32 size = array ? 16 * (elements - 1) + element : element;
        if (startsRow || offset % 16 + size > 16) {
            offset = alignRow(offset);
        }
        if (m.offset != offset) {
            out.problem = std::format(
                "root data member '{}' is at byte {} on Vulkan but {} on D3D12 (Vulkan packs push constants "
                "tightly; D3D12 lets no vector cross a 16-byte row and starts arrays, matrices and structs on "
                "one): add padding members in the HLSL struct and its C++ mirror so both agree",
                name, m.offset, offset);
            break;
        }
        if (array && elements > 1 && m.array.stride != alignRow(element)) {
            out.problem = std::format("root data array '{}' has {}-byte elements on Vulkan but {} on D3D12: use "
                                      "elements of 16 bytes (float4, uint4)",
                                      name, m.array.stride, alignRow(element));
            break;
        }
        offset += size;
    }
    return offset;
}
#endif

// Reads what RI needs from SPIR-V (SPIRV-Reflect, P67) and rejects bindings RI
// does not set up. Every problem is reported as a readable error.
ShaderInfo reflect(Bytecode bytecode, SpvReflectShaderStageFlagBits stage, const char *call, const char *stageName) {
    SpvReflectShaderModule module{};
    if (bytecode.empty() || bytecode.size() % 4 != 0 ||
        spvReflectCreateShaderModule2(SPV_REFLECT_MODULE_FLAG_NO_COPY, bytecode.size(), bytecode.data(), &module) !=
            SPV_REFLECT_RESULT_SUCCESS) {
        reportError(ErrorCategory::eProgrammerError,
                    std::format("{}: the {} shader is not valid SPIR-V (the Vulkan backend takes SPIR-V)", call,
                                stageName));
    }
    std::string problem;
    ShaderInfo info;

    if (spvReflectGetEntryPoint(&module, "main") == nullptr) {
        problem = "the shader has no entry point named \"main\"";
    } else if (module.shader_stage != stage) {
        problem = std::format("the shader is not a {} shader", stageName);
    }

    // Root data (P45): at most one push-constant block.
    if (problem.empty() && module.push_constant_block_count > 1) {
        problem = "the shader declares more than one root data block (EQ_ROOT_DATA)";
    } else if (problem.empty() && module.push_constant_block_count == 1) {
        const SpvReflectBlockVariable &block = module.push_constant_blocks[0];
        info.rootDataSize = block.offset + block.size;
        info.hasRootData = true;
#if EQUINE_VALIDATION
        if (module.generator == SPV_REFLECT_GENERATOR_GOOGLE_SPIREGG) {
            DxLayout layout;
            dxStructSize(block.members, block.member_count, "", layout);
            if (!layout.problem.empty()) {
                problem = layout.problem + " (P54)";
            }
        }
#endif
    }
#if EQUINE_VALIDATION
    if (problem.empty()) {
        info.inputs = stageValues(module.input_variables, module.input_variable_count, "in.var.");
        info.outputs = stageValues(module.output_variables, module.output_variable_count, "out.var.");
        for (uint32 i = 0; i < module.capability_count; ++i) {
            info.untypedPointers |= module.capabilities[i].value == SpvCapabilityUntypedPointersKHR;
            info.barycentric |= module.capabilities[i].value == SpvCapabilityFragmentBarycentricKHR;
            info.derivativeQuads |= module.capabilities[i].value == SpvCapabilityComputeDerivativeGroupQuadsKHR;
            info.derivativeLinear |= module.capabilities[i].value == SpvCapabilityComputeDerivativeGroupLinearKHR;
        }
    }
#endif

    // SV_VertexID and SV_InstanceID (P117): DXC's defaults are gl_VertexIndex
    // and gl_InstanceIndex, which include the first vertex, vertex offset and
    // first instance; RI's rule subtracts gl_BaseVertex and gl_BaseInstance.
    // A shader that adds SV_StartVertexLocation or SV_StartInstanceLocation
    // back has the subtraction folded away, so the base built-in is gone; the
    // DrawParameters capability DXC added for it stays, and is taken as the
    // rule's mark. Not caught: a shader compiled without the rule that reads
    // both SV_InstanceID and SV_StartInstanceLocation (or the vertex pair)
    // looks like one compiled with it.
    if (problem.empty()) {
        bool drawParameters = false;
        for (uint32 i = 0; i < module.capability_count; ++i) {
            drawParameters |= module.capabilities[i].value == SpvCapabilityDrawParameters;
        }
        bool vertexIndex = false;
        bool baseVertex = drawParameters;
        bool instanceIndex = false;
        bool baseInstance = drawParameters;
        for (uint32 i = 0; i < module.input_variable_count; ++i) {
            // SPIRV-Reflect stores -1 for an input that is not a built-in, which
            // is no SpvBuiltIn value: compared as an integer, never cast.
            const int builtIn = module.input_variables[i]->built_in;
            vertexIndex |= builtIn == SpvBuiltInVertexIndex;
            baseVertex |= builtIn == SpvBuiltInBaseVertex;
            instanceIndex |= builtIn == SpvBuiltInInstanceIndex;
            baseInstance |= builtIn == SpvBuiltInBaseInstance;
        }
        if (vertexIndex && !baseVertex) {
            problem = "SV_VertexID would include the first vertex and vertex offset (DXC's default): compile the "
                      "shader with -fvk-support-nonzero-base-vertex (P117)";
        } else if (instanceIndex && !baseInstance) {
            problem = "SV_InstanceID would include the first instance (DXC's default): compile the shader with "
                      "-fvk-support-nonzero-base-instance (P117)";
        }
    }

    // The descriptor heaps: set 0 binding 0 (ResourceDescriptorHeap) and set 1
    // binding 0 (SamplerDescriptorHeap with -fvk-bind-sampler-heap 0 1); and
    // EQ_CONSTANT_BUFFER slots, uniform buffers at set 2, bindings 0 to 7 (P112).
    for (uint32 i = 0; problem.empty() && i < module.descriptor_binding_count; ++i) {
        const SpvReflectDescriptorBinding &b = module.descriptor_bindings[i];
        const bool resourceHeap = b.set == 0 && b.binding == 0;
        const bool samplerHeap = b.set == 1 && b.binding == 0 && b.descriptor_type == SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLER;
        if (resourceHeap || samplerHeap) {
            continue;
        }
        if (b.set == kConstantBufferSet) {
            const bool isSlot = b.descriptor_type == SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER && b.count == 1 &&
                                b.binding < kMaxConstantBuffers;
            if (!isSlot) {
                problem = std::format("set 2 is reserved for EQ_CONSTANT_BUFFER (single constant buffers at "
                                      "bindings 0 to {}), but the shader declares '{}' at binding {} there",
                                      kMaxConstantBuffers - 1, b.name != nullptr ? b.name : "?", b.binding);
                continue;
            }
            info.constantBuffers.mask |= 1u << b.binding;
            info.constantBuffers.sizes[b.binding] = (b.block.size + 15) / 16 * 16;
            continue;
        }
        if (b.set == 0 && b.binding == 1 && b.descriptor_type == SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLER) {
            problem = "SamplerDescriptorHeap is at set 0, binding 1 (DXC's default): compile the shader with "
                      "-fvk-bind-sampler-heap 0 1";
        } else {
            problem = std::format("the shader declares '{}' at set {}, binding {}: declared resources are not "
                                  "supported yet; reach resources through ResourceDescriptorHeap[] (P30)",
                                  b.name != nullptr ? b.name : "?", b.set, b.binding);
        }
    }
    spvReflectDestroyShaderModule(&module);
    if (!problem.empty()) {
        reportError(ErrorCategory::eProgrammerError, std::format("{}: {} shader: {}", call, stageName, problem));
    }
    return info;
}


// The pipeline layout for `rootDataSize` bytes of root data and the given
// constant buffer slots, once they fit the GPU (P44, P112).
VkPipelineLayout createLayout(DeviceState &state, const DeviceLimits &limits, uint32 rootDataSize,
                              const Validation::ConstantBufferSlots &slots, const char *call) {
    if (const Validation::CheckResult problem = Validation::checkRootBudget(
            rootDataSize, slots, limits.maxRootDataSize, limits.maxConstantViewSize, call)) {
        reportError(ErrorCategory::eUnsupported, *problem);
    }
    if (slots.mask != 0 && !state.pushDescriptors) {
        reportError(ErrorCategory::eUnsupported,
                    std::format("{}: EQ_CONSTANT_BUFFER needs push descriptors (Vulkan 1.4 or VK_KHR_push_descriptor), "
                                "which this GPU lacks (DeviceLimits::constantBuffers, P112)",
                                call));
    }
    return createPipelineLayout(state, rootDataSize, slots.mask);
}

void keepConstantBuffers(Pipeline &pipeline, const Validation::ConstantBufferSlots &slots) {
    pipeline.constantBuffers = slots.mask;
    std::copy(slots.sizes.begin(), slots.sizes.end(), pipeline.internal.constantBufferSizes);
}

// Per-primitive pixel inputs (P101 (5)). D3D12 links a mesh pipeline's pixel inputs to the mesh outputs by
// semantic, so HLSL pixel shaders declare per-primitive values like any other input. Vulkan needs the fragment
// input itself decorated PerPrimitiveEXT, which DXC cannot know when it compiles the pixel shader alone. RI knows
// both stages here: every pixel input at the location of a per-primitive mesh output is decorated, with the
// MeshShadingEXT capability and the SPV_EXT_mesh_shader extension if the module lacks them. Inputs that already
// carry the decoration (EQ_PER_PRIMITIVE, equine/perprimitive.hlsli, or GLSL's perprimitiveEXT) are left as they are.
namespace spirv {
constexpr uint32 kOpExtension = 10, kOpCapability = 17, kOpVariable = 59, kOpDecorate = 71;
constexpr uint32 kDecorationLocation = 30, kDecorationPerPrimitive = 5271;
constexpr uint32 kStorageInput = 1, kStorageOutput = 3;
constexpr uint32 kCapabilityMeshShading = 5283;
constexpr std::string_view kMeshExtension = "SPV_EXT_mesh_shader";
constexpr size_t kHeaderWords = 5;

std::span<const uint32> words(Bytecode code) {
    return {reinterpret_cast<const uint32 *>(code.data()), code.size() / sizeof(uint32)};
}

// Calls fn(opcode, operands) for each instruction after the header.
template <typename Fn>
void forEachInstruction(std::span<const uint32> w, Fn fn) {
    for (size_t i = kHeaderWords; i < w.size();) {
        const uint32 count = w[i] >> 16;
        if (count == 0 || i + count > w.size()) {
            return;
        }
        fn(w[i] & 0xffffu, w.subspan(i + 1, count - 1), i);
        i += count;
    }
}

struct Interface {
    std::vector<std::pair<uint32, uint32>> locations; // (variable id, location)
    std::vector<uint32> perPrimitive;                 // ids decorated PerPrimitiveEXT
    std::vector<uint32> variables;                    // ids of variables in the storage class asked for
    bool meshCapability = false;
    bool meshExtension = false;
};

Interface readInterface(std::span<const uint32> w, uint32 storageClass) {
    Interface out;
    forEachInstruction(w, [&](uint32 op, std::span<const uint32> a, size_t) {
        if (op == kOpCapability && !a.empty() && a[0] == kCapabilityMeshShading) {
            out.meshCapability = true;
        } else if (op == kOpExtension) {
            const char *text = reinterpret_cast<const char *>(a.data());
            out.meshExtension |= std::string_view(text, strnlen(text, a.size() * 4)) == kMeshExtension;
        } else if (op == kOpDecorate && a.size() >= 2) {
            if (a[1] == kDecorationLocation && a.size() >= 3) {
                out.locations.emplace_back(a[0], a[2]);
            } else if (a[1] == kDecorationPerPrimitive) {
                out.perPrimitive.push_back(a[0]);
            }
        } else if (op == kOpVariable && a.size() >= 3 && a[2] == storageClass) {
            out.variables.push_back(a[1]);
        }
    });
    return out;
}

bool contains(const std::vector<uint32> &v, uint32 x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// Locations of the mesh shader's per-primitive outputs.
std::vector<uint32> perPrimitiveLocations(Bytecode mesh) {
    const Interface in = readInterface(words(mesh), kStorageOutput);
    std::vector<uint32> result;
    for (const auto &[id, location] : in.locations) {
        if (contains(in.perPrimitive, id) && contains(in.variables, id)) {
            result.push_back(location);
        }
    }
    return result;
}

// The pixel shader with its inputs at `locations` decorated PerPrimitiveEXT; empty when nothing had to change.
std::vector<uint32> decoratePerPrimitiveInputs(Bytecode pixel, const std::vector<uint32> &locations) {
    const std::span<const uint32> w = words(pixel);
    const Interface in = readInterface(w, kStorageInput);
    std::vector<uint32> targets;
    for (const auto &[id, location] : in.locations) {
        if (contains(in.variables, id) && contains(locations, location) && !contains(in.perPrimitive, id)) {
            targets.push_back(id);
        }
    }
    if (targets.empty()) {
        return {};
    }
    std::vector<uint32> out(w.begin(), w.begin() + kHeaderWords);
    bool capabilityDone = in.meshCapability, extensionDone = in.meshExtension, decorationsDone = false;
    forEachInstruction(w, [&](uint32 op, std::span<const uint32>, size_t at) {
        // SPIR-V module order: capabilities, then extensions, ..., then annotations.
        if (!capabilityDone && op != kOpCapability) {
            out.insert(out.end(), {(2u << 16) | kOpCapability, kCapabilityMeshShading});
            capabilityDone = true;
        }
        if (!extensionDone && op != kOpCapability && op != kOpExtension) {
            std::vector<uint32> text((kMeshExtension.size() + 4) / 4, 0); // null-terminated, padded to words
            std::memcpy(text.data(), kMeshExtension.data(), kMeshExtension.size());
            out.push_back(static_cast<uint32>((1 + text.size()) << 16) | kOpExtension);
            out.insert(out.end(), text.begin(), text.end());
            extensionDone = true;
        }
        if (!decorationsDone && op == kOpDecorate) {
            for (uint32 id : targets) {
                out.insert(out.end(), {(3u << 16) | kOpDecorate, id, kDecorationPerPrimitive});
            }
            decorationsDone = true;
        }
        const uint32 count = w[at] >> 16;
        out.insert(out.end(), w.begin() + static_cast<std::ptrdiff_t>(at), w.begin() + static_cast<std::ptrdiff_t>(at + count));
    });
    return out;
}
} // namespace spirv

// The SPIR-V without its request for maximal reconvergence (P127), for a GPU that lacks it:
// the compile rule asks for it in every shader, and Vulkan refuses the request there.
// `needed` says whether the shader has wave operations or group barriers, which rely on it.
std::vector<uint32> withoutMaximalReconvergence(Bytecode bytecode, bool &needed) {
    const std::span<const uint32> code = spirv::words(bytecode);
    std::vector<uint32> out(code.begin(), code.begin() + static_cast<std::ptrdiff_t>(std::min(spirv::kHeaderWords, code.size())));
    spirv::forEachInstruction(code, [&](uint32 op, std::span<const uint32> a, size_t at) {
        needed |= op == SpvOpControlBarrier || (op >= SpvOpGroupNonUniformElect && op <= SpvOpGroupNonUniformQuadSwap);
        if (op == SpvOpExecutionMode && a.size() >= 2 && a[1] == SpvExecutionModeMaximallyReconvergesKHR) {
            return;
        }
        if (op == SpvOpExtension) {
            const char *text = reinterpret_cast<const char *>(a.data());
            if (std::string_view(text, strnlen(text, a.size() * 4)) == "SPV_KHR_maximal_reconvergence") {
                return;
            }
        }
        const std::span<const uint32> instruction = code.subspan(at, a.size() + 1);
        out.insert(out.end(), instruction.begin(), instruction.end());
    });
    return out;
}

VkShaderModule createModule(DeviceState &state, Bytecode bytecode) {
    std::vector<uint32> stripped;
    if (!state.maximalReconvergence) {
        bool needed = false;
        stripped = withoutMaximalReconvergence(bytecode, needed);
        bytecode = std::as_bytes(std::span(stripped));
#if EQUINE_VALIDATION
        if (needed && !state.reconvergenceWarned.exchange(true)) {
            std::fprintf(stderr, "[EquineRI] warning: this GPU has no VK_KHR_shader_maximal_reconvergence "
                                 "(DeviceLimits::maximalReconvergence): shaders with wave operations or group barriers "
                                 "after a branch or in a loop may misbehave (P127)\n");
        }
#endif
    }
    const VkShaderModuleCreateInfo moduleInfo{
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = bytecode.size(),
        .pCode = reinterpret_cast<const uint32 *>(bytecode.data()),
    };
    VkShaderModule module = VK_NULL_HANDLE;
    checkVk(state.functions.vkCreateShaderModule(state.device, &moduleInfo, nullptr, &module), "vkCreateShaderModule");
    return module;
}

VkStencilOp stencilOpOf(StencilOp op) {
    switch (op) {
    case StencilOp::eKeep: return VK_STENCIL_OP_KEEP;
    case StencilOp::eZero: return VK_STENCIL_OP_ZERO;
    case StencilOp::eReplace: return VK_STENCIL_OP_REPLACE;
    case StencilOp::eIncrementClamp: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case StencilOp::eDecrementClamp: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case StencilOp::eInvert: return VK_STENCIL_OP_INVERT;
    case StencilOp::eIncrementWrap: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case StencilOp::eDecrementWrap: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    }
    return VK_STENCIL_OP_KEEP;
}

VkBlendFactor blendFactorOf(BlendFactor factor) {
    switch (factor) {
    case BlendFactor::eZero: return VK_BLEND_FACTOR_ZERO;
    case BlendFactor::eOne: return VK_BLEND_FACTOR_ONE;
    case BlendFactor::eSrcColor: return VK_BLEND_FACTOR_SRC_COLOR;
    case BlendFactor::eOneMinusSrcColor: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case BlendFactor::eDstColor: return VK_BLEND_FACTOR_DST_COLOR;
    case BlendFactor::eOneMinusDstColor: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case BlendFactor::eSrcAlpha: return VK_BLEND_FACTOR_SRC_ALPHA;
    case BlendFactor::eOneMinusSrcAlpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case BlendFactor::eDstAlpha: return VK_BLEND_FACTOR_DST_ALPHA;
    case BlendFactor::eOneMinusDstAlpha: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    }
    return VK_BLEND_FACTOR_ONE;
}

VkBlendOp blendOpOf(BlendOp op) {
    switch (op) {
    case BlendOp::eAdd: return VK_BLEND_OP_ADD;
    case BlendOp::eSubtract: return VK_BLEND_OP_SUBTRACT;
    case BlendOp::eReverseSubtract: return VK_BLEND_OP_REVERSE_SUBTRACT;
    case BlendOp::eMin: return VK_BLEND_OP_MIN;
    case BlendOp::eMax: return VK_BLEND_OP_MAX;
    }
    return VK_BLEND_OP_ADD;
}

VkCompareOp compareOf(CompareOp op);

VkStencilOpState stencilFaceOf(const StencilState &stencil, const StencilFace &face) {
    return {.failOp = stencilOpOf(face.fail),
            .passOp = stencilOpOf(face.pass),
            .depthFailOp = stencilOpOf(face.depthFail),
            .compareOp = compareOf(face.compare),
            .compareMask = stencil.readMask,
            .writeMask = stencil.writeMask,
            .reference = stencil.reference};
}

VkCompareOp compareOf(CompareOp op) {
    switch (op) {
    case CompareOp::eNever: return VK_COMPARE_OP_NEVER;
    case CompareOp::eLess: return VK_COMPARE_OP_LESS;
    case CompareOp::eEqual: return VK_COMPARE_OP_EQUAL;
    case CompareOp::eLessEqual: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case CompareOp::eGreater: return VK_COMPARE_OP_GREATER;
    case CompareOp::eNotEqual: return VK_COMPARE_OP_NOT_EQUAL;
    case CompareOp::eGreaterEqual: return VK_COMPARE_OP_GREATER_OR_EQUAL;
    case CompareOp::eAlways: return VK_COMPARE_OP_ALWAYS;
    }
    return VK_COMPARE_OP_ALWAYS;
}

VkPrimitiveTopology topologyOf(Topology topology) {
    switch (topology) {
    case Topology::eTriangleList: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    case Topology::eTriangleStrip: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    case Topology::eLineList: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case Topology::eLineStrip: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
    case Topology::ePointList: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    case Topology::ePatchList: return VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
    }
    return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
}

VkCullModeFlags cullOf(CullMode cull) {
    switch (cull) {
    case CullMode::eNone: return VK_CULL_MODE_NONE;
    case CullMode::eFront: return VK_CULL_MODE_FRONT_BIT;
    case CullMode::eBack: return VK_CULL_MODE_BACK_BIT;
    }
    return VK_CULL_MODE_NONE;
}

} // namespace

Pipeline createComputePipeline(Device &device, const ComputePipelineDesc &desc) {
    DeviceState &state = *device.internal.state;
    const ShaderInfo info = reflect(desc.shader, SPV_REFLECT_SHADER_STAGE_COMPUTE_BIT, "createComputePipeline", "compute");
    EQ_VALIDATE(Validation::checkComputeDerivatives(info.derivativeQuads && !state.derivativeQuads,
                                                    info.derivativeLinear && !state.derivativeLinear,
                                                    "createComputePipeline"));
    EQ_VALIDATE(Validation::checkUntypedPointers(info.untypedPointers, state.untypedPointers, "createComputePipeline",
                                                 "compute"));
    const VkPipelineLayout layout =
        createLayout(state, device.limits, info.rootDataSize, info.constantBuffers, "createComputePipeline");
    const VkShaderModule module = createModule(state, desc.shader);
    const VkComputePipelineCreateInfo pipelineInfo{
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                  .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                  .module = module,
                  .pName = "main"},
        .layout = layout,
    };
    VkPipeline pipeline = VK_NULL_HANDLE;
    const VkResult result =
        state.functions.vkCreateComputePipelines(state.device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline);
    state.functions.vkDestroyShaderModule(state.device, module, nullptr);
    checkVk(result, "vkCreateComputePipelines");

    Pipeline out;
    out.rootDataSize = info.rootDataSize;
    keepConstantBuffers(out, info.constantBuffers);
    out.internal.pipeline = reinterpret_cast<uint64>(pipeline);
    out.internal.layout = reinterpret_cast<uint64>(layout);
    out.internal.id = EQ_VK_TRACK(&state);
    if (!desc.name.empty()) {
        applyName(*device.internal.state, out, desc.name);
    }
    return out;
}

namespace {

// Stages the GPU may lack (P102), reported in every build.
void checkStageSupport(const Device &device, const GraphicsPipelineDesc &desc, const char *call) {
    if (!desc.geometry.empty() && !device.limits.geometryShaders) {
        reportError(ErrorCategory::eUnsupported,
                    std::format("{}: this GPU has no geometry shaders (DeviceLimits::geometryShaders)", call));
    }
    if ((!desc.hull.empty() || !desc.domain.empty()) && !device.limits.tessellation) {
        reportError(ErrorCategory::eUnsupported,
                    std::format("{}: this GPU has no tessellation (DeviceLimits::tessellation)", call));
    }
}

} // namespace

// Complete state up front (P38), no vertex input (P39), dynamic viewport and
// scissor (set by cmdBeginRendering), dynamic rendering formats.
Pipeline createGraphicsPipeline(Device &device, const GraphicsPipelineDesc &desc) {
    DeviceState &state = *device.internal.state;
    constexpr const char *kCall = "createGraphicsPipeline";
    const bool meshPipeline = !desc.mesh.empty();
    if (meshPipeline == !desc.vertex.empty() || (!desc.task.empty() && !meshPipeline)) {
        reportError(ErrorCategory::eProgrammerError,
                    std::format("{}: give a vertex shader, or a mesh shader (with an optional task shader), not both",
                                kCall));
    }
    if (meshPipeline && !device.limits.meshShaders) {
        reportError(ErrorCategory::eUnsupported,
                    std::format("{}: this GPU has no mesh shaders (DeviceLimits::meshShaders)", kCall));
    }
    checkStageSupport(device, desc, kCall);
    EQ_VALIDATE(Validation::checkGraphicsStages(meshPipeline, !desc.hull.empty(), !desc.domain.empty(),
                                                !desc.geometry.empty(), desc.topology == Topology::ePatchList,
                                                desc.patchControlPoints));
    // Every stage, with its reflection; one root data block for the whole pipeline (P44).
    struct Stage {
        Bytecode code;
        SpvReflectShaderStageFlagBits reflectStage;
        VkShaderStageFlagBits stage;
        const char *name;
    };
    std::vector<Stage> stageList;
    if (meshPipeline) {
        if (!desc.task.empty()) {
            stageList.push_back({desc.task, SPV_REFLECT_SHADER_STAGE_TASK_BIT_EXT, VK_SHADER_STAGE_TASK_BIT_EXT, "task"});
        }
        stageList.push_back({desc.mesh, SPV_REFLECT_SHADER_STAGE_MESH_BIT_EXT, VK_SHADER_STAGE_MESH_BIT_EXT, "mesh"});
    } else {
        stageList.push_back({desc.vertex, SPV_REFLECT_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_VERTEX_BIT, "vertex"});
        if (!desc.hull.empty()) {
            stageList.push_back({desc.hull, SPV_REFLECT_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
                                 VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, "hull"});
        }
        if (!desc.domain.empty()) {
            stageList.push_back({desc.domain, SPV_REFLECT_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
                                 VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT, "domain"});
        }
        if (!desc.geometry.empty()) {
            stageList.push_back(
                {desc.geometry, SPV_REFLECT_SHADER_STAGE_GEOMETRY_BIT, VK_SHADER_STAGE_GEOMETRY_BIT, "geometry"});
        }
    }
    if (!desc.pixel.empty()) {
        stageList.push_back({desc.pixel, SPV_REFLECT_SHADER_STAGE_FRAGMENT_BIT, VK_SHADER_STAGE_FRAGMENT_BIT, "pixel"});
    }
    uint32 rootDataSize = 0;
    Validation::ConstantBufferSlots constantBuffers;
    const char *rootStage = nullptr;
    [[maybe_unused]] std::vector<Validation::StageValue> producerOutputs;
    [[maybe_unused]] const char *producer = "";
    for (const Stage &stage : stageList) {
        const ShaderInfo info = reflect(stage.code, stage.reflectStage, kCall, stage.name);
        EQ_VALIDATE(Validation::checkUntypedPointers(info.untypedPointers, state.untypedPointers, kCall, stage.name));
        EQ_VALIDATE(Validation::checkBarycentrics(info.barycentric, state.barycentric, kCall, stage.name));
        if (const Validation::CheckResult clash =
                Validation::mergeConstantBuffers(constantBuffers, info.constantBuffers, kCall, stage.name)) {
            reportError(ErrorCategory::eProgrammerError, *clash);
        }
        if (stage.stage == VK_SHADER_STAGE_FRAGMENT_BIT) {
            EQ_VALIDATE(Validation::checkStageLink(producerOutputs, info.inputs, producer, "location"));
        } else if (stage.stage != VK_SHADER_STAGE_TASK_BIT_EXT) {
            producerOutputs = info.outputs;
            producer = stage.name;
        }
        if (!info.hasRootData) {
            continue;
        }
        if (rootStage != nullptr && info.rootDataSize != rootDataSize) {
            reportError(ErrorCategory::eProgrammerError,
                        std::format("{}: the {} shader declares {} bytes of root data and the {} shader {}; "
                                    "every stage must declare the same root data (P44)",
                                    kCall, rootStage, rootDataSize, stage.name, info.rootDataSize));
        }
        rootDataSize = info.rootDataSize;
        rootStage = stage.name;
    }
    EQ_VALIDATE(Validation::checkGraphicsState(desc.colorFormats.size(), desc.blend.size(), desc.stencil.test,
                                               hasStencil(desc.depthFormat)));
    const VkPipelineLayout layout = createLayout(state, device.limits, rootDataSize, constantBuffers, kCall);

    // Mesh pipelines: the pixel inputs that read per-primitive outputs get PerPrimitiveEXT (see spirv:: above).
    std::vector<uint32> linkedPixel;
    if (meshPipeline && !desc.pixel.empty()) {
        linkedPixel = spirv::decoratePerPrimitiveInputs(desc.pixel, spirv::perPrimitiveLocations(desc.mesh));
    }
    std::vector<VkShaderModule> modules;
    std::vector<VkPipelineShaderStageCreateInfo> stages;
    for (const Stage &stage : stageList) {
        const bool patched = stage.stage == VK_SHADER_STAGE_FRAGMENT_BIT && !linkedPixel.empty();
        modules.push_back(createModule(state, patched ? std::as_bytes(std::span(linkedPixel)) : stage.code));
        stages.push_back({.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                          .stage = stage.stage,
                          .module = modules.back(),
                          .pName = "main"});
    }

    std::vector<VkFormat> colorFormats;
    for (Format format : desc.colorFormats) {
        colorFormats.push_back(toVkFormat(format));
    }
    const VkFormat depthFormat = toVkFormat(desc.depthFormat);
    const VkPipelineRenderingCreateInfo renderingInfo{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = static_cast<uint32>(colorFormats.size()),
        .pColorAttachmentFormats = colorFormats.data(),
        .depthAttachmentFormat = depthFormat,
        .stencilAttachmentFormat = hasStencil(desc.depthFormat) ? depthFormat : VK_FORMAT_UNDEFINED,
    };
    const VkPipelineVertexInputStateCreateInfo vertexInput{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    const VkPipelineInputAssemblyStateCreateInfo inputAssembly{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = topologyOf(desc.topology)};
    const VkPipelineViewportStateCreateInfo viewport{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
    const VkPipelineTessellationStateCreateInfo tessellation{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
        .patchControlPoints = desc.patchControlPoints};
    const DepthBias &bias = desc.depthBias;
    const bool biased = bias.constant != 0 || bias.slope != 0.0f;
    const VkPipelineRasterizationStateCreateInfo rasterization{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .depthClampEnable = desc.depthClamp ? VK_TRUE : VK_FALSE,
        .polygonMode = desc.fill == FillMode::eWireframe ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL,
        .cullMode = cullOf(desc.cull),
        .frontFace = desc.frontCounterClockwise ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE,
        .depthBiasEnable = biased ? VK_TRUE : VK_FALSE,
        .depthBiasConstantFactor = static_cast<float>(bias.constant),
        .depthBiasClamp = bias.clamp,
        .depthBiasSlopeFactor = bias.slope,
        .lineWidth = 1.0f,
    };
    const VkPipelineMultisampleStateCreateInfo multisample{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = static_cast<VkSampleCountFlagBits>(desc.samples),
    };
    const VkPipelineDepthStencilStateCreateInfo depthStencil{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        // Writing depth needs the test on: test with eAlways when only writing,
        // as on D3D12, so both backends write depth for the same descriptions.
        .depthTestEnable = desc.depth.test || desc.depth.write ? VK_TRUE : VK_FALSE,
        .depthWriteEnable = desc.depth.write ? VK_TRUE : VK_FALSE,
        .depthCompareOp = desc.depth.test ? compareOf(desc.depth.compare) : VK_COMPARE_OP_ALWAYS,
        .stencilTestEnable = desc.stencil.test ? VK_TRUE : VK_FALSE,
        .front = stencilFaceOf(desc.stencil, desc.stencil.front),
        .back = stencilFaceOf(desc.stencil, desc.stencil.back),
    };
    // One blend state per color target; none given: written as is.
    std::vector<VkPipelineColorBlendAttachmentState> blendAttachments(
        colorFormats.size(), {.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                                VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT});
    for (size_t i = 0; i < desc.blend.size() && i < blendAttachments.size(); ++i) {
        const BlendState &b = desc.blend[i];
        blendAttachments[i] = {.blendEnable = b.enable ? VK_TRUE : VK_FALSE,
                               .srcColorBlendFactor = blendFactorOf(b.srcColor),
                               .dstColorBlendFactor = blendFactorOf(b.dstColor),
                               .colorBlendOp = blendOpOf(b.colorOp),
                               .srcAlphaBlendFactor = blendFactorOf(b.srcAlpha),
                               .dstAlphaBlendFactor = blendFactorOf(b.dstAlpha),
                               .alphaBlendOp = blendOpOf(b.alphaOp),
                               .colorWriteMask = static_cast<VkColorComponentFlags>(b.writeMask)};
    }
    const VkPipelineColorBlendStateCreateInfo blend{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = static_cast<uint32>(blendAttachments.size()),
        .pAttachments = blendAttachments.data(),
    };
    // The stencil reference is set by cmdSetPipeline or cmdSetStencilReference (P104).
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                            VK_DYNAMIC_STATE_STENCIL_REFERENCE};
    const VkPipelineDynamicStateCreateInfo dynamic{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 3, .pDynamicStates = dynamicStates};
    const VkGraphicsPipelineCreateInfo pipelineInfo{
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &renderingInfo,
        .stageCount = static_cast<uint32>(stages.size()),
        .pStages = stages.data(),
        // Mesh pipelines have no vertex input or input assembly.
        .pVertexInputState = meshPipeline ? nullptr : &vertexInput,
        .pInputAssemblyState = meshPipeline ? nullptr : &inputAssembly,
        .pTessellationState = desc.hull.empty() ? nullptr : &tessellation,
        .pViewportState = &viewport,
        .pRasterizationState = &rasterization,
        .pMultisampleState = &multisample,
        .pDepthStencilState = &depthStencil,
        .pColorBlendState = &blend,
        .pDynamicState = &dynamic,
        .layout = layout,
    };
    VkPipeline pipeline = VK_NULL_HANDLE;
    const VkResult result =
        state.functions.vkCreateGraphicsPipelines(state.device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline);
    for (VkShaderModule module : modules) {
        state.functions.vkDestroyShaderModule(state.device, module, nullptr);
    }
    checkVk(result, "vkCreateGraphicsPipelines");

    Pipeline out;
    out.rootDataSize = rootDataSize;
    keepConstantBuffers(out, constantBuffers);
    out.internal.pipeline = reinterpret_cast<uint64>(pipeline);
    out.internal.layout = reinterpret_cast<uint64>(layout);
    out.internal.graphics = true;
    out.internal.depthWrite = desc.depth.write;
    out.internal.stencilReference = desc.stencil.reference;
    out.internal.id = EQ_VK_TRACK(&state);
    if (!desc.name.empty()) {
        applyName(*device.internal.state, out, desc.name);
    }
    return out;
}

void destroyPipeline(Device &device, Pipeline &pipeline) {
    EQ_VK_CHECK_THREAD(device.internal.state);
    DeviceState &state = *device.internal.state;
    EQ_VK_CHECK_ALIVE(&state, pipeline.internal.id, "pipeline");
    EQ_VK_UNTRACK(&state, pipeline.internal.id);
    if (!pipeline.internal.imported) { // P77: an imported pipeline stays the user's
        state.functions.vkDestroyPipeline(state.device, native(pipeline).pipeline, nullptr);
        state.functions.vkDestroyPipelineLayout(state.device, native(pipeline).layout, nullptr);
    }
    pipeline = {};
}

// ── Import (P77) ─────────────────────────────────────────────────────────────

Pipeline importPipeline(Device &device, VkPipeline pipeline, VkPipelineLayout layout, bool graphics,
                        uint32 rootDataSize) {
    EQ_VK_CHECK_THREAD(device.internal.state);
    [[maybe_unused]] DeviceState &state = *device.internal.state;
    Pipeline result;
    result.rootDataSize = rootDataSize;
    result.internal.pipeline = reinterpret_cast<uint64>(pipeline);
    result.internal.layout = reinterpret_cast<uint64>(layout);
    result.internal.graphics = graphics;
    result.internal.imported = true;
    result.internal.id = EQ_VK_TRACK(&state);
    return result;
}

} // namespace RI::Vk
