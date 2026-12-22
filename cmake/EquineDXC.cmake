# DXC for build-time shader compilation (CONTEXT.md P4, P93)
#
# One pinned DirectX Shader Compiler release, downloaded at configure time and
# verified by SHA-256, like the Agility SDK (P55). The release ships the DXIL
# signer (dxil.dll / libdxil.so), so DXIL compiled on any platform loads on
# D3D12. Used by tests and samples; RI itself consumes bytecode only (P29).
#
# Options:
#   EQUINE_DXC_DIR                                 - a DXC build's bin directory, used instead of the
#                                                    release's dxc (P121); empty by default
#
# Provides:
#   EQUINE_DXC_EXECUTABLE                          - the dxc executable
#   EQUINE_DXC_SPIRV_RAW_INT64_ATOMICS             - ON when that dxc compiles RWByteAddressBuffer
#                                                    64-bit atomics to SPIR-V (also a global property)
#   equine_add_shaders(<target> PROFILE <p> SOURCES <files...>)
#       compiles each file to <build>/shaders/<name>.spv and <name>.dxil, adds
#       them as dependencies of <target>, and defines EQUINE_SHADER_DIR on it.

include_guard(GLOBAL)

set(EQUINE_DXC_VERSION "v1.9.2609")
if (WIN32)
    set(EQUINE_DXC_ARCHIVE "dxc_2026_09_29.zip")
    set(EQUINE_DXC_SHA256 "ad31b1fc8443175d204f77a611fdb3ef2ec42759bdc2f1167368de24a4a7e7f1")
    set(EQUINE_DXC_RELATIVE_EXE "bin/x64/dxc.exe")
    set(EQUINE_DXC_RELATIVE_LIBRARY "bin/x64/dxcompiler.dll")
    set(EQUINE_DXC_RELATIVE_INCLUDE "inc")
