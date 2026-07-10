# Community Mission Split-Journal Window Design

## Summary

Redesign the native Community Mission window as an authentic NosTale-style split journal. The left pane remains an at-a-glance list of the three daily missions. Selecting a mission updates a focused detail pane on the right.

The redesign changes presentation and local interaction only. It must preserve the existing community quest packet contract, reward behavior, Task List and My Progress semantics, native window lifecycle, and snapshot-driven rendering performance.

## Current Problems

The current `520 x 250` window is functional but visually flat:

- The three rows have almost identical visual weight.
- The objective, category, progress, reset time, and reward compete within each row.
- Reset time is repeated three times even though it is shared by the whole daily mission set.
- Reward icons float at the right edge without a clear relationship to completion.
- The active tab and the current reading mode are visually weak.
- The layout uses the available width poorly and does not feel like a purpose-built NosTale system window.

## Goals

- Make the window look like an official NosTale feature rather than a modern overlay.
- Preserve the stock black, bronze, and muted-blue UI language, bitmap typography, title bar, tabs, close button, and panel descriptors.
- Keep all three missions visible at all times in the left pane.
- Give the selected mission a clear objective, progress, reset time, and contextual status in the right pane.
- Keep reward information interactive on Task List through the existing stock buff-card information window.
- Make My Progress clearly about personal contribution rather than duplicating Task List.
- Preserve one-shot rendering after a new snapshot and avoid any per-message widget rebuild.
- Preserve native generation leases and the existing crash-hardening rules for cached widgets.

## Non-Goals

- No server packet, database, reward, or reset-rule changes.
- No new community mission types.
- No custom web-style typography, rounded cards, gradients unrelated to stock assets, or Arcane branding.
- No new `.NOS` image assets are required for the window frame.
- No background UI worker and no periodic full-window refresh.
- No deletion or replacement of unrelated native UI systems.

## Approved Visual Direction

The approved direction is the Split Mission Journal:

- Approximate outer size: `580 x 300` pixels.
- Existing stock title bar and close control remain at the top.
- Existing Task List and My Progress tabs remain directly below the title bar.
- The body is divided into a `180`-pixel mission navigator and a larger detail pane.
- The left pane shows all visible missions, their compact progress value, and a restrained selected-row treatment.
- The right pane shows one selected mission with a larger title, objective, progress treatment, reset time, and contextual footer panel.
- The first visible mission is selected when the window is created. The selected mission remains stable when switching tabs if that mission is still present.

Exact dimensions may move by a few pixels during native-client visual testing, but the two-pane hierarchy must remain intact.

## Interaction Model

### Mission selection

- A left click on a visible mission row selects it.
- Selection changes local UI state only and sends no packet.
- Selecting a row refreshes only the detail pane.
- Hidden or unavailable rows cannot be selected.
- If the selected row disappears after a snapshot, selection falls back to the first visible row.

### Task List

The left pane displays community progress for each mission. The detail pane displays:

- Mission title.
- Objective text.
- Community progress value and progress bar.
- Shared daily reset time.
- Completion state.
- Interactive reward buff icon and reward name.

Right-clicking or hovering the reward continues to use the existing stock buff-card information behavior.

### My Progress

The left pane displays the player's contribution percentage or completion state for each mission. The detail pane displays:

- Mission title and objective.
- Personal contribution percentage and numerator/denominator.
- Contribution progress bar.
- Shared daily reset time.
- A contribution status panel in place of the reward panel.

The reward slot remains hidden in this mode, preserving current behavior.

### Completed state

- Completed community missions use a restrained stock gold/green selected treatment and the label `Completed`.
- Completed personal contributions use the same treatment with `Contribution completed`.
- Completion is informational. It does not create a claim button or change automatic reward delivery.

### Existing window behavior

The following behavior remains unchanged:

- Dragging from the title region.
- Escape to close.
- Stock close button.
- Task List and My Progress tab callbacks.
- Screen-transition hiding and lease invalidation.
- Reward hover and right-click information behavior.

## Native Widget Structure

The window remains a native client widget tree built in `bridge.c`.

### Persistent window widgets

- Outer frame panel.
- Title label and close button.
- Two tab panels and tab labels.
- Body panel.
- Left navigation panel.
- Right detail panel.
- Shared reset label.
- Detail title, objective, progress, and status labels.
- Progress track and progress fill widgets.
- One detail reward slot.
- One detail reward name label.

### Per-mission widgets

Each of the three mission rows owns only the widgets needed for the left navigator:

- Row panel.
- Mission title label.
- Compact progress/status label.

