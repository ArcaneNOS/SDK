# Event Timers Stable Agenda Design

**Status:** Approved for implementation planning  
**Date:** 2026-07-10  
**Scope:** `crates/arcane-sdk-dll` native Event Timers window only

## Goal

Replace the current four large flat timer panels with an authentic NosTale-style Stable Agenda window that is easier to scan, keeps inactive events visible, emphasizes the next meaningful timer transition, and can accept additional event rows without duplicating native layout logic.

The redesign must preserve the current timer data, shortcut button, packet contract, main-thread countdown updates, non-modal behavior, drag/close behavior, and native widget safety.

## Non-goals

- Do not add Caligor, Amarok, Asgobas Instant Combat, Clol, or any other deferred timer in this release.
- Do not change the `arc_timers` request or `arc_tmr` response packet contract.
- Do not change the Event Timers shortcut icon or qnaml prompt positioning.
- Do not add custom event artwork, new `.NOS` assets, animation, custom branding, or guessed native descriptors.
- Do not publish to the CDN as part of implementation. The first deployment target is `C:\ArcaneLocalhost`.
- Do not add scrolling or paging in this release.

## Existing behavior to preserve

- The window is non-modal so movement and normal UI input remain usable.
- It opens centered only when first constructed and keeps its dragged position after close/reopen.
- It is draggable through the stock caption bar, non-resizable, closable through the stock close button, and closable with Escape.
- The four existing rows remain in this stable order:
  1. Instant Combat
  2. Act 4
  3. Zenas Time Space
  4. Erenia Time Space
- Countdown rendering remains on the captured client UI thread and advances at most once per second.
- Map, login, character-select, and screen transitions close the window and invalidate native widget leases.
- Invalid or unrelated packets are ignored without replacing the last valid snapshot.

## Selected visual direction

The approved direction is **Stable Agenda**.

The form keeps the client’s stock dark frame, caption bar, close button, panel descriptors, text renderer, and shadows. The content area contains stable horizontal agenda rows rather than cards or a dynamically reordered priority queue.

Each row has three visual zones:

1. **Event identity:** event title on the left.
2. **Context:** a concise secondary line beneath the title.
3. **Time state:** a large right-aligned countdown with a smaller phase label beneath it.

Rows never move when their countdown or phase changes. There is no animation.

### Visual hierarchy

- The event with the nearest non-negative timer transition receives a thin stock-gold left edge and a gold event title.
- Other running or scheduled rows use pale neutral title text, ivory countdown text, and muted beige context text.
- Inactive rows remain visible and use subdued grey text.
- If all events are inactive, no row is highlighted.
- Alternating restrained dark row tones separate entries without adding custom drawing effects.
- No per-event icons are used because exact official descriptors do not exist for all four entries in the verified client contract. The implementation must not substitute unrelated assets.

## Window geometry

- Target width: `520` client pixels.
- Four-row height: `292` client pixels.
- Caption/body alignment must follow the existing stock native form insets.
- Agenda row height: `54` pixels.
- Agenda row gap: `5` pixels.
- The height is derived from the number of visible rows:

  ```text
  window_height = 61
                + visible_row_count * row_height
                + max(visible_row_count - 1, 0) * row_gap
  ```

- The native row pool supports at most eight rows. At eight rows the calculated height is `528` pixels. The window grows vertically as rows are added, while preserving its top-left position and remaining clamped to the client viewport.
- With the current four rows, no scrollbar or paging control is present.
- Supporting more than eight rows requires a separate paging design and is outside this scope.

## Structured timer model

Rust remains authoritative for timer meaning. It converts a decoded `StatusTimerSnapshot` into an ordered collection of structured agenda rows.

Each row contains:

- Stable event key.
- Display title.
- Context/detail text.
- Primary countdown text.
- Phase label.
- Phase enum or native state code.
- Optional non-negative remaining seconds used for urgency ranking.
- Inactive flag.
- Highlighted flag.

The native C bridge must not parse display strings to infer timer meaning or styling.

### Current row mapping

#### Instant Combat

- Detail: `Next scheduled event` when scheduled.
- Countdown: formatted remaining time.
- Phase: `Starts in`.
- At zero: countdown `Now`, phase `Starting`.
- Inactive: countdown `-`, phase `Not running`.

#### Act 4

- Detail contains clamped Angel percentage, Demon percentage, and raid element when available.
- Countdown: active raid remaining time.
- Phase: `Raid ends in`.
- At zero: countdown `Now`, phase `Raid ending`.
- Without an active raid: percentages remain visible, countdown `-`, phase `No active raid`.

#### Zenas Time Space and Erenia Time Space

- State `2`: detail `PvP event running`, phase `Ends in`.
- State `1`: detail `Audience phase`, phase `Opens in`.
- At zero: countdown `Now`, with phase `Ending` or `Opening` according to state.
- Any other state: countdown `-`, phase `Not running`.

