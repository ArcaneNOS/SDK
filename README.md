# Arcane SDK

Arcane SDK provides the runtime and game features for the 32-bit Windows NosTale client. The client adapter supplies events to the runtime. Features turn those events into typed snapshots for the UI and add-ons.

## Repository layout

| Directory | Contents |
| --- | --- |
| [sdk/data](sdk/data) | Portable game models, packet parsers, and appearance catalogs. |
| [sdk/runtime](sdk/runtime) | Configuration, feature lifecycle, event delivery, timers, and logging. |
| [sdk/features](sdk/features) | Built-in game features and their registration. |
| [sdk/addons](sdk/addons) | The ranked widget and motion-emote add-on. |
| [client](client) | Windows bindings, DLL entry points, and security. |
| [config](config) | Runtime settings and artwork. |
| [manifests](manifests) and [metadata](metadata) | The client manifest and its source data. |
| [scripts](scripts) | Build, packaging, and maintenance tools. |

The INI catalogs live beside the code that embeds them. Edit role colors and wings in [appearance](sdk/data/src/appearance), mission text in [battle_pass](sdk/features/src/battle_pass), and emotes in [motion](sdk/addons/src/motion).

## Development

Use the Rust toolchain in `rust-toolchain.toml`. From the workspace root, check the portable library with `cargo check --locked -p arcane-sdk-data`. To compile-check the runtime and game features for the client, use a Windows installation with the MSVC x86 tools.

```powershell
cargo check --locked --target i686-pc-windows-msvc -p arcane-sdk-runtime -p arcane-sdk-features -p arcane-sdk-addons-example
```

The native distribution also requires the stock splash resource at `vendor/stock/EWSF.EWS`. Packaging produces `dist/EWSF.EWS` and `dist/arcane_sdk_dll.dll`.

[Example configuration](config/arcane-sdk.example.toml) · [License](LICENSE)
