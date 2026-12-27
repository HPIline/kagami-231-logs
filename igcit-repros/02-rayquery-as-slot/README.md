# 02 — `RayQuery` misses on non-zero elements of `UPDATE_AFTER_BIND` TLAS descriptor array

All 16 elements of `gTlas[16]` (`VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR`) are populated with the exact same TLAS handle before command buffer recording. Tracing the same ray against `gTlas[0]`, `gTlas[1]`, `gTlas[2]`, and `RaytracingAccelerationStructure(gParams.tlasAddr)` shows that setting `VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT` causes non-zero array slots (`[1]`, `[2]`) to miss, while slot `[0]` and the device-address path always hit.

## Build (x64 Native Tools Command Prompt, `VULKAN_SDK` set)

```powershell
slangc ray_query_slot.slang -target spirv -profile spirv_1_6 -capability spvRayQueryKHR -fvk-use-scalar-layout -fvk-use-entrypoint-name -matrix-layout-row-major -o ray_query_slot.spv
spirv-val --target-env vulkan1.4 ray_query_slot.spv
cl /nologo /std:c++20 /EHsc /W4 /WX /I"%VULKAN_SDK%\Include" repro_as_slot.cpp /link /LIBPATH:"%VULKAN_SDK%\Lib" vulkan-1.lib
```

## Run

```powershell
$env:VK_LOADER_LAYERS_DISABLE = "~implicit~"
.\repro_as_slot.exe ray_query_slot.spv --validate
.\repro_as_slot.exe ray_query_slot.spv --validate --pb
.\repro_as_slot.exe ray_query_slot.spv --validate --uab
.\repro_as_slot.exe ray_query_slot.spv --validate --uab --pb
```

## Result on Intel Arc B580 (`32.0.101.9261`)

All four runs report 0 Vulkan validation issues.

| `UPDATE_AFTER_BIND` | `PARTIALLY_BOUND` | `slot[0]` | `slot[1]` | `slot[2]` | `deviceAddress` | Exit |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 0 | 1 (HIT) | 1 (HIT) | 1 (HIT) | 1 (HIT) | 0 |
| 0 | 1 | 1 (HIT) | 1 (HIT) | 1 (HIT) | 1 (HIT) | 0 |
| 1 | 0 | 1 (HIT) | 0 (MISS) | 0 (MISS) | 1 (HIT) | 1 |
| 1 | 1 | 1 (HIT) | 0 (MISS) | 0 (MISS) | 1 (HIT) | 1 |

See `run.log` and `ray_query_slot.spvasm`.
