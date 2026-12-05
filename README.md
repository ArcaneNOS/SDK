# Arcane SDK

Arcane SDK provides the runtime and game features for the 32-bit Windows NosTale client. The client adapter supplies events to the runtime. Features turn those events into typed snapshots for the UI and add-ons.

## Code layout

| Crate | Responsibility |
| --- | --- |
| `arcane-sdk-data` | Portable game models and parsers for battle-pass progress, community quests, raid-box drops, rankings, and appearance settings. |
| `arcane-sdk-runtime` | TOML configuration, feature lifecycle, event delivery, timers, logging, and service registration. |
| `arcane-sdk-features` | Game features, raid lists, battle-pass text rendering, and Discord presence. |
| `arcane-sdk-addons-example` | The ranked widget and motion-emote add-on. |
| `arcane-sdk-bindings`, `arcane-sdk-dll`, `arcane-sdk-security` | The existing Windows client adapter, DLL entry points, and security implementation. |

Game data and presentation code can use `arcane-sdk-data` directly. The runtime and feature crates re-export the types used by existing callers.

## Development

Use the Rust toolchain in `rust-toolchain.toml`. From the workspace root, check the portable library with `cargo check --locked -p arcane-sdk-data`. To compile-check the runtime and game features for the client, use a Windows installation with the MSVC x86 tools.

```powershell
cargo check --locked --target i686-pc-windows-msvc -p arcane-sdk-runtime -p arcane-sdk-features -p arcane-sdk-addons-example
```

The native distribution also requires the stock splash resource at `vendor/stock/EWSF.EWS`. Packaging produces `dist/EWSF.EWS` and `dist/arcane_sdk_dll.dll`.

The SDK configuration and feature catalogs live in `config/`. The build embeds the INI files for role colors, wing styles, mission descriptions, and motion-emote definitions. [Example configuration](config/arcane-sdk.example.toml) · [License](LICENSE)
