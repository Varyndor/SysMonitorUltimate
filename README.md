# SysMonitor Ultimate

**English** | [Türkçe](README.tr.md)

A native, portable Windows system monitor built with **C++23**, **WinUI 3** and **Windows App SDK**. It brings live telemetry, hardware inventory, process inspection, sensor statistics, SQLite history, event log reading, ETW diagnostics and PresentMon frame analysis into one lightweight desktop application.

## Highlights

- **Live dashboard** — CPU, memory, GPU, storage, network, temperatures, clocks, power, voltages and fans in a single adaptive overview with clean axis scales, hover tooltips and toggleable legend series.
- **Sensors** — per-sensor instant, minimum, maximum and average values with history-aware cold-start feedback.
- **Processes** — sortable columns, filtering, system capacity percentages, async process icons with an LRU cache, context menu actions, and process details including modules and threads.
- **Connections** — IPv4/IPv6 TCP and UDP endpoints resolved to their owning process; click a row to open process details.
- **Storage** — physical disk activity, IOPS, latency, queue depth and NVMe SMART health data.
- **Network** — physical adapter throughput, link speed, totals and packet errors.
- **Hardware & Windows inventory** — WMI, CPUID, SMBIOS, registry, Task Scheduler, Windows Update history, display configuration, firewall, Secure Boot, volumes, applications and services.
- **Events** — System and Application event log entries with readable messages, severity and time-range filters, plus "Load more".
- **Alerts** — CPU/RAM/Disk thresholds with 10-second sustained-exceedance detection, 5-point recovery hysteresis, and tray notifications.
- **History & reports** — SQLite WAL history (24 h raw samples, 30-day minute rollups, 365-day hourly rollups) and CSV / JSON / HTML report export.
- **ETW diagnostics** — optional system trace capture with circular 128 MiB ETL and per-PID network/disk summaries.
- **Frame analysis** — PresentMon capture for application/display FPS, P99 frame time, slowest 1% average and dropped frames.
- **Desktop integration** — compact mini mode, system tray summary tooltip, Mica/Acrylic backdrop where supported, light/dark themes, JSON settings and keyboard shortcuts (`Ctrl+F`, `F5`, `Space`, `Esc`).
- **Localization** — **English by default**, Turkish as the second language, switchable at runtime from Settings.

## Requirements

- Windows 10 x64 (version 1809 or later) or Windows 11 x64.
- For builds: Visual Studio 2022 (Build Tools or IDE) with the **Desktop development with C++** workload, MSVC v143, Windows SDK, CMake **3.25+**, Git and PowerShell.
- Optional runtime components:
  - **AMD Ryzen Master SDK** installed locally for Ryzen CPU sensors (never bundled; the bridge copies the required SDK DLLs from the local installation into the app data folder).
  - **NVML / Intel IGCL** headers are fetched during bootstrap for optional GPU telemetry; the corresponding vendor drivers must be present at runtime.
  - **ETW system trace** may require administrator privileges.

## Quick start (portable)

1. Download or build the portable `dist` folder.
2. Run `Start.bat` or `dist\SysMonitorUltimate.exe`.
3. Keep the runtime files next to `SysMonitorUltimate.exe`; the app-local Windows App SDK runtime and merged resource indexes (`resources.pri`, `SysMonitorUltimate.pri`) are required.

User data is stored only under `%LOCALAPPDATA%\SysMonitorUltimate` (`settings.json`, `history.sqlite`, `frames/`, `traces/`, `exports/`). The application does not send telemetry or make outbound network connections.

## Build from source

```powershell
.\tools\bootstrap.ps1
cmake --preset x64-release
cmake --build --preset x64-release
ctest --preset x64-release
.\tools\publish.ps1
```

`tools\bootstrap.ps1` restores the pinned packages in `winapp.yaml`, downloads optional vendor headers/tools (ADLX, Intel IGCL, NVML header, PresentMon), and prepares the app-local runtime with `tools\prepare-runtime.ps1`. If `.winapp` and `.tools` already exist, bootstrap can be skipped.

The build also produces `build\bin\Release\SysMonitorProbe.exe` for CLI sanity checks:

```powershell
.\build\bin\Release\SysMonitorProbe.exe
.\build\bin\Release\SysMonitorProbe.exe --inventory
.\build\bin\Release\SysMonitorProbe.exe --reports
.\build\bin\Release\SysMonitorTests.exe
```

Windowless runtime check of the portable build:

```powershell
Start-Process -FilePath .\dist\SysMonitorUltimate.exe -ArgumentList '--verify' -WindowStyle Hidden -Wait
Get-Content "$env:LOCALAPPDATA\SysMonitorUltimate\release-verification.txt"
```

## Language and settings

- **Default language:** English.
- **Second language:** Turkish (`Ayarlar → Dil → Türkçe` / `Settings → Language → Türkçe`).
- The preference is persisted as `"lang": "en"` or `"lang": "tr"` in `%LOCALAPPDATA%\SysMonitorUltimate\settings.json`.
- All application UI text goes through a localization layer. Some data values that originate from Windows itself (event log messages, WMI/provider values, device names) follow the Windows language or provider resources; event log messages fall back to the system locale when an English language resource is unavailable.

## Project layout

```text
src/
  core/        Metrics, monitor worker loop, SQLite history, ETW trace session
  ui/          WinUI 3 dashboard, theme, charts, table pool, localization, settings
  windows/     Collectors, WMI/inventory providers, sensors, details, PresentMon bridge
tests/         Core and fixture tests (73 checks)
tools/         Dependency bootstrap, runtime preparation, portable publish scripts
docs/          Development notes (English primary, Turkish secondary)
assets/        Application icon assets
CMakeLists.txt, CMakePresets.json, .clang-format, winapp.yaml
```

See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) for architecture, data sources and design notes (Türkçe: [docs/DEVELOPMENT.tr.md](docs/DEVELOPMENT.tr.md)).

## Known limitations

- Windows x64 only; Windows 11 and ARM64 were not fully validated.
- Vendor sensors depend on installed drivers/SDKs and access rights; unsupported metrics show a dash or provider status instead of a value.
- ETW diagnostics requires elevated privileges for system tracing; PresentMon is needed for frame analysis.
- Some Windows/provider strings remain in the Windows locale; full localization coverage is provided for the application UI and its own generated text.
- Frame capture results depend on the running game and present mode.

## Contributing, security and license

- [Contributing](CONTRIBUTING.md)
- [Security policy](SECURITY.md)
- [Changelog](CHANGELOG.md)
- [Third-party notices](THIRD_PARTY_NOTICES.md)
- [MIT License](LICENSE)

SysMonitor Ultimate is released under the MIT License. Vendor SDKs and tools are not redistributed in this repository; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