elseif (CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    set(EQUINE_DXC_ARCHIVE "linux_dxc_2026_09_28.x86_x64.tar.gz")
    set(EQUINE_DXC_SHA256 "96faadc7f5c282d2ffda49804beb4c3ee38127bc252b723234e3c5cdf7aa39a1")
    set(EQUINE_DXC_RELATIVE_EXE "bin/dxc")
    set(EQUINE_DXC_RELATIVE_LIBRARY "lib/libdxcompiler.so")
    set(EQUINE_DXC_RELATIVE_INCLUDE "include/dxc")
else()
    message(FATAL_ERROR "No pinned DXC release for this host (${CMAKE_HOST_SYSTEM_NAME} ${CMAKE_HOST_SYSTEM_PROCESSOR}).")
endif()
set(EQUINE_DXC_URL
    "https://github.com/microsoft/DirectXShaderCompiler/releases/download/${EQUINE_DXC_VERSION}/${EQUINE_DXC_ARCHIVE}")
set(EQUINE_DXC_ROOT "${CMAKE_BINARY_DIR}/_deps/dxc-${EQUINE_DXC_VERSION}")
set(EQUINE_DXC_EXECUTABLE "${EQUINE_DXC_ROOT}/${EQUINE_DXC_RELATIVE_EXE}")
# The compiler library and its header, for the runtime shader-compilation helper (P29).
set(EQUINE_DXC_LIBRARY "${EQUINE_DXC_ROOT}/${EQUINE_DXC_RELATIVE_LIBRARY}")
set(EQUINE_DXC_INCLUDE_DIR "${EQUINE_DXC_ROOT}/${EQUINE_DXC_RELATIVE_INCLUDE}")

if (NOT EXISTS "${EQUINE_DXC_EXECUTABLE}")
    message(STATUS "Equine DXC: downloading ${EQUINE_DXC_VERSION}")
    set(EQUINE_DXC_PACKAGE "${EQUINE_DXC_ROOT}-${EQUINE_DXC_ARCHIVE}")
    file(DOWNLOAD "${EQUINE_DXC_URL}" "${EQUINE_DXC_PACKAGE}"
        EXPECTED_HASH SHA256=${EQUINE_DXC_SHA256}
        TLS_VERIFY ON
        STATUS EQUINE_DXC_DOWNLOAD_STATUS
    )
    list(GET EQUINE_DXC_DOWNLOAD_STATUS 0 EQUINE_DXC_DOWNLOAD_CODE)
    if (NOT EQUINE_DXC_DOWNLOAD_CODE EQUAL 0)
        message(FATAL_ERROR "Failed to download DXC ${EQUINE_DXC_VERSION}: ${EQUINE_DXC_DOWNLOAD_STATUS}")
    endif()
    file(ARCHIVE_EXTRACT INPUT "${EQUINE_DXC_PACKAGE}" DESTINATION "${EQUINE_DXC_ROOT}")
    file(REMOVE "${EQUINE_DXC_PACKAGE}")
    if (NOT EXISTS "${EQUINE_DXC_EXECUTABLE}")
        message(FATAL_ERROR "DXC extraction is missing '${EQUINE_DXC_EXECUTABLE}'. Delete '${EQUINE_DXC_ROOT}' and reconfigure.")
    endif()
endif()

# A DXC build used instead of the release's compiler (P121): the directory
# holding its dxc executable, for a fix no release has yet. Its dxc and
# dxcompiler are copied next to the release's DXIL signer, so DXIL still loads
# on D3D12 whatever signer the build has; the release's headers stay. Copied
# with configure_file, so rebuilding that DXC reconfigures and copies again.
# Shaders already compiled are not recompiled: delete <build>/shaders.
set(EQUINE_DXC_DIR "" CACHE PATH "Bin directory of a DXC build to use instead of the pinned release's dxc (P121)")
if (EQUINE_DXC_DIR)
    get_filename_component(dxc_dir "${EQUINE_DXC_DIR}" ABSOLUTE)
    get_filename_component(dxc_exe_name "${EQUINE_DXC_RELATIVE_EXE}" NAME)
    get_filename_component(dxc_library_name "${EQUINE_DXC_RELATIVE_LIBRARY}" NAME)
    get_filename_component(dxc_library_dir "${EQUINE_DXC_RELATIVE_LIBRARY}" DIRECTORY)
    get_filename_component(dxc_exe_dir "${EQUINE_DXC_RELATIVE_EXE}" DIRECTORY)
    if (WIN32)
        set(dxc_signer_name "dxil.dll")
        set(dxc_library_source "${dxc_dir}/${dxc_library_name}")
    else()
        # A Linux build puts the libraries in lib/, next to bin/.
        set(dxc_signer_name "libdxil.so")
        set(dxc_library_source "${dxc_dir}/../lib/${dxc_library_name}")
    endif()
    foreach(file IN ITEMS "${dxc_dir}/${dxc_exe_name}" "${dxc_library_source}")
        if (NOT EXISTS "${file}")
            message(FATAL_ERROR "EQUINE_DXC_DIR is '${EQUINE_DXC_DIR}', which lacks '${file}'. "
                                "Give the bin directory of a DXC build.")
        endif()
    endforeach()
    set(dxc_local "${CMAKE_BINARY_DIR}/_deps/dxc-local")
    configure_file("${dxc_dir}/${dxc_exe_name}" "${dxc_local}/${dxc_exe_dir}/${dxc_exe_name}" COPYONLY)
    configure_file("${dxc_library_source}" "${dxc_local}/${dxc_library_dir}/${dxc_library_name}" COPYONLY)
    configure_file("${EQUINE_DXC_ROOT}/${dxc_library_dir}/${dxc_signer_name}"
                   "${dxc_local}/${dxc_library_dir}/${dxc_signer_name}" COPYONLY)
    set(EQUINE_DXC_EXECUTABLE "${dxc_local}/${EQUINE_DXC_RELATIVE_EXE}")
    set(EQUINE_DXC_LIBRARY "${dxc_local}/${EQUINE_DXC_RELATIVE_LIBRARY}")
    message(STATUS "Equine DXC: the build in ${EQUINE_DXC_DIR}, with the signer of ${EQUINE_DXC_VERSION}, "
                   "at ${EQUINE_DXC_EXECUTABLE}")
else()
    message(STATUS "Equine DXC: ${EQUINE_DXC_VERSION} at ${EQUINE_DXC_EXECUTABLE}")
endif()

# Whether this DXC compiles RWByteAddressBuffer 64-bit atomics to SPIR-V (P121):
# 1.9.2609 does not (most methods fail; unsigned Min64/Max64 are truncated to 32
# bits, which this probe does not see). Tests use it to leave out their shader.
set(dxc_probe "${CMAKE_BINARY_DIR}/_deps/dxc_probe_raw_int64_atomics.hlsl")
file(WRITE "${dxc_probe}" "RWByteAddressBuffer b;\n[numthreads(1, 1, 1)] void main() { b.InterlockedAdd64(0, 1); }\n")
execute_process(
    COMMAND "${EQUINE_DXC_EXECUTABLE}" -T cs_6_6 -E main -spirv -fspv-target-env=vulkan1.3 "${dxc_probe}"
    RESULT_VARIABLE dxc_probe_result OUTPUT_QUIET ERROR_QUIET)
if (dxc_probe_result EQUAL 0)
    set(EQUINE_DXC_SPIRV_RAW_INT64_ATOMICS ON)
else()
    set(EQUINE_DXC_SPIRV_RAW_INT64_ATOMICS OFF)
endif()
set_property(GLOBAL PROPERTY EQUINE_DXC_SPIRV_RAW_INT64_ATOMICS ${EQUINE_DXC_SPIRV_RAW_INT64_ATOMICS})

set(EQUINE_SHADER_INCLUDE_DIR "${CMAKE_CURRENT_LIST_DIR}/../shaders")
# Variables exist only in the directory that include()s this file; the rule
# below may be called from anywhere (a parent project too), so it reads these.
set_property(GLOBAL PROPERTY EQUINE_DXC_EXECUTABLE "${EQUINE_DXC_EXECUTABLE}")
set_property(GLOBAL PROPERTY EQUINE_SHADER_INCLUDE_DIR "${EQUINE_SHADER_INCLUDE_DIR}")

# One rule for both backends (P54): DX buffer layout on SPIR-V too, so one C++
# mirror of root data fits both. Reflection is stripped from DXIL to prove RI
# does not need it (P67).
function(equine_add_shaders target)
    get_property(EQUINE_DXC_EXECUTABLE GLOBAL PROPERTY EQUINE_DXC_EXECUTABLE)
    get_property(EQUINE_SHADER_INCLUDE_DIR GLOBAL PROPERTY EQUINE_SHADER_INCLUDE_DIR)
    cmake_parse_arguments(ARG "" "PROFILE" "SOURCES" ${ARGN})
    if (NOT ARG_PROFILE OR NOT ARG_SOURCES)
        message(FATAL_ERROR "equine_add_shaders(<target> PROFILE <profile> SOURCES <files...>)")
    endif()
    # RI's own includes (<equine/root.hlsli>, <equine/grid.hlsli>, ...): any change rebuilds.
    file(GLOB equine_includes "${EQUINE_SHADER_INCLUDE_DIR}/equine/*.hlsli")
    set(out_dir "${CMAKE_BINARY_DIR}/shaders")
    foreach(source IN LISTS ARG_SOURCES)
        get_filename_component(source "${source}" ABSOLUTE)
        get_filename_component(name "${source}" NAME_WE)
        # One rule per shader, shared by every target that uses it. Outputs are
        # named after the file alone, so two sources with one name would share
        # them: the second would silently load the first's bytecode.
        set(shader_target "equine_shader_${name}")
        if (TARGET "${shader_target}")
            get_property(first_source TARGET "${shader_target}" PROPERTY EQUINE_SHADER_SOURCE)
            if (NOT first_source STREQUAL source)
                message(FATAL_ERROR "equine_add_shaders: two shaders named '${name}' (${first_source} and "
                                    "${source}); compiled shaders are named after the file, so rename one.")
            endif()
        endif()
        if (NOT TARGET "${shader_target}" AND ARG_PROFILE MATCHES "^lib_")
            # Libraries (work graphs, P50) are D3D12 only: DXIL, no entry point.
            add_custom_command(
                OUTPUT "${out_dir}/${name}.dxil"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${out_dir}"
                COMMAND "${EQUINE_DXC_EXECUTABLE}" -T ${ARG_PROFILE} -HV 2021 -I "${EQUINE_SHADER_INCLUDE_DIR}" -WX
                        -M -MF "${out_dir}/${name}.d" -Fo "${out_dir}/${name}.dxil" "${source}"
                COMMAND "${EQUINE_DXC_EXECUTABLE}" -T ${ARG_PROFILE} -HV 2021 -I "${EQUINE_SHADER_INCLUDE_DIR}" -WX
                        -Qstrip_reflect -Qstrip_debug -Fo "${out_dir}/${name}.dxil" "${source}"
                DEPENDS "${source}" ${equine_includes}
                DEPFILE "${out_dir}/${name}.d"
                COMMENT "Compiling ${name} (${ARG_PROFILE}) to DXIL"
                VERBATIM
            )
            add_custom_target("${shader_target}" DEPENDS "${out_dir}/${name}.dxil")
            set_property(TARGET "${shader_target}" PROPERTY EQUINE_SHADER_SOURCE "${source}")
        elseif (NOT TARGET "${shader_target}")
            set(common -T ${ARG_PROFILE} -E main -HV 2021 -I "${EQUINE_SHADER_INCLUDE_DIR}" -WX)
            # Samplers in their own set, so heaps of any size share one layout (P94);
            # SV_VertexID without the first vertex or vertex offset, SV_InstanceID
            # without the first instance, as D3D12 (P117); stage values numbered by
            # semantic name (P101 (5)); lanes rejoin as the source shows (P127).
            set(spirv_rules -fvk-bind-sampler-heap 0 1 -fvk-support-nonzero-base-vertex
                -fvk-support-nonzero-base-instance -fvk-stage-io-order=alpha
                -fspv-enable-maximal-reconvergence)
            # Every file the source includes, the user's too: DXC lists them
            # (-M -MF, which compiles nothing) once per output, since __spirv__
            # can change the includes, into one depfile naming the .spv.
            add_custom_command(
                OUTPUT "${out_dir}/${name}.spv" "${out_dir}/${name}.dxil"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${out_dir}"
                COMMAND "${EQUINE_DXC_EXECUTABLE}" ${common} -spirv -M -MF "${out_dir}/${name}.spv.d"
                        -Fo "${out_dir}/${name}.spv" "${source}"
                COMMAND "${EQUINE_DXC_EXECUTABLE}" ${common} -M -MF "${out_dir}/${name}.dxil.d"
                        -Fo "${out_dir}/${name}.spv" "${source}"
                COMMAND "${CMAKE_COMMAND}" -E cat "${out_dir}/${name}.spv.d" "${out_dir}/${name}.dxil.d" > "${out_dir}/${name}.d"
                COMMAND "${EQUINE_DXC_EXECUTABLE}" ${common} -spirv -fspv-target-env=vulkan1.3 -fvk-use-dx-layout
                        ${spirv_rules} -Fo "${out_dir}/${name}.spv" "${source}"
                COMMAND "${EQUINE_DXC_EXECUTABLE}" ${common} -Qstrip_reflect -Qstrip_debug
                        -Fo "${out_dir}/${name}.dxil" "${source}"
                DEPENDS "${source}" ${equine_includes}
                DEPFILE "${out_dir}/${name}.d"
                COMMENT "Compiling ${name} (${ARG_PROFILE}) to SPIR-V and DXIL"
                VERBATIM
            )
            add_custom_target("${shader_target}" DEPENDS "${out_dir}/${name}.spv" "${out_dir}/${name}.dxil")
            set_property(TARGET "${shader_target}" PROPERTY EQUINE_SHADER_SOURCE "${source}")
        endif()
        add_dependencies("${target}" "${shader_target}")
    endforeach()
    target_compile_definitions("${target}" PRIVATE "EQUINE_SHADER_DIR=\"${out_dir}\"")
endfunction()
