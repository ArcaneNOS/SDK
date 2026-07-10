# Event Timers Stable Agenda Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the flat Event Timers list with the approved authentic NosTale Stable Agenda while preserving the existing four timers, one-second UI-thread updates, native lifecycle safety, and future row extensibility.

**Architecture:** Rust converts the existing `arc_tmr` snapshot into structured agenda rows and selects the nearest transition. The C bridge owns an eight-row leased widget pool and receives each render through an atomic begin/update/commit transaction, resizing the stock form from the committed row count and mutating only changed labels or styles.

**Tech Stack:** Rust 2024, MSVC C with x86 Delphi-style inline assembly, `i686-pc-windows-msvc`, native TEW/TNT client widgets, Cargo tests, PowerShell release build/deploy, `C:\ArcaneLocalhost` smoke testing.

---

## File Map

- Modify `crates/arcane-sdk-dll/src/lib.rs`
  - Structured Event Timer agenda row model.
  - Nearest-transition selection.
  - Structured native FFI transaction.
  - Pure formatting/ordering tests and native source-contract tests.
- Modify `crates/arcane-sdk-dll/native/bridge.c`
  - Eight-row leased Stable Agenda tree.
  - Fixed-capacity staged and committed row buffers.
  - Atomic begin/update/commit exports.
  - Changed-only label/style mutation and adaptive form height.
  - Loading, hide, close, and root-generation reset behavior.
- Do not modify packet decoding outside the current `arc_tmr` first-slice fields.
- Do not modify the shortcut icon, qnaml prompt positioning, `.NOS` archives, server code, or CDN artifacts.
- Never stage `.superpowers/` or `deploy-arcane-sdk.log`.

## Existing contracts to retain

- `StatusTimerNativeRuntimeState::poll_render_tick` remains the only one-second render driver and stays on the client main/UI thread.
- The window remains non-modal, draggable, non-resizable, Escape-closeable, and position-preserving after close/reopen.
- The existing `arc_timers` request and `arc_tmr` response are unchanged.
- The display order remains Instant Combat, Act 4, Zenas Time Space, Erenia Time Space.
- The existing verified native form, panel, label, close-button, visibility, geometry, and lease contracts are reused. No new RVA is needed.

---

### Task 1: Add the Structured Stable Agenda Row Model

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs:171`
- Modify: `crates/arcane-sdk-dll/src/lib.rs:976-1395`
- Test: `crates/arcane-sdk-dll/src/lib.rs:10434-10489`

- [ ] **Step 1: Write failing pure-model tests**

Add these tests beside the existing status-timer packet tests:

```rust
fn status_timer_agenda_test_snapshot(received_at: Instant) -> StatusTimerSnapshot {
    StatusTimerSnapshot {
        instant_combat_seconds: 120,
        act4_angel_percent: 20,
        act4_demon_percent: 80,
        act4_raid_element: "Hatus".to_owned(),
        act4_raid_seconds: 840,
        zenas_pvp_state: 2,
        zenas_pvp_seconds: 1440,
        erenia_pvp_state: 1,
        erenia_pvp_seconds: 2640,
        received_at,
    }
}

#[test]
fn status_timer_agenda_keeps_stable_order_and_highlights_nearest_transition() {
    let received_at = Instant::now();
    let rows = status_timer_agenda_rows(
        &status_timer_agenda_test_snapshot(received_at),
        received_at,
    );

    assert_eq!(rows.len(), 4);
    assert_eq!(rows[0].key, StatusTimerEventKey::InstantCombat);
    assert_eq!(rows[1].key, StatusTimerEventKey::Act4);
    assert_eq!(rows[2].key, StatusTimerEventKey::ZenasTimeSpace);
    assert_eq!(rows[3].key, StatusTimerEventKey::EreniaTimeSpace);
    assert_eq!(rows[0].countdown, "2m 00s");
    assert_eq!(rows[0].phase.label(), "Starts in");
    assert!(rows[0].highlighted);
    assert!(rows[1..].iter().all(|row| !row.highlighted));
    assert_eq!(rows[1].detail, "Angel 20% | Demon 80% | Hatus");
}

#[test]
fn status_timer_agenda_keeps_inactive_rows_visible_without_highlight() {
    let received_at = Instant::now();
    let snapshot = StatusTimerSnapshot {
        instant_combat_seconds: -1,
        act4_angel_percent: 101,
        act4_demon_percent: -5,
        act4_raid_element: "Morcos".to_owned(),
        act4_raid_seconds: -1,
        zenas_pvp_state: 0,
        zenas_pvp_seconds: -1,
        erenia_pvp_state: 0,
        erenia_pvp_seconds: -1,
        received_at,
    };

    let rows = status_timer_agenda_rows(&snapshot, received_at);

    assert_eq!(rows.len(), 4);
    assert!(rows.iter().all(|row| row.inactive));
    assert!(rows.iter().all(|row| !row.highlighted));
    assert!(rows.iter().all(|row| row.countdown == "-"));
    assert_eq!(rows[0].phase, StatusTimerAgendaPhase::NotRunning);
    assert_eq!(rows[1].detail, "Angel 100% | Demon 0%");
    assert_eq!(rows[1].phase, StatusTimerAgendaPhase::NoActiveRaid);
}

#[test]
fn status_timer_agenda_highlight_is_generic_for_future_rows_and_stable_ties() {
    let mut rows = vec![
        StatusTimerAgendaRow::test_row(StatusTimerEventKey::InstantCombat, Some(30)),
        StatusTimerAgendaRow::test_row(StatusTimerEventKey::Act4, Some(30)),
        StatusTimerAgendaRow::test_row(StatusTimerEventKey::Future(5), Some(10)),
        StatusTimerAgendaRow::test_row(StatusTimerEventKey::Future(6), None),
        StatusTimerAgendaRow::test_row(StatusTimerEventKey::Future(7), Some(10)),
    ];

    status_timer_mark_nearest_transition(&mut rows);

    assert_eq!(rows.len(), 5);
    assert!(rows[2].highlighted);
    assert!(!rows[4].highlighted, "stable order must break equal-time ties");
}
```

Add this test-only constructor inside `impl StatusTimerAgendaRow`:

```rust
#[cfg(test)]
fn test_row(key: StatusTimerEventKey, remaining_seconds: Option<i32>) -> Self {
    Self {
        key,
        title: "Test",
        detail: String::new(),
        countdown: remaining_seconds
            .map(format_status_timer_seconds)
            .unwrap_or_else(|| "-".to_owned()),
        phase: if remaining_seconds.is_some() {
            StatusTimerAgendaPhase::StartsIn
        } else {
            StatusTimerAgendaPhase::NotRunning
        },
        remaining_seconds,
        inactive: remaining_seconds.is_none(),
        highlighted: false,
    }
}
```

- [ ] **Step 2: Run the new tests and verify red state**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc status_timer_agenda_ -- --nocapture
```

Expected: compilation fails because `StatusTimerAgendaRow`, `StatusTimerEventKey`, `StatusTimerAgendaPhase`, and `status_timer_agenda_rows` do not exist.

- [ ] **Step 3: Add the structured agenda types and builders**

