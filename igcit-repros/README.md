# Intel Arc B580 Vulkan 1.4 Standalone Reproducers

Four minimal standalone Vulkan 1.4 reproducers isolated while testing an open-source renderer on Intel Arc B580 Graphics (driver `32.0.101.9261`). Every shader passes `spirv-val --target-env vulkan1.4`, and every control/safe run reports 0 Vulkan validation issues.

## Shared Test Environment

- CPU: Intel(R) Core(TM) Ultra 7 270K Plus
- RAM: 48 GB
- Discrete GPU: Intel(R) Arc(TM) B580 Graphics (`vendorID 0x8086`, `deviceID 0xE20B`, Vulkan API `1.4.364`, driver `32.0.101.9261`, date `2026-11-27`, Conformance `1.4.2.0`)
- Integrated GPU: Intel(R) Graphics (`vendorID 0x8086`, `deviceID 0x7D67`, driver `32.0.101.9261`)
- OS: Windows 11 Pro 26H2 (Build `10.0.26300`)
- Toolchain: Vulkan SDK `1.4.363.1`, Slang `v2026.22.1`, MSVC `19.44` (VS 2022 BuildTools)
- Full `vulkaninfo`: [`../vulkaninfo-full.txt`](../vulkaninfo-full.txt)

## Reproducers

| Folder | Symptom | Control |
| --- | --- | --- |
| `01-mesh-multientry/` | Access violation in `igc_default64!OpenVulkanCompiler+0x135910` creating a `VK_EXT_mesh_shader` pipeline from a combined `MeshEXT` + `Fragment` module | Same source compiled as two single-entry modules passes |
| `02-rayquery-as-slot/` | `RayQuery` misses on non-zero elements (`[1]`, `[2]`) when `VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT` is set on `VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR` array | `flags=0` and `PARTIALLY_BOUND`-only hit on all slots; `slot[0]` and device address always hit |
| `03-chained-ptr-access-chain/` | Access violation in `igc_default64!getJITVersion+0x8428e0` in `vkCreateComputePipelines` on chained `PhysicalStorageBuffer` `OpPtrAccessChain` across a loop | Indexing directly from push-constant root pointer passes |
| `04-push-constant-array-device-lost/` | Dynamic `OpAccessChain` into a non-zero-offset (`68`) `PushConstant` `uint[3]` inside an `[unroll]` loop leaves readback sentinel `0xCAFEBABE` untouched and causes `VK_ERROR_DEVICE_LOST` when feeding bindless `Texture2D[]` | Constant-indexed selection `[0..2]` passes with expected readback |
