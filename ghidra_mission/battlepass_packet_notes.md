# Battlepass Packet RE Notes

Scope: `C:\Nostale\NostaleClientX.exe`, reversed on 2026-03-08 through the local Ghidra MCP bridge on port `8081`, with local disassembly used where Ghidra only exposed interior labels.

Important correction after separating the overlapping packet families:

- `bpo` / `bpm` / `bpm2` / `bpp` / `bpt` are the battlepass family.
- `stp` / `stp2` / `stp_s` / `stpm` / `stbm` are a separate trainer-specialist family.
- the confusion came from the client reusing almost the same internal row layouts and many of the same rendering helpers in two sibling widgets
- battlepass-side object: `PTR_DAT_007889d0`
- trainer-specialist-side object: `PTR_DAT_007879d0`, with UI helpers around `PTR_DAT_00789a40`
- in `FUN_00567e88`, some `b*` callbacks are stored as interior/shared Ghidra labels (`LAB_...`) instead of clean standalone function symbols; the label VAs are useful as dispatcher anchors, but the parser-body addresses documented later in this note are the reliable places to reason about the battlepass fields

This note now focuses on the battlepass-side packet family only:

- `bpo`
- `bpm`
- `bpm2`
- `bpp`
- `bpt`

Trainer-specialist packets are called out separately only where needed to explain the earlier mix-up.

## Confidence levels

- `Confirmed`: directly backed by dispatcher registration, parser code, and UI consumption.
- `Strong inference`: not named by the client, but the usage is consistent across parser and UI code.
- `Unknown`: stored and reused by the client, but the exact gameplay meaning is still not pinned.

## Dispatcher map

The receive dispatcher is built in `FUN_00567e88`. The raw string block around `0x00569e40` contains two neighboring packet families that were easy to conflate.

Battlepass family:

| Header | String VA | Dispatcher target in Ghidra | Battlepass-side object | Confidence |
| --- | --- | --- | --- | --- |
| `bpo` | `0x00569e8c` | `LAB_006ef208` | `PTR_DAT_007889d0` | Confirmed |
| `bpm` | `0x00569e98` | `LAB_006f0218` | `PTR_DAT_007889d0` | Confirmed |
| `bpm2` | `0x00569ea4` | `FUN_006f02d8` | `PTR_DAT_007889d0` | Confirmed |
| `bpp` | `0x00569eb4` | `LAB_006f0870` | `PTR_DAT_007889d0` | Confirmed |
| `bpt` | `0x00569ec0` | `LAB_006f0e54` | `PTR_DAT_007889d0` | Confirmed |

Trainer-specialist family:

| Header | String VA | Dispatcher target in Ghidra | Trainer-specialist-side object | Confidence |
| --- | --- | --- | --- | --- |
| `stp` | `0x00569e40` | `FUN_006ee53c` | `PTR_DAT_007879d0` | Confirmed |
| `stp2` | `0x00569e4c` | `LAB_006ee910` | related UI under `PTR_DAT_00789a40` | Strong inference |
| `stp_s` | `0x00569e5c` | `LAB_006edf38` | `PTR_DAT_007879d0` | Confirmed |
| `stpm` | `0x00569e6c` | `LAB_006ede28` | `PTR_DAT_007879d0` family | Strong inference |
| `stbm` | `0x00569e7c` | `DAT_006ef048` | `PTR_DAT_007879d0` | Confirmed |

Important caution:

- do not treat the `LAB_...` addresses above as clean parser-entry symbols
- for the battlepass family, the parser bodies that actually write `PTR_DAT_007889d0` are the ones documented later in this note (`0x006ee354`, `0x006ee968`, `0x006eed3c`, `0x006eefc8`, `0x006ee254`)
- for the trainer-specialist family, `FUN_006ee53c` directly proves the same row layout is reused on `PTR_DAT_007879d0`

## Client send side

The client also contains these battlepass sends:

- `bp_open`
- `bp_close`
- `bp_msel `
- `bp_psel 0 `
- `bp_psel 1 `
- `bp_psel 2`

High-confidence meaning:

