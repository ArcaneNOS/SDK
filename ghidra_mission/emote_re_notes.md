# Emote reverse notes

Scope: stock NosTale emoticon FX path in `C:\Nostale\NostaleClientX.exe`, verified against live `C:\Nostale\NostaleData` on 2026-04-07.

## Main result

The stock face emoticons are not sourced from `NStpuData` or `NSmp/NSpp`.

They are resolved by native emoticon classes into `NStpeDataXX.NOS` texture ids:

- `TDefaultEmoticonFx` -> `0x4F100000` / `0x4F110000` texture families
- `TDefaultFourEmoticonFx` -> `0x4F150000` texture family

## Exact Alt+S face match

The angry/yellow face shown for the stock `Alt+S` emoticon matches these `NStpe` records exactly:

- `NStpeData02.NOS` id `1326514202` = `0x4F11001A`
- `NStpeData03.NOS` id `1326514203` = `0x4F11001B`

Those are the two variant records for the same face family.

## Class RTTI

The class metadata block around `0x005A12EC` contains the ASCII class name `TDefaultEmoticonFx`.

The class metadata block around `0x005A1354` contains the ASCII class name `TDefaultFourEmoticonFx`.

## Factory split

`0x005A13F8` dispatches effect ids by range:

- `5000-5999` -> constructs `TDefaultEmoticonFx` through `0x005A1FFC`
- `6000-6999` -> constructs `TDefaultFourEmoticonFx` through `0x005A22A8`

## TDefaultEmoticonFx

Constructor: `0x005A1FFC`

Relevant setup:

- stores source actor pointer at `[this+0xC0]`
- if local emoticon id `> 0x45`, sets `[this+0xB9] = 1` and `[this+0xB8] = local_id - 0x46`
- otherwise sets `[this+0xB9] = 0` and `[this+0xB8] = local_id + 1`

Render/update method: `0x005A20FC`

Relevant key builder:

- queries a variant through `0x004860E0` with base key `0x4F100000`
- clamps that variant to `0..1`
- if `[this+0xB9] != 0`:
  - `render_key = 0x4F110000 + variant + 2 * [this+0xB8]`
- else:
  - `render_key = 0x4F100000 + variant * [this+0xB8]`

For the exact angry face:

- `0x4F11001A` / `0x4F11001B` means `[this+0xB8] = 13`
- that implies local emoticon id `0x53`
- because this class is created from the `5000-5999` range, the corresponding effect id is inferred to be `5000 + 0x53 = 5083`

That final `5083` value is an inference from the verified constructor math and factory range, not from a separately observed packet.

## TDefaultFourEmoticonFx

Constructor: `0x005A22A8`

Relevant setup:

- stores source actor pointer at `[this+0xC0]`
- writes `[this+0xB8] = arg << 2`

Render/update method: `0x005A2380`

Relevant key builder:

- queries a variant through `0x004860E0` with base key `0x4F100001`
- clamps that variant to `0..3`
- computes `render_key = 0x4F150000 + variant + [this+0xB8]`

This is a different stock emoticon family than the normal face path above.

## Practical modding impact

- To replace the stock `Alt+S` angry face image, patch `0x4F11001A` and `0x4F11001B` in `NStpeData02.NOS` and `NStpeData03.NOS`.
- To replace other stock face emoticons, inspect nearby `0x4F1100xx` records across `NStpeData00-07.NOS`.
- Adding brand-new stock emoticons still needs exe-side work because the client resolves hardcoded effect-id families and texture-key formulas.
