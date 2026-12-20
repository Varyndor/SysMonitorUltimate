# Third-Party Notices

SysMonitor Ultimate is licensed under the MIT License (see `LICENSE`). The repository does not redistribute vendor SDK binaries or third-party runtime images. Build and publishing scripts fetch pinned dependencies into ignored `.tools/`, `.winapp/` and `dist/` directories. Review the upstream license terms before redistributing any built package.

## Build-time dependencies fetched by `tools/bootstrap.ps1`

| Component | Source | Notes |
|---|---|---|
| Windows App SDK 2.7.2, C++/WinRT, WIL, Windows SDK packages | NuGet / Microsoft (`winapp.yaml`) | Restored by `winapp restore`; app-local runtime files are copied into `dist/` during local publishing. |
| WinApp CLI v0.8.0 | https://github.com/microsoft/winappCli | Build-time helper downloaded into `.tools/`. |
| AMD ADLX SDK | https://github.com/GPUOpen-LibrariesAndSDKs/ADLX | SDK source files (`ADLXHelper.cpp`, `WinAPIs.cpp`) are fetched into `.tools/adlx/` and compiled into the application binary; built release packages redistribute this compiled code. Check AMD's ADLX license before redistribution. |
| Intel Graphics Control Library headers | https://github.com/intel/drivers.gpu.control-library | Fetched into `.tools/igcl/` for optional Intel GPU telemetry. |
| NVIDIA NVML header | https://developer.nvidia.com/ | Header fetched into `.tools/nvml/`; NVIDIA software license applies. |
| Intel PresentMon 2.6.1 | https://github.com/GameTechDev/PresentMon | Executable and license fetched into `.tools/presentmon/`; `tools/publish.ps1` copies the license file into `dist/`. |

## Runtime dependencies

- **Windows App SDK / WinUI 3 runtime**: app-local runtime files are required next to `SysMonitorUltimate.exe`. Microsoft license terms apply.
- **MSVC runtime redistributable files**: copied by `tools/publish.ps1` from the installed Visual Studio redistribution directory when available.
- **SQLite (`winsqlite3`)**: provided by Windows.
- **AMD Ryzen Master SDK**: optional; never bundled. `RyzenBridge` looks for a local AMD Ryzen Master SDK installation and copies the required SDK DLLs into `%LOCALAPPDATA%\SysMonitorUltimate\RyzenBridge` at runtime only when present.
- **Vendor GPU libraries** (NVML / Intel IGCL): loaded only if present on the target system; optional telemetry is unavailable otherwise.

## Assets

- Application icon assets in `assets/` (`app.ico`, `app.png`) are part of this project.
- UI built with standard Windows controls and Segoe UI / Segoe MDL2 Assets system fonts.
