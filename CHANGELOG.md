# Changelog

## [0.1.0] - 2026-12-20

### Fixed

- History database schema is normalized (`metrics` table + integer `metric_id`, `WITHOUT ROWID` samples/rollups) with automatic migration of existing databases; sensor history is sampled every 30 seconds instead of 5 seconds; history clearing and retention use incremental vacuum.
- Virtual/filter network adapters are excluded when a physical adapter is present; GPU usage is aggregated as the maximum across engines instead of summing engines.
- CSV export neutralizes formula injection (`=`, `+`, `-`, `@`, tab, CR) and embedded line breaks; sensitive inventory fields are filtered from CSV/JSON/HTML exports.
- ETL, frame CSV and export files are retained with bounded policies; ETL traces no longer capture process command lines; Ryzen bridge restricts inherited handles, verifies copied DLL contents and uses a separate stderr; bootstrap downloads are SHA-256 pinned.
- UI lifecycle and stability fixes: owned process map, thread-safe localization state, shared worker ownership and orderly shutdown, SEH guard around sensor/driver calls, PDH error visibility, COM initialization balance, STA-safe inventory discovery, RAII WLAN buffers, typed event variant reads, aligned processor topology parsing.
- Performance: cached theme filter queries, diagnostics change detection, partial process sorting, cached DXGI adapters, shared snapshot process/connection vectors, swprintf number formatting, static Ryzen labels, ADLX support cache, resolved NVML/IGCL function table, deferred chart redraw and segment reclamation.
- UX/accessibility: high-DPI geometry persistence and `WM_DPICHANGED`, automation names/IDs/live region, loading and empty states, settings save error reporting and debounce, capture start feedback, live frame target list, tray restore maximized state, stricter event time filter and more robust JSON settings parsing.
- Hardware inventory expanded: SMBIOS parser now decodes BIOS/system/board/chassis/CPU/cache/slot/memory/port/OEM/battery/probe/cooling/power-supply/TPM records with additional fields; WMI inventory adds system product UUID, enclosure, memory array, cache memory, PCIe slots, USB controllers, printers, keyboards, pointing devices, optical drives, logical disks, partitions, hotfixes, TPM/WMI probes/fans and many more fields.
- Live telemetry additions: per-process TCP receive/transmit rates (ESTATS, shown as TCP ↓/TCP ↑ columns), page file usage, processor queue, C1/C2/C3 times, TCP retransmit/segment/connection counters, thermal-zone PDH readings, live Wi-Fi signal/link speed/channel, live battery charge/remaining time, and processor topology details.
- Turkish terminology corrected: "İzlek" (thread) replaced with "İş parçacığı"; per-logical-processor readings are labeled "Mantıksal işlemci N" (English "Logical processor N") instead of "Thread N".
- Infrastructure: CI runs `--verify`, version consistency check, build hardening flags, JUnit test output, CodeQL/Dependabot/dependency review workflows, pure-library test target, unique export filenames, linear P99 interpolation and documentation corrections.
- Final release audit: preserve legacy raw/minute/hourly history during migration, recover failed history writes, filter device and network identifiers from reports, keep frame capture targets stable as processes change, safely finish diagnostics on window close, restore compressed NVML archives on Windows, and align CI with Visual Studio 2022.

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
- 105 checks registered across the core and pure CTest targets, covering metrics, history migration and export, settings, localization and monitor concurrency.

### Build, packaging and tooling

- CMake presets and `.clang-format` configuration.
- Bootstrap/prepare-runtime/publish scripts for app-local Windows App SDK runtime and portable output.
- `tools/publish.ps1` now produces a clean `dist/` folder with `Start.bat` and creates `artifacts/SysMonitorUltimate-0.1.0-win-x64-portable.zip` plus `.sha256`; optional Authenticode signing hooks.
- Tag-driven `Portable release` GitHub Actions workflow for `v*` tags.
- Optional Inno Setup 6 installer script (`tools/installer.iss`, `tools/build-installer.ps1`).
- Version metadata aligned to `0.1.0` / `0.1.0.0` with Windows `VERSIONINFO` resource.
- English and Turkish documentation and public repository metadata.
