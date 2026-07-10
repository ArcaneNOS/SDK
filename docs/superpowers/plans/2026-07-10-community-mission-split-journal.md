# Community Mission Split-Journal Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the flat Community Mission row list with the approved authentic NosTale split-journal window while preserving packets, rewards, native lifecycle safety, and snapshot-only rendering.

**Architecture:** Rust remains authoritative for mission semantics and produces a structured native row view for Task List or My Progress. The C bridge owns a persistent leased widget tree with a left mission navigator, a selected-mission detail pane, one stock SP-gauge progress widget, and one selected reward slot. Rendering becomes an explicit begin/update/commit transaction so a packet or tab change refreshes the window once, while local row selection refreshes only the detail pane.

**Tech Stack:** Rust 2024, MSVC C with x86 Delphi-style inline assembly, `i686-pc-windows-msvc`, native TEW/TNT client widgets, Ghidra MCP at `http://localhost:8081/sse`, Cargo tests, PowerShell build/deploy, `C:\ArcaneLocalhost` smoke testing.

---

## File Map

- Modify `crates/arcane-sdk-dll/src/lib.rs`
  - Structured Community Mission row view.
  - Native FFI declarations and render transaction.
  - Pure progress/completion tests and native source-contract regressions.
- Modify `crates/arcane-sdk-dll/native/bridge.c`
  - Stock gauge adapter.
  - Split-journal widget tree and leases.
  - Mission selection, render transaction, reward detail slot, mouse handling, lifecycle reset.
- Do not modify packet decoding in `crates/arcane-sdk-features/src/community_quests.rs`.
- Do not modify `.NOS` archives, SDK configuration, server code, or CDN artifacts.
- Never stage `.superpowers/` or `deploy-arcane-sdk.log`.

## Verified Native Reference

The active Ghidra project for `Arcane.exe` was queried before this plan was written.

- `list_strings(filter="SP GAUGE")` returned `0x00623F1C` and `0x00623F30`.
- `get_xrefs_to(0x00623F1C)` identified `FUN_00623310`.
- `decompile_function_by_address(0x00623310)` proved the stock gauge path:
  - Class slot: `PTR_PTR_00614DF4` -> RVA `0x00214DF4`.
  - Constructor: `FUN_00618C14` -> RVA `0x00218C14`.
  - Sheet: `0x5F000030`.
  - Track descriptor slot: `PTR_DAT_0078CDEC` -> RVA `0x0038CDEC`.
  - Fill descriptor slot: `PTR_DAT_0078D4C4` -> RVA `0x0038D4C4`.
  - Track setter: `FUN_004A70E8` -> RVA `0x000A70E8`.
  - Fill setter: `FUN_004A70F8` -> RVA `0x000A70F8`.
  - Maximum setter: `FUN_004A724C` -> RVA `0x000A724C`.
  - Value setter: `FUN_004A7410` -> RVA `0x000A7410`.

Re-run the read-only proof at implementation time because native addresses are client-build-specific. If any value differs, update the constants and the source-contract test from the live binary before proceeding.

---

### Task 1: Preserve the Existing Snapshot-Only Lag Fix

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs:659-945`
- Test: `crates/arcane-sdk-dll/src/lib.rs:10920-10949`

- [ ] **Step 1: Inspect the existing dirty change without modifying it**

Run:

```powershell
git diff -- crates/arcane-sdk-dll/src/lib.rs
git status --short
```

Expected: the diff contains `render_pending: AtomicBool`, sets it after a decoded `cqst` packet, and consumes it with `swap(false, Ordering::AcqRel)` in `commit_ui`. `.superpowers/` and `deploy-arcane-sdk.log` remain untracked.

- [ ] **Step 2: Run the focused regression**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_rows_render_only_after_a_new_snapshot -- --exact --nocapture
```

Expected: PASS.

- [ ] **Step 3: Commit only the lag fix**

Run:

```powershell
git add -- crates/arcane-sdk-dll/src/lib.rs
git diff --cached --name-only
git commit -m "fix: render community missions only on snapshots"
```

Expected: only `crates/arcane-sdk-dll/src/lib.rs` is committed. Do not stage `.superpowers/` or `deploy-arcane-sdk.log`.

---

### Task 2: Add the Stock NosTale Gauge Adapter

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs:10992-11018`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:251-275`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:5108-5150`

- [ ] **Step 1: Re-run the Ghidra proof and keep the output in the implementation log**

Run:

```powershell
curl.exe -N --max-time 3 http://localhost:8081/sse
@'
import sys
sys.path.insert(0, r'scripts')
from ghidra_mcp_client import GhidraMCPClient

with GhidraMCPClient() as client:
    print(client.call_tool_text('list_strings', {'filter': 'SP GAUGE', 'limit': 20}))
    print(client.call_tool_text('get_xrefs_to', {'address': '0x00623f1c', 'limit': 20}))
    print(client.call_tool_text('decompile_function_by_address', {'address': '0x00623310'}, timeout=60))