- `bp_open`: request/open the battlepass view.
- `bp_close`: close the battlepass view.
- `bp_msel <x>`: mission tab/filter selection.
- `bp_psel <0|1|2>`: reward/page track selection.

The send strings are confirmed. The exact caller functions for every one of them were not fully remapped in this note.

Separate trainer-specialist send-side strings also exist in the same binary:

- `sp_msel `
- `sppt 0 `
- `sppt 1 `

That split is one of the cleanest proofs that the `st*` family is not the battlepass family even though the two widgets share similar row/render logic.

## Internal client data split

The battlepass UI keeps two separate main lists:

- Mission list at `battlepass + 0x114`
  - fed by `bpm` and `bpm2`
- Reward/page list at `battlepass + 0x300`
  - fed by `bpp`

Additional battlepass-side state:

- top signed timer/status field at `battlepass + 0x134`
  - fed by `bpt`
- auxiliary open/sub-view state
  - fed by `bpo`

The trainer-specialist widget at `PTR_DAT_007879d0` mirrors much of this internal layout, which is why the first two passes mixed the families together.

## Mission row structure used by `bpm` and `bpm2`

The client allocates a `0x28` byte mission row.

```c
struct BattlePassMissionRow {
    int16_t mission_select_id;    // +0x00
    int16_t mission_type;         // +0x02
    int16_t mission_group;        // +0x04
    int16_t row_state;            // +0x0A
    int32_t current_value;        // +0x0C
    int32_t target_value;         // +0x10
    int32_t param_value;          // +0x14
    int32_t aux_icon_value;       // +0x18
    int32_t aux_icon_variant;     // +0x1C
    int32_t raw_status_value;     // +0x20
    string  param_text;           // +0x24
};
```

Notes:

- `param_value` and `param_text` are overloaded.
- `row_state` is not sent directly. It is derived by the parser from special values and progress comparison.

## `bpm`

Handler entry: `0x006ee968`

Purpose:

- Clears the existing mission list.
- Stores header state used by the battlepass mission panel.
- Rebuilds the mission rows.
- Refreshes the mission UI.

Format:

```text
bpm <mission_count> <panel_enabled> <bp_bar_max> <header_u3> <header_u4>
    [ <mission_select_id> <mission_type> <mission_group> <current_value> <target_value>
      <param_value_or_text> <aux_icon_value> <raw_status_value> <aux_icon_variant> ]*
```

### `bpm` header arguments

| Index | Name | Meaning | Confidence |
| --- | --- | --- | --- |
| `0` | `mission_count` | Number of mission rows carried by this packet. | Confirmed |
| `1` | `panel_enabled` | Controls whether the mission panel is shown. Stored at `battlepass + 0x138`. If `0`, the panel is hidden. | Confirmed |
| `2` | `bp_bar_max` | Max value applied to the main BP progress bar. Stored at `battlepass + 0x13c`. | Confirmed |
| `3` | `header_u3` | Stored at `battlepass + 0x12c` and reused during redraw. Exact gameplay meaning not pinned. | Unknown |
| `4` | `header_u4` | Stored at `battlepass + 0x130` and reused during redraw. Exact gameplay meaning not pinned. | Unknown |

### `bpm` mission row arguments

| Index | Name | Meaning | Confidence |
| --- | --- | --- | --- |
| `0` | `mission_select_id` | Value cached on the mission-row select widget and sent back to the server as `bp_msel <value>` when that row is selected. | Confirmed |
| `1` | `mission_type` | Mission objective/template id. Drives the description formatter and overload rules. | Confirmed |
| `2` | `mission_group` | Mission tab/group. The UI filters on this field with values `0`, `1`, `2`. | Confirmed |
| `3` | `current_value` | Current progress value. | Confirmed |
| `4` | `target_value` | Target progress value. | Confirmed |
| `5` | `param_value_or_text` | Extra mission-specific parameter. Numeric for most mission types. Raw string when `mission_type == 44`. | Confirmed |
| `6` | `aux_icon_value` | Numeric auxiliary-icon lookup value. The redraw code reads this field and maps values such as `5`, `10`, `20`, `30`, `40`, `50`, `60`, `70`, `80`, `90`, `100` to concrete mission-row badge resources. | Confirmed |
| `7` | `raw_status_value` | Raw status/timer value used for row status text. Also receives special negative sentinels. | Confirmed |
| `8` | `aux_icon_variant` | Auxiliary-icon table selector. The redraw code branches on this field to choose which badge-resource table is used for `aux_icon_value`. | Confirmed |

