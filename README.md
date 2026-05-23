# Arcane SDK

Arcane SDK is a Rust workspace for building a Windows `i686-pc-windows-msvc` payload that keeps the legacy `EWSF.EWS` DLL contract (`ShowNostaleSplash`, `FreeNostaleSplash`) while moving runtime orchestration, manifest validation, feature logic, and most hook management into Rust.

The workspace verifies the target client against a generated manifest, installs native hooks, and runs an event-driven runtime for first-party features and addons. The default build outputs are `dist\EWSF.EWS` and `dist\arcane_sdk_dll.dll`; the first keeps the legacy client entry contract, and the second stays loaded as the per-process SDK runtime.

## Workspace Layout

- `crates/arcane-sdk-dll`
  - Injected `cdylib` host plus native bridge and shim code.
  - Embeds `manifests/client.toml` as the fallback manifest at build time.
  - Patches [`config/splash.png`](config/splash.png) into the vendored stock splash module used during startup.
- `crates/arcane-sdk-bindings`
  - Unsafe client boundary for manifest loading, executable verification, trampoline installation, layout validation, and UI patch bindings.
- `crates/arcane-sdk-runtime`
  - Safe runtime primitives such as `SdkAppBuilder`, config loading, feature lifecycle, packet dispatch, scheduling, and service registration.
- `crates/arcane-sdk-features`
  - First-party feature implementations for character, connection, map, game-file, UI, Discord, battle pass, and raid-list state.
- `crates/arcane-sdk-addons-example`
  - Example addons for the ranked widget and motion-emote workflow.
- `crates/arcane-sdk-security`
  - Optional text-section integrity checks and transport crypto support.
- `metadata/`
  - Checked-in layout and pattern metadata used by manifest tooling and runtime validation.
- `manifests/`
  - Active client manifest used by tests and embedded fallback builds. In the current repo state this is [`manifests/client.toml`](manifests/client.toml).
- `config/`
  - Example SDK config, INI assets, and the splash image patched into the stock splash module.
- `scripts/`
  - Build, deploy, manifest refresh, and research helpers.
- `ghidra_mission/`
  - Reverse-engineering notes that support the checked-in metadata.

## Requirements

- Windows
- Rust stable with the `i686-pc-windows-msvc` target enabled
- Visual Studio 2022 Build Tools with the x86/x64 MSVC C++ toolchain component
- PowerShell
- Python 3 for manifest generation and refresh scripts

The helper scripts assume an Arcane deployment rooted at `C:\Arcane`. Adjust paths if your deployment lives elsewhere.

## Quick Start

The checked-in example config is already set up for a wrapper named `localhost.exe`. If you are targeting another executable, change `client.expected_executable_name` before deploying it.

1. Create the runtime config next to the deployed payload:

```powershell
New-Item -ItemType Directory -Force C:\Arcane\config | Out-Null
Copy-Item .\config\arcane-sdk.example.toml C:\Arcane\config\arcane-sdk.toml
```

2. Refresh the active manifest from the client you are launching:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\refresh-client-manifest.ps1 `
  -ClientExe C:\Arcane\localhost.exe `
  -DeployToClient
```

That updates the repo copy at `manifests\client.toml` and deploys the same manifest to `C:\Arcane\manifests\client.toml`.

3. Build the payload:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1
```

4. Deploy after the client exits:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\deploy-arcane-sdk-when-client-exits.ps1
```

After a successful build, the main artifacts are `dist\EWSF.EWS` and `dist\arcane_sdk_dll.dll`. The deployment script copies both payloads into `C:\Arcane\`.

## Build

Recommended build command:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1
```

That script:

- locates `VsDevCmd.bat` with `vswhere`
- builds `arcane-sdk-dll` for `i686-pc-windows-msvc`
- verifies the produced DLL is large enough to be a valid payload
- copies `target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll` to `dist\EWSF.EWS` and `dist\arcane_sdk_dll.dll`

If you prefer invoking Cargo directly, run it inside an MSVC developer shell:

```powershell
cargo build -p arcane-sdk-dll --release --target i686-pc-windows-msvc
```

## Test

Run the workspace tests inside an x86 MSVC developer environment:

```powershell
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsDevCmd = & $vswhere -latest -products * `
  -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
  -find 'Common7\Tools\VsDevCmd.bat'
cmd /c "`"$vsDevCmd`" -arch=x86 -host_arch=x64 && cd /d $PWD && cargo test --workspace --target i686-pc-windows-msvc"
```

The current test suite covers:

- manifest loading and layout validation against [`manifests/client.toml`](manifests/client.toml)
- packet replay fixtures and example addon state updates
- feature and catalog behavior
- runtime config and INI parsing
- transport crypto and integrity helper logic

## Configuration

At runtime the DLL looks for `config\arcane-sdk.toml` next to the deployed module. If no config file exists, the runtime falls back to built-in defaults.

Important details:

- Relative paths in config are resolved from the deployed module directory, not from the repository root.
- The code default for `client.expected_executable_name` is `NostaleClientX.exe`.
- The example file [`config/arcane-sdk.example.toml`](config/arcane-sdk.example.toml) overrides that to `localhost.exe`.
- Default log output is `dist\arcane-sdk.log` relative to the deployed module directory.
- Bootstrap diagnostics are written next to the module as `arcane-sdk.bootstrap.log`.

Manifest resolution order:

1. `client.manifest_path` from `config\arcane-sdk.toml`, if set
2. `manifests\client.toml` next to the deployed module
3. the embedded copy of [`manifests/client.toml`](manifests/client.toml) that was compiled into `arcane-sdk-dll`

Feature toggles live under `[features.*]`, example addons under `[addons.*]`, and optional integrity verification under `[security]`.

## Manifest Workflow

The checked-in manifest is the source of truth for tests and the build-time embedded fallback.

To regenerate it explicitly:

```powershell
python .\scripts\generate_client_manifest.py `
  --repo-root . `
  --client-exe C:\Arcane\localhost.exe `
  --file-version <FILE_VERSION> `
  --output .\manifests\client.toml
```

In practice, the easier path is the refresh wrapper:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\refresh-client-manifest.ps1 `
  -ClientExe C:\Arcane\localhost.exe `
  -DeployToClient
```

The manifest generator is stdlib-only Python and consumes:

- [`metadata/pattern_registry.json`](metadata/pattern_registry.json)
- [`metadata/layouts.json`](metadata/layouts.json)
- [`scripts/pattern_mapping.json`](scripts/pattern_mapping.json)

## Runtime Notes

- `ARCANE_SKIP_TRANSPORT=1` disables the Rust transport crypto hook installation.
- `ARCANE_ENABLE_CONSOLE=1` enables the native shim console output.
- [`scripts/deploy-ewsf-when-client-exits.ps1`](scripts/deploy-ewsf-when-client-exits.ps1) is available if you only want to wait for the client to exit and then replace `EWSF.EWS` plus the backend runtime DLL.
- The stock splash shown during startup is loaded from a temporary module built from `vendor/stock/EWSF.EWS` with [`config/splash.png`](config/splash.png) patched into it at build time.

## License

MIT. See [`LICENSE`](LICENSE).
