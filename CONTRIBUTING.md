# Contributing

Thanks for considering a contribution to SysMonitor Ultimate.

## Language

- **English is the primary project language** for code, comments, commit messages, documentation and issues.
- Turkish translations are maintained in `README.tr.md` and `docs/DEVELOPMENT.tr.md`; Turkish issues/PR descriptions are welcome, but please include an English summary where practical.

## Development setup

1. Install Visual Studio 2022 (or Build Tools) with the Desktop development with C++ workload, Windows SDK, CMake 3.25+ and Git.
2. Bootstrap dependencies:
   ```powershell
   .\tools\bootstrap.ps1
   ```
3. Configure, build and test:
   ```powershell
   cmake --preset x64-release
   cmake --build --preset x64-release
   ctest --preset x64-release
   ```
4. Optional portable output:
   ```powershell
   .\tools\publish.ps1
   ```

If a build fails during runtime preparation, re-run `tools/prepare-runtime.ps1` (or bootstrap) after removing only the generated `.winapp/` folder.

## Code guidelines

- Target C++23 and keep the existing module boundaries (`core`, `windows`, `ui`).
- Follow `.clang-format` (Microsoft base, 4 spaces, 110 columns). Keep lines readable even where an existing file has dense legacy code.
- Do not rename internal metric keys/entity labels that are used by history lookups unless you also provide a migration path for existing `history.sqlite` data.
- Keep UI work off worker threads. Publish immutable snapshots from `Monitor`; update WinUI controls only on the UI dispatcher.
- Avoid adding blocking I/O or expensive allocations to timer/UI update paths; reuse `TablePool` rows and chart visuals where possible.
- New user-facing UI text must go through `Localizer::T` or the existing `Text`/`Button` helper path, with both English and Turkish entries. English is the default language.
- Never commit generated folders (`.winapp/`, `.tools/`, `build/`, `dist/`), local settings, SQLite history, logs, screenshots containing personal desktop content, or vendor SDK binaries.

## Tests

- Add or update checks in `tests/core_tests.cpp` for logic changes, especially metrics, settings parsing/validation, localization rules, history/export behavior and problem reproduction cases.
- Run `ctest --preset x64-release` before opening a pull request and mention the result.

## Releases and packaging

- Keep the version aligned in `CMakeLists.txt`, `app.manifest` and `src/app.rc`.
- `tools/publish.ps1` creates the portable ZIP and `.sha256` under `artifacts/`. `tools/build-installer.ps1` optionally creates an Inno Setup installer when Inno Setup 6 is installed.
- Code signing is optional and driven by `SYSMON_CERT_THUMBPRINT` / `SYSMON_SIGNTOOL`; never commit certificates, PFX files or passwords.
- Release tags use the `v*` form (for example `v0.1.0`) and trigger `.github/workflows/release.yml`.

## Pull requests

- Keep changes focused and describe the behavior change, testing performed and any platform/provider assumptions.
- Include screenshots or a short recording for visual/UI changes; avoid capturing personal desktop content or running games.
- Update `README.md` / `README.tr.md` or `docs/` if behavior, build steps or settings change.

## Reporting issues

Use the issue templates under `.github/ISSUE_TEMPLATE/`. Include Windows version, GPU/driver vendor, build type (Release/Debug) and whether optional SDKs (Ryzen Master, PresentMon) are installed. Do not attach full process lists, local user paths or event logs that may contain personal data; redact where needed.