'@ | python -
```

Expected: the output contains `FUN_00618c14`, `0x5f000030`, `FUN_004a70e8`, `FUN_004a70f8`, `FUN_004a724c`, and `FUN_004a7410` with the descriptor slots listed in Verified Native Reference.

- [ ] **Step 2: Write the failing source-contract test**

Add this test beside `community_quest_window_uses_stock_panel_descriptor_slots`:

```rust
#[test]
fn community_quest_split_journal_uses_stock_sp_gauge_contract() {
    let bridge = include_str!("../native/bridge.c");

    assert!(bridge.contains("ARCANE_TEW_GAUGE_CLASS_RVA 0x00214DF4u"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_CTOR_RVA 0x00218C14u"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_SHEET 0x5F000030u"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_TRACK_DESC_PTR_RVA 0x0038CDECu"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_FILL_DESC_PTR_RVA 0x0038D4C4u"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_SET_TRACK_RVA 0x000A70E8u"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_SET_FILL_RVA 0x000A70F8u"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_SET_MAX_RVA 0x000A724Cu"));
    assert!(bridge.contains("ARCANE_TEW_GAUGE_SET_VALUE_RVA 0x000A7410u"));
    assert!(bridge.contains("arcane_community_quest_create_progress_gauge"));
    assert!(bridge.contains("arcane_community_quest_set_progress_percent"));
}
```

- [ ] **Step 3: Run the test and verify it fails**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_split_journal_uses_stock_sp_gauge_contract -- --exact --nocapture
```

Expected: FAIL because the gauge constants and helpers do not exist.

- [ ] **Step 4: Add the exact native constants and helpers**

Add these constants with the Community Mission constants:

```c
#define ARCANE_TEW_GAUGE_CLASS_RVA 0x00214DF4u
#define ARCANE_TEW_GAUGE_CTOR_RVA 0x00218C14u
#define ARCANE_TEW_GAUGE_SHEET 0x5F000030u
#define ARCANE_TEW_GAUGE_TRACK_DESC_PTR_RVA 0x0038CDECu
#define ARCANE_TEW_GAUGE_FILL_DESC_PTR_RVA 0x0038D4C4u
#define ARCANE_TEW_GAUGE_SET_TRACK_RVA 0x000A70E8u
#define ARCANE_TEW_GAUGE_SET_FILL_RVA 0x000A70F8u
#define ARCANE_TEW_GAUGE_SET_MAX_RVA 0x000A724Cu
#define ARCANE_TEW_GAUGE_SET_VALUE_RVA 0x000A7410u
```

Add these helpers after `arcane_community_quest_create_panel`:

```c
static uintptr_t arcane_community_quest_create_progress_gauge(
    uintptr_t parent,
    int16_t left,
    int16_t top,
    int16_t right,
    int16_t bottom)
{
    uintptr_t exe_base;
    uintptr_t gauge;
    uintptr_t track_descriptor;
    uintptr_t fill_descriptor;
    uintptr_t set_track_fn;
    uintptr_t set_fill_fn;
    uintptr_t set_max_fn;

    gauge = arcane_community_quest_construct_widget(
        ARCANE_TEW_GAUGE_CLASS_RVA,
        ARCANE_TEW_GAUGE_CTOR_RVA,
        parent);
    if (gauge == 0)
    {
        return 0;
    }

    exe_base = arcane_main_module_base();
    if (exe_base == 0)
    {
        return 0;
    }
    track_descriptor = *(uintptr_t*)(exe_base + ARCANE_TEW_GAUGE_TRACK_DESC_PTR_RVA);
    fill_descriptor = *(uintptr_t*)(exe_base + ARCANE_TEW_GAUGE_FILL_DESC_PTR_RVA);
    set_track_fn = exe_base + ARCANE_TEW_GAUGE_SET_TRACK_RVA;
    set_fill_fn = exe_base + ARCANE_TEW_GAUGE_SET_FILL_RVA;
    set_max_fn = exe_base + ARCANE_TEW_GAUGE_SET_MAX_RVA;
    if (track_descriptor == 0 ||
        fill_descriptor == 0 ||
        !arcane_native_pointer_is_executable(set_track_fn) ||
        !arcane_native_pointer_is_executable(set_fill_fn) ||
        !arcane_native_pointer_is_executable(set_max_fn))
    {
        return 0;
    }

    arcane_community_quest_set_bounds(gauge, left, top, right, bottom);
    *(uint32_t*)(gauge + 0x51) = ARCANE_TEW_GAUGE_SHEET;
    __asm
    {
        mov eax, gauge
        mov edx, track_descriptor
        call set_track_fn
        mov eax, gauge
        mov edx, fill_descriptor
        call set_fill_fn
        mov eax, gauge
        mov edx, 100
        call set_max_fn
    }
    return gauge;
}

static void arcane_community_quest_set_progress_percent(uintptr_t gauge, uint32_t percent)
{
    uintptr_t exe_base;
    uintptr_t set_value_fn;

    if (gauge == 0)
    {
        return;
    }
    if (percent > 100)
    {
        percent = 100;
    }

    exe_base = arcane_main_module_base();
    set_value_fn = exe_base + ARCANE_TEW_GAUGE_SET_VALUE_RVA;
    if (exe_base == 0 || !arcane_native_pointer_is_executable(set_value_fn))
    {
        return;
    }
    __asm
    {
        mov eax, gauge
        mov edx, percent
        call set_value_fn
    }
}
```

- [ ] **Step 5: Run the focused test and commit**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_split_journal_uses_stock_sp_gauge_contract -- --exact --nocapture
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "feat: add stock community mission progress gauge"
```

Expected: PASS and one focused commit.

---

### Task 3: Introduce the Structured Rust Native Row View

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs:909-945`
- Modify: `crates/arcane-sdk-dll/src/lib.rs:3048-3065`
- Modify: `crates/arcane-sdk-dll/src/lib.rs:6774-6811`
- Test: `crates/arcane-sdk-dll/src/lib.rs` tests module

- [ ] **Step 1: Write failing pure unit tests for both tabs**

Add these tests to the existing tests module:

```rust
fn community_quest_native_view_test_row() -> CommunityQuestRow {
    CommunityQuestRow {
        quest_type: CommunityQuestType::KillMonsters,
        current_value: 250,
        target_value: 100,
        completed: false,
        contributed_today: true,
        active_buff: false,
        personal_contribution_value: 4,
        personal_required_contribution: 10,
        personal_contribution_percent: 40,
        reward_type: arcane_sdk_features::CommunityQuestRewardType::ExperienceBoost,
        reward_value: 10,
        reward_buff_card_id: 5023,
    }
}

#[test]
fn community_quest_task_view_clamps_progress_and_keeps_reward() {
    let view = community_quest_native_row_view(&community_quest_native_view_test_row(), 0);

    assert_eq!(view.title, "Kill Monsters");
    assert_eq!(view.objective, "Defeat monsters within +/- 10 levels.");
    assert_eq!(view.progress_text, "250 / 100");
    assert_eq!(view.progress_percent, 100);
    assert!(!view.completed);
    assert_eq!(view.reward_buff_card_id, 5023);
    assert_eq!(view.reward_name, "Community Experience Boost");
}

#[test]
fn community_quest_personal_view_hides_reward_and_uses_contribution() {
    let view = community_quest_native_row_view(&community_quest_native_view_test_row(), 1);

    assert_eq!(view.progress_text, "40% (4 / 10)");
    assert_eq!(view.progress_percent, 40);
    assert!(!view.completed);
    assert_eq!(view.reward_buff_card_id, 0);
    assert_eq!(view.reward_name, "");
}
```

- [ ] **Step 2: Run both tests and verify they fail**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc community_quest_task_view_ -- --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc community_quest_personal_view_ -- --nocapture
```

Expected: FAIL because `community_quest_native_row_view` and its view type do not exist.

- [ ] **Step 3: Replace combined formatting with a structured view**

Replace `community_quest_row_description` and `community_quest_row_progress` with:

```rust
#[derive(Debug, Clone, PartialEq, Eq)]
struct CommunityQuestNativeRowView {
    title: &'static str,
    objective: &'static str,
    progress_text: String,
    progress_percent: u32,
    completed: bool,
    reward_buff_card_id: u32,
    reward_name: &'static str,
}

fn community_quest_row_title(row: &CommunityQuestRow) -> &'static str {
    match row.quest_type {
        CommunityQuestType::KillMonsters => "Kill Monsters",
        CommunityQuestType::CompleteQuests => "Complete Quests",
        CommunityQuestType::CompleteRaids => "Complete Raids",
        CommunityQuestType::Unknown(_) => "Community Mission",
    }
}

fn community_quest_row_objective(row: &CommunityQuestRow) -> &'static str {
    match row.quest_type {
        CommunityQuestType::KillMonsters => "Defeat monsters within +/- 10 levels.",
        CommunityQuestType::CompleteQuests => "Complete quests together.",
        CommunityQuestType::CompleteRaids => "Complete raids together.",
        CommunityQuestType::Unknown(_) => "Complete the active community objective.",
    }
}