Add after `StatusTimerSnapshot`:

```rust
const STATUS_TIMER_NATIVE_ROW_CAPACITY: usize = 8;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum StatusTimerEventKey {
    InstantCombat,
    Act4,
    ZenasTimeSpace,
    EreniaTimeSpace,
    Future(u32),
}

#[repr(u32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum StatusTimerAgendaPhase {
    NotRunning = 0,
    StartsIn = 1,
    Starting = 2,
    RaidEndsIn = 3,
    RaidEnding = 4,
    EndsIn = 5,
    Ending = 6,
    OpensIn = 7,
    Opening = 8,
    NoActiveRaid = 9,
}

impl StatusTimerAgendaPhase {
    fn label(self) -> &'static str {
        match self {
            Self::NotRunning => "Not running",
            Self::StartsIn => "Starts in",
            Self::Starting => "Starting",
            Self::RaidEndsIn => "Raid ends in",
            Self::RaidEnding => "Raid ending",
            Self::EndsIn => "Ends in",
            Self::Ending => "Ending",
            Self::OpensIn => "Opens in",
            Self::Opening => "Opening",
            Self::NoActiveRaid => "No active raid",
        }
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
struct StatusTimerAgendaRow {
    key: StatusTimerEventKey,
    title: &'static str,
    detail: String,
    countdown: String,
    phase: StatusTimerAgendaPhase,
    remaining_seconds: Option<i32>,
    inactive: bool,
    highlighted: bool,
}

impl StatusTimerAgendaRow {
    fn timed(
        key: StatusTimerEventKey,
        title: &'static str,
        detail: String,
        seconds: i32,
        pending_phase: StatusTimerAgendaPhase,
        now_phase: StatusTimerAgendaPhase,
    ) -> Self {
        if seconds < 0 {
            return Self::inactive(key, title, detail, StatusTimerAgendaPhase::NotRunning);
        }
        Self {
            key,
            title,
            detail,
            countdown: if seconds == 0 {
                "Now".to_owned()
            } else {
                format_status_timer_seconds(seconds)
            },
            phase: if seconds == 0 { now_phase } else { pending_phase },
            remaining_seconds: Some(seconds),
            inactive: false,
            highlighted: false,
        }
    }

    fn inactive(
        key: StatusTimerEventKey,
        title: &'static str,
        detail: String,
        phase: StatusTimerAgendaPhase,
    ) -> Self {
        Self {
            key,
            title,
            detail,
            countdown: "-".to_owned(),
            phase,
            remaining_seconds: None,
            inactive: true,
            highlighted: false,
        }
    }

    #[cfg(test)]
    fn test_row(key: StatusTimerEventKey, remaining_seconds: Option<i32>) -> Self {
        Self {
            key,
            title: "Test",
            detail: String::new(),
            countdown: remaining_seconds
                .map(format_status_timer_seconds)
                .unwrap_or_else(|| "-".to_owned()),
            phase: if remaining_seconds.is_some() {
                StatusTimerAgendaPhase::StartsIn
            } else {
                StatusTimerAgendaPhase::NotRunning
            },
            remaining_seconds,
            inactive: remaining_seconds.is_none(),
            highlighted: false,
        }
    }
}
```

Add these builders after `status_remaining_seconds`:

```rust
fn status_timer_mark_nearest_transition(rows: &mut [StatusTimerAgendaRow]) {
    let nearest = rows
        .iter()
        .enumerate()
        .filter_map(|(index, row)| row.remaining_seconds.map(|seconds| (seconds, index)))
        .min_by_key(|(seconds, index)| (*seconds, *index))
        .map(|(_, index)| index);

    for (index, row) in rows.iter_mut().enumerate() {
        row.highlighted = nearest == Some(index);
    }
}

fn status_timer_act6_agenda_row(
    key: StatusTimerEventKey,
    title: &'static str,
    state: i32,
    seconds: i32,
) -> StatusTimerAgendaRow {
    match state {
        2 => StatusTimerAgendaRow::timed(
            key,
            title,
            "PvP event running".to_owned(),
            seconds,
            StatusTimerAgendaPhase::EndsIn,
            StatusTimerAgendaPhase::Ending,
        ),
        1 => StatusTimerAgendaRow::timed(
            key,
            title,
            "Audience phase".to_owned(),
            seconds,
            StatusTimerAgendaPhase::OpensIn,
            StatusTimerAgendaPhase::Opening,
        ),
        _ => StatusTimerAgendaRow::inactive(
            key,
            title,
            "PvP event".to_owned(),
            StatusTimerAgendaPhase::NotRunning,
        ),
    }
}

fn status_timer_agenda_rows(
    snapshot: &StatusTimerSnapshot,
    now: Instant,
) -> Vec<StatusTimerAgendaRow> {
    let instant_seconds = status_remaining_seconds(
        snapshot.instant_combat_seconds,
        snapshot.received_at,
        now,
    );
    let raid_seconds = status_remaining_seconds(
        snapshot.act4_raid_seconds,
        snapshot.received_at,
        now,
    );
    let angel = snapshot.act4_angel_percent.clamp(0, 100);
    let demon = snapshot.act4_demon_percent.clamp(0, 100);
    let element = match snapshot.act4_raid_element.as_str() {
        "" | "-" | "0" | "Nothing" | "None" => None,
        other => Some(other),
    };
    let act4_detail = if raid_seconds >= 0 {
        match element {
            Some(element) => format!("Angel {angel}% | Demon {demon}% | {element}"),
            None => format!("Angel {angel}% | Demon {demon}% | Raid"),
        }
    } else {
        format!("Angel {angel}% | Demon {demon}%")
    };

    let mut rows = Vec::with_capacity(STATUS_TIMER_NATIVE_ROW_CAPACITY);
    rows.push(StatusTimerAgendaRow::timed(
        StatusTimerEventKey::InstantCombat,
        "Instant Combat",
        "Next scheduled event".to_owned(),
        instant_seconds,
        StatusTimerAgendaPhase::StartsIn,
        StatusTimerAgendaPhase::Starting,
    ));
    rows.push(if raid_seconds < 0 {
        StatusTimerAgendaRow::inactive(
            StatusTimerEventKey::Act4,
            "Act 4",
            act4_detail,
            StatusTimerAgendaPhase::NoActiveRaid,
        )
    } else {
        StatusTimerAgendaRow::timed(
            StatusTimerEventKey::Act4,
            "Act 4",
            act4_detail,
            raid_seconds,
            StatusTimerAgendaPhase::RaidEndsIn,
            StatusTimerAgendaPhase::RaidEnding,
        )
    });
    rows.push(status_timer_act6_agenda_row(
        StatusTimerEventKey::ZenasTimeSpace,
        "Zenas Time Space",
        snapshot.zenas_pvp_state,
        status_remaining_seconds(snapshot.zenas_pvp_seconds, snapshot.received_at, now),
    ));
    rows.push(status_timer_act6_agenda_row(
        StatusTimerEventKey::EreniaTimeSpace,
        "Erenia Time Space",
        snapshot.erenia_pvp_state,
        status_remaining_seconds(snapshot.erenia_pvp_seconds, snapshot.received_at, now),
    ));
    status_timer_mark_nearest_transition(&mut rows);
    rows
}
```

