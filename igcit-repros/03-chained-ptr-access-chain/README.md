# 03 — Chained `PhysicalStorageBuffer` `OpPtrAccessChain` crash in `vkCreateComputePipelines`

Computing a hoisted `Sample* dst = gParams.samples + kBaseOffset + thread * kStride;` outside a loop and indexing `dst[i]` across multiple `continue` branches inside the loop produces chained `OpPtrAccessChain` instructions on `PhysicalStorageBuffer`, which crashes `igc_default64!getJITVersion+0x8428e0` (`mov qword ptr [rax], rdx` with `rax=0`) inside `vkCreateComputePipelines`. Indexing directly from `gParams.samples[sampleBase + i]` passes with 0 validation issues.

## Build (x64 Native Tools Command Prompt, `VULKAN_SDK` set)

```powershell
slangc chained_ptr_crash.slang -target spirv -profile spirv_1_6 -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -o chained_ptr_crash.spv
slangc chained_ptr_pass.slang -target spirv -profile spirv_1_6 -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -o chained_ptr_pass.spv
spirv-val --target-env vulkan1.4 chained_ptr_crash.spv
spirv-val --target-env vulkan1.4 chained_ptr_pass.spv
cl /nologo /std:c++20 /EHsc /W4 /WX /I"%VULKAN_SDK%\Include" repro_compute_compile.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
```

## Run

```powershell
$env:VK_LOADER_LAYERS_DISABLE = "~implicit~"
.\repro_compute_compile.exe chained_ptr_pass.spv main --validate
.\repro_compute_compile.exe chained_ptr_crash.spv main
```

## Result on Intel Arc B580 (`32.0.101.9261`)

- `chained_ptr_pass.spv`: `VK_SUCCESS`, 0 validation issues, exit `0`.
- `chained_ptr_crash.spv`: access violation (`0xC0000005`, exit `-1073741819`) at `igc_default64!getJITVersion+0x8428e0`.

See `run.log`, `chained_ptr_crash.spvasm`, and `chained_ptr_pass.spvasm`.