The current per-row reward slots are replaced by the single selected-mission reward slot in the detail pane. Reward-card data stays cached per mission so selection can reconfigure that slot without a new packet.

All persistent widget references must remain `ArcaneNativeLease` values. No new raw persistent widget pointer is allowed.

## Stock Progress Treatment

Authenticity requires a stock client progress treatment rather than a hand-drawn modern bar.

Before implementing the progress widgets, inspect the live client or Ghidra project for an existing stock progress-bar constructor and descriptor used by a comparable NosTale mission or status window. Reuse that constructor/descriptor when it is safe for this client build.

If a dedicated stock progress widget cannot be reused safely, use stock inset panel descriptors for the track and fill. Do not introduce a custom Direct2D, GDI, or off-thread renderer.

The progress fill width is clamped from `0` to `100` percent and must never produce inverted or out-of-bounds rectangles.

## Runtime Data Contract

The current C bridge receives a combined title/description string and a combined progress/time string. The split journal needs structured values.

Refactor the Rust-side formatting into separate helpers:

- Mission title.
- Mission objective.
- Active-tab progress label.
- Active-tab progress percentage.
- Active-tab completion state.
- Shared reset text.

Extend the native bridge contract so each row update receives the structured fields required by the navigator and detail pane. Set the shared reset text once per snapshot rather than embedding it in every row.

The Rust runtime remains authoritative for community versus personal progress calculations. The C bridge must not parse formatted strings to recover numbers.

## Rendering and Performance

- The native widget tree is constructed once per valid screen generation.
- A new `cqst` snapshot sets the existing one-shot render flag.
- Tab changes request one re-render using the already cached snapshot.
- Mission selection updates only local widget visibility, text, bounds, and reward-slot configuration.
- Ordinary Windows messages do not rebuild rows or reapply snapshot data.
- Progress widgets update only after a snapshot, tab change, or mission selection.
- No polling loop is added.

This preserves the fix for the previous severe lag when the Community Mission window was open.

## Lifecycle and Crash Safety

- Validate the live root before creating the window.
- Cache all new widgets with the correct screen generation lease.
- Clear hover state before replacing or hiding the selected reward slot.
- Release prior reward-slot data before configuring a different mission.
- Reset selection, dragging, hover, pressed, and detail-slot state on screen exit.
- Guard all native entry points with the existing structured exception handling boundary.
- Keep widget mutation on the client UI thread.
- Do not weaken debugger protection or native safety checks.

## Empty and Partial Data

- While waiting for the first snapshot, show the frame and tabs with a single muted `Waiting for mission data...` label.
- Hide the waiting label after at least one visible row is rendered.
- If only one or two rows are present, render only those rows and select the first visible one.
- Unknown mission types use the existing generic Community Mission title and safe fallback objective.

## Files in Scope

Expected production modifications:

- `crates/arcane-sdk-dll/native/bridge.c`
- `crates/arcane-sdk-dll/src/lib.rs`

Expected design and implementation documentation:

- `docs/superpowers/specs/2026-07-10-community-mission-split-journal-design.md`
- A separate implementation plan under `docs/superpowers/plans/`

No production files are expected to be deleted. No unrelated configuration or `.NOS` archive should be modified for this redesign.

## Verification Strategy

### Focused automated verification

- Add a source-contract regression for the split-journal widget hierarchy.
- Add a regression proving structured progress values are sent to the C bridge instead of parsed from formatted text.
- Add a regression for progress percentage clamping.
- Add a regression proving My Progress hides the reward slot.
- Add a regression for selected-row fallback when a row becomes unavailable.
- Preserve the existing one-shot `render_pending` regression.
- Preserve native lease and screen-root validation regressions.

### Build verification

- Run the focused Community Mission tests.
- Run the full `arcane-sdk-dll` test suite.
- Build the x86 release DLL.

### Local client smoke test

Deploy the verified DLL to `C:\ArcaneLocalhost` and restart the client. Verify:

- Initial first-row selection.
- All three left rows are readable.
- Selection changes the right detail pane.
- Task List and My Progress show the correct distinct data.
- Progress bars match numeric values.
- Reward hover and right-click information still work on Task List.
- Reward UI is hidden on My Progress.
- Completed and incomplete states render correctly.
- Dragging, Escape, and close button still work.
- Reopening and map/screen transitions do not leave stale widgets.
- The window remains responsive while open and logs show no repeated row rebuild.

## Rollback

The redesign is isolated to the Community Mission native widget construction, structured row update contract, and related tests. Rollback restores the previous window construction and FFI signature without changing server data or community mission packets.
