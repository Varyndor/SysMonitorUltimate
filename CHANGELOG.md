# Changelog

## 0.1.0 — Initial public release

### Added

- Native C++23 / WinUI 3 desktop application with an adaptive overview, live charts, hover tooltips, series toggling and cold-start hints.
- System telemetry: CPU, memory, GPU (DXGI/PDH, optional AMD ADLX, NVIDIA NVML and Intel IGCL), storage/NVMe SMART, network and AMD Ryzen bridge.
- Process table with sortable headers, filtering, context menu actions, async LRU process icons and process details (modules/threads).
- Connection table with process name resolution and event log viewer with readable messages, severity/time-range filters and incremental loading.
- Hardware and Windows inventory: WMI, CPUID topology, SMBIOS, display configuration, power/Secure Boot, WLAN, tasks, updates, services, drivers, software, volumes and applications.
- Alerts with 10-second sustained threshold checks, recovery hysteresis and tray notifications.
- SQLite WAL history (raw/rollup/hourly), CSV/JSON/HTML export and safe history clearing with confirmation.
- ETW diagnostics and PresentMon frame analysis.
- Settings stored as validated JSON: language (English default, Turkish secondary), theme, sampling interval, thresholds, window geometry, mini-mode topmost and alert notifications.
- Keyboard shortcuts, compact mini mode, tray summary tooltip and Mica/Acrylic backdrop when supported.
- 73 core checks registered with CTest, covering metrics, history/export, settings and localization.

### Build, packaging and tooling

- CMake presets and `.clang-format` configuration.
- Bootstrap/prepare-runtime/publish scripts for app-local Windows App SDK runtime and portable output.
- `tools/publish.ps1` now produces a clean `dist/` folder with `Start.bat` and creates `artifacts/SysMonitorUltimate-0.1.0-win-x64-portable.zip` plus `.sha256`; optional Authenticode signing hooks.
- Tag-driven `Portable release` GitHub Actions workflow for `v*` tags.
- Optional Inno Setup 6 installer script (`tools/installer.iss`, `tools/build-installer.ps1`).
- Version metadata aligned to `0.1.0` / `0.1.0.0` with Windows `VERSIONINFO` resource.
- English and Turkish documentation and public repository metadata.
