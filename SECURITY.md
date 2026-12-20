# Security Policy

## Supported versions

SysMonitor Ultimate is developed from the `main` branch. Security fixes are applied there; there are no long-term release branches at this time.

## Reporting a vulnerability

Please report security issues **privately** through GitHub Security Advisories ("Report a vulnerability") on the repository rather than opening a public issue.

Include:

- A short description of the issue and its impact.
- Steps to reproduce or a proof of concept.
- Affected component (for example, ETW trace handling, PresentMon invocation, history database, settings parsing).
- Version or commit hash and Windows version, if relevant.

We aim to acknowledge security reports within 48 hours and to provide an initial assessment or remediation plan as soon as practical.

Please allow reasonable time for a response before public disclosure.

## Scope and privacy notes

- SysMonitor Ultimate runs locally and does not send telemetry or make outbound network connections. Its "Network" page reads local adapter counters only.
- Application data (`settings.json`, `history.sqlite`, captures, reports, `ui-errors.log`) is stored under `%LOCALAPPDATA%\SysMonitorUltimate`.
- Reports filter common identifiers, command fields and event messages. They can still contain machine-specific inventory and installed software names, so review reports before sharing them.
- Optional ETW system tracing and some WMI/event channels may require elevated privileges. The app requests `asInvoker`; elevation is only needed for features that Windows requires it for.
- `tools/bootstrap.ps1` downloads upstream dependencies pinned to specific commits/versions into ignored local folders. Review scripts before running them on untrusted machines.
- Vendor SDK binaries are not committed to this repository. Report issues in third-party components to their respective vendors.
- Release archives may be unsigned unless a certificate is configured. Verify downloads against the published `.sha256` checksum; Windows SmartScreen may warn about unsigned builds.