fn community_quest_progress_percent(current: i32, target: i32) -> u32 {
    let target = target.max(1) as i64;
    let current = i64::from(current.max(0)).min(target);
    ((current * 100) / target) as u32
}

fn community_quest_reward_name(row: &CommunityQuestRow) -> &'static str {
    match row.reward_type {
        CommunityQuestRewardType::ExperienceBoost => "Community Experience Boost",
        CommunityQuestRewardType::DoubleDropChance => "Community Item Drop Boost",
        CommunityQuestRewardType::DoubleRaidBoxChance => "Community Raid Box Boost",
        CommunityQuestRewardType::Unknown(_) => "Community reward",
    }
}

fn community_quest_native_row_view(
    row: &CommunityQuestRow,
    active_tab: u32,
) -> CommunityQuestNativeRowView {
    if active_tab == 1 {
        let required = row.personal_required_contribution.max(1);
        let contribution = row.personal_contribution_value.clamp(0, required);
        let percent = row.personal_contribution_percent.clamp(0, 100) as u32;
        let completed = percent >= 100;
        return CommunityQuestNativeRowView {
            title: community_quest_row_title(row),
            objective: community_quest_row_objective(row),
            progress_text: if completed {
                format!("Contribution completed ({contribution} / {required})")
            } else {
                format!("{percent}% ({contribution} / {required})")
            },
            progress_percent: percent,
            completed,
            reward_buff_card_id: 0,
            reward_name: "",
        };
    }

    CommunityQuestNativeRowView {
        title: community_quest_row_title(row),
        objective: community_quest_row_objective(row),
        progress_text: if row.completed {
            "Completed".to_owned()
        } else {
            format!("{} / {}", row.current_value.max(0), row.target_value.max(1))
        },
        progress_percent: if row.completed {
            100
        } else {
            community_quest_progress_percent(row.current_value, row.target_value)
        },
        completed: row.completed,
        reward_buff_card_id: row.reward_buff_card_id.max(0) as u32,
        reward_name: community_quest_reward_name(row),
    }
}
```

Add `CommunityQuestRewardType` to the existing `arcane_sdk_features` import list at the top of `lib.rs`.

- [ ] **Step 4: Extend the FFI declarations and render transaction**

Replace the row FFI declarations with:

```rust
fn arcane_begin_community_quest_window_update(
    active_tab: u32,
    remaining: *const c_char,
) -> i32;
fn arcane_update_community_quest_window_row(
    row_index: u32,
    title: *const c_char,
    objective: *const c_char,
    progress: *const c_char,
    reward_name: *const c_char,
    progress_percent: u32,
    completed: i32,
    reward_buff_card_id: u32,
    visible: i32,
) -> i32;
fn arcane_commit_community_quest_window_update() -> i32;
```

Update `render_snapshot` to build one `CString` for remaining time, call `arcane_begin_community_quest_window_update`, send each structured row, and call `arcane_commit_community_quest_window_update` after the loop:

```rust
fn render_snapshot(&self, snapshot: &CommunityQuestSnapshot) -> bool {
    let active_tab = self.active_tab.load(Ordering::Acquire).min(1);
    let Ok(remaining) = CString::new(community_quest_remaining_text(snapshot.remaining_minutes)) else {
        return false;
    };
    unsafe {
        if arcane_set_community_quest_window_visible(1) == 0 {
            log::warn!("Community quest native window create/show failed");
            return false;
        }
        if arcane_begin_community_quest_window_update(active_tab, remaining.as_ptr()) == 0 {
            return false;
        }
    }

    for (index, row) in snapshot.rows.iter().take(3).enumerate() {
        let view = community_quest_native_row_view(row, active_tab);
        let Ok(title) = CString::new(view.title) else { continue };
        let Ok(objective) = CString::new(view.objective) else { continue };
        let Ok(progress) = CString::new(view.progress_text) else { continue };
        let Ok(reward_name) = CString::new(view.reward_name) else { continue };
        unsafe {
            let _ = arcane_update_community_quest_window_row(
                index as u32,
                title.as_ptr(),
                objective.as_ptr(),
                progress.as_ptr(),
                reward_name.as_ptr(),
                view.progress_percent,
                view.completed as i32,
                view.reward_buff_card_id,
                1,
            );
        }
    }

    unsafe { arcane_commit_community_quest_window_update() != 0 }
}
```

Replace the old C row export and add these compile-safe transaction exports. Task 5 replaces their bodies with the real widget transaction:

```c
__declspec(dllexport) int arcane_begin_community_quest_window_update(
    uint32_t active_tab,
    const char* remaining)
{
    (void)active_tab;
    (void)remaining;
    return g_community_quest_window != 0 ? 1 : 0;
}

__declspec(dllexport) int arcane_update_community_quest_window_row(
    uint32_t row_index,
    const char* title,
    const char* objective,
    const char* progress,
    const char* reward_name,
    uint32_t progress_percent,
    int completed,
    uint32_t reward_buff_card_id,
    int visible)
{
    (void)row_index;
    (void)title;
    (void)objective;
    (void)progress;
    (void)reward_name;
    (void)progress_percent;
    (void)completed;
    (void)reward_buff_card_id;
    (void)visible;
    return g_community_quest_window != 0 ? 1 : 0;
}

__declspec(dllexport) int arcane_commit_community_quest_window_update(void)
{
    return g_community_quest_window != 0 ? 1 : 0;
}
```

- [ ] **Step 5: Run tests and commit**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc community_quest_task_view_ -- --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc community_quest_personal_view_ -- --nocapture
git add -- crates/arcane-sdk-dll/src/lib.rs crates/arcane-sdk-dll/native/bridge.c
git commit -m "refactor: structure community mission native rows"
```

Expected: both pure tests pass and the commit contains only the structured contract plus compile-safe transaction exports.

---

### Task 4: Build the Leased Split-Journal Widget Tree

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs` tests module
- Modify: `crates/arcane-sdk-dll/native/bridge.c:529-579`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:7318-7493`

- [ ] **Step 1: Write the failing widget-tree regression**

Add:

```rust
#[test]
fn community_quest_window_builds_leased_split_journal_tree() {
    let bridge = include_str!("../native/bridge.c");

    assert!(bridge.contains("ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH 580"));
    assert!(bridge.contains("ARCANE_COMMUNITY_QUEST_WINDOW_HEIGHT 300"));
    assert!(bridge.contains("g_community_quest_window_navigation_panel_lease"));
    assert!(bridge.contains("g_community_quest_window_detail_panel_lease"));
    assert!(bridge.contains("g_community_quest_window_waiting_label_lease"));
    assert!(bridge.contains("g_community_quest_window_detail_title_lease"));
    assert!(bridge.contains("g_community_quest_window_detail_objective_lease"));
    assert!(bridge.contains("g_community_quest_window_detail_progress_lease"));
    assert!(bridge.contains("g_community_quest_window_detail_reward_name_lease"));
    assert!(bridge.contains("g_community_quest_window_detail_gauge_lease"));
    assert!(bridge.contains("ArcaneCommunityQuestDetailReward"));
    assert!(bridge.contains("ArcaneCommunityQuestRowWidgets"));
    assert!(bridge.contains("char objective[ARCANE_COMMUNITY_QUEST_TEXT_OBJECTIVE_CAPACITY]"));
    assert!(!bridge.contains("ArcaneNativeLease category_label;"));
}
```

- [ ] **Step 2: Run the test and verify it fails**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_window_builds_leased_split_journal_tree -- --exact --nocapture
```

Expected: FAIL on missing layout constants and leases.

- [ ] **Step 3: Replace the row cache and add detail leases**

Use this native data layout:

```c
#define ARCANE_COMMUNITY_QUEST_TEXT_TITLE_CAPACITY 64u
#define ARCANE_COMMUNITY_QUEST_TEXT_OBJECTIVE_CAPACITY 160u
#define ARCANE_COMMUNITY_QUEST_TEXT_PROGRESS_CAPACITY 96u
#define ARCANE_COMMUNITY_QUEST_TEXT_REWARD_NAME_CAPACITY 96u
#define ARCANE_COMMUNITY_QUEST_TEXT_REMAINING_CAPACITY 48u

typedef struct ArcaneCommunityQuestRowWidgets
{
    ArcaneNativeLease panel;
    ArcaneNativeLease title_label;
    ArcaneNativeLease progress_label;
    ArcaneNativeLease reward_slot;
    ArcaneNativeLease reward_slot_data;
    char title[ARCANE_COMMUNITY_QUEST_TEXT_TITLE_CAPACITY];
    char objective[ARCANE_COMMUNITY_QUEST_TEXT_OBJECTIVE_CAPACITY];
    char progress[ARCANE_COMMUNITY_QUEST_TEXT_PROGRESS_CAPACITY];
    char reward_name[ARCANE_COMMUNITY_QUEST_TEXT_REWARD_NAME_CAPACITY];
    uint32_t progress_percent;
    uint32_t reward_buff_card_id;
    uint8_t completed;
    uint8_t visible;
} ArcaneCommunityQuestRowWidgets;

typedef struct ArcaneCommunityQuestDetailReward
{
    ArcaneNativeLease slot;
    ArcaneNativeLease slot_data;
    uint32_t row_index;
    uint32_t reward_buff_card_id;
} ArcaneCommunityQuestDetailReward;
```

Add these leases and object macros beside the existing Community Mission window leases:

```c
static ArcaneNativeLease g_community_quest_window_navigation_panel_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_panel_lease = {0};
static ArcaneNativeLease g_community_quest_window_waiting_label_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_title_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_objective_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_progress_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_reward_name_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_remaining_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_gauge_lease = {0};
static ArcaneNativeLease g_community_quest_window_detail_status_lease = {0};

#define g_community_quest_window_navigation_panel ARCANE_LEASE_OBJECT(g_community_quest_window_navigation_panel_lease)
#define g_community_quest_window_detail_panel ARCANE_LEASE_OBJECT(g_community_quest_window_detail_panel_lease)
#define g_community_quest_window_waiting_label ARCANE_LEASE_OBJECT(g_community_quest_window_waiting_label_lease)
#define g_community_quest_window_detail_title ARCANE_LEASE_OBJECT(g_community_quest_window_detail_title_lease)
#define g_community_quest_window_detail_objective ARCANE_LEASE_OBJECT(g_community_quest_window_detail_objective_lease)
#define g_community_quest_window_detail_progress ARCANE_LEASE_OBJECT(g_community_quest_window_detail_progress_lease)
#define g_community_quest_window_detail_reward_name ARCANE_LEASE_OBJECT(g_community_quest_window_detail_reward_name_lease)
#define g_community_quest_window_detail_remaining ARCANE_LEASE_OBJECT(g_community_quest_window_detail_remaining_lease)
#define g_community_quest_window_detail_gauge ARCANE_LEASE_OBJECT(g_community_quest_window_detail_gauge_lease)
#define g_community_quest_window_detail_status ARCANE_LEASE_OBJECT(g_community_quest_window_detail_status_lease)
```

Add:

```c
static uint32_t g_community_quest_selected_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
static char g_community_quest_remaining_text[ARCANE_COMMUNITY_QUEST_TEXT_REMAINING_CAPACITY];
static ArcaneCommunityQuestDetailReward g_community_quest_detail_reward = {0};
```

- [ ] **Step 4: Replace the window dimensions and construction**

Use these layout constants:

```c
#define ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH 580
#define ARCANE_COMMUNITY_QUEST_WINDOW_HEIGHT 300
#define ARCANE_COMMUNITY_QUEST_NAV_LEFT 8
#define ARCANE_COMMUNITY_QUEST_NAV_TOP 8
#define ARCANE_COMMUNITY_QUEST_NAV_RIGHT 182
#define ARCANE_COMMUNITY_QUEST_NAV_BOTTOM 221
#define ARCANE_COMMUNITY_QUEST_DETAIL_LEFT 186
#define ARCANE_COMMUNITY_QUEST_DETAIL_TOP 8
#define ARCANE_COMMUNITY_QUEST_DETAIL_RIGHT 556
#define ARCANE_COMMUNITY_QUEST_DETAIL_BOTTOM 221
#define ARCANE_COMMUNITY_QUEST_NAV_ROW_HEIGHT 58
#define ARCANE_COMMUNITY_QUEST_NAV_ROW_GAP 4
```

In `arcane_create_community_quest_window`:

1. Keep the outer frame, title, close button, header, and tabs.
2. Resize the body to the new window bounds.
3. Create the navigation and detail panels inside the body.
4. Create three navigation rows with only title and compact progress labels.
5. Create detail title, objective, progress, reward name, remaining, status, gauge, and waiting labels.
6. Create exactly one reward slot inside the detail panel.
7. Hide the reward, status, and detail widgets until the first committed update.

Use this exact detail-tree construction after the body panel exists:

```c
g_community_quest_window_navigation_panel = arcane_community_quest_create_panel(
    g_community_quest_window_body,
    ARCANE_COMMUNITY_QUEST_NAV_LEFT,
    ARCANE_COMMUNITY_QUEST_NAV_TOP,
    ARCANE_COMMUNITY_QUEST_NAV_RIGHT,
    ARCANE_COMMUNITY_QUEST_NAV_BOTTOM,
    ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
    ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);
