---
symbols: [RI::cmdSetRootData, RI::kMaxRootDataSize]
---

# RI::cmdSetRootData

## What it does

`RI::cmdSetRootData(cmd, data)` sets the current pipeline's [root data](../concepts/root-data.md):
a small struct of values (such as descriptor heap slots and constants) that the shader
declares with `EQ_ROOT_DATA` and that subsequent dispatches and draws read. The bytes are
copied into the command list immediately, so you can modify or destroy the source data right
after the call.

The core function `RI::cmdSetRootData` takes raw bytes (`std::span<const std::byte>`). The
typed helper [`RI::Helpers::cmdSetRootData(cmd, value)`](../helpers/typed-commands.md) takes
a trivially copyable value (not a pointer or `std::span`), forwards `sizeof(value)` bytes, and
checks at compile time that its size is a multiple of 4 and at most `RI::kMaxRootDataSize`
(256 bytes) ([P107](../design-notes/decisions.md#p107)). To pass a struct to
`RI::cmdSetRootData` directly, view its bytes with `std::as_bytes(std::span(&value, 1))`.

## Signature

--8<-- "generated/signatures/RI.cmdSetRootData.md"

## Example

The struct mirrors the shader's declaration:

```hlsl
--8<-- "snippets/hlsl/doc_compute.hlsl:root-data"
```

```cpp
--8<-- "snippets/ri/compute.cpp:root-struct"
```

```cpp
--8<-- "snippets/ri/compute.cpp:set-state"
```

## The same in native code

=== "RI"

    ```cpp
    --8<-- "snippets/ri/compute.cpp:set-state"
    ```

=== "Vulkan"

    ```cpp
    --8<-- "snippets/vulkan/compute.cpp:root-data"
    ```

    What to watch for: push constants are set with a pipeline layout and stage flags that
    must match the layout's push-constant range. RI's ranges use `VK_SHADER_STAGE_ALL`.

=== "D3D12"

    ```cpp
    --8<-- "snippets/d3d12/compute.cpp:root-data"
    ```

    What to watch for: root constants are counted in 32-bit values, and parameter 0 is the
    one RI's root signatures reserve for root data.

## Rules and errors

- Call `cmdSetRootData` after [`cmdSetPipeline`](cmdSetPipeline.md), because the data belongs
  to the current pipeline. Set it again after switching pipelines.
- In validation builds, `data.size()` must equal the current pipeline's `pipeline.rootDataSize`.
  A mismatch is reported as a programmer error (for example,
  `programmer error: root data is 8 bytes, but the pipeline's shader declares 20 bytes`).
  Calling `cmdSetRootData` when the shader declares no root data (`pipeline.rootDataSize == 0`),
  or before any pipeline is set, is also a programmer error.
- Keep the C++ struct members in the same order and layout as the HLSL struct; RI's shader
  compile rule (`equine_add_shaders`) uses D3D12's constant-buffer layout on both backends
  ([P54](../design-notes/decisions.md#p54)).

## Related decisions

- [P45](../design-notes/decisions.md#p45): `EQ_ROOT_DATA`.
- [P44](../design-notes/decisions.md#p44): the size is the shader's.
- [P24](../design-notes/decisions.md#p24): checked against reflection under validation.
- [P94](../design-notes/decisions.md#p94): root data in Milestone 2.
- [P107](../design-notes/decisions.md#p107): bytes in core, typed values in helpers; `kMaxRootDataSize`.