### `bpm` overload: mission type `44`

If `mission_type == 44` (`0x2C`):

- argument `5` is read as a raw string
- that string is copied into the row's internal string slot
- the numeric `param_value` field is not the primary source for formatting

For every other mission type:

- argument `5` is read as an integer
- the row's string slot remains empty unless a later path fills it

### `bpm` row state derivation

`row_state` is derived like this:

- `raw_status_value == -999` -> `row_state = 4`
- `raw_status_value == -998` -> `row_state = 0`
- `raw_status_value == -997` -> `row_state = 3`
- else if `current_value < target_value` and `current_value == -1` -> `row_state = 2`
- else if `current_value < target_value` -> `row_state = 1`
- else -> `row_state = 0`

Priority rule:

- the `raw_status_value` sentinels are checked first
- only if `raw_status_value` is not `-999`, `-998`, or `-997` does the parser fall back to `current_value` vs `target_value`
- `bpt` can later overwrite an already-built mission row with `0`, `3`, or `4`, but it never writes `1` or `2`

### Mission row-state reference

This is the practical row-state matrix for battlepass mission rows.

| `row_state` | How `bpm` / `bpm2` reach it | How `bpt` reaches it | Visible in mission list | Claim button | Notes |
| --- | --- | --- | --- | --- | --- |
| `0` | `raw_status_value == -998`, or `current_value >= target_value` with no overriding sentinel | `row_raw_status == -998` | Yes | Yes | Normal completed/neutral branch. This is the only branch that shows the mission claim button. |
| `1` | `current_value < target_value`, `current_value != -1`, and `raw_status_value` is not `-999/-998/-997` | Not directly reachable from verified `bpt` writes | Yes | No | Normal in-progress branch. |
| `2` | `current_value == -1`, `current_value < target_value`, and `raw_status_value` is not `-999/-998/-997` | Not directly reachable from verified `bpt` writes | Yes | No | Special visible non-claimable branch. If your `actualAchievement` field is the packet's `current_value`, then `actualAchievement = -1` is the real packet-level trigger for this state. |
| `3` | `raw_status_value == -997` | `row_raw_status == -997` | No in the normal filtered mission list | No | Expired/failed branch. The renderer has a case for it, but the mission-list filter excludes rows with state `3`. |
| `4` | `raw_status_value == -999` | `row_raw_status == -999` | No in the normal filtered mission list | No | Locked/disabled branch. The renderer has a case for it, but the mission-list filter excludes rows with state `4`. |
| `5` | Not reachable from verified `bpm` / `bpm2` logic | Not reachable from verified `bpt` logic | Potentially yes if some other writer sets it | No | The renderer has a `5` case and treats it like `4`, but no verified battlepass packet writer in this note sets it. |

Additional `row_state 0` nuance:

- `row_state 0` has two sub-branches in the renderer
- if `raw_status_value >= 0`, the row uses the normal completed status-text path
- if `raw_status_value < 0` and is not one of `-999`, `-998`, or `-997`, the row still stays in `state 0`, still shows the claim button, but reuses the same fixed localized label used by the expired path
- this is why a broken reversed packet can show expired-looking text while still behaving like a `state 0` mission row

Observed UI meaning:

- `0`: completed / neutral / claimable
- `1`: in progress
- `2`: special visible non-claimable state
- `3`: expired / failed style
- `4`: locked / disabled style
- `5`: same visual family as `4`, but not reached by the verified packet writers here

Only the numeric transitions are confirmed. The human-facing names above are the most defensible interpretation of the UI branches.

## `bpm2`

Handler entry: `0x006eed3c`

Purpose:

- Builds mission rows using the same layout as `bpm`
- does not carry the 5-field `bpm` header
- appends rows directly to the raw mission list, then refreshes the mission UI

Format:

```text
bpm2
    [ <mission_select_id> <mission_type> <mission_group> <current_value> <target_value>
      <param_value_or_text> <aux_icon_value> <raw_status_value> <aux_icon_variant> ]*
```

Per-row argument meaning is the same as `bpm`.

Practical difference from `bpm`:

- `bpm` updates mission header state and mission rows
- `bpm2` updates mission rows only

## Reward/page row structure used by `bpp`

The client allocates a `0x16` byte reward/page row.

```c
struct BattlePassRewardRow {
    int16_t page_no;                  // +0x00
    int16_t before_current_page;      // +0x02
    int16_t free_item_vnum;           // +0x04
    int16_t free_item_count;          // +0x06
    int16_t free_state;               // +0x08
    int16_t free_item_style_flag;     // +0x0A
    int16_t premium_item_vnum;        // +0x0C
    int16_t premium_item_count;       // +0x0E
    int16_t premium_state;            // +0x10
    int16_t premium_item_style_flag;  // +0x12
    int16_t row_style_flag;           // +0x14
};
```

## `bpp`

Handler entry: `0x006eefc8`

Purpose:

- Clears and rebuilds the reward/page track.
- Stores current BP points and premium-track ownership state.
- Refreshes the reward/page UI.

Format:

```text
bpp 999 <bp_points> <premium_track_access_flag>
```

or

```text
bpp <row_count> <bp_points> <premium_track_access_flag>
    [ <page_no> <free_item_vnum_signed> <free_item_count>
      <premium_item_vnum_signed> <premium_item_count>
      <free_state> <premium_state> <row_style_flag> ]*
```

### `bpp` header arguments

| Index | Name | Meaning | Confidence |
| --- | --- | --- | --- |
| `0` | `row_count` or `999` | Normal mode: number of reward rows. Special mode: `999` means "progress-only update", so the client refreshes totals without rebuilding the reward list. | Confirmed |
| `1` | `bp_points` | Current battlepass points / progress. Stored at `battlepass + 0x124`, shown as text, used as the main reward-track bar value, and divided by `50` to derive the current page group. | Confirmed |
| `2` | `premium_track_access_flag` | Stored at `battlepass + 0x128`. The reward redraw path checks this field before enabling premium-claim interaction and before choosing the premium-track status text. | Confirmed |

### `bpp` row arguments

| Index | Name | Meaning | Confidence |
| --- | --- | --- | --- |
| `0` | `page_no` | Page number shown on the row. | Confirmed |
| `1` | `free_item_vnum_signed` | Signed free reward item id. `abs(value)` is the item vnum. Sign also becomes a style flag. | Confirmed |
| `2` | `free_item_count` | Free reward quantity. | Confirmed |
| `3` | `premium_item_vnum_signed` | Signed premium reward item id. `abs(value)` is the item vnum. Sign also becomes a style flag. | Confirmed |
| `4` | `premium_item_count` | Premium reward quantity. | Confirmed |
| `5` | `free_state` | Free reward claim state. | Confirmed |
| `6` | `premium_state` | Premium reward claim state. | Confirmed |
| `7` | `row_style_flag` | Extra row theme/style selector used by the UI. Exact gameplay meaning still not pinned. | Unknown |

### Signed item id behavior

For `free_item_vnum_signed` and `premium_item_vnum_signed`:

- the client stores `abs(value)` as the actual item vnum
- the sign test `value < 1` becomes a separate item style flag

So:

- positive -> normal item vnum, style flag `0`
- zero or negative -> style flag `1`

If the absolute item id becomes `0`, the corresponding reward icon is hidden.

### `bpp` reward state codes

The reward buttons are driven by these states:

- `0` -> locked / not claimable
- `1` -> claimable
- `2` -> already claimed

These meanings are strongly supported by the UI branches.

### `bpp` page grouping rule

The client derives the current page group from:

```text
current_page_group = bp_points / 50
```

So the client treats `50` BP as one page block for reward-row availability.

## `bpt`

Handler entry: `0x006ee254`

Purpose:

- Updates the mission list by row index, without resending the full `bpm` row payload.
- Writes a global header field and one raw status/timer value per mission row.
- Triggers a mission-panel refresh afterward.