g_community_quest_window_detail_panel = arcane_community_quest_create_panel(
    g_community_quest_window_body,
    ARCANE_COMMUNITY_QUEST_DETAIL_LEFT,
    ARCANE_COMMUNITY_QUEST_DETAIL_TOP,
    ARCANE_COMMUNITY_QUEST_DETAIL_RIGHT,
    ARCANE_COMMUNITY_QUEST_DETAIL_BOTTOM,
    ARCANE_COMMUNITY_QUEST_BODY_DESC_PTR_RVA,
    ARCANE_COMMUNITY_QUEST_HEADER_STRETCH_PTR_RVA);

g_community_quest_window_detail_title = arcane_community_quest_create_label(
    g_community_quest_window_detail_panel, 12, 10, 350, 30, 0xFFFFD46Au, "");
g_community_quest_window_detail_objective = arcane_community_quest_create_label(
    g_community_quest_window_detail_panel, 12, 34, 350, 72, 0xFFE5D7B7u, "");
g_community_quest_window_detail_progress = arcane_community_quest_create_label(
    g_community_quest_window_detail_panel, 12, 82, 350, 100, 0xFF84A2FFu, "");
g_community_quest_window_detail_gauge = arcane_community_quest_create_progress_gauge(
    g_community_quest_window_detail_panel, 12, 104, 350, 116);
g_community_quest_window_detail_remaining = arcane_community_quest_create_label(
    g_community_quest_window_detail_panel, 12, 124, 350, 143, 0xFF84A2FFu, "");
ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot) = arcane_community_quest_create_reward_slot(
    g_community_quest_window_detail_panel, 12, 158, 48, 194);
g_community_quest_window_detail_reward_name = arcane_community_quest_create_label(
    g_community_quest_window_detail_panel, 58, 158, 350, 179, 0xFFFFFFFFu, "");
g_community_quest_window_detail_status = arcane_community_quest_create_label(
    g_community_quest_window_detail_panel, 58, 181, 350, 202, 0xFFE5D7B7u, "");
g_community_quest_window_waiting_label = arcane_community_quest_create_label(
    g_community_quest_window_detail_panel,
    12, 92, 350, 121, 0xFFE5D7B7u, "Waiting for mission data...");
```

The row loop must use:

```c
row_top = (int16_t)(6 + row_index *
    (ARCANE_COMMUNITY_QUEST_NAV_ROW_HEIGHT + ARCANE_COMMUNITY_QUEST_NAV_ROW_GAP));
ARCANE_LEASE_OBJECT(row->panel) = arcane_community_quest_create_panel(
    g_community_quest_window_navigation_panel,
    6,
    row_top,
    ARCANE_COMMUNITY_QUEST_NAV_RIGHT - ARCANE_COMMUNITY_QUEST_NAV_LEFT - 6,
    (int16_t)(row_top + ARCANE_COMMUNITY_QUEST_NAV_ROW_HEIGHT),
    ARCANE_COMMUNITY_QUEST_ROW_DESC_PTR_RVA,
    ARCANE_COMMUNITY_QUEST_ROW_STRETCH_PTR_RVA);
ARCANE_LEASE_OBJECT(row->title_label) = arcane_community_quest_create_label(
    ARCANE_LEASE_OBJECT(row->panel), 8, 8, 160, 27, 0xFFFFFFFFu, "");
ARCANE_LEASE_OBJECT(row->progress_label) = arcane_community_quest_create_label(
    ARCANE_LEASE_OBJECT(row->panel), 8, 32, 160, 50,
    ARCANE_COMMUNITY_QUEST_TAB_INACTIVE_TEXT_COLOR, "");
```

Keep the two legacy per-row reward lease fields compile-only until Task 6 refactors every reward helper to the selected detail slot. Do not construct per-row reward widgets in the new row loop. Update `arcane_clear_community_quest_window_rows` in this task so it no longer references the removed `category_label`; it should hide only the row panel, title, progress label, and the single detail widgets. Task 6 removes the legacy reward lease fields after all helper references are migrated.

The clear loop becomes:

```c
for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
{
    row = &g_community_quest_rows[row_index];
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), 0);
    arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->progress_label), 0);
    row->visible = 0;
    row->title[0] = '\0';
    row->objective[0] = '\0';
    row->progress[0] = '\0';
    row->reward_name[0] = '\0';
    row->progress_percent = 0;
    row->completed = 0;
    row->reward_buff_card_id = 0;
    arcane_community_quest_clear_reward_buff_slot(row);
}
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 1);
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_title, 0);
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_objective, 0);
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_progress, 0);
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_remaining, 0);
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_gauge, 0);
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_reward_name, 0);
arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_status, 0);
```

- [ ] **Step 5: Run the test and commit**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_window_builds_leased_split_journal_tree -- --exact --nocapture
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "feat: build community mission split journal"
```

Expected: PASS and no raw persistent widget pointers are introduced.

---

### Task 5: Implement Transactional Row Updates and Selection Fallback

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs` tests module
- Modify: `crates/arcane-sdk-dll/native/bridge.c:9259-9360`

- [ ] **Step 1: Write the failing render-transaction regression**

Add:

```rust
#[test]
fn community_quest_split_journal_commits_rows_transactionally() {
    let production = production_lib_source();
    let bridge = include_str!("../native/bridge.c");

    assert!(production.contains("arcane_begin_community_quest_window_update"));
    assert!(production.contains("arcane_commit_community_quest_window_update"));
    assert!(bridge.contains("arcane_community_quest_select_first_visible_row"));
    assert!(bridge.contains("arcane_community_quest_refresh_selected_detail"));
    assert!(bridge.contains("Waiting for mission data..."));
    assert!(bridge.contains("g_community_quest_selected_row"));
    assert!(bridge.contains("arcane_community_quest_copy_text"));
}
```

- [ ] **Step 2: Run the test and verify it fails**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_split_journal_commits_rows_transactionally -- --exact --nocapture
```

Expected: FAIL because the compile-safe exports do not implement the transaction.

- [ ] **Step 3: Add bounded text storage and selection helpers**

Add:

```c
static void arcane_community_quest_copy_text(char* destination, size_t capacity, const char* source)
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

static uint32_t arcane_community_quest_select_first_visible_row(void)
{
    uint32_t row_index;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        if (g_community_quest_rows[row_index].visible != 0)
        {
            return row_index;
        }
    }
    return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
}
```

- [ ] **Step 4: Implement begin/update/commit exports**