- [ ] **Step 4: Run the model tests**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc status_timer_agenda_ -- --nocapture
```

Expected: all three new tests pass.

- [ ] **Step 5: Commit the structured model**

Run:

```powershell
git add -- crates/arcane-sdk-dll/src/lib.rs
git diff --cached --check
git diff --cached --name-only
git commit -m "feat: structure event timer agenda rows"
```

Expected: only `crates/arcane-sdk-dll/src/lib.rs` is staged and the commit succeeds.

---

### Task 2: Replace the Flat Rust/C Row Contract with a Transaction

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs:1169-1218`
- Modify: `crates/arcane-sdk-dll/src/lib.rs:3080-3092`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:8426-8507`
- Test: `crates/arcane-sdk-dll/src/lib.rs` tests module

- [ ] **Step 1: Write the failing transaction source-contract test**

Add:

```rust
#[test]
fn status_timer_runtime_uses_structured_agenda_transaction() {
    let source = production_lib_source();
    let bridge = include_str!("../native/bridge.c");

    assert!(source.contains("status_timer_agenda_rows(snapshot, now)"));
    assert!(source.contains("arcane_begin_status_timer_window_update"));
    assert!(source.contains("arcane_commit_status_timer_window_update"));
    assert!(bridge.contains("arcane_begin_status_timer_window_update"));
    assert!(bridge.contains("arcane_commit_status_timer_window_update"));
    assert!(!source.contains("arcane_clear_status_timer_window_rows();"));
}
```

- [ ] **Step 2: Run the test and verify it fails**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_runtime_uses_structured_agenda_transaction -- --exact --nocapture
```

Expected: FAIL because the begin/commit exports do not exist and Rust still clears flat rows.

- [ ] **Step 3: Replace the Rust FFI declarations**

Replace the old clear/update declarations with:

```rust
fn arcane_begin_status_timer_window_update(visible_row_count: u32, loading: i32) -> i32;
fn arcane_update_status_timer_window_row(
    row_index: u32,
    title: *const c_char,
    detail: *const c_char,
    countdown: *const c_char,
    phase: *const c_char,
    phase_kind: u32,
    highlighted: i32,
    inactive: i32,
    visible: i32,
) -> i32;
fn arcane_commit_status_timer_window_update() -> i32;
```

- [ ] **Step 4: Switch loading and snapshot rendering to the transaction**

Replace `show_loading_window` and `render_snapshot` with:

```rust
fn show_loading_window(&self) -> bool {
    unsafe {
        if arcane_set_status_timer_window_visible(1) == 0 {
            return false;
        }
        arcane_begin_status_timer_window_update(STATUS_TIMER_RENDER_ROW_COUNT as u32, 1) != 0
            && arcane_commit_status_timer_window_update() != 0
    }
}

fn render_snapshot(&self, snapshot: &StatusTimerSnapshot, now: Instant) -> bool {
    let rows = status_timer_agenda_rows(snapshot, now);
    if rows.len() > STATUS_TIMER_NATIVE_ROW_CAPACITY {
        return false;
    }
    unsafe {
        if arcane_set_status_timer_window_visible(1) == 0
            || arcane_begin_status_timer_window_update(rows.len() as u32, 0) == 0
        {
            return false;
        }
    }

    for (index, row) in rows.iter().enumerate() {
        let Ok(title) = CString::new(row.title) else { return false };
        let Ok(detail) = CString::new(row.detail.replace('\0', " ")) else { return false };
        let Ok(countdown) = CString::new(row.countdown.replace('\0', " ")) else { return false };
        let Ok(phase) = CString::new(row.phase.label()) else { return false };
        unsafe {
            if arcane_update_status_timer_window_row(
                index as u32,
                title.as_ptr(),
                detail.as_ptr(),
                countdown.as_ptr(),
                phase.as_ptr(),
                row.phase as u32,
                row.highlighted as i32,
                row.inactive as i32,
                1,
            ) == 0
            {
                return false;
            }
        }
    }

    unsafe { arcane_commit_status_timer_window_update() != 0 }
}
```

- [ ] **Step 5: Replace the old C exports with compile-safe transaction exports**

Replace `arcane_clear_status_timer_window_rows` and the old row export with:

```c
__declspec(dllexport) int arcane_begin_status_timer_window_update(
    uint32_t visible_row_count,
    int loading)
{
    (void)visible_row_count;
    (void)loading;
    return g_status_timer_window != 0 ? 1 : 0;
}

__declspec(dllexport) int arcane_update_status_timer_window_row(
    uint32_t row_index,
    const char* title,
    const char* detail,
    const char* countdown,
    const char* phase,
    uint32_t phase_kind,
    int highlighted,
    int inactive,
    int visible)
{
    (void)row_index;
    (void)title;
    (void)detail;
    (void)countdown;
    (void)phase;
    (void)phase_kind;
    (void)highlighted;
    (void)inactive;
    (void)visible;
    return g_status_timer_window != 0 ? 1 : 0;
}

__declspec(dllexport) int arcane_commit_status_timer_window_update(void)
{
    return g_status_timer_window != 0 ? 1 : 0;
}
```

- [ ] **Step 6: Replace the old row expectation tests**

Update the two existing packet tests to assert `status_timer_agenda_rows`. The first test’s core assertions become:

```rust
let rows = status_timer_agenda_rows(&snapshot, received_at + Duration::from_secs(60));
assert_eq!(rows[0].countdown, "2m 00s");
assert_eq!(rows[0].phase, StatusTimerAgendaPhase::StartsIn);
assert_eq!(rows[1].detail, "Angel 20% | Demon 80% | Hatus");
assert_eq!(rows[1].countdown, "14m 00s");
assert_eq!(rows[2].countdown, "24m 00s");
assert_eq!(rows[2].phase, StatusTimerAgendaPhase::EndsIn);
assert_eq!(rows[3].countdown, "44m 00s");
assert_eq!(rows[3].phase, StatusTimerAgendaPhase::OpensIn);
```

The inactive test’s core assertions become:

```rust
let rows = status_timer_agenda_rows(&snapshot, received_at);
assert!(rows.iter().all(|row| row.inactive));
assert!(rows.iter().all(|row| row.countdown == "-"));
assert_eq!(rows[1].detail, "Angel 100% | Demon 0%");
assert_eq!(rows[1].phase, StatusTimerAgendaPhase::NoActiveRaid);
```

Delete the obsolete `StatusTimerRenderRow`, `status_timer_render_rows`, `format_act6_pvp_row`, `format_status_act4_row`, and `format_status_timer_event_state` after no call site remains.

