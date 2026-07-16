# Arcane SDK

Native C++20 SDK for the Arcane NosTale client. The repository contains only
the supported implementation:

- `EWSF.EWS`: minimal x86 loader preserving the stock splash ABI.
- `arcane_sdk_dll.dll`: x86 in-process agent for verified hooks, native UI,
  packets, and bounded state snapshots.
- `arcane-sdk-host.exe`: isolated x64 host for configuration, feature models,
  packet routing, and UI commands.

The agent and host communicate through an owner-only local named pipe. An
unknown client executable fails closed before native hooks are installed.

## Layout

- `include/`: shared contracts, ownership helpers, IPC, and UI components.
- `src/agent/`: x86 in-process agent and native hooks.
- `src/host/`: x64 host and feature models.
- `src/loader/`: export-compatible `EWSF.EWS` loader.
- `tests/`: focused contract tests.
- `contracts/`: supported-client identity and verified hook evidence. These
  files are required to bind a build to the exact client executable.
- `tools/`: build-time client-contract generation.
- `config/`: the two runtime configuration files packaged with the SDK.
- `resources/EWSF.stock`: required stock splash module loaded by `EWSF.EWS`.

## Requirements

- Windows
- Visual Studio 2022 Build Tools with x86 and x64 MSVC toolchains
- CMake 3.28 or newer
- Python 3
- PowerShell

## Build

```powershell
.\build.ps1 `
  -Configuration Release `
  -ClientExe C:\ArcaneLocalhost\Arcane.exe `
  -OutputDirectory dist
```

The build verifies the executable against `contracts/client.toml`, regenerates
the C++ contract, builds both architectures, and packages:

- `EWSF.EWS`
- `EWSF.stock`
- `arcane_sdk_dll.dll`
- `arcane-sdk-host.exe`
- `arcane-sdk.toml`
- `MotionEmoteConfig.ini`
- `sdk-target.json`

## Deploy locally

```powershell
.\deploy-localhost.ps1
```

The deployment waits for the client and host to exit, verifies the target
client fingerprint, copies each artifact atomically to `C:\ArcaneLocalhost`,
and verifies destination hashes. Both source and target directories can be
overridden through script parameters.
## Crash diagnostics

Fatal failures in either the injected agent or the SDK host create two files
beside the SDK binaries:

- `arcane-sdk-crash.log`: readable exception, module/offset, memory-access,
  register, stack-candidate, client-fingerprint, and last-stage information.
- `arcane-sdk-crash-<timestamp>-p<pid>-t<tid>.dmp`: a Windows minidump for
  WinDbg or Visual Studio.

Keep the log and its matching dump when reporting a crash. Hook or pattern
validation failures that are rejected safely remain in `arcane-sdk-startup.log`.

When the launcher provides `ARCANE_CLIENT_LIFETIME_PIPE_NAME`, the injected
agent connects to that named pipe during startup and retains the handle for the
Arcane process lifetime. This keeps launcher process tracking, tray behavior,
and update finalization synchronized with the actual game lifetime.



## Focused tests

Tests are opt-in and should be built only for the changed contract:

```powershell
cmake -S . -B build-focused -G "Visual Studio 17 2022" -A Win32 `
  -DARCANE_BUILD_FOCUSED_TESTS=ON
cmake --build build-focused --config Release --target <test-target>
```

Do not enable a native patch for a new client build until its instruction
boundary and ABI are re-established in `contracts/`.

## License

MIT. See `LICENSE`.
