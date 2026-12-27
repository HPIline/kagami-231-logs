# 04 — Dynamic `OpAccessChain` into non-zero-offset `PushConstant` array (`[unroll]` loop)

With a 136-byte push-constant struct inside a 256-byte range where `uint pyramid[3]` starts at byte offset 68 (and large `UPDATE_AFTER_BIND | PARTIALLY_BOUND | UPDATE_UNUSED_WHILE_PENDING` bindless arrays matching the engine layout), dynamically indexing `gParams.pyramid[uint(i)]` inside an `OpLoopMerge ... Unroll` loop fails on Intel Arc B580 (`32.0.101.9261`):

1. `pc_array_readback.slang` (no texture sampling): `readback[0..2]` (written inside the unrolled loop using dynamic `OpAccessChain` into `gParams.pyramid[uint(i)]`) remains untouched at its initial sentinel `0xCAFEBABE`, while `readback[3..5]` (constant indices `[0]`, `[1]`, `[2]`) reads `[1, 2, 3]`.
2. `pc_array_pass.slang` vs `pc_array_fail.slang` (bindless `Texture2D[]` sampling): constant-indexed selection completes with `VK_SUCCESS` and expected values (`[0x3CCCC000, 0x3D4CC000, 0x3D999000]`), while dynamic indexing returns `VK_ERROR_DEVICE_LOST`.

All three shaders pass `spirv-val --target-env vulkan1.4`, and all three runs report 0 Vulkan validation issues.

## Build (x64 Native Tools Command Prompt, `VULKAN_SDK` set)

```powershell
slangc pc_array_readback.slang -target spirv -profile spirv_1_6 -capability spvImageQuery -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -o pc_array_readback.spv
slangc pc_array_pass.slang -target spirv -profile spirv_1_6 -capability spvImageQuery -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -o pc_array_pass.spv
slangc pc_array_fail.slang -target spirv -profile spirv_1_6 -capability spvImageQuery -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -o pc_array_fail.spv
spirv-val --target-env vulkan1.4 pc_array_readback.spv
spirv-val --target-env vulkan1.4 pc_array_pass.spv
spirv-val --target-env vulkan1.4 pc_array_fail.spv
cl /nologo /std:c++20 /EHsc /W4 /WX /I"%VULKAN_SDK%\Include" repro_pc_array.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
```

## Run

```powershell
$env:VK_LOADER_LAYERS_DISABLE = "~implicit~"
# Safe readback test (no GPU reset)
.\repro_pc_array.exe pc_array_readback.spv --validate
# Control sampling test
.\repro_pc_array.exe pc_array_pass.spv --validate
# Triggers VK_ERROR_DEVICE_LOST
.\repro_pc_array.exe pc_array_fail.spv --validate
```

## Result on Intel Arc B580 (`32.0.101.9261`)

- `pc_array_readback.spv`: `VK_SUCCESS`, 0 validation issues, `readback[0..2] = [0xCAFEBABE, 0xCAFEBABE, 0xCAFEBABE]`, `readback[3..5] = [0x00000001, 0x00000002, 0x00000003]`.
- `pc_array_pass.spv`: `VK_SUCCESS`, 0 validation issues, `readback[0..2] = [0x3CCCC000, 0x3D4CC000, 0x3D999000]`, `readback[3..5] = [0x00000001, 0x00000002, 0x00000003]`.
- `pc_array_fail.spv`: `VK_ERROR_DEVICE_LOST` (`-4`), 0 validation issues.

See `run.log`, `pc_array_readback.spvasm`, `pc_array_pass.spvasm`, and `pc_array_fail.spvasm`.
