# NSeff RE notes

Scope: current Ghidra database reached through the local MCP SSE bridge on 2026-03-28.

## High-confidence function map

- `0x00565d6c` loads the client resource managers and calls `FUN_0049c070`
- `0x0049c070` loads `NSeffData.NOS` and initializes the runtime effect managers
- `0x0049c1e8` resolves an `NSeff` id and spawns an effect instance
- `0x0049c658` loads one effect payload from `NSeffData.NOS` into the cache
- `0x0049caa4` expands one cached effect into runtime child items
- `0x0049c3c4` copies the first 0x18 bytes of the raw payload into a cache node and rewrites the child pointer
- `0x0049c38c` patches one child block against the shared tail blob
- `0x0049c2d8` patches the triple-list child sections at `+0x60` and `+0x9c`
- `0x0049c360` patches the single-list child sections at `+0x84` and `+0x90`
- `0x00462f3c` loads an `NT Data` archive header plus its `(id, offset)` table
- `0x00461830` binary-searches the `(id, offset)` table
- `0x00462de4` looks up one record id and returns `record_offset + 0x0d`

## NT Data archive format

This is the archive format used by `NSeffData.NOS`, `NSmpDataXX.NOS`, and `NSppDataXX.NOS`.

- file header size: `0x15`
- entry count: `u32 @ 0x10`
- direct-index flag: `u8 @ 0x14`
- entry table start: `0x15`
- entry layout: `u32 id`, `u32 record_offset`

Record layout at `record_offset`:

- `u32 type_tag`
- `u32 unpacked_size`
- `u32 stored_size`
- `u8 compression_flag`
- payload starts at `record_offset + 0x0d`

`NSeffData.NOS` records in this client are stored raw with `compression_flag == 0`.
`NSmpDataXX.NOS` and `NSppDataXX.NOS` records are commonly zlib-compressed with `compression_flag == 1`.

## NSeff payload format

Raw on-disk effect payload:

- fixed header: `0x18` bytes
- child count: `u16 @ 0x0c`
- raw child array: `child_count * 0xc0` bytes at `+0x18`
- shared tail blob: starts immediately after the raw child array

Runtime cache node built by `0x0049c3c4`:

- `+0x00`: effect id
- `+0x04`: last-use tick
- `+0x08`: raw payload pointer
- `+0x0c`: child count
- `+0x0e`: rewritten child-array pointer (`raw_payload + 0x18`)

Each raw child is `0xc0` bytes. The loader consumes extra per-child data from the shared tail blob in this order:

1. `child + 0x60` through `0x0049c2d8`
2. `child + 0x84` through `0x0049c360`
3. `child + 0x90` through `0x0049c360`
4. `child + 0x9c` through `0x0049c2d8`

The helper script at [scripts/nseff_inspector.py](/C:/Users/Erwann/Documents/SDK/scripts/nseff_inspector.py) mirrors that layout and exposes the fixed child fields plus the patched tail segments.

## NSeff runtime expansion

The later pass on `0x0049caa4` matters more than the old `NSmp` / `NSpp` guess.

- `0x0049c1e8` resolves one `NSeff` id through `0x0049c658` and then expands it through `0x0049caa4`
- `0x0049caa4` walks every child record and chooses a runtime constructor family from:
  - `child + 0x04`
  - `child + 0x18`
  - plus the timing/control bytes at `+0x06`, `+0x07`, and `+0x5a..+0x5d`
- the chosen constructors include:
  - `0x00499cac`
  - `0x004994f0`
  - `0x004996b8`
  - `0x00499b30`
  - `0x0049ab48`
  - `0x0049ac78`
  - `0x0049a504`
  - `0x0049a438`
  - `0x0049a870`
  - `0x0049a6cc`
  - `0x0049b45c`
  - `0x0049b518`

Important correction:

- the portal `NSeff` child path does **not** prove a direct `child + 0x08 -> NSmp` or `child + 0x0c -> NSpp` mapping
- those fields may still matter elsewhere, but `0x0049caa4` itself does not use them as direct sprite-bank ids

So the old browser preview that painted raw `NSmp` / `NSpp` images for an `NSeff` child was misleading and has been disabled.