Format:

```text
bpt <header_u0> <row0_raw_status> <row1_raw_status> <row2_raw_status> ...
```

### `bpt` arguments

| Index | Name | Meaning | Confidence |
| --- | --- | --- | --- |
| `0` | `header_u0` | Stored at `battlepass + 0x134`. Exact gameplay meaning not pinned. | Unknown |
| `1..n` | `row_raw_status` | Applied by row index to the already-loaded mission rows. Written to each row's `raw_status_value` field. | Confirmed |

Important behavior:

- `bpt` does not carry mission ids.
- row `1` updates mission row `0`
- row `2` updates mission row `1`
- and so on

So the packet is position-based and only makes sense after a prior `bpm` or `bpm2`.

### `bpt` special values

For each per-row status value:

- `-999` -> force `row_state = 4`
- `-998` -> force `row_state = 0`
- `-997` -> force `row_state = 3`

For any other value:

- the client updates the row's `raw_status_value`
- the existing row order is kept
- the refresh uses the new raw value for row text/timer formatting

## `bpo`

Handler entry: `0x006ee354`

Purpose:

- Updates another battlepass-related short array and mode flag.
- Appears to be a lighter init/state packet used around opening or changing a battlepass-related view.

Format:

```text
bpo -2
```

or

```text
bpo -3
```

or

```text
bpo -4
```

or

```text
bpo <value0> <value1> <value2> ...
```

Observed meaning:

- `-2` -> clears the tracked state array and resets the mode flag
- `-3` -> sets mode flag `1`
- `-4` -> sets mode flag `2`
- otherwise -> writes each argument to a row-indexed short array and refreshes the related widget

The packet is clearly battlepass-adjacent, but the exact UI name for this sub-view is still not pinned.

## Cross-packet flow

The client-side flow is:

1. The UI sends `bp_open`, `bp_close`, `bp_msel`, or `bp_psel`.
2. The server answers with battlepass state packets.
3. `bpm` populates the main mission block and header state.
4. `bpm2` appends or refreshes mission rows using the same `0x28` row layout.
5. `bpp` populates the reward/page rows and BP totals.
6. `bpt` applies positional timer/status updates to the already-loaded mission rows.
7. `bpo` updates the small auxiliary battlepass-side state block.

## Field summary

### High-confidence meanings

- first-draft `bpm.mission_type`
  - objective/template id
- first-draft `bpm.mission_group`
  - mission tab/group (`0`, `1`, `2`)
- first-draft `bpm.current_value`
  - current mission progress
- first-draft `bpm.target_value`
  - target mission progress
- first-draft `bpm.param_value_or_text`
  - numeric extra parameter normally, raw string for mission type `44`
- first-draft `bpm.raw_status_value`
  - status/timer field with negative special values
- first-draft `bpp.bp_points`
  - battlepass point progress
- first-draft `bpp.has_premium_track`
  - premium-track access gate used to enable premium-claim UI and choose premium-track status text
- first-draft `bpp.free_state`, `bpp.premium_state`
  - `0=locked`, `1=claimable`, `2=claimed`

### Second-pass resolved use

- first-draft `bpm.header_u3`
  - exact client use in this build: written to `battlepass + 0x12c`, but no read-side consumer was found inside the battlepass widget methods
  - practical meaning: treat it as write-only client state unless another code path is found
- first-draft `bpm.header_u4`
  - exact client use in this build: written to `battlepass + 0x130`, but no read-side consumer was found inside the battlepass widget methods
  - practical meaning: also write-only from the current UI's point of view
- first-draft `bpm.aux_icon_value`
  - exact UI use: mission-row auxiliary badge/icon key
  - the mission redraw code selects a concrete icon resource from this value
  - variant `0` uses the `0x2432`-`0x2441` icon family
  - non-zero variant uses the `0x2640`-`0x2649` icon family
- first-draft `bpm.aux_icon_variant`
  - exact UI use: icon-table selector for `aux_icon_value`
  - it does not change row state logic; it changes which badge family is sampled