- [ ] **Step 7: Run focused tests**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc status_timer_ -- --nocapture
```

Expected: all status-timer tests pass and no dead-code warning remains for the obsolete flat renderer.

- [ ] **Step 8: Commit the transaction contract**

```powershell
git add -- crates/arcane-sdk-dll/src/lib.rs crates/arcane-sdk-dll/native/bridge.c
git diff --cached --check
git diff --cached --name-only
git commit -m "refactor: transact structured event timer rows"
```

Expected: only the Rust DLL source and native bridge are staged and the commit succeeds.

---

### Task 3: Build the Eight-Row Leased Stable Agenda Tree

**Files:**
- Modify: `crates/arcane-sdk-dll/native/bridge.c:343-356`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:660-705`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:8207-8364`
- Test: `crates/arcane-sdk-dll/src/lib.rs` tests module

- [ ] **Step 1: Write the failing leased-tree test**

Add:

```rust
#[test]
fn status_timer_window_builds_eight_row_stable_agenda_tree() {
    let bridge = include_str!("../native/bridge.c");

    for expected in [
        "ARCANE_STATUS_TIMER_WINDOW_WIDTH 520",
        "ARCANE_STATUS_TIMER_WINDOW_HEIGHT 292",
        "ARCANE_STATUS_TIMER_ROW_CAPACITY 8u",
        "ARCANE_STATUS_TIMER_ROW_HEIGHT 54",
        "ARCANE_STATUS_TIMER_ROW_GAP 5",
        "g_status_timer_window_waiting_label_lease",
        "g_status_timer_tree_ready",
        "ArcaneStatusTimerRowData",
        "ArcaneNativeLease accent_panel;",
        "ArcaneNativeLease detail_label;",
        "ArcaneNativeLease countdown_label;",
        "ArcaneNativeLease phase_label;",
    ] {
        assert!(bridge.contains(expected), "missing Stable Agenda contract: {expected}");
    }
    assert!(!bridge.contains("ArcaneNativeLease value_label;"));
}
```

- [ ] **Step 2: Run the test and verify it fails**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_window_builds_eight_row_stable_agenda_tree -- --exact --nocapture
```

Expected: FAIL on the old `500x324`, four-row, title/value tree.

- [ ] **Step 3: Replace constants and row storage**

Use:

```c
#define ARCANE_STATUS_TIMER_WINDOW_WIDTH 520
#define ARCANE_STATUS_TIMER_WINDOW_HEIGHT 292
#define ARCANE_STATUS_TIMER_WINDOW_DRAG_HEIGHT 28
#define ARCANE_STATUS_TIMER_FIXED_CHROME_HEIGHT 61
#define ARCANE_STATUS_TIMER_ROW_CAPACITY 8u
#define ARCANE_STATUS_TIMER_ROW_HEIGHT 54
#define ARCANE_STATUS_TIMER_ROW_GAP 5
#define ARCANE_STATUS_TIMER_ROW_TOP 10
#define ARCANE_STATUS_TIMER_TEXT_SCALE 1
#define ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_SCALE 2
#define ARCANE_STATUS_TIMER_TEXT_FONT 4
#define ARCANE_STATUS_TIMER_TEXT_SHADOW_MODE 3
#define ARCANE_STATUS_TIMER_TITLE_TEXT_COLOR 0xFFFFFFFFu
#define ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR 0xFFE5D7B7u
#define ARCANE_STATUS_TIMER_HIGHLIGHT_TITLE_COLOR 0xFFFFD46Au
#define ARCANE_STATUS_TIMER_DETAIL_TEXT_COLOR 0xFFA8A79Cu
#define ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_COLOR 0xFFF4EBD2u
#define ARCANE_STATUS_TIMER_PHASE_TEXT_COLOR 0xFFC8B98Eu
#define ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR 0xFF777771u
#define ARCANE_STATUS_TIMER_ROW_PANEL_TINT_EVEN 0xFFFFFFFFu
#define ARCANE_STATUS_TIMER_ROW_PANEL_TINT_ODD 0xFFE8E2D6u
#define ARCANE_STATUS_TIMER_ACCENT_TINT 0xFFFFD46Au
#define ARCANE_STATUS_TIMER_TEXT_TITLE_CAPACITY 64u
#define ARCANE_STATUS_TIMER_TEXT_DETAIL_CAPACITY 160u
#define ARCANE_STATUS_TIMER_TEXT_COUNTDOWN_CAPACITY 32u
#define ARCANE_STATUS_TIMER_TEXT_PHASE_CAPACITY 32u
#define ARCANE_STATUS_TIMER_BUTTON_TINT 0xFFFFFFFFu
```

Replace the row type with:

```c
typedef struct ArcaneStatusTimerRowData
{
    char title[ARCANE_STATUS_TIMER_TEXT_TITLE_CAPACITY];
    char detail[ARCANE_STATUS_TIMER_TEXT_DETAIL_CAPACITY];
    char countdown[ARCANE_STATUS_TIMER_TEXT_COUNTDOWN_CAPACITY];
    char phase[ARCANE_STATUS_TIMER_TEXT_PHASE_CAPACITY];
    uint32_t phase_kind;
    uint8_t highlighted;
    uint8_t inactive;
    uint8_t visible;
} ArcaneStatusTimerRowData;

typedef struct ArcaneStatusTimerRowWidgets
{
    ArcaneNativeLease panel;
    ArcaneNativeLease accent_panel;
    ArcaneNativeLease title_label;
    ArcaneNativeLease detail_label;
    ArcaneNativeLease countdown_label;
    ArcaneNativeLease phase_label;
    ArcaneStatusTimerRowData committed;
    ArcaneStatusTimerRowData staged;
    uint8_t staged_received;
} ArcaneStatusTimerRowWidgets;
```

Add the waiting lease:

```c
static ArcaneNativeLease g_status_timer_window_waiting_label_lease = {0};
#define g_status_timer_window_waiting_label ARCANE_LEASE_OBJECT(g_status_timer_window_waiting_label_lease)
static ArcaneStatusTimerRowWidgets g_status_timer_rows[ARCANE_STATUS_TIMER_ROW_CAPACITY];
static uint8_t g_status_timer_tree_ready = 0;
```

- [ ] **Step 4: Replace the mandatory tree construction and row loop**

Replace the existing title/close/body block so every mandatory stock widget is validated before any child uses it:

```c
set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
g_status_timer_window_title = arcane_community_quest_create_label(
    g_status_timer_window,
    12, 5,
    ARCANE_STATUS_TIMER_WINDOW_WIDTH - 34, 28,
    ARCANE_STATUS_TIMER_TITLE_TEXT_COLOR,
    "Event timers");
if (g_status_timer_window_title == 0)
{
    return 0;
}
arcane_status_timer_style_large_label_text(g_status_timer_window_title);
arcane_native_set_widget_interactive(g_status_timer_window_title, 0);

close_button = arcane_community_quest_construct_widget(
    ARCANE_TEW_GRAPHIC_BUTTON_CLASS_RVA,
    ARCANE_TEW_GRAPHIC_BUTTON_CTOR_RVA,
    g_status_timer_window);
g_status_timer_window_close_button = close_button;
if (close_button == 0)
{
    return 0;
}
arcane_community_quest_set_bounds(
    close_button,
    ARCANE_STATUS_TIMER_WINDOW_WIDTH - 24, 4,
    ARCANE_STATUS_TIMER_WINDOW_WIDTH - 4, 24);
arcane_status_timer_configure_close_button(close_button);
arcane_native_set_widget_visible(set_visible_fn, close_button, 1);

g_status_timer_window_body = arcane_community_quest_create_panel(
    g_status_timer_window,
    8, 33,
    ARCANE_STATUS_TIMER_WINDOW_WIDTH - 8,
    ARCANE_STATUS_TIMER_WINDOW_HEIGHT - 8,
    ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
    ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
if (g_status_timer_window_body == 0)
{
    return 0;
}
arcane_native_set_widget_visible(set_visible_fn, g_status_timer_window_body, 1);
```

