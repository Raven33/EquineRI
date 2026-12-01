# Build and test

This page takes you from a fresh clone to a passing test run. EquineRI builds with CMake and
Ninja, with clang on Linux (Vulkan backend) and clang-cl on Windows (Vulkan and D3D12
backends) ([P2](../design-notes/decisions.md#p2), [P14](../design-notes/decisions.md#p14)).

## 1. Install the tools

=== "Linux"

    - CMake 3.25 or newer, and Ninja.
    - clang and **clang-tidy** (every standalone build runs clang-tidy, and configuring fails
      if it is missing).
    - The Vulkan loader (your distribution's `vulkan-icd-loader`, or the Vulkan SDK). The
      Vulkan headers are included as a git submodule.
    - For validation builds (`clang-debug`, or any build with `EQUINE_VALIDATION=ON`): the
      Khronos validation layer (`vulkan-validation-layers`, or the Vulkan SDK). Creating a
      device stops with an *unsupported* error if `VK_LAYER_KHRONOS_validation` is missing.
    - A GPU driver with Vulkan 1.3, to run the GPU tests.

=== "Windows"

    - CMake 3.25 or newer, Ninja, and LLVM (clang-cl and clang-tidy).
    - The Vulkan SDK (for the Vulkan loader, and the validation layer in validation builds).
      The Vulkan headers are included as a git submodule.
    - The Windows SDK. CMake downloads the **Agility SDK** (the newer D3D12 runtime) at
      configure time, so you do not install it yourself
      ([P55](../design-notes/decisions.md#p55)).
    - A GPU driver with Vulkan 1.3 and D3D12 shader model 6.6, to run the GPU tests.

Configuring also downloads one pinned DirectX Shader Compiler (DXC) release to build the
test shaders ([P93](../design-notes/decisions.md#p93)). The DXC download and the Windows
Agility SDK download are each checked against a SHA-256 hash, so the first configure needs
network access.

## 2. Get the sources

The Vulkan function loader `volk` ([P89](../design-notes/decisions.md#p89)) and the other
third-party dependencies (`Vulkan-Headers`, `SPIRV-Reflect`, and `glfw`) are git
submodules:

```text
git clone --recursive <repository URL>
```

In an existing clone, fetch them with `git submodule update --init --recursive`. Configuring
stops with an error telling you which submodule is missing if any have not been fetched.

## 3. Configure and build with a preset

The presets in `CMakePresets.json` hold every setting, so one name is enough. Each preset
builds into `build/<preset>`.

=== "Linux"

    ```text
    cmake --preset clang-debug
    cmake --build --preset clang-debug
    ```

=== "Windows"

    ```text
    cmake --preset clangcl-debug
    cmake --build --preset clangcl-debug
    ```

Run these from a terminal where clang-cl is on the `PATH` (on Windows, a Visual Studio
developer prompt works).

| Preset (Linux / Windows) | Build type | Validation | Sanitizers | Tests |
|---|---|---|---|---|
| `clang-debug` / `clangcl-debug` | Debug | on | on | yes |
| `clang-release` / `clangcl-release` | Release | off | on | no |
| `clang-bench` / `clangcl-bench` | Release | off | **off** | yes |

- **Validation** (`EQUINE_VALIDATION`) turns on the native validation layers and RI's own
  checks; see [Validation](../concepts/validation.md).
- **Sanitizers** (AddressSanitizer and UndefinedBehaviorSanitizer) are on in every
  configuration except the `bench` presets, which exist only for measuring performance.

## 4. Run the tests

```text
ctest --preset clang-debug
```

On Windows, use `clangcl-debug` instead of `clang-debug`. The tests come in two groups:

- **GPU-free tests** (`ri.*`): test the error channel, validation checks, and DXIL parsing.
  They run anywhere, including machines without a GPU.
- **GPU tests** (`vk.*`, `d3d12.*`, `sample.compute_readback.*`): run the backend tests
  and sample on your real GPU. They carry the `gpu` label, so you can skip them with:

```text
ctest --preset clang-debug -LE gpu
```

Some tests abort on purpose (for example, to check what an error message looks like). They
still pass because CTest checks the message they print.

## 5. Use RI in your own code

Link the backend library and include one header:

```cmake
target_link_libraries(my_app PRIVATE EquineVulkanBackend)   # or EquineD3D12Backend
```

```cpp
--8<-- "snippets/ri/device.cpp:create-device"
```

`<RI/RI.hpp>` makes `RI::` name the backend you linked ([P90](../design-notes/decisions.md#p90)).
Code that should run on both backends is compiled twice, once per backend, in separate targets
([P83](../design-notes/decisions.md#p83)). A D3D12 executable also exports the Agility SDK
symbols and deploys its runtime; see [Use RI in your project](use-in-your-project.md) for
the full subproject setup and [D3D12 device creation](../native/d3d12/device-creation.md)
for the exports.

## Optional: compile the documentation snippets

Every code example on this site is a complete source file under `docs/site/snippets/`. To
check that they all compile against your build:

```text
cmake --preset clang-debug -DEQUINE_BUILD_DOC_SNIPPETS=ON
cmake --build --preset clang-debug
```

The snippets are compiled, never run. D3D12 snippets are compiled only when the D3D12
backend is on (Windows).

<!-- internal -->
To build this site itself, see [Writing pages](../about/writing-pages.md).
<!-- /internal -->
