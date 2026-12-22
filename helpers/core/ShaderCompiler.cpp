// Implements ShaderCompiler.hpp (P29, P41, P125): loads the DXC library at run time
// and compiles with RI's rule for the backend the helper is built against
// (the arguments of equine_add_shaders in cmake/EquineDXC.cmake).

#include <RI/Helpers/ShaderCompiler.hpp>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <dxcapi.h>

#include <format>

namespace RI::inline EQUINE_RI_ABI::Helpers {

namespace {

std::wstring wide(std::string_view text) { return {text.begin(), text.end()}; } // arguments are ASCII

void *loadLibrary(const char *path) {
#if defined(_WIN32)
    return LoadLibraryA(path);
#else
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

void *symbol(void *library, const char *name) {
#if defined(_WIN32)
    return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(library), name));
#else
    return dlsym(library, name);
#endif
}

template <typename T>
void releaseCom(void *&object) {
    if (object != nullptr) {
        static_cast<T *>(object)->Release();
        object = nullptr;
    }
}

template <typename Blob>
void copyBytes(Blob *blob, std::vector<std::byte> &out) {
    const auto *bytes = static_cast<const std::byte *>(blob->GetBufferPointer());
    out.assign(bytes, bytes + blob->GetBufferSize());
}

} // namespace

ShaderCompiler createShaderCompiler(const char *dxcLibrary) {
    const char *path = dxcLibrary != nullptr ? dxcLibrary : EQUINE_DXC_LIBRARY;
    ShaderCompiler compiler;
    compiler.internal.library = loadLibrary(path);
    if (compiler.internal.library == nullptr) {
        reportError(ErrorCategory::eUnsupported, std::format("Helpers::createShaderCompiler: cannot load {}", path));
    }
    const auto create = reinterpret_cast<DxcCreateInstanceProc>(symbol(compiler.internal.library, "DxcCreateInstance"));
    IDxcCompiler3 *dxc = nullptr;
    IDxcUtils *utils = nullptr;
    IDxcIncludeHandler *includes = nullptr;
    if (create == nullptr || FAILED(create(CLSID_DxcCompiler, IID_PPV_ARGS(&dxc))) ||
        FAILED(create(CLSID_DxcUtils, IID_PPV_ARGS(&utils))) || FAILED(utils->CreateDefaultIncludeHandler(&includes))) {
        reportError(ErrorCategory::eUnsupported,
                    std::format("Helpers::createShaderCompiler: {} is not a usable DXC library", path));
    }
    compiler.internal.compiler = dxc;
    compiler.internal.utils = utils;
    compiler.internal.includes = includes;
    return compiler;
}

void destroyShaderCompiler(ShaderCompiler &compiler) {
    releaseCom<IDxcIncludeHandler>(compiler.internal.includes);
    releaseCom<IDxcUtils>(compiler.internal.utils);
    releaseCom<IDxcCompiler3>(compiler.internal.compiler);
    // The library stays loaded: DXC keeps process-wide state.
    compiler = {};
}

CompiledShader compileShader(ShaderCompiler &compiler, const ShaderSource &source) {
    std::vector<std::wstring> args = {wide(source.name), L"-T", wide(source.profile), L"-HV", L"2021",
                                      L"-I", wide(EQUINE_SHADER_INCLUDE_DIR)};
    if (!source.profile.starts_with("lib_")) {
        args.insert(args.end(), {L"-E", wide(source.entry)});
    }
    for (const std::string &dir : source.includeDirectories) {
        args.insert(args.end(), {L"-I", wide(dir)});
    }
    for (const std::string &define : source.defines) {
        args.insert(args.end(), {L"-D", wide(define)});
    }
#if EQUINE_BACKEND_VULKAN
    // RI's rule (P93, P94, P117, P101 (5)): DX layout, samplers in their own
    // set, SV_VertexID without the first vertex or vertex offset, SV_InstanceID
    // without the first instance, stage values numbered by semantic name rather
    // than declaration order.
    args.insert(args.end(), {L"-spirv", L"-fspv-target-env=vulkan1.3", L"-fvk-use-dx-layout", L"-fvk-bind-sampler-heap",
                             L"0", L"1", L"-fvk-support-nonzero-base-vertex",
                             L"-fvk-support-nonzero-base-instance", L"-fvk-stage-io-order=alpha",
                             L"-fspv-enable-maximal-reconvergence"}); // P127
    // Vulkan pipelines look up "main" (P29): another entry keeps its HLSL name
    // in the source and is called "main" in the SPIR-V, as DXIL needs no name.
    if (!source.profile.starts_with("lib_") && source.entry != "main") {
        args.push_back(L"-fspv-entrypoint-name=main");
    }
#endif
    for (const std::string &argument : source.arguments) {
        args.push_back(wide(argument));
    }
    std::vector<LPCWSTR> pointers;
    for (const std::wstring &arg : args) {
        pointers.push_back(arg.c_str());
    }
    const DxcBuffer buffer{.Ptr = source.code.data(), .Size = source.code.size(), .Encoding = DXC_CP_UTF8};
    IDxcResult *result = nullptr;
    auto *dxc = static_cast<IDxcCompiler3 *>(compiler.internal.compiler);
    CompiledShader out;
    if (FAILED(dxc->Compile(&buffer, pointers.data(), static_cast<UINT32>(pointers.size()),
                            static_cast<IDxcIncludeHandler *>(compiler.internal.includes), IID_PPV_ARGS(&result)))) {
        out.messages = "DXC could not run";
        return out;
    }
    IDxcBlobUtf8 *errors = nullptr;
    if (SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr)) && errors != nullptr) {
        out.messages.assign(errors->GetStringPointer(), errors->GetStringLength());
        errors->Release();
    }
    HRESULT status = E_FAIL;
    result->GetStatus(&status);
    IDxcBlob *object = nullptr;
    if (SUCCEEDED(status) && SUCCEEDED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr)) &&
        object != nullptr) {
        copyBytes(object, out.bytecode);
        object->Release();
    }
    result->Release();
    return out;
}