Then create the waiting label and eight rows inside `arcane_create_status_timer_window`:

```c
g_status_timer_window_waiting_label = arcane_community_quest_create_label(
    g_status_timer_window_body,
    18,
    104,
    ARCANE_STATUS_TIMER_WINDOW_WIDTH - 34,
    136,
    ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR,
    "Waiting for server timers...");
if (g_status_timer_window_waiting_label == 0)
{
    return 0;
}
arcane_status_timer_style_large_label_text(g_status_timer_window_waiting_label);

for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
{
    int16_t row_top = (int16_t)(ARCANE_STATUS_TIMER_ROW_TOP +
        row_index * (ARCANE_STATUS_TIMER_ROW_HEIGHT + ARCANE_STATUS_TIMER_ROW_GAP));
    ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
    memset(&row->committed, 0, sizeof(row->committed));
    memset(&row->staged, 0, sizeof(row->staged));
    row->staged_received = 0;
    ARCANE_LEASE_OBJECT(row->panel) = arcane_community_quest_create_panel(
        g_status_timer_window_body,
        10,
        row_top,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 26,
        (int16_t)(row_top + ARCANE_STATUS_TIMER_ROW_HEIGHT),
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    if (ARCANE_LEASE_OBJECT(row->panel) == 0)
    {
        return 0;
    }
    arcane_status_timer_style_row_panel(ARCANE_LEASE_OBJECT(row->panel), row_index);
    ARCANE_LEASE_OBJECT(row->accent_panel) = arcane_community_quest_create_panel(
        ARCANE_LEASE_OBJECT(row->panel),
        5, 5, 9, 49,
        ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
        ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
    ARCANE_LEASE_OBJECT(row->title_label) = arcane_community_quest_create_label(
        ARCANE_LEASE_OBJECT(row->panel),
        15, 5, 330, 25,
        ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR, "");
    ARCANE_LEASE_OBJECT(row->detail_label) = arcane_community_quest_create_label(
        ARCANE_LEASE_OBJECT(row->panel),
        15, 28, 330, 49,
        ARCANE_STATUS_TIMER_DETAIL_TEXT_COLOR, "");
    ARCANE_LEASE_OBJECT(row->countdown_label) = arcane_community_quest_create_label(
        ARCANE_LEASE_OBJECT(row->panel),
        340, 4, 470, 29,
        ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_COLOR, "");
    ARCANE_LEASE_OBJECT(row->phase_label) = arcane_community_quest_create_label(
        ARCANE_LEASE_OBJECT(row->panel),
        340, 31, 470, 50,
        ARCANE_STATUS_TIMER_PHASE_TEXT_COLOR, "");
    if (ARCANE_LEASE_OBJECT(row->panel) == 0 ||
        ARCANE_LEASE_OBJECT(row->accent_panel) == 0 ||
        ARCANE_LEASE_OBJECT(row->title_label) == 0 ||
        ARCANE_LEASE_OBJECT(row->detail_label) == 0 ||
        ARCANE_LEASE_OBJECT(row->countdown_label) == 0 ||
        ARCANE_LEASE_OBJECT(row->phase_label) == 0)
    {
        return 0;
    }
    *(uint32_t*)(ARCANE_LEASE_OBJECT(row->accent_panel) + 0x41) = ARCANE_STATUS_TIMER_ACCENT_TINT;
    arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->title_label));
    arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->detail_label));
    arcane_status_timer_style_countdown_text(ARCANE_LEASE_OBJECT(row->countdown_label));
    arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->phase_label));
}
g_status_timer_tree_ready = 1;
```

Set `g_status_timer_tree_ready = 0` before constructing a new tree. Change the same-root early return to:

```c
if (g_status_timer_window != 0 && g_status_timer_window_root == root_widget)
{
    return g_status_timer_tree_ready ? g_status_timer_window : 0;
}
```

Change the row-panel helper signature and add the countdown style helper:

```c
static void arcane_status_timer_style_row_panel(uintptr_t panel, uint32_t row_index)
{
    if (panel == 0)
    {
        return;
    }
    *(uint32_t*)(panel + 0x41) = (row_index % 2u) == 0
        ? ARCANE_STATUS_TIMER_ROW_PANEL_TINT_EVEN
        : ARCANE_STATUS_TIMER_ROW_PANEL_TINT_ODD;
    arcane_native_set_widget_interactive(panel, 0);
}

static void arcane_status_timer_style_countdown_text(uintptr_t label)
{
    uint8_t* style;
    if (label == 0)
    {
        return;
    }
    style = (uint8_t*)(label + ARCANE_COMMUNITY_QUEST_LABEL_TEXT_STYLE_OFFSET);
    style[0] = ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_SCALE;
    style[1] = ARCANE_STATUS_TIMER_TEXT_FONT;
    style[10] = ARCANE_STATUS_TIMER_TEXT_SHADOW_MODE;
}
```

After the construction loop, initialize every child as hidden before returning the hidden form:

```c
set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
arcane_native_set_widget_visible(
    set_visible_fn,
    g_status_timer_window_waiting_label,
    0);
for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
{
    ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->accent_panel), 0);
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), 0);
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->detail_label), 0);
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->countdown_label), 0);
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->phase_label), 0);
}
arcane_gold_eater_set_native_form_visible(g_status_timer_window, 0);
return g_status_timer_window;
```

- [ ] **Step 5: Update the existing stock-style test**

Replace `status_timer_window_uses_stock_dark_readable_style` with:

```rust
#[test]
fn status_timer_window_uses_stock_dark_readable_style() {
    let bridge = include_str!("../native/bridge.c");
    let status_window = bridge
        .split("static uintptr_t arcane_create_status_timer_window")
        .nth(1)
        .and_then(|section| {
            section
                .split("__declspec(dllexport) int arcane_set_status_timer_window_visible")
                .next()
        })
        .expect("status timer window section should exist");

    for expected in [
        "ARCANE_STATUS_TIMER_WINDOW_WIDTH 520",
        "ARCANE_STATUS_TIMER_WINDOW_HEIGHT 292",
        "ARCANE_STATUS_TIMER_ROW_HEIGHT 54",
        "ARCANE_STATUS_TIMER_ROW_GAP 5",
        "ARCANE_STATUS_TIMER_TEXT_SCALE 1",
        "ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_SCALE 2",
        "ARCANE_STATUS_TIMER_TITLE_TEXT_COLOR 0xFFFFFFFFu",
        "ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR 0xFFE5D7B7u",
        "ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_COLOR 0xFFF4EBD2u",
        "arcane_status_timer_style_row_panel(ARCANE_LEASE_OBJECT(row->panel), row_index);",
        "arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->title_label));",
        "arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->detail_label));",
        "arcane_status_timer_style_countdown_text(ARCANE_LEASE_OBJECT(row->countdown_label));",
        "arcane_status_timer_style_large_label_text(ARCANE_LEASE_OBJECT(row->phase_label));",
        "ARCANE_LEASE_OBJECT(row->accent_panel)",
    ] {
        assert!(
            bridge.contains(expected),
            "status timer bridge is missing expected Stable Agenda marker: {expected}"
        );
    }

    assert!(
        status_window
            .contains("8,\r\n        33,\r\n        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 8")
            || status_window
                .contains("8,\n        33,\n        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 8"),
        "status timer body should retain the stock form body inset",
    );
    assert!(
        !bridge.contains("ARCANE_STATUS_TIMER_VALUE_TEXT_COLOR 0xFFC8F6B0u")
            && !bridge.contains("ARCANE_STATUS_TIMER_TITLE_TEXT_COLOR 0xFFFFD46Au"),
        "status timer window should not restore the old green/yellow debug palette",
    );
}
```

