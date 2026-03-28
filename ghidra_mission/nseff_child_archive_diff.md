# NSeff child archive diff

Scope: exact portal-child archive linkage confirmed from `NostaleClientX.exe` on 2026-03-28.

This file records the correction to the older `NSmp` / `NSpp` guess and only keeps the links that are directly supported by the client code and the live `.NOS` data files.

## Confirmed correction

- The portal `NSeff` child render path does **not** use `raw_u32_08` or `raw_u32_0c` as direct `NSmp` / `NSpp` ids.
- For the family-0 portal children used by the standard portal effects, the render path reads the raw child record directly.
- The actual render-resource key is the **full dword at `child + 0x10`**.
- The dword at `child + 0x54` is used for timing / frame-selection math, not as the archive record id.

## Exact code path

Portal-family effects like `811`, `812`, `813`, `814`, `816`, `817`, `818`, `819`, and `832` are made of `family_u8_04 = 0`, `kind_u8_18 = 2` children, so they take the `0x00499B3C` / `0x00499CB8` constructor path selected by `0x0049CAA4`.

The proven render chain is:

- `0x0049CAA4`: choose the per-child constructor from `child + 0x04` and `child + 0x18`
- `0x004994A8`: later call `0x00498C14` with the saved raw child pointer in `eax`
- `0x00498C82`: call `0x00498434` with `edx = dword ptr [child + 0x54]`
- `0x00499098`: load `edx = dword ptr [child + 0x10]`
- `0x004990A1`: call `0x004881DC` with that dword as the render-resource key

So the two important raw child fields are:

- `child + 0x10`: render-resource key
- `child + 0x54`: timing / frame-selection input

## Geometry manager setup

The map geometry managers are built in `0x00489570`.

- `0x7802CC`: geometry manager created from `NStgData.NOS` with `NStpData.NOS` dependency
- `0x7802D0`: geometry manager created from `NStgeData.NOS` with `NStpeData.NOS` dependency when split mode is enabled
- `0x0078C464`: global pointer to the two-slot geometry-manager array

The `0x00498C14 -> 0x004990A1` portal render path uses:

- `mov eax, dword ptr [0x78C464]`
- `mov eax, dword ptr [eax + 4]`

That is the second slot of the geometry-manager array.

## Open portal `812`

Effect `812` is the standard open portal spawned by `gp type=2`.

The `child + 0x10` keys used by `812` are:

- child `0`: `0x4F000210`
- child `1`: `0x4F000041`
- children `2..11`: `0x4F010005`

Those exact keys exist in `NStgeData.NOS`:

- `0x4F000210`
- `0x4F000041`
- `0x4F010005`

So for the open portal effect `812`, the proven archive link is:

- `NSeffData.NOS` child `+0x10` -> `NStgeData.NOS` record id

## Other portal effects

I also checked the `child + 0x10` keys used by the other portal-effect ids:

- `811`, `813`, `814`, `816`, `8549`, `8550`, `8551`, `8552`: keys resolve in `NStgeData.NOS`
- `817`, `818`, `819`, `832`: most keys resolve in `NStgeData.NOS`, but `0x0100007F` and `0x0100026A` are present in `NStgData03.NOS` / `NStgData02.NOS`

I am **not** labeling the `0x0100007F` / `0x0100026A` branch as fully code-proven yet, because that needs one more constructor/manager trace. The archive hits are real, but this file only treats the `812 -> NStgeData.NOS` path as fully closed.

## What is no longer claimed

- no direct `raw_u32_08 -> NSmp`
- no direct `raw_u32_0c -> NSpp`
- no direct `child + 0x54 -> archive record id`