`arcane_begin_community_quest_window_update` must:

- Clamp and store the active tab.
- Copy the shared remaining text.
- Clear hover/pressed reward state.
- Mark all rows invisible without clearing the remembered selected index.
- Hide navigation rows and detail widgets.
- Show `Waiting for mission data...`.

`arcane_update_community_quest_window_row` must:

- Validate `row_index`.
- Copy title, objective, progress, and reward name into fixed buffers.
- Clamp `progress_percent` to `100`.
- Store completion, reward card, and visibility.
- Update the left row title/progress labels only.

`arcane_commit_community_quest_window_update` must:

- Keep `g_community_quest_selected_row` if it is still visible.
- Otherwise call `arcane_community_quest_select_first_visible_row`.
- Hide the waiting label when a row exists.
- Show the waiting label and clear the detail pane when no row exists.
- Refresh selected styling and the right detail pane once.

Use this selection guard:

```c
if (g_community_quest_selected_row >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
    g_community_quest_rows[g_community_quest_selected_row].visible == 0)
{
    g_community_quest_selected_row = arcane_community_quest_select_first_visible_row();
}
```

Replace the compile-safe exports from Task 3 with these implementations. Keep the existing `__try/__except` style used by neighboring exports:

Add these stock-derived text colours with the split-journal layout constants:

```c
#define ARCANE_COMMUNITY_QUEST_SELECTED_TITLE_COLOR 0xFFFFD46Au
#define ARCANE_COMMUNITY_QUEST_NORMAL_TITLE_COLOR 0xFFFFFFFFu
#define ARCANE_COMMUNITY_QUEST_PROGRESS_TEXT_COLOR 0xFF84A2FFu
#define ARCANE_COMMUNITY_QUEST_COMPLETED_TEXT_COLOR 0xFFC8F6B0u
```

```c
__declspec(dllexport) int arcane_begin_community_quest_window_update(
    uint32_t active_tab,
    const char* remaining)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    uint32_t row_index;
    ArcaneCommunityQuestRowWidgets* row;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_window == 0)
        {
            return 0;
        }
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        g_community_quest_active_tab = active_tab != 0 ? 1 : 0;
        arcane_set_community_quest_window_tab(g_community_quest_active_tab);
        arcane_community_quest_copy_text(
            g_community_quest_remaining_text,
            sizeof(g_community_quest_remaining_text),
            remaining);
        arcane_community_quest_clear_reward_buff_hover_info();
        g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
        g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;

        for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
        {
            row = &g_community_quest_rows[row_index];
            row->visible = 0;
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), 0);
            arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->progress_label), 0);
        }

        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 1);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_title, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_objective, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_progress, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_remaining, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_gauge, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_reward_name, 0);
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_status, 0);
        arcane_native_set_widget_visible(
            set_visible_fn,
            ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot),
            0);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

__declspec(dllexport) int arcane_update_community_quest_window_row(
    uint32_t row_index,
    const char* title,
    const char* objective,
    const char* progress,
    const char* reward_name,
    uint32_t progress_percent,
    int completed,
    uint32_t reward_buff_card_id,
    int visible)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    ArcaneCommunityQuestRowWidgets* row;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
        {
            return 0;
        }
        row = &g_community_quest_rows[row_index];
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        row->visible = visible != 0 ? 1 : 0;
        row->completed = completed != 0 ? 1 : 0;
        row->progress_percent = progress_percent > 100 ? 100 : progress_percent;
        row->reward_buff_card_id = reward_buff_card_id;
        arcane_community_quest_copy_text(row->title, sizeof(row->title), title);
        arcane_community_quest_copy_text(row->objective, sizeof(row->objective), objective);
        arcane_community_quest_copy_text(row->progress, sizeof(row->progress), progress);
        arcane_community_quest_copy_text(row->reward_name, sizeof(row->reward_name), reward_name);
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->title_label), row->title);
        arcane_community_quest_assign_label_text(ARCANE_LEASE_OBJECT(row->progress_label), row->progress);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->panel), row->visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->title_label), row->visible);
        arcane_native_set_widget_visible(set_visible_fn, ARCANE_LEASE_OBJECT(row->progress_label), row->visible);
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static void arcane_community_quest_refresh_navigation_style(void)
{
    uint32_t row_index;
    ArcaneCommunityQuestRowWidgets* row;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        row = &g_community_quest_rows[row_index];
        if (row->visible == 0)
        {
            continue;
        }
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->title_label),
            ARCANE_COMMUNITY_QUEST_NORMAL_TITLE_COLOR);
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->progress_label),
            row->completed != 0
                ? ARCANE_COMMUNITY_QUEST_COMPLETED_TEXT_COLOR
                : ARCANE_COMMUNITY_QUEST_PROGRESS_TEXT_COLOR);
    }
}

static void arcane_community_quest_refresh_selected_detail(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;
    ArcaneCommunityQuestRowWidgets* row;

    if (g_community_quest_selected_row >= ARCANE_COMMUNITY_QUEST_ROW_COUNT)
    {
        return;
    }
    row = &g_community_quest_rows[g_community_quest_selected_row];
    if (row->visible == 0)
    {
        return;
    }
    exe_base = arcane_main_module_base();
    set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_title, row->title);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_objective, row->objective);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_progress, row->progress);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_remaining, g_community_quest_remaining_text);
    arcane_community_quest_assign_label_text(g_community_quest_window_detail_reward_name, row->reward_name);
    arcane_community_quest_assign_label_text(
        g_community_quest_window_detail_status,
        g_community_quest_active_tab != 0
            ? (row->completed != 0 ? "Contribution completed" : "Your contribution")
            : (row->completed != 0 ? "Completed" : "In progress"));
    arcane_community_quest_set_progress_percent(g_community_quest_window_detail_gauge, row->progress_percent);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_title, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_objective, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_progress, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_remaining, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_gauge, 1);
    arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_detail_status, 1);
}

__declspec(dllexport) int arcane_commit_community_quest_window_update(void)
{
    uintptr_t exe_base;
    uintptr_t set_visible_fn;

    __try
    {
        exe_base = arcane_main_module_base();
        if (exe_base == 0 || g_community_quest_window == 0)
        {
            return 0;
        }
        set_visible_fn = exe_base + ARCANE_COMMUNITY_QUEST_SET_VISIBLE_RVA;
        if (g_community_quest_selected_row >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
            g_community_quest_rows[g_community_quest_selected_row].visible == 0)
        {
            g_community_quest_selected_row = arcane_community_quest_select_first_visible_row();
        }
        if (g_community_quest_selected_row == ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW)
        {
            arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 1);
            return 1;
        }
        arcane_native_set_widget_visible(set_visible_fn, g_community_quest_window_waiting_label, 0);
        arcane_community_quest_refresh_navigation_style();
        arcane_community_quest_refresh_selected_detail();
        return 1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}
```

