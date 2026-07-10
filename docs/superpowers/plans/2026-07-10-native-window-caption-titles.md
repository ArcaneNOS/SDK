# Native Window Caption Titles Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Restyle only the Community Mission and Event Timers caption titles with a slightly larger stock NosTale font, left alignment, and vertical centering while preserving both windows' placement and body UI.

**Architecture:** A dedicated native caption-title helper writes the three Ghidra-verified TEW label style bytes for scale, font, and alignment. Both caption labels call that helper, while the existing shared Event Timers body-label helper and all window geometry remain untouched.

**Tech Stack:** Rust 2024 source-contract tests, MSVC C with x86 Delphi-style native widgets, Ghidra MCP evidence from `Arcane.exe`, `i686-pc-windows-msvc`, Cargo, PowerShell release packaging, B2/Cloudflare CDN publication.

---

## File Map

- Modify `crates/arcane-sdk-dll/src/lib.rs`
  - Add one source-contract regression test for caption-only styling and unchanged title geometry/body helper behavior.
- Modify `crates/arcane-sdk-dll/native/bridge.c`
  - Add caption-title constants and a dedicated style helper.
  - Apply the helper to Community Mission and Event Timers title labels only.
- Do not modify window centering, dragging, bounds, rows, mission body controls, packets, `.NOS` files, server code, or launcher configuration.
- Never stage `.superpowers/` or `deploy-arcane-sdk.log`.

## Task 1: Lock the caption contract with a failing test

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs`
- Test: `crates/arcane-sdk-dll/src/lib.rs`

- [ ] **Step 1: Add the source-contract regression test**

Add this test beside the existing native Event Timers window tests:

```rust
#[test]
fn native_caption_titles_use_stock_font_and_left_vertical_alignment() {
    let bridge = include_str!("../native/bridge.c");

    for expected in [
        "ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE 2",
        "ARCANE_NATIVE_CAPTION_TITLE_TEXT_FONT 4",
        "ARCANE_NATIVE_CAPTION_TITLE_TEXT_ALIGNMENT 1",
    ] {
        assert!(
            bridge.contains(expected),
            "missing native caption title contract: {expected}",
        );
    }

    let title_style = bridge
        .split("static void arcane_native_style_window_caption_title")
        .nth(1)
        .and_then(|section| section.split("static void").next())
        .expect("dedicated native caption title style helper should exist");
    assert!(title_style.contains(
        "style[0] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE;"
    ));
    assert!(title_style.contains(
        "style[1] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_FONT;"
    ));
    assert!(title_style.contains(
        "style[10] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_ALIGNMENT;"
    ));

    let community_title = bridge
        .split("g_community_quest_window_title = arcane_community_quest_create_label(")
        .nth(1)
        .and_then(|section| section.split("close_button =").next())
        .expect("Community Mission caption title construction should exist");
    assert!(community_title.contains("g_community_quest_window,\n        8,\n        5,"));
    assert!(community_title.contains("ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 34,\n        24,"));
    assert!(community_title.contains(
        "arcane_native_style_window_caption_title(g_community_quest_window_title);"
    ));

    let status_title = bridge
        .split("g_status_timer_window_title = arcane_community_quest_create_label(")
        .nth(1)
        .and_then(|section| section.split("close_button =").next())
        .expect("Event Timers caption title construction should exist");
    assert!(status_title.contains("g_status_timer_window,\n        12, 5,"));
    assert!(status_title.contains("ARCANE_STATUS_TIMER_WINDOW_WIDTH - 34, 28,"));
    assert!(status_title.contains(
        "arcane_native_style_window_caption_title(g_status_timer_window_title);"
    ));
    assert!(!status_title.contains(
        "arcane_status_timer_style_large_label_text(g_status_timer_window_title);"
    ));

    let body_style = bridge
        .split("static void arcane_status_timer_style_large_label_text")
        .nth(1)
        .and_then(|section| {
            section.split("static void arcane_status_timer_style_countdown_text").next()
        })
        .expect("Event Timers body-label helper should exist");
    assert!(body_style.contains("style[0] = ARCANE_STATUS_TIMER_TEXT_SCALE;"));
    assert!(body_style.contains("style[1] = ARCANE_STATUS_TIMER_TEXT_FONT;"));
    assert!(body_style.contains("style[10] = ARCANE_STATUS_TIMER_TEXT_SHADOW_MODE;"));
}
```

- [ ] **Step 2: Run the focused test and verify RED**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_caption_titles_use_stock_font_and_left_vertical_alignment -- --nocapture
```

Expected: the test fails because `ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE 2` and the dedicated helper do not exist yet.

## Task 2: Implement the dedicated native caption style

**Files:**
- Modify: `crates/arcane-sdk-dll/native/bridge.c`
- Test: `crates/arcane-sdk-dll/src/lib.rs`

- [ ] **Step 1: Add the verified caption style constants**

Add these beside the existing native label offsets:

```c
#define ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE 2
#define ARCANE_NATIVE_CAPTION_TITLE_TEXT_FONT 4
#define ARCANE_NATIVE_CAPTION_TITLE_TEXT_ALIGNMENT 1
```

- [ ] **Step 2: Add the caption-only helper**

Add this immediately after `arcane_community_quest_set_label_color`:

```c
static void arcane_native_style_window_caption_title(uintptr_t label)
{
    uint8_t* style;

    if (label == 0)
    {
        return;
    }

    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    style[0] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE;
    style[1] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_FONT;
    style[10] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_ALIGNMENT;
}
```

- [ ] **Step 3: Style only the two caption labels**

Immediately after the Community Mission title construction, add:

```c
arcane_native_style_window_caption_title(g_community_quest_window_title);
```

Replace the Event Timers title-only call:

```c
arcane_status_timer_style_large_label_text(g_status_timer_window_title);
```

with:

```c
arcane_native_style_window_caption_title(g_status_timer_window_title);
```

Do not change `arcane_status_timer_style_large_label_text` or either title's bounds.

- [ ] **Step 4: Run the focused test and verify GREEN**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_caption_titles_use_stock_font_and_left_vertical_alignment -- --nocapture
```

Expected: the focused regression passes.

- [ ] **Step 5: Run the existing position-preservation regression**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc status_timer_window_preserves_dragged_position_after_close -- --nocapture
```

Expected: the existing first-open centering and reopen position test passes unchanged.

- [ ] **Step 6: Review and commit the implementation**

Run:

```powershell
git diff --check
git diff -- crates/arcane-sdk-dll/src/lib.rs crates/arcane-sdk-dll/native/bridge.c
git add -- crates/arcane-sdk-dll/src/lib.rs crates/arcane-sdk-dll/native/bridge.c
git diff --cached --name-only
git commit -m "fix: align native window caption titles"
```

Expected: only the two intended source files are committed; local `.superpowers/` state and deployment logs remain untracked.

## Task 3: Verify, build, deploy, push, and publish

**Files:**
- Build: `target/i686-pc-windows-msvc/release/arcane_sdk_dll.dll`
- Package: `dist/EWSF.EWS`, `dist/arcane_sdk_dll.dll`
- Deploy: `C:\ArcaneLocalhost\EWSF.EWS`, `C:\ArcaneLocalhost\arcane_sdk_dll.dll`, `C:\Arcane\EWSF.EWS`, `C:\Arcane\arcane_sdk_dll.dll`
- Publish: generated launcher manifest and CDN objects through `scripts/publish-launcher-update.ps1`

- [ ] **Step 1: Run the complete SDK test suite**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc
powershell -ExecutionPolicy Bypass -File scripts/assert-dual-client-packaging.ps1
```

Expected: all SDK tests, including the new caption regression, pass; packaging self-tests exit `0`.

- [ ] **Step 2: Build and package the exact release payload**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build.ps1
Get-FileHash -Algorithm SHA256 target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll, dist\EWSF.EWS, dist\arcane_sdk_dll.dll
Get-Item target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll, dist\EWSF.EWS, dist\arcane_sdk_dll.dll | Select-Object FullName, Length
```

Expected: the three payloads exceed 1 MB and have identical sizes and SHA-256 hashes.

- [ ] **Step 3: Deploy the exact payload to both client folders**

After confirming `Arcane.exe`, `localhost.exe`, and `NostaleClientX.exe` are not running, copy the release DLL to the four targets and compare every hash to the release source.

Expected: all four deployed SDK files exactly match the release DLL. No server restart is required; a client restart is required to load the replacement DLL.

- [ ] **Step 4: Push the committed branch**

Run:

```powershell
git status --short
git push -u origin codex/sdk-client-crash-hardening-impl
```

Expected: the remote branch advances through the design, plan, and implementation commits; unrelated untracked files are not pushed.

- [ ] **Step 5: Publish the tested `C:\Arcane` payload**

Run:

```powershell
$version = Get-Date -Format 'yyyy.MM.dd.HHmmss'
powershell -ExecutionPolicy Bypass -File scripts/publish-launcher-update.ps1 -GameFolder 'C:\Arcane' -Version $version -PatchNotes 'Improved native Community Mission and Event Timers caption titles'
```

Expected: manifest generation, B2 upload, Cloudflare purge, and built-in CDN hash/size verification all succeed.

- [ ] **Step 6: Independently verify every public SDK route**

Read the published manifest and compare its SDK hash and size to the local release. Download and hash root/client, versioned/unversioned, and legacy unversioned SDK URLs.

Expected: every route returns the exact published byte length and SHA-256. If an unversioned Worker response is stale, issue a zone-wide cache purge and repeat the entire route matrix until all values agree.

- [ ] **Step 7: Final repository and artifact audit**

Run:

```powershell
git status --short
git log --oneline -8
git diff --check
```

Expected: source and documentation commits are present, the branch is pushed, public bytes are proven current, and only known local `.superpowers/` state or deployment logs remain untracked.

## Plan Self-Review

- Spec coverage: stock font, modest size increase, Event Timers left alignment, both titles' vertical centering, unchanged Community Mission horizontal placement, and unchanged window placement all have direct regression or source checks.
- Scope: the plan touches only the two caption labels and their source-contract test; body labels and window geometry are explicit non-goals.
- Type consistency: the constants and helper names are identical in the test and C implementation steps.
- Delivery: local payload parity, branch push, manifest parity, versioned/unversioned URL checks, and stale Worker cache recovery are explicit.