- first-draft `bpp.row_style_flag`
  - exact UI use: reward-row skin/theme switch
  - `0` selects the blue asset palette from `PTR_DAT_007887e4`
  - `>= 1` selects the purple/pink asset palette from `PTR_DAT_0078a8d8`
  - it changes visuals only, not claim-state logic
- first-draft `bpt.header_u0`
  - the signed field at `battlepass + 0x134` is rendered as a day/hour/minute delta
  - `FUN_005ddf70` formats it through `0x005dde88` for non-negative values and `0x005ddefc` for negative values
  - both helpers split the integer into days (`/ 1440`), hours (`/ 60`), and minutes
  - `FUN_005eb1f8` uses the sign of this field to choose between two localized label pairs in the related top widget
  - the first draft attached this UI field to the wrong packet name, so keep the UI meaning but not the old `bpt` packet-name claim
- first-draft `bpo` sub-view
  - withdraw the earlier `PTR_DAT_0078940c` guess
  - that 3-tab widget belongs to other packet families such as `lev` and `at`
  - do not reuse that old sub-view attribution for battlepass

### Remaining caution

- the authoritative split for this client build is `b* = battlepass`, `st* = trainer specialist`
- the dispatcher's `LAB_...` callback labels are still useful anchors, but the object-target split (`PTR_DAT_007889d0` vs `PTR_DAT_007879d0`) is the safer way to reason about which subsystem a parser belongs to
- if you continue reversing adjacent packet families, keep the two widgets separate from the start because their row layouts and helper methods are intentionally similar

## Practical warning for server-side implementation

The biggest pitfalls are:

- `bpt` is positional, not id-based
  - if mission row order differs from the client's current `bpm`/`bpm2` state, updates will land on the wrong rows
- `bpm` argument `5` is overloaded
  - mission type `44` must send a string there
  - other mission types send an integer there
- `bpp` item ids are sign-sensitive
  - the absolute value is the item id
  - the sign becomes a separate style flag
- `bpp` uses `999` as a special header value
  - this is not a row count
  - it means "progress-only refresh"

## Adding or updating Battle Pass mission types

What is client-locked:

- `mission_type` is a client-owned numeric formatter key.
- The server enum must keep the same numeric values the client expects.
- Adding a brand-new numeric mission type is not a server-only change.
- If the live client does not already format that `mission_type`, you must patch the client widget/parser/formatter first.

What is currently proven from RE in this note:

- the packet field mapped by the server enum is `bpm.mission_type`
- mission type `44` is a confirmed overload where packet arg `5` is a raw string instead of an integer
- mission groups are `0=daily`, `1=weekly`, `2=seasonal`

What is not proven here:

- a full formatter-label map for every possible numeric mission type in this client build
- any justification for renumbering the existing server enum values

Practical rule:

- do not renumber `BattlePassMissionType`
- only add or rename enum members when you can tie the numeric value back to the client formatter behavior

### Client formatter switch in `FUN_005de0a4`

The battlepass mission list is not using a fully data-driven formatter. The client redraw path in `FUN_005de0a4` branches directly on `mission_type`, so a truly new numeric mission type requires client work, not only a server enum update.

What the redraw logic proves:

- `mission_type` `1..28` is a table-driven family. The client indexes `PTR_DAT_00787774` with `mission_type`, so those numbers are fixed in this build and must not be renumbered on the server.
- `29` has its own branch and formats a named target through `FUN_004d0d04(param)`. This is consistent with `CompleteSpecificRaid = 29`.
- `30` has its own named-target branch instead of using the generic `1..28` template table. This is consistent with `DefeatMonster = 30`.
- `31`, `33`, and `34` use a named-object lookup branch around `FUN_004d26e8(...)`, which is consistent with the server treating them as item- or object-based missions.
- `32` has its own special formatter path and is not part of the generic template-table family.
- `35` is a dedicated special-case branch, which fits the one-off timed Mother Cuby mission.
- `36` and `37` are grouped together in a shared pet-progression formatter family.
- `38`, `40`, `41`, `42`, and `43` are grouped into one numeric-threshold formatter family.
- `39` has its own named-target branch through `FUN_004d0d04(param)`, which is consistent with `IncreaseMonsterTraining = 39`.
- `44` is confirmed special. The parser reads packet arg `5` as raw text and the redraw path consumes that stored string directly. This strongly confirms `CompleteSpecificTimeSpace = 44`.
- `45`, `46`, `48`, and `49` are grouped into another generic numeric formatter family. This is consistent with level/champion-level/minigame milestone missions.
- `47` has its own quest-name lookup branch through `FUN_004d5398(..., questId, ...)`, which strongly confirms `CompleteQuest = 47`.
- `50` and `51` are grouped together as a final pair, consistent with the Catacombs mission pair.