Add forward declarations for `arcane_community_quest_refresh_navigation_style` and `arcane_community_quest_refresh_selected_detail` next to the existing Community Mission helper declarations.

- [ ] **Step 5: Run focused tests and commit**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_split_journal_commits_rows_transactionally -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_rows_render_only_after_a_new_snapshot -- --exact --nocapture
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "feat: commit community mission rows transactionally"
```

Expected: both tests pass, including the previous lag regression.

---

### Task 6: Move Reward Interaction into the Selected Detail Pane

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs:11020-11080`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:7115-7305`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:9364-9635`

- [ ] **Step 1: Write the failing selected-reward regression**

Add:

```rust
#[test]
fn community_quest_reward_interaction_targets_selected_detail_slot() {
    let bridge = include_str!("../native/bridge.c");

    assert!(bridge.contains("ArcaneCommunityQuestDetailReward"));
    assert!(bridge.contains("g_community_quest_detail_reward"));
    assert!(bridge.contains("g_community_quest_selected_row"));
    assert!(bridge.contains("arcane_community_quest_configure_detail_reward_slot"));
    assert!(bridge.contains("arcane_community_quest_clear_detail_reward_slot"));
    assert!(!bridge.contains("ArcaneNativeLease reward_slot;\n    ArcaneNativeLease reward_slot_data;"));
}
```

- [ ] **Step 2: Run the test and verify it fails**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_reward_interaction_targets_selected_detail_slot -- --exact --nocapture
```

Expected: FAIL while reward helpers still use a per-row slot.

- [ ] **Step 3: Refactor reward slot ownership**

Replace the per-row reward helper contract with:

```c
static void arcane_community_quest_clear_detail_reward_slot(void);
static int arcane_community_quest_configure_detail_reward_slot(
    uint32_t row_index,
    uint32_t reward_buff_card_id);
```

The refactored helpers must use:

```c
reward_slot = ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot);
ARCANE_LEASE_OBJECT(g_community_quest_detail_reward.slot_data) = slot_data;
g_community_quest_detail_reward.row_index = row_index;
g_community_quest_detail_reward.reward_buff_card_id = reward_buff_card_id;
```

Clearing the slot must release native slot data, zero the widget slot bytes, clear the detail reward lease/data fields, disable interaction, and reset pressed/hover state.

- [ ] **Step 4: Refresh the selected detail pane**

Implement `arcane_community_quest_refresh_selected_detail` so it:

- Assigns selected title, objective, progress, reward name, and remaining text.
- Calls `arcane_community_quest_set_progress_percent` with the stored percent.
- Shows completion/status styling.
- Configures the detail reward only when `g_community_quest_active_tab == 0` and the selected row has a reward card.
- Hides and clears the reward slot on My Progress.

The reward branch must be:

```c
if (g_community_quest_active_tab == 0 && row->reward_buff_card_id != 0)
{
    arcane_community_quest_configure_detail_reward_slot(
        g_community_quest_selected_row,
        row->reward_buff_card_id);
}
else
{
    arcane_community_quest_clear_detail_reward_slot();
}
```

- [ ] **Step 5: Convert reward hit-testing and mouse forwarding**

`arcane_community_quest_hit_test_reward_slot` must inspect only `g_community_quest_detail_reward.slot` and return its stored `row_index`. The show, release, hover, and unhover helpers must validate the requested row against `g_community_quest_detail_reward.row_index` and forward to the single detail slot.

- [ ] **Step 6: Run focused reward tests and commit**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc community_quest_reward_ -- --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_window_uses_tnt_icon_widget_for_reward_slots -- --exact --nocapture
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "refactor: focus community mission reward details"
```

Expected: all reward-slot regressions pass and only one reward widget is constructed.

---

### Task 7: Add Mission Selection and Selected/Completed Styling

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs` tests module
- Modify: `crates/arcane-sdk-dll/native/bridge.c:5617-5635`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:9637-9790`

- [ ] **Step 1: Write the failing selection regression**

Add:

```rust
#[test]
fn community_quest_mouse_selects_navigation_rows_before_dragging() {
    let bridge = include_str!("../native/bridge.c");
    let handler = bridge
        .split("arcane_handle_community_quest_window_mouse_message")
        .nth(1)
        .expect("community mission mouse handler exists");

    assert!(bridge.contains("arcane_community_quest_hit_test_navigation_row"));
    assert!(bridge.contains("arcane_community_quest_select_row"));
    assert!(bridge.contains("ARCANE_COMMUNITY_QUEST_SELECTED_TITLE_COLOR"));
    assert!(bridge.contains("ARCANE_COMMUNITY_QUEST_COMPLETED_TEXT_COLOR"));
    assert!(handler.find("arcane_community_quest_select_row").unwrap()
        < handler.find("g_community_quest_window_dragging = 1").unwrap());
}
```

- [ ] **Step 2: Run the test and verify it fails**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_mouse_selects_navigation_rows_before_dragging -- --exact --nocapture
```

Expected: FAIL because row hit-testing and styling do not exist.

- [ ] **Step 3: Add row hit-testing and selection**

Add:

```c
static uint32_t arcane_community_quest_hit_test_navigation_row(int32_t mouse_x, int32_t mouse_y)
{
    uint32_t row_index;
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        if (g_community_quest_rows[row_index].visible == 0)
        {
            continue;
        }
        if (!arcane_community_quest_read_widget_absolute_rect(
                ARCANE_LEASE_OBJECT(g_community_quest_rows[row_index].panel),
                &left, &top, &right, &bottom))
        {
            continue;
        }
        if (mouse_x >= left && mouse_x < right && mouse_y >= top && mouse_y < bottom)
        {
            return row_index;
        }
    }
    return ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
}

