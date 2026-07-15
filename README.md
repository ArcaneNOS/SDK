# Arcane SDK

Arcane SDK is a native C++20 SDK for the Arcane NosTale client. The supported
implementation is split into three small Windows components:

- `EWSF.EWS`: a minimal x86 loader that preserves the stock splash ABI.
- `arcane_sdk_dll.dll`: the x86 in-process agent that owns verified hooks,
  native UI access, packet interception, and bounded state snapshots.
- `arcane-sdk-host.exe`: the x64 out-of-process host that owns configuration,
  feature models, packet routing, and UI command construction.

The agent and host communicate through an owner-only local named pipe. Native
patches are tied to the exact client contract in `manifests/client.toml` and
`sdk-v2/contracts/`; an unknown client build fails closed before hooks are
installed.

## Repository layout

- `sdk-v2/include/`: shared contracts, ownership helpers, IPC, UI components,
  and fixed-capacity wire structures.
- `sdk-v2/src/agent/`: x86 in-process agent and native hooks.
- `sdk-v2/src/host/`: x64 host and feature models.
- `sdk-v2/src/loader/`: legacy `EWSF.EWS` export-compatible loader.
- `sdk-v2/tests/`: focused contract and state tests.
- `sdk-v2/contracts/`: feature parity ledger and Ghidra-verified client
  evidence.
- `config/`: runtime TOML configuration and retained client assets.
- `manifests/`: exact supported-client identity and symbol contract.
- `scripts/`: build, deployment, inspection, manifest, and client-asset tools.
- `vendor/stock/EWSF.EWS`: stock splash module packaged beside the loader.

The previous Rust workspace has been removed. Rust, Cargo, .NET, and managed
runtimes are not required by the SDK or its production package.

## Requirements

- Windows
- Visual Studio 2022 Build Tools with x86 and x64 MSVC toolchains
- CMake 3.28 or newer
- Python 3
- PowerShell

## Build

Build both architectures and package the targeted payload:

```powershell
.\scripts\build-v2.ps1 `
  -Configuration Release `
  -ClientExe C:\ArcaneLocalhost\Arcane.exe `
  -OutputDirectory dist-v2-localhost
```

The build verifies the executable version, size, and SHA-256 against
`manifests/client.toml`, regenerates the C++ client contract, enables MSVC
hardening, and produces:

- `EWSF.EWS`
- `EWSF.stock`
- `arcane_sdk_dll.dll`
- `arcane-sdk-host.exe`
- `arcane-sdk.toml`
- `MotionEmoteConfig.ini`
- `sdk-v2-target.json`

## Deploy locally

The guarded deployment waits until the client and SDK host have exited, checks
the build fingerprint against the target client, copies each artifact
atomically, and verifies the destination hashes:

```powershell
.\scripts\deploy-v2-localhost-when-client-exits.ps1
```

The script defaults to `dist-v2-localhost` and `C:\ArcaneLocalhost`. Use its
parameters when targeting another local folder.

## Focused tests

Tests are opt-in and are intended for changes to the corresponding contract or
feature boundary:

```powershell
cmake -S sdk-v2 -B sdk-v2\build-focused -G "Visual Studio 17 2022" -A Win32 `
  -DARCANE_BUILD_FOCUSED_TESTS=ON
cmake --build sdk-v2\build-focused --config Release --target <test-target>
```

Do not enable a native patch for a new client build until its instruction
boundary and ABI are re-established and recorded in `sdk-v2/contracts/`.

## License

MIT. See `LICENSE`.