Practical consequence:

- If you only want to support an already-existing client mission type, keep the numeric id and add the missing server emitter.
- If you want a brand-new numeric mission type that is not already handled by `FUN_005de0a4`, you must patch the client formatter and likely the packet-arg lookup path as well.
- The current server enum range `1..51` matches the client switch shape well enough that there is no evidence here for renumbering any existing `BattlePassMissionType` value.

### Delphi-side hook strategy for custom mission ids

The stale redraw-callsite approach is not the correct long-term hook for the live client.

2026-04-10 confirmed live-client path on `C:\Nostale\localhost.exe`:

- the Battle Pass formatter entry is at raw file offset `0x001CD954`, which maps to RVA `0x001CE554` / VA `0x005CE554`
- the per-row title write happens later in the same formatter, around RVA `0x001CEFA8`
- each visible row title widget pointer lives at `battlepass + 0x168 + rowIndex * 4`
- the actual text field inside that row-title object is at `+0x88`

Critical string ownership detail from live RE:

- `0x00405AF4` takes `LPCSTR` source text and forwards into `0x004059AC`
- `0x004059AC` converts ANSI text into the destination BSTR field
- `0x00405944` later frees that destination field with `SysFreeString`

Practical consequence:

- do not treat the row-title object as a `TEWLabel`
- do not stuff a raw wide-pointer into the `+0x88` field
- if you want to override a Battle Pass title safely, write it through the same ANSI-to-BSTR assignment path the stock formatter uses

That is the strategy now implemented in the local client mod project:

- hook the row-render phase at RVA `0x001CEFA8`
- inspect the live `BattlePassMissionRow`
- if `mission_type` is one of the custom registry entries, build replacement ANSI text
- assign that text back through `0x00405AF4` into the row-title field at `titleWidget + 0x88`

This avoids touching packet parsing while still allowing:

- brand-new mission ids above `51`
- text overrides for existing mission ids
- template-driven client-side descriptions using row fields such as `current_value`, `target_value`, `param_value`, and `param_text`

Current server implementation status:

- the server only emits progress for a subset of the client mission types right now
- implemented handlers exist for:
  - `1 CommendPlayers`
  - `2 CompleteRaids`
  - `5 CompleteRainbowBattles`
  - `18 KillPlayersGlacernon`
  - `19 ReachReputation`
  - `24 SpendGold`
  - `29 CompleteSpecificRaid`
  - `30 DefeatMonster`
  - `45 ReachLevel`
  - `46 ReachChampionLevel`
  - `47 CompleteQuest`

How to add support for an already-existing client mission type:

1. Confirm the numeric `mission_type` from the client or RE notes.
2. Add the enum member in `server/srcs/WingsAPI.Game/BattlePass/BattlePassEnums.cs` without changing existing numeric values.
3. Add the gameplay emitter in `server/srcs/_plugins/Plugin.BattlePass/Integration/`.
4. If the mission depends on a specific parameter match, update the server-side matcher in `CharacterBattlePass.RequiresExactTrackingParam(...)`.
5. Add the season mission row in `server-files/battlepass/*.yaml` with the correct `mission_type`, `tracking_param`, `target_value`, and `param_display`.
6. Rebuild and verify the client text matches the expected objective.

How to update an existing mission type safely:

- if only the gameplay trigger is wrong, fix the integration handler or progress mode on the server
- if the description text is wrong but the numeric id is correct, the problem is in the client formatter or the parameter you send
- if the mission needs a string parameter, only type `44` is currently confirmed to use the raw-string overload in packet arg `5`
