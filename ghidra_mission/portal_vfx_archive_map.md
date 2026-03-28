# Portal VFX archive map

Scope: complete mapping of portal effect VFX assets to .NOS archives, verified from `NostaleClientX.exe` v3248 and live `NostaleData/` on 2026-03-28.

## Overview

Portal VFX are composed from three layers of .NOS archives:

| Layer | Archive | Purpose |
|---|---|---|
| Orchestration | `NSeffData.NOS` | Effect definition: which children, timing, scale, positions |
| Geometry | `NStgeData.NOS` | Vertex/UV mesh data for each sprite quad |
| Pixels | `NStpeDataXX.NOS` | Actual texture images (16bpp, various resolutions) |

The render chain is:

```
NSeffData.NOS effect record
  -> each child has a render_key at child+0x10
  -> NStgeData.NOS geometry record (vertex positions, UVs)
  -> NStpeDataXX.NOS pixel record (texture, same key as NStge)
```

The geometry manager at `[0x0078C464]+4` (second slot) pairs `NStgeData.NOS` with `NStpeData.NOS` as its pixel backend, both loaded in `TerrainArchive_LoadSet` (`0x00489570`).

Effects 817/818/819/832 also use `0x01xxxxxx` keys that resolve through the base map geometry path (`NStgDataXX.NOS` + `NStpDataXX.NOS`) instead of the effect geometry path.

## Texture size reference

NStpe pixel records are raw 16bpp (RGB565 or ARGB4444) with an 8-byte header:

| Record size (bytes) | Texture dimensions |
|---|---|
| 2,056 | 32x32 |
| 8,200 | 64x64 |
| 32,776 | 128x128 |
| 262,152 | ~512x256 |
| 524,296 | ~512x512 |

64x64 and smaller are typically gradient ramps or particle masks. 128x128 and above are the recognizable VFX sprites.

## Effect 811 — closed/inactive portal (11 children, 3 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size | Role |
|---|---|---|---|---|---|---|
| 1325400130 | 0x4F000042 | x1 | NStpeData02.NOS | 64x64 | 7,940 B | Portal base (large geo mesh) |
| 1325400128 | 0x4F000040 | x1 | NStpeData00.NOS | 64x64 | 376 B | Portal glow |
| 1325465605 | 0x4F010005 | x9 | NStpeData05.NOS | 64x64 | 197 B | Particles (staggered timing) |

## Effect 812 — standard open portal (12 children, 3 unique keys)

This is the most common portal, spawned by `gp` packet with type=2.

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size | Role |
|---|---|---|---|---|---|---|
| 1325400592 | 0x4F000210 | x1 | NStpeData00.NOS | 128x128 | 267 B | Portal ring base |
| 1325400129 | 0x4F000041 | x1 | NStpeData01.NOS | 128x128 | 7,871 B | Animated glow (main visual) |
| 1325465605 | 0x4F010005 | x10 | NStpeData05.NOS | 64x64 | 197 B | Particles (delays: 0-2400ms) |

## Effect 813 — enhanced portal (15 children, 3 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size | Role |
|---|---|---|---|---|---|---|
| 1325465600 | 0x4F010000 | x1 | NStpeData00.NOS | 128x128 | 197 B | Aura ring |
| 1325400592 | 0x4F000210 | x1 | NStpeData00.NOS | 128x128 | 267 B | Portal ring base |
| 1325465605 | 0x4F010005 | x13 | NStpeData05.NOS | 64x64 | 197 B | Particles |

## Effect 814 — raid portal (8 children, 5 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size |
|---|---|---|---|---|---|
| 1325400130 | 0x4F000042 | x1 | NStpeData02.NOS | 64x64 | 7,940 B |
| 1325400546 | 0x4F0001E2 | x1 | NStpeData02.NOS | 128x128 | 197 B |
| 1325400592 | 0x4F000210 | x1 | NStpeData00.NOS | 128x128 | 267 B |
| 1325465600 | 0x4F010000 | x2 | NStpeData00.NOS | 128x128 | 197 B |
| 1325465605 | 0x4F010005 | x3 | NStpeData05.NOS | 64x64 | 197 B |

## Effect 816 (14 children, 9 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size |
|---|---|---|---|---|---|
| 1325400192 | 0x4F000080 | x2 | NStpeData00.NOS | ~512x256 | 1,569 B |
| 1325400582 | 0x4F000206 | x1 | NStpeData06.NOS | 128x128 | 1,400 B |
| 1325400583 | 0x4F000207 | x1 | NStpeData07.NOS | 64x64 | 197 B |
| 1325400584 | 0x4F000208 | x1 | NStpeData00.NOS | 32x32 | 1,463 B |
| 1325400585 | 0x4F000209 | x1 | NStpeData01.NOS | 32x32 | 1,463 B |
| 1325400586 | 0x4F00020A | x4 | NStpeData02.NOS | 32x32 | 237 B |
| 1325400588 | 0x4F00020C | x1 | NStpeData04.NOS | 32x32 | 293 B |
| 1325400591 | 0x4F00020F | x2 | NStpeData07.NOS | 128x128 | 605 B |
| 1325465600 | 0x4F010000 | x1 | NStpeData00.NOS | 128x128 | 197 B |

