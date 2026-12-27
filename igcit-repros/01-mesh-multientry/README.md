# 01 — Multi-entry MeshEXT + Fragment SPIR-V crash in `igc-default64.dll`

Creating a `VK_EXT_mesh_shader` graphics pipeline from a single SPIR-V module containing both a `MeshEXT` entry point (`meshMain`) and a `Fragment` entry point (`fragmentMain`) triggers an access violation in `igc_default64!OpenVulkanCompiler+0x135910` (`mov rdx, qword ptr [rax+18h]` with `rax=0`). Compiling the exact same source into two single-entry SPIR-V modules succeeds with 0 validation issues.

## Build (x64 Native Tools Command Prompt, `VULKAN_SDK` set)

```powershell
# Compile shaders with Slang v2026.22.1
slangc mesh_triangle.slang -target spirv -profile spirv_1_6 -capability spvMeshShadingEXT -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -o mesh_combined.spv
slangc mesh_triangle.slang -target spirv -profile spirv_1_6 -capability spvMeshShadingEXT -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -entry meshMain -o mesh_only.spv
slangc mesh_triangle.slang -target spirv -profile spirv_1_6 -capability spvMeshShadingEXT -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -entry fragmentMain -o frag_only.spv

# Validate all modules
spirv-val --target-env vulkan1.4 mesh_combined.spv
spirv-val --target-env vulkan1.4 mesh_only.spv
spirv-val --target-env vulkan1.4 frag_only.spv

# Build host app
cl /nologo /std:c++20 /EHsc /W4 /WX /I"%VULKAN_SDK%\Include" repro_mesh.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
```

## Run

```powershell
$env:VK_LOADER_LAYERS_DISABLE = "~implicit~"
.\repro_mesh.exe --split mesh_only.spv frag_only.spv --validate
.\repro_mesh.exe --combined mesh_combined.spv
```

## Result on Intel Arc B580 (`32.0.101.9261`)

- `--split mesh_only.spv frag_only.spv --validate`: `VK_SUCCESS`, 0 validation issues, exit `0`.
- `--combined mesh_combined.spv`: access violation (`0xC0000005`, exit `-1073741819`) at `igc_default64!OpenVulkanCompiler+0x135910`.

See `run.log` and `mesh_combined.spvasm`.
