# Battlepass Packet RE Notes

Scope: `C:\Nostale\NostaleClientX.exe`, reversed on 2026-03-08 through the local Ghidra MCP bridge on port `8081`, with local disassembly used where Ghidra only exposed interior labels.

This note focuses on the battlepass packet family around:

- `bpm`
- `bpm2`
- `bpp`
- `bpt`
- `bpo`

It also includes the matching client send packets for context.

## Confidence levels

- `Confirmed`: directly backed by dispatcher registration, parser code, and UI consumption.
- `Strong inference`: not named by the client, but the usage is consistent across parser and UI code.
- `Unknown`: stored and reused by the client, but the exact gameplay meaning is still not pinned.

## Dispatcher map

The receive dispatcher is built in `FUN_00567e88`.

| Header | String VA | Receive entry | Notes |
| --- | --- | --- | --- |
| `bpo` | `0x00569e8c` | `0x006ee354` | Battlepass-related mode/init packet. |
| `bpm` | `0x00569e98` | `0x006ee968` | Main mission block update. |
| `bpm2` | `0x00569ea4` | `0x006eed3c` | Compact mission row update using the same row layout as `bpm`. |
| `bpp` | `0x00569eb4` | `0x006eefc8` | Page/reward track update. |
| `bpt` | `0x00569ec0` | `0x006ee254` | Per-row status/timer refresh. |

Important: `bpm` is not registered twice. The second nearby string is `bpm2`.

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

## Internal client data split

The battlepass UI keeps two separate main lists:

- Mission list at `battlepass + 0x114`
  - fed by `bpm` and `bpm2`
- Reward/page list at `battlepass + 0x300`
  - fed by `bpp`

`bpt` does not rebuild the mission list. It updates existing mission rows by index, so it depends on a previous `bpm` or `bpm2`.

## Mission row structure used by `bpm` and `bpm2`

The client allocates a `0x28` byte mission row.

```c
struct BattlePassMissionRow {
    int16_t mission_id;           // +0x00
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
    [ <mission_id> <mission_type> <mission_group> <current_value> <target_value>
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
| `0` | `mission_id` | Mission id / mission badge id. Used for mission icon lookup and kept on the row widgets. | Strong inference |
| `1` | `mission_type` | Mission objective/template id. Drives the description formatter and overload rules. | Confirmed |
| `2` | `mission_group` | Mission tab/group. The UI filters on this field with values `0`, `1`, `2`. | Confirmed |
| `3` | `current_value` | Current progress value. | Confirmed |
| `4` | `target_value` | Target progress value. | Confirmed |
| `5` | `param_value_or_text` | Extra mission-specific parameter. Numeric for most mission types. Raw string when `mission_type == 44`. | Confirmed |
| `6` | `aux_icon_value` | Numeric value used to choose an auxiliary icon family shown on the mission row. Often values like `5`, `10`, `20`, `30`, `40`, `50`, `60`, `70`, `80`, `90`, `100`. | Strong inference |
| `7` | `raw_status_value` | Raw status/timer value used for row status text. Also receives special negative sentinels. | Confirmed |
| `8` | `aux_icon_variant` | Switches the auxiliary icon set used for `aux_icon_value`. | Strong inference |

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

Observed UI meaning:

- `0`: default/completed/neutral state
- `1`: in progress
- `2`: special unavailable/uninitialized state
- `3`: failed/expired style
- `4`: locked/disabled style

Only the numeric codes are confirmed. The human names above are strong inference from the row colors and text branches.

## `bpm2`

Handler entry: `0x006eed3c`

Purpose:

- Builds mission rows using the same layout as `bpm`
- does not carry the 5-field `bpm` header
- appends rows directly to the raw mission list, then refreshes the mission UI

Format:

```text
bpm2
    [ <mission_id> <mission_type> <mission_group> <current_value> <target_value>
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
bpp 999 <bp_points> <has_premium_track>
```

or

```text
bpp <row_count> <bp_points> <has_premium_track>
    [ <page_no> <free_item_vnum_signed> <free_item_count>
      <premium_item_vnum_signed> <premium_item_count>
      <free_state> <premium_state> <row_style_flag> ]*
```

### `bpp` header arguments

| Index | Name | Meaning | Confidence |
| --- | --- | --- | --- |
| `0` | `row_count` or `999` | Normal mode: number of reward rows. Special mode: `999` means "progress-only update", so the client refreshes totals without rebuilding the reward list. | Confirmed |
| `1` | `bp_points` | Current battlepass points / progress. Stored at `battlepass + 0x124`, shown as text, used as the main reward-track bar value, and divided by `50` to derive the current page group. | Confirmed |
| `2` | `has_premium_track` | Stored at `battlepass + 0x128`. Gates premium-claim interaction and premium-access text. | Strong inference |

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
3. `bpm` and `bpm2` populate mission rows.
4. `bpp` populates the reward/page rows and progress totals.
5. `bpt` updates mission raw status values without rebuilding the whole mission list.
6. `bpo` updates a related battlepass state/mode block.

## Field summary

### High-confidence meanings

- `bpm.mission_type`
  - objective/template id
- `bpm.mission_group`
  - mission tab/group (`0`, `1`, `2`)
- `bpm.current_value`
  - current mission progress
- `bpm.target_value`
  - target mission progress
- `bpm.param_value_or_text`
  - numeric extra parameter normally, raw string for mission type `44`
- `bpm.raw_status_value`
  - status/timer field with negative special values
- `bpp.bp_points`
  - battlepass point progress
- `bpp.has_premium_track`
  - premium track ownership/availability gate
- `bpp.free_state`, `bpp.premium_state`
  - `0=locked`, `1=claimable`, `2=claimed`
- `bpt.row_raw_status`
  - row-indexed refresh of mission raw status/timer

### Still unknown

- `bpm.header_u3`
- `bpm.header_u4`
- `bpm.aux_icon_value` exact gameplay name
- `bpm.aux_icon_variant` exact gameplay name
- `bpp.row_style_flag`
- `bpt.header_u0`
- the exact sub-view updated by `bpo`

Those fields are all stored and used by the client, but this pass did not pin their final gameplay names.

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