- [ ] **Step 6: Run focused tests**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_window_builds_eight_row_stable_agenda_tree -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_window_uses_stock_dark_readable_style -- --exact --nocapture
```

Expected: both native tree/style source-contract tests pass.

- [ ] **Step 7: Commit the leased native tree**

```powershell
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git diff --cached --check
git diff --cached --name-only
git commit -m "feat: build leased event timer stable agenda"
```

Expected: only the Rust DLL source and native bridge are staged and the commit succeeds.

---

### Task 4: Implement Atomic Native Commit, Adaptive Height, and Changed-Only Updates

**Files:**
- Modify: `crates/arcane-sdk-dll/native/bridge.c:660-705`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:8426-8507`
- Test: `crates/arcane-sdk-dll/src/lib.rs` tests module

- [ ] **Step 1: Write failing transaction and performance tests**

Add:

```rust
#[test]
fn status_timer_native_transaction_is_atomic_bounded_and_changed_only() {
    let bridge = include_str!("../native/bridge.c");

    for expected in [
        "g_status_timer_update_active",
        "g_status_timer_update_row_count",
        "g_status_timer_committed_row_count",
        "g_status_timer_committed_loading",
        "arcane_status_timer_copy_text",
        "arcane_status_timer_apply_row",
        "arcane_status_timer_resize_window_for_rows",
        "row->staged_received",
        "if (!row->staged_received)",
    ] {
        assert!(bridge.contains(expected), "missing transaction guard: {expected}");
    }
    assert!(bridge.contains("strcmp(row->committed.title, row->staged.title) != 0"));
    assert!(bridge.contains("visible_row_count > ARCANE_STATUS_TIMER_ROW_CAPACITY"));
    assert!(bridge.contains("g_status_timer_committed_row_count != g_status_timer_update_row_count"));
    assert!(bridge.contains("g_status_timer_committed_loading != g_status_timer_update_loading"));
}
```

- [ ] **Step 2: Run the test and verify it fails**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_native_transaction_is_atomic_bounded_and_changed_only -- --exact --nocapture
```

Expected: FAIL because the compile-safe exports do not stage or commit rows.

- [ ] **Step 3: Add transaction globals and bounded helpers**

Add:

```c
static uint32_t g_status_timer_update_row_count = 0;
static uint8_t g_status_timer_update_loading = 0;
static uint8_t g_status_timer_update_active = 0;
static uint32_t g_status_timer_committed_row_count = ARCANE_STATUS_TIMER_ROW_CAPACITY + 1u;
static uint8_t g_status_timer_committed_loading = 2u;

static void arcane_status_timer_copy_text(char* destination, size_t capacity, const char* source)
{
    size_t index;
    if (destination == NULL || capacity == 0)
    {
        return;
    }
    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }
    for (index = 0; index + 1 < capacity && source[index] != '\0'; ++index)
    {
        destination[index] = source[index];
    }
    destination[index] = '\0';
}

```

- [ ] **Step 4: Add adaptive sizing**

Add:

```c
static int16_t arcane_status_timer_height_for_rows(uint32_t row_count)
{
    uint32_t clamped = row_count > ARCANE_STATUS_TIMER_ROW_CAPACITY
        ? ARCANE_STATUS_TIMER_ROW_CAPACITY
        : row_count;
    uint32_t gaps = clamped > 0 ? clamped - 1 : 0;
    return (int16_t)(ARCANE_STATUS_TIMER_FIXED_CHROME_HEIGHT +
        clamped * ARCANE_STATUS_TIMER_ROW_HEIGHT +
        gaps * ARCANE_STATUS_TIMER_ROW_GAP);
}

