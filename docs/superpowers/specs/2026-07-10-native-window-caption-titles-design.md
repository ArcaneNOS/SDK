# Native Window Caption Titles Design

**Status:** Approved for implementation
**Date:** 2026-07-10
**Scope:** `crates/arcane-sdk-dll` native Community Mission and Event Timers caption titles only

## Goal

Make the `Community mission` and `Event timers` caption text slightly larger and more authentic to the stock NosTale interface. Keep both titles vertically centered in their caption bars, and left-align `Event timers` instead of centering it horizontally.

## Existing behavior to preserve

- Do not change either window's initial screen position, dimensions, centering behavior, drag behavior, close behavior, or reopen position.
- Keep `Community mission` at its current horizontal inset and alignment.
- Keep `Event timers` at its current horizontal inset while changing only its text alignment.
- Do not alter body labels, timer rows, waiting text, mission tabs, mission details, close buttons, panels, packet contracts, lifecycle handling, or native widget ownership.
- Keep the client stock TEW label renderer and existing white title color.

## Ghidra-verified native label contract

The `TEWLabels` constructor at `Arcane.exe+0xA1CD4` initializes the title-relevant style bytes as follows:

- `label + 0x72`: text scale, stock default `1`.
- `label + 0x73`: font selector, stock default `4`.
- `label + 0x7C`: text alignment mode, stock default `3`.

The renderer at `Arcane.exe+0x9F804` proves the alignment modes used here:

- `1`: left-aligned horizontally and centered vertically.
- `3`: centered horizontally and vertically.

The current generic label constructor writes mode `1`, so Community Mission already has the desired left and vertical alignment. The Event Timers shared large-label helper overwrites that byte with `3`, which causes the reported horizontal centering. The same helper is also used by timer row and waiting labels, so changing it would create unrelated UI regressions.

Stock client windows commonly combine font selector `4` with scale `2` for prominent native labels. This is the selected modest title-size increase.

## Selected implementation

Add one dedicated caption-title styling helper in `bridge.c`. It writes only the three verified style bytes needed by title labels:

- scale `2`;
- font `4`;
- alignment mode `1`.

Apply the helper immediately after constructing `g_community_quest_window_title` and `g_status_timer_window_title`.

The helper is intentionally separate from `arcane_status_timer_style_large_label_text`. Timer body labels retain their current scale, font, and alignment. Existing title bounds remain unchanged:

- Community Mission: left inset `8`, top `5`, right `window width - 34`, bottom `24`.
- Event Timers: left inset `12`, top `5`, right `window width - 34`, bottom `28`.

These bounds leave the window layouts and close-button spacing untouched while alignment mode `1` vertically centers the larger stock-font title inside each existing caption label rectangle.

## Regression protection

Add native source-contract tests that prove:

- a dedicated caption helper uses scale `2`, font `4`, and alignment `1`;
- both caption title objects call the dedicated helper;
- the Event Timers shared body-label helper remains unchanged;
- the existing Community Mission and Event Timers title bounds remain unchanged;
- Event Timers first-open centering and dragged-position preservation code remains unchanged.

Run the focused tests first, then the complete `arcane-sdk-dll` test suite and the release build.

## Delivery

- Copy the verified release DLL to `C:\ArcaneLocalhost` and `C:\Arcane` using the existing SDK deployment workflow.
- Push the target branch without staging unrelated `.superpowers/` or local deployment logs.
- Publish the exact release artifact to the CDN.
- Verify manifest and payload size/SHA-256 parity for root/client, versioned/unversioned, and legacy unversioned SDK URLs.
- Purge or invalidate the Worker cache path if any unversioned response is stale, then repeat the parity checks.
