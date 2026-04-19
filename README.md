# Arcane SDK

Rust-first refactor of the Arcane NosTale SDK.

## Current Architecture

The workspace now builds around four layers:

1. `crates/arcane-sdk-dll`
   Native `x86` shim plus the Rust `cdylib` host that keeps the injected DLL contract (`ShowNostaleSplash`, `FreeNostaleSplash`).
2. `crates/arcane-sdk-bindings`
   Unsafe client boundary, manifest loading, executable verification, and ported layout validation.
3. `crates/arcane-sdk-runtime`
   Safe runtime with `SdkAppBuilder`, `Feature`, `GameContext`, `PacketBus`, `SchedulerHandle`, typed TOML config, and service registration.
4. First-party feature/addon crates
   `arcane-sdk-features`, `arcane-sdk-addons-example`, and `arcane-sdk-security`.

The SDK now treats the Rust workspace plus checked-in metadata under `metadata/` as the source of truth. The old `ClientModding/` tree is no longer required for the default build or manifest tooling.

## Client Contract

- Target: `i686-pc-windows-msvc`
- Current embedded fallback build: `NostaleClientX.exe` version `0.9.3.3251`
- Embedded manifest: [manifests/nostaleclientx-0.9.3.3251.toml](manifests/nostaleclientx-0.9.3.3251.toml)
- SHA-256:
  `6F54E2B1FDBDFC820C8888BB7B148EF1E4C7C3D6673027986AF92E33350D3110`

At runtime the SDK now prefers an on-disk `manifests/client.toml` next to the client and only falls back to the embedded manifest if no local manifest exists.

## Build

Default Rust build:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1
```

That script:

- locates the Visual Studio developer command prompt
- builds `arcane-sdk-dll` for `i686-pc-windows-msvc`
- copies the resulting DLL to `dist\EWSF.EWS`

## Test

Run the workspace tests inside an MSVC developer environment:

```powershell
$vsDevCmd = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat'
cmd /c "`"$vsDevCmd`" -arch=x86 -host_arch=x64 && cd /d $PWD && cargo test --workspace --target i686-pc-windows-msvc"
```

Covered today:

- generated manifest parsing
- ported layout validation against the generated manifest
- packet header parsing and replay fixture parsing
- config builder behavior

## Manifest Generation

Regenerate the live-client manifest with:

```powershell
python .\scripts\generate_client_manifest.py `
  --client-exe C:\Arcane\NostaleClientX.exe `
  --file-version 0.9.3.3251 `
  --output .\manifests\nostaleclientx-0.9.3.3251.toml
```

Or refresh the active local manifest for the currently launched wrapper/client:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\refresh-client-manifest.ps1 `
  -ClientExe C:\Arcane\localhost.exe `
  -DeployToClient
```

That generates `manifests/client.toml` in the repo and deploys it to `C:\Arcane\manifests\client.toml`.

The generator consumes:

- `scripts/pattern_mapping.json`
- `metadata/pattern_registry.json`
- `metadata/layouts.json`

## Config

Sample runtime config:

- [config/arcane-sdk.example.toml](config/arcane-sdk.example.toml)

The runtime looks for `config/arcane-sdk.toml` first. If `client.manifest_path` is set it uses that file; otherwise it prefers `manifests/client.toml` next to the client and only then falls back to the embedded manifest.

Auxiliary metadata/config paths used by the Rust port:

- [metadata/pattern_registry.json](metadata/pattern_registry.json)
- [metadata/layouts.json](metadata/layouts.json)
- [config/RoleColorConfig.ini](config/RoleColorConfig.ini)