## Urgency selection

The highlighted row is selected entirely in Rust:

1. Consider rows with a non-negative remaining-seconds value.
2. Choose the smallest remaining value, regardless of whether that transition starts, opens, or ends an event.
3. Resolve ties using the stable display order.
4. If no row has a valid countdown, highlight nothing.

This is a visual emphasis only. Rows are never reordered.

## Native widget architecture

The C bridge owns one persistent leased widget tree:

- Stock native form.
- Stock caption/title and close button.
- Stock body panel.
- Dedicated waiting label.
- Eight preconstructed leased agenda row panels.
- Per row: title label, detail label, countdown label, and phase label.

Unused rows remain hidden. No persistent raw widget pointer may bypass `ArcaneNativeLease`.

The redesign reuses already verified native form, panel, label, visibility, geometry, and text contracts. It must not add a client-build-specific RVA without fresh Ghidra proof and a source-contract regression.

## Render transaction

The Rust/C boundary becomes a structured transaction:

1. `begin` stages the visible-row count and loading state without mutating the visible tree.
2. `update` copies one structured row into bounded native buffers and records its state.
3. `commit` validates the complete update, resizes the form, assigns changed text/colors, and shows the committed rows.

Requirements:

- A failed or incomplete transaction must not display a mixture of old and new rows.
- Native text buffers are fixed-capacity and always NUL-terminated.
- Widget creation occurs once per valid screen/root generation, not once per second.
- The one-second tick may submit structured values, but the bridge updates a label or color only when its cached value changed.
- Loading uses the dedicated waiting label rather than a fake timer row.
- Closing the window stops the one-second render path through the existing Rust `active` flag.

## Extensibility

Adding a timer within the eight-row capacity requires:

1. Extending the decoded snapshot when the server packet gains the field.
2. Adding one Rust row builder entry with its stable key and formatting rules.
3. Adding pure formatting and urgency tests.

It must not require new C row structs, duplicated construction code, new hit-testing logic, or manual geometry branches.

The current release continues to decode and render only the existing first timer slice. Deferred packet fields remain intentionally ignored.

## Lifecycle and safety

- All live widget creation and mutation remains on the captured client UI thread.
- Close and screen-exit paths hide the form, clear cached row content, and invalidate local visible-state bookkeeping.
- A changed root or native generation reconstructs the leased widget tree and never reuses stale widgets.
- The form hide path must not construct a new window merely to hide it.
- Invalid widget leases, missing roots, invalid native functions, and malformed packets fail closed without native dispatch.
- The redesign must preserve current debounce behavior for the shortcut button.

## Verification

### Pure Rust tests

- Existing packet decoding remains unchanged.
- Stable order for all four rows.
- Instant Combat scheduled, zero, and inactive states.
- Act 4 percentages, raid element, active raid, zero, and no-raid states.
- Zenas/Erenia running, opening, zero, and inactive states.
- Countdown formatting at seconds, minutes, and hours.
- Nearest-transition highlight selection.
- Stable tie-breaking.
- No highlight when every row is inactive.
- Future fifth-row construction does not require native changes.

### Native source-contract tests

- Stock form and panel contract remains in use.
- Every persistent widget is lease-backed.
- Exactly eight reusable row widget groups are constructed.
- Structured `begin/update/commit` exports exist.
- Text is copied into bounded buffers.
- Window height is calculated from committed visible rows.
- No per-tick widget construction or row destruction occurs.
- No custom asset or fallback descriptor path is introduced.
- Hide/screen-exit paths clear local state without creating a form.

### Existing regressions

The complete DLL test suite must continue proving:

- Non-modal Event Timers behavior.
- First-open centering and dragged-position preservation.
- Disabled native resize border.
- Stock readable styling.
- Shortcut icon and qnaml positioning.
- UI-thread-only native commits and lease-generation rejection.

### Local client smoke test

After a successful x86 release build and hash-verified deployment to `C:\ArcaneLocalhost`:

1. Open the Event Timers window from the existing shortcut.
2. Confirm the dedicated loading state appears before data.
3. Confirm all four rows remain visible in stable order.
4. Confirm countdowns update once per second without row reconstruction or visible flicker.
5. Confirm the nearest transition receives the only gold emphasis.
6. Confirm inactive entries remain visible and muted.
7. Confirm Act 4 percentages and raid details remain readable.
8. Confirm close button, Escape, dragging, reopen position, movement, and other UI input still work.
9. Change map/screen and reopen; confirm no stale widgets or state.
10. Inspect SDK logs for native exceptions, repeated construction, or per-message render spam.

No server restart is required for this SDK-only redesign. A client restart is required after local deployment.
