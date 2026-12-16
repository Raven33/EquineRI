// The any-thread list (P106): pipeline creation, waits and pure queries on
// other threads while the device thread records and submits; every other call
// from another thread is reported in validation builds.

#include "GpuTestCommon.hpp"

#include <TestHarness.hpp>

#include <RI/RI.hpp>
#include <RI/Helpers/ShaderCompiler.hpp>
#include <RI/Helpers/TypedCommands.hpp>

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using gputest::createTestDevice;
using gputest::loadShader;

namespace {

// Sets an environment variable for this scope.
class ScopedEnv {
public:
    ScopedEnv(const char *name, const char *value) : name_(name) {
#if defined(_WIN32)
        _putenv_s(name, value);
#else
        setenv(name, value, 1);
#endif
    }
    ~ScopedEnv() {
#if defined(_WIN32)
        _putenv_s(name_, "");
#else
        unsetenv(name_);
#endif
    }
    ScopedEnv(const ScopedEnv &) = delete;
    ScopedEnv &operator=(const ScopedEnv &) = delete;

private:
    const char *name_;
};

// Validation builds: Khronos validation 1.4.363 crashes ~10% of runs of this
// test with GPU-assisted validation on (printf runs on it too). Its queue
// thread's vkWaitSemaphores (gpuav::QueueSubState::Retire) faults in the
// driver, on RADV and NVIDIA alike, when an application thread waits on the
// timeline while others create pipelines; all three are legal together. The
// layer reads these at instance creation (inside createDevice); core
// validation, thread checks included, stays on. Drop once the layer is fixed.
RI::Device createDeviceWithoutGpuAv() {
    const ScopedEnv gpuav("VK_KHRONOS_VALIDATION_GPUAV_ENABLE", "false");
    const ScopedEnv printf("VK_KHRONOS_VALIDATION_PRINTF_ENABLE", "false");
    return createTestDevice();
}

struct FillRoot {
    uint32 inputSlot;
    uint32 outputSlot;
    uint32 paramsSlot;
    float scale;
    uint32 count;
};

} // namespace

// Eight threads create named pipelines and ask pure queries while this thread
// records, submits and waits; a ninth thread waits on the submitted points.
// Then every pipeline runs once.
EQ_TEST(threads, pipelines_on_other_threads) {
    RI::Device device = createDeviceWithoutGpuAv();
    const std::vector<std::byte> bytecode = loadShader("fill");
    constexpr int kThreads = 8;
    constexpr int kPerThread = 16;

    RI::Memory memory = RI::allocateMemory(device, RI::MemoryKind::eGPU, 1 << 16, nullptr, "thread test memory");
    RI::Buffer buffer = RI::createBuffer(device, memory, 0,
                                         {.size = 256, .usage = RI::BufferUsage::eCopyDst, .name = "cleared"});
    RI::DescriptorHeap heap = RI::createDescriptorHeap(device, {.resourceCount = 8});
    RI::CommandList cmd = RI::createCommandList(device, "device thread commands");

    std::vector<std::vector<RI::Pipeline>> made(kThreads);
    std::atomic<int> finished{0};
    std::atomic<bool> queriesOk{true};
    std::vector<std::thread> workers;
    for (int t = 0; t < kThreads; ++t) {
        workers.emplace_back([&, t] {
            for (int i = 0; i < kPerThread; ++i) {
                const RI::MemoryRequirements requirements =
                    RI::bufferRequirements(device, {.size = 256, .usage = RI::BufferUsage::eRead});
                if (requirements.size < 256 ||
                    !RI::formatSupported(device, RI::Format::eRGBA8Unorm, RI::TextureUsage::eSampled)) {
                    queriesOk = false;
                }
                made[t].push_back(RI::createComputePipeline(device, {.shader = bytecode, .name = "worker pipeline"}));
            }
            ++finished;
        });
    }

    std::atomic<uint64> lastPoint{0};
    std::atomic<bool> stop{false};
    std::thread waiter([&] {
        RI::Queue queue = device.graphicsQueue;
        while (!stop) {
            const RI::TimelinePoint point{lastPoint.load()};
            RI::wait(queue, point);
            if (!RI::isReached(queue, point)) {
                queriesOk = false;
            }
        }
    });

    int submissions = 0;
    while (finished < kThreads || submissions == 0) {
        if (submissions > 0) {
            RI::resetCommandList(cmd);
        }
        RI::cmdBegin(cmd);
        RI::cmdClearBuffer(cmd, buffer, 7);
        RI::cmdEnd(cmd);
        const RI::TimelinePoint point = RI::submit(device.graphicsQueue, cmd);
        lastPoint = point.value;
        RI::wait(device.graphicsQueue, point);
        ++submissions;
    }
    for (std::thread &worker : workers) {
        worker.join();
    }
    stop = true;
    waiter.join();
    EQ_CHECK(queriesOk);

    RI::resetCommandList(cmd);
    RI::cmdBegin(cmd);
    RI::cmdSetHeap(cmd, heap);
    for (const std::vector<RI::Pipeline> &pipelines : made) {
        EQ_CHECK(pipelines.size() == kPerThread);
        for (const RI::Pipeline &pipeline : pipelines) {
            RI::cmdSetPipeline(cmd, pipeline);
            RI::Helpers::cmdSetRootData(cmd, FillRoot{.count = 0}); // every thread returns at once
            RI::cmdDispatch(cmd, 1, 1, 1);
        }
    }
    RI::cmdEnd(cmd);
    RI::wait(device.graphicsQueue, RI::submit(device.graphicsQueue, cmd));

    for (std::vector<RI::Pipeline> &pipelines : made) {
        for (RI::Pipeline &pipeline : pipelines) {
            RI::destroyPipeline(device, pipeline);
        }
    }
    RI::destroyCommandList(device, cmd);
    RI::destroyDescriptorHeap(device, heap);
    RI::destroyBuffer(device, buffer);
    RI::freeMemory(device, memory);
    RI::destroyDevice(device);
}