static void arcane_community_quest_select_row(uint32_t row_index)
{
    if (row_index >= ARCANE_COMMUNITY_QUEST_ROW_COUNT ||
        g_community_quest_rows[row_index].visible == 0)
    {
        return;
    }
    if (g_community_quest_selected_row == row_index)
    {
        return;
    }
    arcane_community_quest_clear_reward_buff_hover_info();
    g_community_quest_selected_row = row_index;
    arcane_community_quest_refresh_navigation_style();
    arcane_community_quest_refresh_selected_detail();
}
```

On `WM_LBUTTONDOWN`, test tabs first, then navigation rows, then title-bar dragging.

- [ ] **Step 4: Add selected-row emphasis to the existing stock styling**

Replace the baseline `arcane_community_quest_refresh_navigation_style` from Task 5 with:

```c
static void arcane_community_quest_refresh_navigation_style(void)
{
    uint32_t row_index;
    ArcaneCommunityQuestRowWidgets* row;

    for (row_index = 0; row_index < ARCANE_COMMUNITY_QUEST_ROW_COUNT; ++row_index)
    {
        row = &g_community_quest_rows[row_index];
        if (row->visible == 0)
        {
            continue;
        }
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->title_label),
            row_index == g_community_quest_selected_row
                ? ARCANE_COMMUNITY_QUEST_SELECTED_TITLE_COLOR
                : ARCANE_COMMUNITY_QUEST_NORMAL_TITLE_COLOR);
        arcane_community_quest_set_label_color(
            ARCANE_LEASE_OBJECT(row->progress_label),
            row->completed != 0
                ? ARCANE_COMMUNITY_QUEST_COMPLETED_TEXT_COLOR
                : ARCANE_COMMUNITY_QUEST_PROGRESS_TEXT_COLOR);
    }
}
```

This sets selected titles to gold, completed progress text to stock green, other progress text to muted blue, and all other titles to white. Do not introduce custom drawing or animation.

- [ ] **Step 5: Run the test and commit**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_mouse_selects_navigation_rows_before_dragging -- --exact --nocapture
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "feat: select community missions in split journal"
```

Expected: PASS and clicking a row has priority over starting a window drag.

---

### Task 8: Harden Lifecycle Reset and Preserve Snapshot-Only Rendering

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs` tests module
- Modify: `crates/arcane-sdk-dll/native/bridge.c:9109-9175`
- Modify: `crates/arcane-sdk-dll/native/bridge.c:11380-11410`

- [ ] **Step 1: Write the failing lifecycle regression**

Add:

```rust
#[test]
fn community_quest_split_journal_resets_selection_and_reward_on_screen_exit() {
    let bridge = include_str!("../native/bridge.c");

    assert!(bridge.contains("g_community_quest_selected_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW"));
    assert!(bridge.contains("arcane_community_quest_clear_detail_reward_slot();"));
    assert!(bridge.contains("g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW"));
    assert!(bridge.contains("g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW"));
    assert!(bridge.contains("g_community_quest_window_dragging = 0"));
}
```

- [ ] **Step 2: Run it and verify it fails**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_split_journal_resets_selection_and_reward_on_screen_exit -- --exact --nocapture
```

Expected: FAIL until every state reset is present in the close/screen-exit path.

- [ ] **Step 3: Reset all local state safely**

In the existing close transition and cached-window invalidation paths:

```c
arcane_community_quest_clear_reward_buff_hover_info();
arcane_community_quest_clear_detail_reward_slot();
g_community_quest_selected_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW;
g_community_quest_window_dragging = 0;
g_community_quest_remaining_text[0] = '\0';
```

Keep the existing `__try/__except` boundary and perform widget mutation only on the client UI thread.

- [ ] **Step 4: Run lifecycle, lease, and lag tests**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_split_journal_resets_selection_and_reward_on_screen_exit -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc tests::community_quest_rows_render_only_after_a_new_snapshot -- --exact --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_lease -- --nocapture
```

Expected: all pass.

- [ ] **Step 5: Commit**

Run:

```powershell
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "fix: harden community mission journal lifecycle"
```

Expected: a focused lifecycle commit.

---

### Task 9: Full Verification, Release Build, and Localhost Deployment

**Files:**
- Verify: `crates/arcane-sdk-dll/src/lib.rs`
- Verify: `crates/arcane-sdk-dll/native/bridge.c`
- Build output: `target/i686-pc-windows-msvc/release/arcane_sdk_dll.dll`
- Deploy targets: `C:\ArcaneLocalhost\EWSF.EWS`, `C:\ArcaneLocalhost\arcane_sdk_dll.dll`

- [ ] **Step 1: Run focused Community Mission tests**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc community_quest_ -- --nocapture
```

Expected: every Community Mission test passes, including stock gauge, structured view, split tree, render transaction, reward detail, selection, lifecycle, leases, and one-shot rendering.

- [ ] **Step 2: Run the complete DLL test suite**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc
```

Expected: all tests pass with zero failures.

- [ ] **Step 3: Build the x86 release payload**

Run:

```powershell
& .\scripts\build.ps1
```

Expected: `target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll`, `dist\EWSF.EWS`, and `dist\arcane_sdk_dll.dll` exist, exceed 1 MB, and have matching SHA-256 hashes.

- [ ] **Step 4: Verify the client is closed and deploy only the SDK binaries**

Run:

```powershell
$running = Get-Process Arcane -ErrorAction SilentlyContinue
if ($running) {
    $running | Select-Object Id, ProcessName, Path
    throw 'Close Arcane.exe before deploying the rebuilt SDK.'
}

$source = Resolve-Path '.\target\i686-pc-windows-msvc\release\arcane_sdk_dll.dll'
$targets = @(
    'C:\ArcaneLocalhost\EWSF.EWS',
    'C:\ArcaneLocalhost\arcane_sdk_dll.dll'
)
foreach ($target in $targets) {
    Copy-Item -LiteralPath $source -Destination $target -Force
    $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $targetHash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
    if ($sourceHash -ne $targetHash) {
        throw "Deployment hash mismatch: $target"
    }
    Get-Item -LiteralPath $target | Select-Object FullName, Length, LastWriteTime
}
```

Expected: both Localhost targets exactly match the built DLL. No server restart is required; a client restart is required.

- [ ] **Step 5: Perform the native client smoke test**

Launch `C:\ArcaneLocalhost\Arcane.exe` and use the existing local test account without recording credentials in the repository. Verify:

1. The Community Mission window opens as a split journal.
2. The first visible mission is selected by default.
3. All three left rows remain readable.
4. Clicking each left row changes only the detail pane.
5. Task List shows community progress, reset time, and the selected reward.
6. My Progress shows personal contribution and hides the reward slot.
7. The stock gauge matches the numeric percentage at `0`, partial, and completed values.
8. Reward hover and right-click information still work.
9. Completed styling remains restrained and readable.
10. Dragging, Escape, and the close button still work.
11. Reopening the window and changing maps/screens does not leave stale widgets.
12. Leaving the window open does not produce lag or repeated row-render logging.

- [ ] **Step 6: Inspect logs and working tree**

Run:

```powershell
Get-Content 'C:\ArcaneLocalhost\arcane-sdk.log' -Tail 200 -ErrorAction SilentlyContinue
git status --short
git log -8 --oneline
```

Expected: no native exception/crash line, no repeated per-message Community Mission row rebuild, only intentional untracked local artifacts, and all implementation commits are present.

---

## Final Completion Gate

Before reporting completion:

- Re-run `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc` after the final smoke-test adjustment, if any.
- Rebuild and redeploy if any source changed during smoke testing.
- Recompute and compare the built DLL and both Localhost target hashes.
- Confirm no server restart is required and the client was restarted.
- Do not publish to CDN or push the branch unless the user explicitly requests those delivery steps.
