# GPU-free unit tests. These link only EquineRI (no backend, no device) so they
# run in any configuration, including CI machines without a GPU.

add_executable(EquineRITests
    "${CMAKE_CURRENT_SOURCE_DIR}/TestMain.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ErrorTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/ValidationTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/DxilTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/AbiTests.cpp"
)
target_include_directories(EquineRITests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(EquineRITests PRIVATE EquineRI)
equine_copy_sanitizer_runtime(EquineRITests)

# One CTest entry per test case so failures are reported individually.
set(EQUINE_RI_TEST_NAMES
    abi.tag_follows_sdk
    error.category_names
    error.report_prints_and_aborts
    validation.tracker_alive_then_destroyed
    validation.tracker_rejects_never_created
    validation.tracker_rejects_other_device
    validation.macro_evaluates_only_when_on
    validation.texture_and_rendering_checks
    validation.stage_link
    validation.graphics_stages
    validation.texture_shapes
    validation.viewport_and_scissor
    validation.rendering_without_attachments
    validation.query_nesting
    validation.int64_atomics
    validation.untyped_pointers
    validation.barycentrics
    validation.compute_derivatives
    validation.tracker_across_threads
    validation.buffer_view_size
    validation.group_counts
    validation.graph_inputs
    validation.constant_buffers
    validation.device_thread
    validation.tracker_names
    validation.small_write
    validation.copy_region
    validation.clear_range
    dxil.fill_heap_and_root_data
    dxil.root_data_4_bytes
    dxil.root_data_64_bytes
    dxil.root_data_with_arrays
    dxil.int64_atomics
    dxil.declared_bindings
    dxil.constant_buffer_slots
    dxil.constant_buffer_past_slot_7_is_error
    dxil.sampler_heap_only
    dxil.space999_other_register_is_error
    dxil.space999_second_resource_is_error
    dxil.newer_psv_layout
    dxil.oldest_psv_layout_numthreads_from_metadata
    dxil.empty_input
    dxil.not_a_container
    dxil.truncated_container
    dxil.missing_parts
    dxil.truncated_bitcode
    dxil.corrupted_bitcode
    dxil.corrupted_container
    dxil.garbage_bitcode
    dxil.signatures
    dxil.pipeline_stages
)
if (EQUINE_VALIDATION)
    list(APPEND EQUINE_RI_TEST_NAMES validation.macro_reports_failure)
endif()

foreach(test_name IN LISTS EQUINE_RI_TEST_NAMES)
    add_test(NAME "ri.${test_name}" COMMAND EquineRITests "${test_name}")
endforeach()

# Cases that abort by design catch SIGABRT and exit cleanly; they pass only if
# the expected message was printed.
set_tests_properties(ri.error.report_prints_and_aborts PROPERTIES
    PASS_REGULAR_EXPRESSION "\\[EquineRI\\] unsupported: mesh shaders are not available\n  at .*ErrorTests\\.cpp:[0-9]+"
)
if (EQUINE_VALIDATION)
    set_tests_properties(ri.validation.macro_reports_failure PROPERTIES
        PASS_REGULAR_EXPRESSION "\\[EquineRI\\] programmer error: slot 3 is still in use\n  at .*ValidationTests\\.cpp:[0-9]+"
    )
endif()

# Guard against a test case existing in source but never registered above.
list(LENGTH EQUINE_RI_TEST_NAMES EQUINE_RI_TEST_COUNT)
add_test(NAME ri.registry_matches COMMAND EquineRITests --expect-count ${EQUINE_RI_TEST_COUNT})


# Portable GPU tests (tests/gpu/), compiled into each backend's GPU test
# executable and registered as "<prefix>.<case>".
set(EQUINE_GPU_SHARED_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/gpu/ComputeTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpu/TextureTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpu/SwapchainTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpu/RayTracingTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpu/HelperTests.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gpu/ThreadTests.cpp"
)
set(EQUINE_GPU_SHARED_TEST_NAMES
    compute.buffer_compute_readback
    compute.command_list_reuse_and_timeline
    compute.memory_kinds
    compute.names_and_markers
    texture.create_and_views
    texture.render_then_sample
    texture.clear_load_op
    texture.depth_write_then_sample
    texture.read_only_depth_section
    texture.read_only_depth_section_sampling
    texture.msaa_render_then_sample
    texture.storage_write_then_sample
    texture.clear_commands
    texture.discard_after_aliasing
    texture.timestamps
    texture.copy_round_trip
    texture.copy_regions
    texture.copy_depth_upload
    texture.occlusion_and_statistics
    texture.indexed_draw_with_blending
    texture.barycentrics
    texture.vertex_id_excludes_offsets
    texture.instance_id_excludes_first_instance
    texture.start_locations_add_offsets_back
    texture.stencil_test
    texture.stencil_reference_command
    texture.mesh_shaders
    texture.mesh_statistics
    texture.mesh_per_primitive_inputs
    texture.resolve_color
    texture.resolve_depth
    texture.indirect_level1
    texture.indirect_level2
    raytracing.build_trace_update
    texture.samplers
    texture.stage_link
    texture.line_strip
    texture.wireframe
    texture.front_face_winding
    texture.wireframe_culls_back_faces
    texture.depth_bias
    texture.depth_clamp
    texture.geometry_shader
    texture.tessellation
    texture.cube_storage_then_sample
    texture.cube_layered_render
    texture.cube_upload_per_mip
    texture.layered_depth_instanced_gs
    texture.volume_copy_render_sample
    texture.viewport_and_scissor
    texture.rendering_without_attachments
    texture.rendering_desc_without_attachment_reports
    compute.int64_atomics
    compute.int64_raw_atomics
    compute.derivatives
    compute.signed_remainder
    helpers.allocators
    helpers.transfers
    helpers.frame_ring_and_profiler
    helpers.shader_compiler
    helpers.shader_link
    helpers.group_grid
    compute.clear_large_buffer
    compute.write_small_data
    compute.clear_buffer_range
    compute.names_at_creation
    threads.pipelines_on_other_threads
    threads.constant_buffer_pipelines_on_other_threads
    texture.unlisted_view_format_reports
    compute.constant_buffers
    compute.constant_buffers_level2
    texture.constant_buffer_shared_slot
    compute.constant_buffer_misaligned_reports
    compute.constant_buffer_budget_reports
)
if (WIN32)
    list(APPEND EQUINE_GPU_SHARED_TEST_NAMES window.swapchain window.resolve_into_screen_4x window.resolve_into_screen_8x window.copy_into_screen)
else()
    list(APPEND EQUINE_GPU_SHARED_TEST_NAMES window.swapchain_x11 window.swapchain_wayland window.resolve_into_screen_x11 window.resolve_into_screen_wayland
        window.copy_into_screen_x11 window.copy_into_screen_wayland)
endif()
set(EQUINE_GPU_SHARED_ABORT_TESTS
    "texture.unlisted_view_format_reports|programmer error: createView: format"
    "texture.rendering_desc_without_attachment_reports|programmer error: cmdBeginRendering: the RenderingDesc has no attachment"
    "compute.constant_buffer_misaligned_reports|programmer error: cmdSetConstantBuffer: slot 0: offset 16 is not a multiple of 256"
    "compute.constant_buffer_budget_reports|unsupported: createComputePipeline: the shader's root data is 256 bytes and it declares 1 constant buffers"
)
if (EQUINE_VALIDATION)
    list(APPEND EQUINE_GPU_SHARED_TEST_NAMES
        compute.root_data_size_mismatch_reports
        compute.pipeline_before_heap_reports
        compute.descriptor_slot_out_of_range_reports
        compute.buffer_used_after_destroy_reports
        compute.named_buffer_used_after_destroy_reports
        compute.unclosed_marker_reports
        texture.depth_write_in_read_only_section_reports
        texture.depth_write_without_test_in_read_only_section_reports
        texture.missing_discard_reports
        texture.read_only_depth_sampling_on_color_reports
        texture.copy_without_usage_reports
        texture.stage_link_mismatch_reports
        compute.too_many_groups_reports
        compute.small_write_too_large_reports
        threads.call_from_other_thread_reports
        compute.constant_buffer_forgotten_reports
    )
    list(APPEND EQUINE_GPU_SHARED_ABORT_TESTS
        "compute.root_data_size_mismatch_reports|programmer error: root data is 8 bytes, but the pipeline's shader declares 20 bytes"
        "compute.pipeline_before_heap_reports|programmer error: cmdSetPipeline: set a descriptor heap with cmdSetHeap first"
        "compute.descriptor_slot_out_of_range_reports|programmer error: slot 8 is outside the resource heap"
        "compute.buffer_used_after_destroy_reports|programmer error: this buffer was destroyed"
        "compute.named_buffer_used_after_destroy_reports|programmer error: this buffer 'particles' was destroyed"
        "compute.unclosed_marker_reports|programmer error: cmdEnd: 1 marker region(s) left open"
        "texture.depth_write_in_read_only_section_reports|programmer error: cmdSetPipeline: the pipeline writes depth"
        "texture.depth_write_without_test_in_read_only_section_reports|programmer error: cmdSetPipeline: the pipeline writes depth"
        "texture.missing_discard_reports|programmer error: cmdBeginRendering: the texture was placed over memory"
        "texture.copy_without_usage_reports|programmer error: cmdCopyTextureToBuffer: the texture needs TextureUsage::eCopySrc"
        "texture.read_only_depth_sampling_on_color_reports|programmer error: createTexture: eReadOnlyDepthSampling needs a depth format"
        "texture.stage_link_mismatch_reports|programmer error: createGraphicsPipeline: the pixel shader reads NORMAL0 at"
        "compute.too_many_groups_reports|programmer error: cmdDispatch: 65536 x 1 x 1 groups"
        "compute.small_write_too_large_reports|programmer error: cmdWriteSmallData: 68 bytes is more than kMaxSmallWriteSize"
        "threads.call_from_other_thread_reports|programmer error: createCommandList: called from thread"
        "compute.constant_buffer_forgotten_reports|programmer error: cmdDispatch: constant buffer slot 0 is not set"
    )
endif()

# The shaders of the portable GPU tests.
function(equine_add_gpu_test_shaders exe)
    set(dir "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    equine_add_shaders(${exe} PROFILE cs_6_6 SOURCES "${dir}/fill.hlsl" "${dir}/read_texture.hlsl" "${dir}/write_storage.hlsl"
                       "${dir}/sample_texture.hlsl" "${dir}/sample_cube.hlsl" "${dir}/write_faces.hlsl"
                       "${dir}/read_volume.hlsl"
                       "${dir}/ray_query.hlsl" "${dir}/atomic64.hlsl" "${dir}/grid_count.hlsl" "${dir}/derivatives.hlsl" "${dir}/signed_remainder.hlsl"
                       "${dir}/constant_buffers.hlsl" "${dir}/constant_buffer_budget.hlsl" "${dir}/constant_buffer_bad.hlsl")
    equine_add_shaders(${exe} PROFILE vs_6_6 SOURCES "${dir}/fullscreen_vs.hlsl" "${dir}/link_vs.hlsl"
                       "${dir}/lines_vs.hlsl" "${dir}/triangle_vs.hlsl" "${dir}/point_vs.hlsl" "${dir}/patch_vs.hlsl"
                       "${dir}/storage_raster_vs.hlsl" "${dir}/instance_vs.hlsl" "${dir}/constant_buffer_vs.hlsl")
    # SV_StartVertexLocation and SV_StartInstanceLocation need shader model 6.8.
    equine_add_shaders(${exe} PROFILE vs_6_8 SOURCES "${dir}/start_location_vs.hlsl")
    equine_add_shaders(${exe} PROFILE ps_6_6 SOURCES "${dir}/solid_ps.hlsl" "${dir}/per_primitive_ps.hlsl" "${dir}/link_ps.hlsl" "${dir}/link_skip_ps.hlsl"
                       "${dir}/color_ps.hlsl" "${dir}/storage_raster_ps.hlsl" "${dir}/constant_buffer_ps.hlsl" "${dir}/barycentrics_ps.hlsl")
    equine_add_shaders(${exe} PROFILE gs_6_6 SOURCES "${dir}/fullscreen_gs.hlsl" "${dir}/layered_gs.hlsl"
                       "${dir}/layered_depth_gs.hlsl")
    equine_add_shaders(${exe} PROFILE hs_6_6 SOURCES "${dir}/patch_hs.hlsl")
    equine_add_shaders(${exe} PROFILE ds_6_6 SOURCES "${dir}/patch_ds.hlsl")
    equine_add_shaders(${exe} PROFILE ms_6_6 SOURCES "${dir}/fullscreen_ms.hlsl" "${dir}/fullscreen_payload_ms.hlsl"
        "${dir}/per_primitive_ms.hlsl")
    equine_add_shaders(${exe} PROFILE as_6_6 SOURCES "${dir}/fullscreen_as.hlsl")
    # RWByteAddressBuffer 64-bit atomics need a DXC with the SPIR-V fix (P121,
    # EQUINE_DXC_DIR); without one, compute.int64_raw_atomics skips.
    get_property(raw_int64_atomics GLOBAL PROPERTY EQUINE_DXC_SPIRV_RAW_INT64_ATOMICS)
    if (raw_int64_atomics)
        equine_add_shaders(${exe} PROFILE cs_6_6 SOURCES "${dir}/atomic64_raw.hlsl")
        target_compile_definitions(${exe} PRIVATE EQUINE_TEST_RAW_INT64_ATOMICS=1)
    endif()
endfunction()

# equine_add_gpu_tests(<exe> <prefix> <names...>): one CTest entry per case.
function(equine_add_gpu_tests exe prefix)
    set(names ${ARGN} ${EQUINE_GPU_SHARED_TEST_NAMES})
    foreach(name IN LISTS names)
        set(test "${prefix}.${name}")
        if (name MATCHES "^${prefix}\\.")
            set(test "${name}")
        endif()
        add_test(NAME "${test}" COMMAND ${exe} "${name}")
        set_tests_properties("${test}" PROPERTIES
            LABELS gpu
            TIMEOUT 120 # a GPU hang fails the test instead of blocking the run
            # Driver leaks only; see the file.
            ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/vulkan/lsan.supp:print_suppressions=0"
        )
    endforeach()
    foreach(entry IN LISTS EQUINE_GPU_SHARED_ABORT_TESTS)
        string(REPLACE "|" ";" parts "${entry}")
        list(GET parts 0 name)
        list(GET parts 1 message)
        string(REPLACE "(" "\\(" message "${message}")
        string(REPLACE ")" "\\)" message "${message}")
        set_tests_properties("${prefix}.${name}" PROPERTIES PASS_REGULAR_EXPRESSION "\\[EquineRI\\] ${message}")
    endforeach()
    list(LENGTH names count)
    add_test(NAME "${prefix}.registry_matches" COMMAND ${exe} --expect-count ${count})
endfunction()

# ── GPU tests ────────────────────────────────────────────────────────────────
# The swapchain tests open a window with GLFW, a test-only dependency (P109).
equine_add_glfw()
# Need a real GPU and driver; labelled "gpu" so `ctest -LE gpu` skips them.
if (TARGET EquineVulkanBackend)
    add_executable(EquineRIVulkanTests
        "${CMAKE_CURRENT_SOURCE_DIR}/TestMain.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/vulkan/DeviceTests.cpp"
        ${EQUINE_GPU_SHARED_SOURCES}
    )
    equine_add_gpu_test_shaders(EquineRIVulkanTests)
    equine_add_shaders(EquineRIVulkanTests PROFILE cs_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/root_arrays.hlsl")
    equine_add_shaders(EquineRIVulkanTests PROFILE cs_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/printf.hlsl")
    target_include_directories(EquineRIVulkanTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(EquineRIVulkanTests PRIVATE EquineVulkanBackend glfw EquineHelpersVulkan)
    equine_copy_sanitizer_runtime(EquineRIVulkanTests)

    set(EQUINE_VK_TEST_NAMES
        vk.list_gpus
        vk.create_destroy_device
        vk.two_devices
        vk.native_features_turn_on_robustness
        vk.native_extension_and_pnext
        vk.list_gpus_while_device_alive
        vk.unknown_gpu_reports
        vk.layout_modes
        vk.sampled_depth_resting_layout
        vk.native_section
        vk.constant_buffers_after_native
        vk.constant_buffer_bad_slot_reports
        vk.import_objects
        vk.work_graph_unsupported_reports
    )
    # The Windows loader (1.4.321) fails the whole instance with
    # VK_ERROR_OUT_OF_HOST_MEMORY when a VK_ADD_DRIVER_FILES driver cannot be
    # loaded (vulkaninfo too), so the premise holds only on Linux. The message
    # filter it checks is platform-independent.
    if (NOT WIN32)
        list(APPEND EQUINE_VK_TEST_NAMES vk.loader_errors_do_not_abort)
    endif()
    if (EQUINE_VALIDATION)
        list(APPEND EQUINE_VK_TEST_NAMES vk.shader_printf vk.root_data_layout_differs_reports
            vk.root_data_layout_of_other_front_ends_unchecked)
    endif()
    equine_add_gpu_tests(EquineRIVulkanTests vk ${EQUINE_VK_TEST_NAMES})
    if (EQUINE_VALIDATION)
        set_tests_properties(vk.shader_printf PROPERTIES PASS_REGULAR_EXPRESSION "EquineRI printf 42 0")
        set_tests_properties(vk.root_data_layout_differs_reports PROPERTIES PASS_REGULAR_EXPRESSION
            "\\[EquineRI\\] programmer error: createComputePipeline: .*root data member 'w' is at byte 4 on Vulkan but 16 on D3D12")
    endif()
    set_tests_properties(vk.constant_buffer_bad_slot_reports PROPERTIES
        PASS_REGULAR_EXPRESSION "\\[EquineRI\\] programmer error: createComputePipeline: compute shader: set 2 is reserved for EQ_CONSTANT_BUFFER"
    )
    set_tests_properties(vk.work_graph_unsupported_reports PROPERTIES
        PASS_REGULAR_EXPRESSION "\\[EquineRI\\] unsupported: createWorkGraph: work graphs are D3D12 only"
    )
    set_tests_properties(vk.unknown_gpu_reports PROPERTIES
        PASS_REGULAR_EXPRESSION "\\[EquineRI\\] programmer error: the GPU 'Nonexistent GPU' is not available"
    )
    if (NOT WIN32)
        # A driver manifest whose library does not exist.
        set(EQUINE_MISSING_VULKAN_DRIVER "equine_missing_vulkan_driver${CMAKE_SHARED_LIBRARY_SUFFIX}")
        configure_file(vulkan/broken_icd.json.in "${CMAKE_CURRENT_BINARY_DIR}/broken_icd.json" @ONLY)
        set_tests_properties(vk.loader_errors_do_not_abort PROPERTIES
            ENVIRONMENT "VK_ADD_DRIVER_FILES=${CMAKE_CURRENT_BINARY_DIR}/broken_icd.json;LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/vulkan/lsan.supp:print_suppressions=0"
        )
    endif()
endif()

if (TARGET EquineD3D12Backend)
    add_executable(EquineRID3D12Tests
        "${CMAKE_CURRENT_SOURCE_DIR}/TestMain.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/d3d12/AgilityExports.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/d3d12/DeviceTests.cpp"
        ${EQUINE_GPU_SHARED_SOURCES}
    )
    equine_add_gpu_test_shaders(EquineRID3D12Tests)
    equine_add_shaders(EquineRID3D12Tests PROFILE lib_6_8 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/work_graph.hlsl")
    target_include_directories(EquineRID3D12Tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(EquineRID3D12Tests PRIVATE EquineD3D12Backend glfw EquineHelpersD3D12)
    equine_copy_sanitizer_runtime(EquineRID3D12Tests)
    equine_deploy_agility_sdk(EquineRID3D12Tests)

    set(EQUINE_D3D12_TEST_NAMES
        d3d12.list_gpus
        d3d12.create_destroy_device
        d3d12.agility_sdk_loaded
        d3d12.two_devices
        d3d12.native_hook_runs_before_creation
        d3d12.list_gpus_while_device_alive
        d3d12.unknown_gpu_reports
        d3d12.native_section
        d3d12.import_objects
        d3d12.work_graph
        d3d12.work_graph_input_limits
        d3d12.work_graph_input_limits_reports
    )
    equine_add_gpu_tests(EquineRID3D12Tests d3d12 ${EQUINE_D3D12_TEST_NAMES})
    set_tests_properties(d3d12.unknown_gpu_reports PROPERTIES
        PASS_REGULAR_EXPRESSION "\\[EquineRI\\] programmer error: the GPU 'Nonexistent GPU' is not available"
    )
    # Which refusal depends on the SDK and the GPU (P111).
    set_tests_properties(d3d12.work_graph_input_limits_reports PROPERTIES
        PASS_REGULAR_EXPRESSION "\\[EquineRI\\] (unsupported: createWorkGraph: maxInputRecords and maxNodeInputs need an Agility SDK preview|programmer error: cmdDispatchGraph: 2 records, but the graph was created with maxInputRecords = 1|unsupported: createWorkGraph: this GPU has no work graphs)"
    )
endif()

# ── Backend conformance (P83) ────────────────────────────────────────────────
# The same source, compiled against each backend; building it is the test.
foreach(backend IN ITEMS Vulkan D3D12)
    if (TARGET Equine${backend}Backend)
        add_library(EquineConformance${backend} OBJECT "${CMAKE_CURRENT_SOURCE_DIR}/conformance/Conformance.cpp")
        target_link_libraries(EquineConformance${backend} PRIVATE Equine${backend}Backend)
    endif()
endforeach()

# ── Test shaders (P93) ───────────────────────────────────────────────────────
equine_add_shaders(EquineRITests PROFILE cs_6_6 SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/fill.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/root4.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/root64.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/root_arrays.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/declared.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/sampler_heap.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/misuse_b1.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/misuse_extra.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/atomic64.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/constant_buffers.hlsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders/constant_buffer_bad.hlsl"
)
equine_add_shaders(EquineRITests PROFILE vs_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/link_vs.hlsl")
equine_add_shaders(EquineRITests PROFILE ps_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/link_skip_ps.hlsl")
equine_add_shaders(EquineRITests PROFILE hs_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/patch_hs.hlsl")
equine_add_shaders(EquineRITests PROFILE ds_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/patch_ds.hlsl")
equine_add_shaders(EquineRITests PROFILE gs_6_6 SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/shaders/layered_gs.hlsl")