CompiledShader linkShaders([[maybe_unused]] ShaderCompiler &compiler, [[maybe_unused]] const ShaderLink &link) {
    CompiledShader out;
#if EQUINE_BACKEND_VULKAN
    out.messages = "Helpers::linkShaders: DXC links DXIL libraries only, not SPIR-V";
#else
    // A linker keeps every library registered with it, so each link has its own.
    const auto create =
        reinterpret_cast<DxcCreateInstanceProc>(symbol(compiler.internal.library, "DxcCreateInstance"));
    IDxcLinker *linker = nullptr;
    if (FAILED(create(CLSID_DxcLinker, IID_PPV_ARGS(&linker)))) {
        out.messages = "DXC could not create its linker";
        return out;
    }
    auto *utils = static_cast<IDxcUtils *>(compiler.internal.utils);
    std::vector<std::wstring> names;
    for (size_t i = 0; i < link.libraries.size(); ++i) {
        names.push_back(std::format(L"library{}", i));
    }
    std::vector<LPCWSTR> pointers;
    std::vector<IDxcBlobEncoding *> blobs; // read by Link, so released after it
    bool registered = true;
    for (size_t i = 0; i < link.libraries.size() && registered; ++i) {
        IDxcBlobEncoding *blob = nullptr;
        registered = SUCCEEDED(utils->CreateBlobFromPinned(link.libraries[i].data(),
                                                           static_cast<UINT32>(link.libraries[i].size()), DXC_CP_ACP,
                                                           &blob));
        if (registered) {
            blobs.push_back(blob);
            registered = SUCCEEDED(linker->RegisterLibrary(names[i].c_str(), blob));
            pointers.push_back(names[i].c_str());
        }
    }
    IDxcOperationResult *result = nullptr;
    if (!registered) {
        out.messages = "DXC could not read a library to link";
    } else if (FAILED(linker->Link(wide(link.entry).c_str(), wide(link.profile).c_str(), pointers.data(),
                                   static_cast<UINT32>(pointers.size()), nullptr, 0, &result))) {
        out.messages = "DXC could not link";
    } else {
        IDxcBlobEncoding *errors = nullptr;
        if (SUCCEEDED(result->GetErrorBuffer(&errors)) && errors != nullptr) {
            const std::string_view text(static_cast<const char *>(errors->GetBufferPointer()), errors->GetBufferSize());
            out.messages = text.substr(0, text.find('\0'));
            errors->Release();
        }
        HRESULT status = E_FAIL;
        result->GetStatus(&status);
        IDxcBlob *object = nullptr;
        if (SUCCEEDED(status) && SUCCEEDED(result->GetResult(&object)) && object != nullptr) {
            copyBytes(object, out.bytecode);
            object->Release();
        } else if (out.messages.empty()) {
            out.messages = "DXC could not link, without a message";
        }
        result->Release();
    }
    linker->Release();
    for (IDxcBlobEncoding *blob : blobs) {
        blob->Release();
    }
#endif
    return out;
}

} // namespace RI::Helpers