// Constant-buffer pipelines on other threads (P106, P112): eight threads start
// together and each creates pipelines of seven slot masks (slot 0 with one of
// slots 1 to 7) in its own order, so they fill Vulkan's set-layout cache, one
// layout per mask, at the same time.
EQ_TEST(threads, constant_buffer_pipelines_on_other_threads) {
    RI::Device device = createDeviceWithoutGpuAv();
    if (!device.limits.constantBuffers) {
        RI::destroyDevice(device);
        return;
    }
    const char *code = R"(#include <equine/root.hlsli>
struct Root { uint outputSlot; };
EQ_ROOT_DATA(Root, root);
struct Block { float4 value; };
EQ_CONSTANT_BUFFER(Block, first, 0);
EQ_CONSTANT_BUFFER(Block, second, SECOND_SLOT);
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    RWStructuredBuffer<float> output = ResourceDescriptorHeap[root.outputSlot];
    output[id.x] = first.value.x + second.value.y;
})";
    constexpr int kMasks = 7;
    std::vector<std::vector<std::byte>> shaders;
    RI::Helpers::ShaderCompiler compiler = RI::Helpers::createShaderCompiler();
    for (int slot = 1; slot <= kMasks; ++slot) {
        const std::string define = "SECOND_SLOT=" + std::to_string(slot);
        RI::Helpers::CompiledShader shader =
            RI::Helpers::compileShader(compiler, {.code = code, .profile = "cs_6_6", .defines = {define}});
        EQ_CHECK(!shader.bytecode.empty());
        shaders.push_back(std::move(shader.bytecode));
    }
    RI::Helpers::destroyShaderCompiler(compiler);

    constexpr int kThreads = 8;
    std::atomic<int> waiting{kThreads};
    std::vector<std::vector<RI::Pipeline>> made(kThreads);
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&, t] {
            waiting.fetch_sub(1);
            while (waiting.load() > 0) {
            }
            for (int i = 0; i < kMasks; ++i) {
                const int mask = t % 2 == 0 ? (i + t) % kMasks : (kMasks - 1 - i + t) % kMasks;
                made[t].push_back(RI::createComputePipeline(device, {.shader = shaders[mask]}));
            }
        });
    }
    for (std::thread &thread : threads) {
        thread.join();
    }
    for (std::vector<RI::Pipeline> &pipelines : made) {
        EQ_CHECK(pipelines.size() == kMasks);
        for (RI::Pipeline &pipeline : pipelines) {
            EQ_CHECK(pipeline.rootDataSize == 4);
            RI::destroyPipeline(device, pipeline);
        }
    }
    RI::destroyDevice(device);
}

#if EQUINE_VALIDATION
// A call outside the any-thread list from another thread (P106).
EQ_TEST(threads, call_from_other_thread_reports) {
    std::signal(SIGABRT, [](int) { std::_Exit(0); });
    RI::Device device = createTestDevice();
    std::thread([&] { RI::createCommandList(device); }).join();
}
#endif
