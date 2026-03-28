# NSmp / NSpp RE notes

Scope: current Ghidra database reached through the local MCP SSE bridge on `127.0.0.1:8081` on `2026-03-28`.

## Ghidra anchors

- `0x0048f68c` loads the effect-side archives and installs:
  - `DAT_0090f2a0` from `NSmnData.NOS` through `FUN_0048caec`
  - `DAT_0090f2a4` from `NSpnData.NOS` through `FUN_0048caec`
  - `DAT_0090f2a8` from `NSmpData.NOS` through `FUN_00463660(..., 800, ...)`
  - `DAT_0090f2ac` from `NSppData.NOS` through `FUN_00463660(..., 0x4b0, ...)`
- `0x00463660` is the generic multi-archive loader. It walks one archive or archive-set and builds `FUN_00462f3c` record readers for each shard.
- `0x0048caec` is the distinct loader for `NSmnData.NOS` and `NSpnData.NOS`. Those two files are not `NT Data` archives.
- `0x00462f3c`, `0x00462de4`, and `0x00461830` confirm the shared `NT Data` archive layout already documented in [nseff_re_notes.md](/C:/Users/Erwann/Documents/SDK/ghidra_mission/nseff_re_notes.md).
- `0x0049193c`, `0x004944a4`, and `0x004961d4` publish runtime objects that use `DAT_0090f2c4` and `DAT_0090f2c8`, the effect-side caches built from the `NSpp` and `NSmp` archive managers.
- `0x0049617c` switches between those caches at runtime.

## NSmn / NSpn selector files

`NSmnData.NOS` and `NSpnData.NOS` both start with `CCINF V1.20`.

- entry count: `u32 @ 0x19`
- first entry starts at `0x1d`
- one entry is:
  - `4 * u32` header words
  - then `7` small tables
- one table is:
  - `u8 item_count`
  - `item_count * 6` bytes
- one table item is:
  - `u16 key`
  - `u32 value`

The browser now parses both files with that layout.

Practical result:

- `NSpnData.NOS` selector tables resolve to real `NSpp` record ids
- for portal-related children, `selector_u16_10` plus `raw_u32_0c` gives useful `NSpp` candidates
- example: selector `528`, key `1` resolves to `NSpp` ids `47951`, `35353`, `27487`, `11350`, and `2655`

## Record structure

The payload structure is consistent across `NSmpDataXX.NOS` and `NSppDataXX.NOS`.

- `u8 frame_count @ +0x00`
- frame table starts at `+0x01`
- one frame descriptor is `0x0c` bytes:
  - `u16 width`
  - `u16 height`
  - `s16 origin_x`
  - `s16 origin_y`
  - `u32 data_offset`

The raw frame data starts at the first `data_offset`.

For every sample checked so far, the frame byte count is exactly:

- `width * height * 2`

That strongly indicates raw `16-bit` pixel blocks.

## Concrete examples

`NSmpData00.NOS`, id `770`:

- frame count: `3`
- frame `0`: `40 x 47`, origin `(19, 43)`, data `0x25 .. 0x0ed5`, size `3760 = 40 * 47 * 2`
- frame `1`: `39 x 47`, origin `(19, 44)`, data `0x0ed5 .. 0x1d27`, size `3666 = 39 * 47 * 2`
- frame `2`: `40 x 48`, origin `(19, 45)`, data `0x1d27 .. 0x2c27`, size `3840 = 40 * 48 * 2`

`NSppData00.NOS`, id `1`:

- frame count: `2`
- frame `0`: `18 x 29`, origin `(-32, 83)`, data `0x19 .. 0x42d`, size `1044 = 18 * 29 * 2`
- frame `1`: `34 x 23`, origin `(-25, 75)`, data `0x42d .. 0xa49`, size `1564 = 34 * 23 * 2`

## Current interpretation

- `NSmp` is the stronger candidate for the main image bank because the child field at `NSeff child + 0x08` commonly points at the larger record ids that look like the visible portal art.
- `NSpp` is the stronger candidate for the companion bank because `NSeff child + 0x0c` often points at small, reused records such as id `1`.
- The exact pixel format is still not proven from code, but the current browser uses useful working guesses:
  - `NSmp`: `RGB565`
  - `NSpp`: `ARGB4444`
  - combined guess: `NSmp RGB565` color with alpha guessed from `NSpp`

That is sufficient for a practical preview UI, but it is still an inference, not a final proof of the true client-side texture decode.

## Correction: this is not the direct NSeff portal path

The later Ghidra pass on `2026-03-28` shows the portal `NSeff` path is a different system.

- `0x0049c658` resolves one `NSeffData.NOS` effect entry
- `0x0049caa4` iterates each `0xc0` child block and chooses a constructor family from `child + 0x04` and `child + 0x18`
- those constructors receive the raw child pointer directly

That means the old browser behavior that treated `NSeff child + 0x08` and `NSeff child + 0x0c` as direct `NSmp` / `NSpp` ids was not justified.

What is proven for the separate sprite-bank system:

- `0x0049460c`, `0x004948a4`, and `0x004962a4` resolve selector keys through `NSmnData.NOS` / `NSpnData.NOS`
- those selector entries fetch timeline/remap records from `NSmcData.NOS` / `NSpcData.NOS` / `NSpmData.NOS`
- the runtime then feeds resolved resource ids plus frame bytes into the `NSmp` / `NSpp` cache managers through `0x0048e858`, `0x0048e8a8`, and `0x0048d350`

So `NSmp` / `NSpp` are real sprite-bank resources, but they are not a proven direct visualization of a portal `NSeff` child.

## Tooling

The live inspector and browser that implement this format are in [nseff_inspector.py](/C:/Users/Erwann/Documents/SDK/scripts/nseff_inspector.py).