## Effect 817 — large portal (23 children, 4 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size |
|---|---|---|---|---|---|
| 16777343 | 0x0100007F | x1 | NStpData1F.NOS | ~512x512 | NO NStge (map geo path) |
| 1325400128 | 0x4F000040 | x1 | NStpeData00.NOS | 64x64 | 376 B |
| 1325465605 | 0x4F010005 | x20 | NStpeData05.NOS | 64x64 | 197 B |
| 1325465665 | 0x4F010041 | x1 | NStpeData01.NOS | 64x64 | 404 B |

## Effect 818 (14 children, 5 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size |
|---|---|---|---|---|---|
| 16777343 | 0x0100007F | x1 | NStpData1F.NOS | ~512x512 | NO NStge (map geo path) |
| 16777834 | 0x0100026A | x6 | NStpData0A.NOS | 2x4 | NO NStge (map geo path) |
| 1325400128 | 0x4F000040 | x1 | NStpeData00.NOS | 64x64 | 376 B |
| 1325400130 | 0x4F000042 | x1 | NStpeData02.NOS | 64x64 | 7,940 B |
| 1325465605 | 0x4F010005 | x5 | NStpeData05.NOS | 64x64 | 197 B |

## Effect 819 (8 children, 5 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size |
|---|---|---|---|---|---|
| 16777343 | 0x0100007F | x1 | NStpData1F.NOS | ~512x512 | NO NStge (map geo path) |
| 1325400274 | 0x4F0000D2 | x1 | NStpeData02.NOS | 64x64 | 434 B |
| 1325400275 | 0x4F0000D3 | x1 | NStpeData03.NOS | 128x128 | 434 B |
| 1325400276 | 0x4F0000D4 | x1 | NStpeData04.NOS | 128x128 | 531 B |
| 1325465605 | 0x4F010005 | x4 | NStpeData05.NOS | 64x64 | 197 B |

## Effect 832 (5 children, 4 unique keys)

| Render key (decimal) | Render key (hex) | Count | Pixel archive | Pixel size | Geometry size |
|---|---|---|---|---|---|
| 16777343 | 0x0100007F | x1 | NStpData1F.NOS | ~512x512 | NO NStge (map geo path) |
| 1325400331 | 0x4F00010B | x1 | NStpeData03.NOS | 128x128 | 5,666 B |
| 1325465605 | 0x4F010005 | x1 | NStpeData05.NOS | 64x64 | 197 B |
| 1325465616 | 0x4F010010 | x2 | NStpeData00.NOS | 64x64 | 197 B |

## Cross-reference: render key to pixel archive

| Pixel archive | Render keys used by portals |
|---|---|
| NStpeData00.NOS | 1325400128, 1325400192, 1325400584, 1325400592, 1325465600, 1325465616 |
| NStpeData01.NOS | 1325400129, 1325400585, 1325465665 |
| NStpeData02.NOS | 1325400130, 1325400274, 1325400546, 1325400586 |
| NStpeData03.NOS | 1325400275, 1325400331 |
| NStpeData04.NOS | 1325400276, 1325400588 |
| NStpeData05.NOS | 1325465605 (shared by ALL portals) |
| NStpeData06.NOS | 1325400582 |
| NStpeData07.NOS | 1325400583, 1325400591 |
| NStpData0A.NOS | 16777834 (map tile archive, used by 818) |
| NStpData1F.NOS | 16777343 (map tile archive, used by 817/818/819/832) |

## Code path reference

- `FUN_006fab34`: `gp` packet handler — reads effect_id from packet, calls `FUN_0053bfc4`
- `FUN_0053bfc4`: map effect manager — stores {key, effect_id, position}, calls `FUN_0049c1e8`
- `FUN_0049c1e8`: effect spawner — EAX=effect_id, resolves from `DAT_0090f314` (NSeffData cache), expands via `DAT_0090f318`
- `FUN_0049c658`: cache lookup/load from NSeffData.NOS
- `FUN_0049caa4`: child expansion — picks constructor per child from `child+0x04` (family) and `child+0x18` (kind)
- Portal children (family=0, kind=2): render via `0x004994A8` -> `0x00498C14` -> `0x004990A1` -> `0x004881DC` with render_key from `child+0x10`
- Geometry manager at `[0x0078C464]+4` (NStgeData+NStpeData pair)