static void arcane_status_timer_resize_window_for_rows(uint32_t row_count)
{
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    int16_t parent_width;
    int16_t parent_height;
    int16_t window_height;
    uintptr_t parent_widget;

    if (g_status_timer_window == 0 ||
        !arcane_community_quest_read_widget_local_rect(
            g_status_timer_window, &left, &top, &right, &bottom))
    {
        return;
    }
    window_height = arcane_status_timer_height_for_rows(row_count);
    parent_widget = *(uintptr_t*)(g_status_timer_window + 0x08);
    arcane_gold_eater_read_parent_area(parent_widget, &parent_width, &parent_height);
    if (left + ARCANE_STATUS_TIMER_WINDOW_WIDTH > parent_width)
    {
        left = parent_width - ARCANE_STATUS_TIMER_WINDOW_WIDTH;
    }
    if (top + window_height > parent_height)
    {
        top = parent_height - window_height;
    }
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    arcane_community_quest_set_bounds(
        g_status_timer_window,
        (int16_t)left,
        (int16_t)top,
        (int16_t)(left + ARCANE_STATUS_TIMER_WINDOW_WIDTH),
        (int16_t)(top + window_height));
    arcane_community_quest_set_bounds(
        g_status_timer_window_body,
        8, 33,
        ARCANE_STATUS_TIMER_WINDOW_WIDTH - 8,
        (int16_t)(window_height - 8));
}
```

- [ ] **Step 5: Add changed-only row application**

Add:

```c
static void arcane_status_timer_apply_row(
    uintptr_t set_visible_fn,
    ArcaneStatusTimerRowWidgets* row)
{
    uint32_t title_color;
    uint32_t detail_color;
    uint32_t countdown_color;
    uint32_t phase_color;
    uint8_t style_changed;
    uint8_t visibility_changed;

    if (row == NULL)
    {
        return;
    }
    if (strcmp(row->committed.title, row->staged.title) != 0)
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->title_label), row->staged.title);
    if (strcmp(row->committed.detail, row->staged.detail) != 0)
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->detail_label), row->staged.detail);
    if (strcmp(row->committed.countdown, row->staged.countdown) != 0)
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->countdown_label), row->staged.countdown);
    if (strcmp(row->committed.phase, row->staged.phase) != 0)
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->phase_label), row->staged.phase);

    title_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : (row->staged.highlighted
            ? ARCANE_STATUS_TIMER_HIGHLIGHT_TITLE_COLOR
            : ARCANE_STATUS_TIMER_ROW_TITLE_TEXT_COLOR);
    detail_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : ARCANE_STATUS_TIMER_DETAIL_TEXT_COLOR;
    countdown_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : ARCANE_STATUS_TIMER_COUNTDOWN_TEXT_COLOR;
    phase_color = row->staged.inactive
        ? ARCANE_STATUS_TIMER_INACTIVE_TEXT_COLOR
        : ARCANE_STATUS_TIMER_PHASE_TEXT_COLOR;
    style_changed = row->committed.inactive != row->staged.inactive ||
        row->committed.highlighted != row->staged.highlighted ||
        row->committed.visible != row->staged.visible;
    visibility_changed = row->committed.visible != row->staged.visible;
    if (style_changed)
    {
        arcane_community_quest_set_label_color(ARCANE_LEASE_OBJECT(row->title_label), title_color);
        arcane_community_quest_set_label_color(ARCANE_LEASE_OBJECT(row->detail_label), detail_color);
        arcane_community_quest_set_label_color(ARCANE_LEASE_OBJECT(row->countdown_label), countdown_color);
        arcane_community_quest_set_label_color(ARCANE_LEASE_OBJECT(row->phase_label), phase_color);
    }
    if (visibility_changed)
    {
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), row->staged.visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), row->staged.visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->detail_label), row->staged.visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->countdown_label), row->staged.visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->phase_label), row->staged.visible);
    }
    if (style_changed)
    {
        arcane_native_set_widget_visible(
            set_visible_fn,
            ARCANE_LEASE_OBJECT(row->accent_panel),
            row->staged.visible && row->staged.highlighted && !row->staged.inactive);
    }
    row->committed = row->staged;
}
```

- [ ] **Step 6: Replace compile-safe exports with atomic transaction implementations**

Use:

```c
__declspec(dllexport) int arcane_begin_status_timer_window_update(
    uint32_t visible_row_count,
    int loading)
{
    uint32_t row_index;
    __try
    {
        if (g_status_timer_window == 0 ||
            !g_status_timer_tree_ready ||
            visible_row_count > ARCANE_STATUS_TIMER_ROW_CAPACITY)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        g_status_timer_update_active = 1;
        g_status_timer_update_row_count = visible_row_count;
        g_status_timer_update_loading = loading != 0;
        for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
        {
            ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
            memset(&row->staged, 0, sizeof(row->staged));
            row->staged_received = 0;
        }
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_update_status_timer_window_row(
    uint32_t row_index,
    const char* title,
    const char* detail,
    const char* countdown,
    const char* phase,
    uint32_t phase_kind,
    int highlighted,
    int inactive,
    int visible)
{
    ArcaneStatusTimerRowWidgets* row;
    __try
    {
        if (!g_status_timer_update_active ||
            row_index >= g_status_timer_update_row_count ||
            row_index >= ARCANE_STATUS_TIMER_ROW_CAPACITY ||
            title == NULL || detail == NULL || countdown == NULL || phase == NULL)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        row = &g_status_timer_rows[row_index];
        arcane_status_timer_copy_text(row->staged.title, sizeof(row->staged.title), title);
        arcane_status_timer_copy_text(row->staged.detail, sizeof(row->staged.detail), detail);
        arcane_status_timer_copy_text(row->staged.countdown, sizeof(row->staged.countdown), countdown);
        arcane_status_timer_copy_text(row->staged.phase, sizeof(row->staged.phase), phase);
        row->staged.phase_kind = phase_kind;
        row->staged.highlighted = highlighted != 0;
        row->staged.inactive = inactive != 0;
        row->staged.visible = visible != 0;
        row->staged_received = 1;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}

__declspec(dllexport) int arcane_commit_status_timer_window_update(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t row_index;
    __try
    {
        if (!g_status_timer_update_active ||
            g_status_timer_window == 0 ||
            !g_status_timer_tree_ready)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        if (!g_status_timer_update_loading)
        {
            for (row_index = 0; row_index < g_status_timer_update_row_count; ++row_index)
            {
                ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
                if (!row->staged_received)
                {
                    g_status_timer_update_active = 0;
                    return 0;
                }
            }
        }
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            g_status_timer_update_active = 0;
            return 0;
        }
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        if (g_status_timer_committed_row_count != g_status_timer_update_row_count)
        {
            arcane_status_timer_resize_window_for_rows(g_status_timer_update_row_count);
        }
        for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
        {
            ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
            if (g_status_timer_update_loading || row_index >= g_status_timer_update_row_count)
            {
                memset(&row->staged, 0, sizeof(row->staged));
            }
            arcane_status_timer_apply_row(set_visible_fn, row);
        }
        if (g_status_timer_committed_loading != g_status_timer_update_loading)
        {
            arcane_native_set_widget_visible(
                set_visible_fn,
                g_status_timer_window_waiting_label,
                g_status_timer_update_loading);
        }
        g_status_timer_committed_row_count = g_status_timer_update_row_count;
        g_status_timer_committed_loading = g_status_timer_update_loading;
        g_status_timer_update_active = 0;
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}
```

- [ ] **Step 7: Run focused tests**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_native_transaction_is_atomic_bounded_and_changed_only -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc status_timer_ -- --nocapture
```

Expected: the transaction test and every status-timer regression pass.

- [ ] **Step 8: Commit the native transaction**

```powershell
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git diff --cached --check
git diff --cached --name-only
git commit -m "feat: commit event timer agenda atomically"
```

Expected: only the Rust DLL source and native bridge are staged and the commit succeeds.

---

### Task 5: Harden Hide, Root Replacement, and Screen-Exit Reset

**Files:**
- Modify: `crates/arcane-sdk-dll/native/bridge.c:8233-8424`
- Test: `crates/arcane-sdk-dll/src/lib.rs` tests module

- [ ] **Step 1: Write the failing lifecycle test**

Add:

```rust
#[test]
fn status_timer_agenda_hide_resets_without_constructing_a_window() {
    let bridge = include_str!("../native/bridge.c");
    let visible = bridge
        .split("__declspec(dllexport) int arcane_set_status_timer_window_visible")
        .nth(1)
        .and_then(|section| section.split("__declspec(dllexport) int arcane_hide_existing_status_timer_window").next())
        .expect("status timer visible export exists");
    let hide = bridge
        .split("__declspec(dllexport) int arcane_hide_existing_status_timer_window")
        .nth(1)
        .and_then(|section| section.split("__declspec(dllexport) int arcane_begin_status_timer_window_update").next())
        .expect("status timer hide export exists");
    let create = bridge
        .split("static uintptr_t arcane_create_status_timer_window")
        .nth(1)
        .and_then(|section| section.split("__declspec(dllexport) int arcane_set_status_timer_window_visible").next())
        .expect("status timer constructor exists");

    assert!(bridge.contains("arcane_status_timer_reset_local_window_state"));
    assert!(visible.find("if (visible == 0)").unwrap()
        < visible.find("arcane_community_quest_live_root_widget").unwrap());
    assert!(hide.contains("arcane_status_timer_reset_local_window_state();"));
    assert!(!hide.contains("arcane_create_status_timer_window"));
    assert!(create.contains("arcane_status_timer_reset_local_window_state();"));
    assert!(bridge.contains("row->committed.visible = 2u;"));
}
```

- [ ] **Step 2: Run the lifecycle test and verify it fails**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_agenda_hide_resets_without_constructing_a_window -- --exact --nocapture
```

Expected: FAIL because the current hide/reset path does not own transaction caches and the visible export resolves/constructs before checking `visible == 0`.

- [ ] **Step 3: Add the local reset helper**

Add a forward declaration and implementation:

```c
static void arcane_status_timer_reset_local_window_state(void);

static void arcane_status_timer_reset_local_window_state(void)
{
    uint32_t row_index;
    g_status_timer_update_active = 0;
    g_status_timer_update_loading = 0;
    g_status_timer_update_row_count = 0;
    g_status_timer_committed_row_count = ARCANE_STATUS_TIMER_ROW_CAPACITY + 1u;
    g_status_timer_committed_loading = 2u;
    for (row_index = 0; row_index < ARCANE_STATUS_TIMER_ROW_CAPACITY; ++row_index)
    {
        ArcaneStatusTimerRowWidgets* row = &g_status_timer_rows[row_index];
        memset(&row->committed, 0, sizeof(row->committed));
        row->committed.visible = 2u;
        memset(&row->staged, 0, sizeof(row->staged));
        row->staged_received = 0;
    }
}
```

The sentinel value `2u` is outside the native boolean domain. It forces the first commit after a hide/reset to reapply row visibility, so reopening into the loading state cannot expose stale child widgets.

Call it in `arcane_create_status_timer_window` after the same-root cached-window early return and before constructing a replacement tree:

```c
if (g_status_timer_window != 0 && g_status_timer_window_root == root_widget)
{
    return g_status_timer_tree_ready ? g_status_timer_window : 0;
}

arcane_status_timer_reset_local_window_state();
g_status_timer_tree_ready = 0;
exe_base = arcane_main_module_base();
```

- [ ] **Step 4: Restructure show/hide exports**

Replace `arcane_set_status_timer_window_visible` with:

```c
__declspec(dllexport) int arcane_set_status_timer_window_visible(int visible)
{
    uintptr_t exe_base;
    uintptr_t root_widget;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0)
        {
            return 0;
        }
        if (visible == 0)
        {
            if (g_status_timer_window != 0)
            {
                arcane_gold_eater_set_native_form_visible(g_status_timer_window, 0);
            }
            arcane_status_timer_reset_local_window_state();
            return 1;
        }
        root_widget = arcane_community_quest_live_root_widget(exe_base);
        if (root_widget == 0 || arcane_create_status_timer_window(root_widget) == 0)
        {
            return 0;
        }
        arcane_gold_eater_set_native_form_visible(g_status_timer_window, 1);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}
```

Replace `arcane_hide_existing_status_timer_window` with:

```c
__declspec(dllexport) int arcane_hide_existing_status_timer_window(void)
{
    __try
    {
        if (g_status_timer_window != 0)
        {
            arcane_gold_eater_set_native_form_visible(g_status_timer_window, 0);
        }
        arcane_status_timer_reset_local_window_state();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_status_timer_update_active = 0;
        return 0;
    }
}
```

- [ ] **Step 5: Run lifecycle and existing behavior tests**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_agenda_hide_resets_without_constructing_a_window -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_window_is_non_modal_and_keeps_gold_eater_modal -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_window_preserves_dragged_position_after_close -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::status_timer_window_disables_native_resize_border -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_lease -- --nocapture
```

Expected: all pass.

- [ ] **Step 6: Commit**

```powershell
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "fix: harden event timer agenda lifecycle"
```

---

### Task 6: Full Verification, Release Build, and Localhost Smoke Test

**Files:**
- Verify: `crates/arcane-sdk-dll/src/lib.rs`
- Verify: `crates/arcane-sdk-dll/native/bridge.c`
- Build output: `target/i686-pc-windows-msvc/release/arcane_sdk_dll.dll`
- Deploy targets: `C:\ArcaneLocalhost\EWSF.EWS`, `C:\ArcaneLocalhost\arcane_sdk_dll.dll`

- [ ] **Step 1: Run every Event Timers regression**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc status_timer_ -- --nocapture
```

Expected: packet, agenda model, urgency, transaction, native tree, style, lifecycle, shortcut, qnaml, and button-cache tests all pass.

- [ ] **Step 2: Run the full DLL suite**

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc
```

Expected: zero failed tests.

- [ ] **Step 3: Build the x86 release payload**

```powershell
& .\scripts\build.ps1
```

Expected: `target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll`, `dist\EWSF.EWS`, and `dist\arcane_sdk_dll.dll` exist, exceed 1 MB, and share one SHA-256 hash.

- [ ] **Step 4: Deploy only the SDK binaries to Localhost with hash verification**

```powershell
$running = Get-Process Arcane -ErrorAction SilentlyContinue
if ($running) {
    $running | Select-Object Id, ProcessName, Path
    throw 'Close Arcane.exe before deploying the rebuilt SDK.'
}

$source = (Resolve-Path '.\target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll').Path
$sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
$targets = @(
    'C:\ArcaneLocalhost\EWSF.EWS',
    'C:\ArcaneLocalhost\arcane_sdk_dll.dll'
)
$results = foreach ($target in $targets) {
    Copy-Item -LiteralPath $source -Destination $target -Force
    $item = Get-Item -LiteralPath $target
    $hash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
    if ($hash -ne $sourceHash) {
        throw "Deployment hash mismatch: $target"
    }
    [PSCustomObject]@{ Path = $item.FullName; Size = $item.Length; SHA256 = $hash }
}
$results | Format-Table -AutoSize
```

Expected: both Localhost targets exactly match the release DLL.

- [ ] **Step 5: Perform the native client smoke test**

Launch `C:\ArcaneLocalhost\Arcane.exe` and use the existing local test account without recording credentials in the repository. Verify:

1. The existing Event Timers shortcut still appears in its current position.
2. Opening before the response shows one centered waiting label, not a fake timer row.
3. The four rows stay in stable order.
4. Every countdown and phase label matches the server snapshot.
5. Countdown text updates once per second without panel reconstruction or flicker.
6. Exactly one nearest transition receives the thin gold edge and gold title.
7. Inactive entries remain visible with `-` and muted text.
8. Act 4 percentages and raid element remain readable.
9. The window is non-modal, draggable, non-resizable, Escape-closeable, and preserves its dragged position after reopen.
10. Map/screen changes do not leave stale rows or crash the client.
11. qnaml prompts and the shortcut icon remain unchanged.

- [ ] **Step 6: Inspect logs and repository state**

```powershell
Get-Content 'C:\ArcaneLocalhost\arcane-sdk.log' -Tail 250 -ErrorAction SilentlyContinue
git status --short
git log -8 --oneline
```

Expected: no native exception, repeated widget-construction, per-message render spam, or unexpected tracked changes. `.superpowers/` and `deploy-arcane-sdk.log` remain untracked.

---

## Final Completion Gate

- Re-run the complete DLL test suite after any smoke-test adjustment.
- Rebuild and redeploy if any source changed after the first smoke test.
- Recompute and compare the release DLL and both Localhost target hashes.
- Confirm no server restart is required and a client restart was performed.
- Do not publish to CDN or push the branch unless the user explicitly requests those delivery steps.
