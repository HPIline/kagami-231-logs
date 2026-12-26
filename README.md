# kagami-231-logs

Verification and diagnostic logs for `carrotciallo/kagami#231` (native Windows on Intel Arc B580).

## Environment
- OS: Windows 26H2 build `26300.10251`
- GPU: Intel(R) Arc(TM) B580 Graphics, driver `32.0.101.9261` (Vulkan reports `101.9261`)
- Vulkan SDK: `1.4.363.1`
- Toolchain: MSVC 19.44 / CMake 3.31.6 / Ninja 1.12.1

## Layout
- `round1/` — `vulkaninfo-full.txt`, `vulkaninfo-summary.txt`, OS and driver metadata.
- `round2/` — Round 2 build/test logs from `ec57795` (excluding `kagami-r2.bundle`).
- `round2-stack/` — `cdb` crash stack (`stack-mesh.log`) and per-case runs (`cases.log`).
- `diag231/` — `diag/b580-231` (`09aa6103`) build logs, `diag231.log` (8 requested cases), and `diag231-combined-check.log` (bonus control run of combined-module `mesh-shader triangle*`).

Paths containing the local Windows user directory (`C:\Users\<redacted>`) are scrubbed before upload.