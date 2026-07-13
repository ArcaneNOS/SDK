use anyhow::Context;
use arcane_sdk_addons_example::{
    MotionEmoteCatalog, MotionEmoteClient, MotionEmoteDispatcher, install_example_addons,
};
use arcane_sdk_bindings::client::VerifiedClient;
use arcane_sdk_bindings::manifest::HookContract;
use arcane_sdk_bindings::{
    BattlePassMissionRow as NativeBattlePassMissionRow, CharacterCreationBindings, ClientBindings,
    ClientManifest, ClientPacketGateway, CompanionSkillBarBindings, CompanionSkillSlotActivity,
    FtptGaugeBindings, InstalledTrampoline, LayoutValidator, SelfServerVisibilityLabelBindings,
    StandardInfoBindings,
};
#[cfg(test)]
use arcane_sdk_features::{BattlePassMissionParameter, BattlePassMissionRowState};
use arcane_sdk_features::{
    BattlePassMissionRow as BattlePassStateMissionRow, BattlePassState, BattlePassTemplateCatalog,
    CommunityQuestRewardType, CommunityQuestRow, CommunityQuestSnapshot, CommunityQuestState,
    CommunityQuestType, NscliCatalog, PlayerCharacterState, RoleDisplayCatalog, WingDisplayCatalog,
    install_core_features,
};
use arcane_sdk_runtime::packet::{PacketDecoder, PacketEnvelope};
use arcane_sdk_runtime::{
    KeyBindEvent, LifecycleEvent, PacketDirection, SdkAppBuilder, SdkConfig, SdkEvent,
    SdkRuntimeHandle, SdkRuntimeRunner, ServiceRegistry, logging,
};
use arcane_sdk_security::{InstalledTransportHooks, install_security, install_transport_crypto};
use once_cell::sync::Lazy;
use parking_lot::Mutex as ParkingMutex;
use sha2::{Digest, Sha256};
use std::cell::UnsafeCell;
use std::collections::{BTreeMap, BTreeSet, VecDeque};
use std::ffi::{CStr, CString, c_char, c_void};
use std::fmt::Write as _;
use std::fs::OpenOptions;
use std::io::{Read, Seek, SeekFrom, Write};
use std::mem::{align_of, size_of};
use std::ops::Range;
use std::panic::{self, AssertUnwindSafe};
use std::path::{Path, PathBuf};
use std::ptr::NonNull;
use std::sync::atomic::{
    AtomicBool, AtomicI32, AtomicPtr, AtomicU8, AtomicU32, AtomicU64, AtomicUsize, Ordering,
};
use std::sync::{Arc, Mutex};
use std::thread;
use std::time::{Duration, Instant};
use windows_sys::Win32::Foundation::{
    CloseHandle, HANDLE, HMODULE, INVALID_HANDLE_VALUE, SysAllocStringLen, SysFreeString,
};
use windows_sys::Win32::Globalization::{CP_ACP, MultiByteToWideChar};
use windows_sys::Win32::Storage::FileSystem::{
    CreateFileW, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_SHARE_WRITE, GetVolumeInformationW,
    OPEN_EXISTING,
};
use windows_sys::Win32::System::Diagnostics::Debug::FlushInstructionCache;
#[cfg(debug_assertions)]
use windows_sys::Win32::System::Diagnostics::Debug::OutputDebugStringA;
use windows_sys::Win32::System::LibraryLoader::GetModuleFileNameW;
use windows_sys::Win32::System::Memory::{PAGE_EXECUTE_READWRITE, VirtualProtect};
use windows_sys::Win32::System::Threading::{GetCurrentProcess, GetCurrentThreadId};
use windows_sys::Win32::UI::WindowsAndMessaging::{
    CallNextHookEx, KillTimer, MSG, PostThreadMessageW, SetTimer, SetWindowsHookExW,
    UnhookWindowsHookEx, WH_GETMESSAGE, WM_KEYDOWN, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_MOUSEMOVE,
    WM_NULL, WM_RBUTTONDOWN, WM_RBUTTONUP, WM_SYSCHAR, WM_SYSDEADCHAR, WM_SYSKEYDOWN, WM_SYSKEYUP,
};
use windows_sys::core::BSTR;
use zeroize::Zeroize;

mod crash_report;
mod native_ui_commit;
mod stock_splash;

use native_ui_commit::{
    NativeUiCommitQueue, UI_COMMIT_CLOSE_TRANSITIONS, UI_COMMIT_COMMUNITY, UI_COMMIT_COMPANION,
    UI_COMMIT_GOLD_EATER, UI_COMMIT_MAP_BOSS, UI_COMMIT_MINIMAP, UI_COMMIT_RAID_BOX,
    UI_COMMIT_SPECIALIST, UI_COMMIT_STATUS_TIMER, UI_COMMIT_TITLE_FAVORITE,
};

const EMBEDDED_SDK_CONFIG: &[u8] =
    include_bytes!(concat!(env!("OUT_DIR"), "/embedded_sdk_config.bin"));
const EMBEDDED_MANIFEST: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/embedded_manifest.bin"));
const BATTLE_PASS_VISIBLE_ROW_COUNT: usize = 9;
const GOLD_EATER_REWARD_COUNT: usize = 10;
const GOLD_EATER_SPIN_FULL_ROTATIONS: usize = 3;
const GOLD_EATER_SPIN_STEP_INTERVAL_MS: u64 = 80;
const FPS_SLEEP_TIMER_SYMBOL: &str = "FpsSleepTimer";
const CRAFTING_SP_CARD_DROP_GATE_SYMBOL: &str = "CraftingSpCardDropGate";
const CRAFTING_SP_CARD_DROP_GATE_STOCK: [u8; 6] = [0x0F, 0x83, 0xD5, 0x00, 0x00, 0x00];
const CRAFTING_SP_CARD_DROP_GATE_PATCHED: [u8; 6] =
    [0x0F, 0x87, 0xD5, 0x00, 0x00, 0x00];
const FPS_SLEEP_TIMER_STOCK_VALUES_MS: [u32; 7] = [32, 16, 13, 10, 7, 6, 3];
const FPS_SLEEP_TIMER_UNLOCKED_MS: u32 = 0;
const BATTLE_PASS_DESCRIPTION_LABEL_OFFSET: usize = 0x168;
const BATTLE_PASS_PROGRESS_LABEL_OFFSET: usize = 0x1B0;
const BATTLE_PASS_DESCRIPTION_TEXT_FIELD_OFFSET: usize = 0x88;
const COMMUNITY_QUEST_BUTTON_CREATE_HOOK_LEN: u32 = 9;
const PLAYER_NAME_DRAW_HOOK_LEN: u32 = 9;
const PLAYER_REPUTATION_ICON_DRAW_HOOK_LEN: u32 = 8;
const PLAYER_ROLE_ICON_DRAW_HOOK_LEN: u32 = 7;
const DRAGON_FAIRY_RENDER_KEY: u32 = 0x4FB09103;
const DRAGON_FAIRY_WATER_EFFECT_TEXTURE_KEY: u32 = 0x4FB09113;
const DRAGON_FAIRY_WATER_EFFECT_GEOMETRY_KEY: u32 = 0x4FB09199;
const DRAGON_FAIRY_REQUIRED_VISUAL_ASSETS: [(&str, u32); 4] = [
    ("NStgeData.NOS", DRAGON_FAIRY_RENDER_KEY),
    ("NStgeData.NOS", DRAGON_FAIRY_WATER_EFFECT_GEOMETRY_KEY),
    ("NStpeData03.NOS", DRAGON_FAIRY_RENDER_KEY),
    ("NStpeData03.NOS", DRAGON_FAIRY_WATER_EFFECT_TEXTURE_KEY),
];
const NOS0577_PACKET_SEND_CALLSITE_SYMBOLS: [&str; 2] =
    ["NoS0577PacketSendExtra", "NoS0577PacketSendBase"];
const ROLE_PLAYER_VISUAL_ROLE_OFFSET: usize = 0x20C;
const ROLE_PLAYER_VISUAL_REPUTATION_FLAGS_OFFSET: usize = 0x224;
const ROLE_PLAYER_VISUAL_REPUTATION_FLAGS_LEN: usize = 3;
// The client's nameplate draw (FUN_0056b1e0) only treats +0x20C as a "role" when the visual
// entity's type byte at +0x04 == 1 (player). Monsters (3) / NPCs (2) reach the same draw path
// but their +0x20C is unrelated data, so the role override must be gated on this type byte.
const ROLE_VISUAL_ENTITY_TYPE_OFFSET: usize = 0x04;
const ROLE_VISUAL_ENTITY_PLAYER_TYPE: u8 = 0x01;
const FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET: usize = 8;
const FTPT_TYPE2_MAX_LITERAL_STORAGE_LEN: usize = FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET + 16;
const FTPT_CLIENT_STATIC_MAX_SUFFIX_DATA_ADDRESSES: [usize; 3] =
    [0x00624D14, 0x0062557C, 0x00624D3C];
const FTPT_CLIENT_STATIC_MAX_SUFFIX_DATA_CAPACITY: usize = 8;
const FTPT_CLIENT_STATIC_MAX_SUFFIX_PATCH_LEN: usize =
    FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET + FTPT_CLIENT_STATIC_MAX_SUFFIX_DATA_CAPACITY;
// After a companion/layout packet the stock client can hide/rebuild the skill bars a few
// frames later, so we re-merge over a short "settle window". The merge reparents live Delphi
// VCL widgets, which is NOT thread-safe, so it must only ever run on the client main thread.
// The window is serviced on the main thread by the message hook (`poll_settle_sync`) and
// the companion-position hooks; the merge is coalesced (rate-limited) so the heavy reparenting
// never runs on every hot-path packet. These windows replace the former off-thread sync bursts.
const COMPANION_SKILL_BAR_STATE_SETTLE_WINDOW_MS: u64 = 120;
const COMPANION_SKILL_BAR_MAP_SETTLE_WINDOW_MS: u64 = 250;
const COMPANION_SKILL_BAR_SETTLE_MIN_INTERVAL_MS: u64 = 15;
const PARTNER_AUTO_SKILL_CONFIG_SYMBOL: &str = "PartnerAutoSkillConfig";
const PARTNER_AUTO_SKILL_COUNT: usize = 36;
const PARTNER_AUTO_SKILL_CONFIG_DAT_OFFSET: u64 = 0x27;
const PARTNER_AUTO_SKILL_CONFIG_FLUSH_MIN_INTERVAL_MS: u64 = 250;
const CONFIG_DAT_FILE_NAME: &str = "Config.dat";
// Ancelloan hiding runs only during short rebuild-settle windows. This keeps stock UI rebuilds
// corrected without permanently walking the full widget tree on the render/UI thread.
const ANCELLOAN_SKILL_BAR_HIDE_MIN_INTERVAL_MS: u64 = 250;
const ANCELLOAN_SKILL_BAR_HIDE_SETTLE_WINDOW_MS: u64 = 750;
const TITLE_FAVORITE_NATIVE_SYNC_MIN_INTERVAL_MS: u64 = 75;
// WH_GETMESSAGE can run hundreds of times per second. Native widget discovery performs guarded
// VirtualQuery-backed pointer validation, so polling every message steals a material part of the
// render thread. Event-driven commits remain immediate; only UI housekeeping is rate-limited.
const NATIVE_UI_HOUSEKEEPING_INTERVAL_MS: u64 = 50;
const SPACE_TARGET_BLOCK_PACKET_HEADER: &str = "arc_tblk";
const GUARD_TALKABLE_PACKET_HEADER: &str = "arc_gtalk";
const ROLE_RANK_ICON_PACKET_HEADER: &str = "ark_ico";
const CLIENT_INTERNAL_MONSTER_VISUAL_TYPE: i32 = 2;
const WIRE_MONSTER_VISUAL_TYPE: i32 = 3;
const ROLE_DRAW_COLOR_LOCAL_OFFSET: isize = -0x10;
const ROLE_DRAW_TEXT_LOCAL_OFFSET: isize = -0x0C;
const ROLE_PLAYER_VISUAL_ID_OFFSET: usize = 0x08;
const ROLE_RANK_ICON_MAX_ENTRIES: usize = 512;
const MOTION_DISPATCH_RECORD_WRAPPER_PTR_OFFSET: usize = 0x00;
const MOTION_DISPATCH_WRAPPER_SKILL_DATA_OFFSET: usize = 0x08;
const MOTION_DISPATCH_WRAPPER_KIND_OFFSET: usize = 0x10;
const MOTION_RUNTIME_STATE_SKILL_DATA_OFFSET: usize = 0x08;
const MOTION_ITEM_ENTRY_ID_OFFSET: usize = 0x08;
const MOTION_STATE_ENTRY_ID_OFFSET: usize = 0x1E;
const SYMBOL_BATTLE_PASS_ANSI_ASSIGN: &[u8] = &[
    0xD4, 0x88, 0xB8, 0x5B, 0x6E, 0x00, 0x28, 0x3A, 0xCD, 0xE2, 0xB5, 0xB9, 0x59, 0x64, 0x21, 0x30,
    0xD5, 0xD0, 0xFB, 0x91,
];
const SYMBOL_WINSOCK_SEND: &[u8] = &[
    0xC1, 0x80, 0xA2, 0x5C, 0x6D, 0x06, 0x13, 0x08, 0xDB, 0xFF, 0x90,
];
const SYMBOL_WINSOCK_RECV: &[u8] = &[
    0xC1, 0x80, 0xA2, 0x5C, 0x6D, 0x06, 0x13, 0x09, 0xDB, 0xF2, 0x82,
];
const SYMBOL_WINSOCK_SELECT: &[u8] = &[
    0xC1, 0x80, 0xA2, 0x5C, 0x6D, 0x06, 0x13, 0x08, 0xDB, 0xFD, 0x91, 0xB4, 0x5E,
];
const SYMBOL_PACKET_SEND: &[u8] = &[0xC6, 0x88, 0xAF, 0x44, 0x67, 0x11, 0x2B, 0x3E, 0xD0, 0xF5];
const SYMBOL_PACKET_RECV: &[u8] = &[0xC6, 0x88, 0xAF, 0x44, 0x67, 0x11, 0x2A, 0x3E, 0xDD, 0xE7];
const NOS0577_ATTESTATION_SCHEME: &str = "arcane-nos0577-v1";
const NOS0577_PROOF_HEX_LEN: usize = 32;
const NOS0577_HMAC_BLOCK_SIZE: usize = 64;
const COMMUNITY_QUEST_NATIVE_BUTTON_CLICK_DEBOUNCE_MS: u64 = 150;
const STATUS_TIMER_NATIVE_BUTTON_CLICK_DEBOUNCE_MS: u64 = 150;
const SPECIALIST_BUILD_SET_NATIVE_BUTTON_CLICK_DEBOUNCE_MS: u64 = 150;
const STATUS_TIMER_RENDER_ROW_COUNT: usize = 4;
const STATUS_TIMER_NATIVE_ROW_CAPACITY: usize = 8;
const NOS0577_SECRET_OBFUSCATED: &[u8] = &[
    0x95, 0xE1, 0xCD, 0x24, 0x0E, 0x5A, 0xF7, 0x9F, 0xE3, 0xD8, 0x76, 0x28, 0x0F, 0xE0, 0xDF, 0xE8,
    0xD0, 0x37, 0x7B, 0x46, 0xA4, 0x8E, 0xFE, 0xC8, 0x13, 0x75, 0x1B, 0xA9, 0x8D, 0xF1, 0x8F, 0x0A,
    0x71, 0x50, 0xBC, 0x80, 0xF4, 0x72, 0x08, 0x7E, 0x58, 0xAA, 0x92, 0xD8, 0x75, 0x1A, 0x77,
];
const SYMBOL_NSCLI_DATA_NOS: &[u8] = &[
    0xD8, 0xBA, 0xAF, 0x43, 0x6B, 0x21, 0x19, 0x2F, 0xDF, 0xDF, 0xBB, 0x84,
];
const SYMBOL_KEY_BIND: &[u8] = &[0xDD, 0x8C, 0xB5, 0x6D, 0x6B, 0x0B, 0x1C];
const SYMBOL_BATTLE_PASS_ROW_RENDER: &[u8] = &[
    0xD4, 0x88, 0xB8, 0x5B, 0x6E, 0x00, 0x28, 0x3A, 0xCD, 0xE2, 0xA6, 0xB8, 0x5D, 0x5F, 0x05, 0x2D,
    0xC2, 0xDC, 0xEE,
];
const SYMBOL_PLAYER_NAME_COLOR_DRAW_SETUP: &[u8] = &[
    0xC6, 0x85, 0xAD, 0x56, 0x67, 0x17, 0x36, 0x3A, 0xD3, 0xF4, 0xB7, 0xB8, 0x46, 0x62, 0x12, 0x07,
    0xD4, 0xD8, 0xEB, 0xAC, 0xB7, 0x41, 0x7D, 0x1B,
];
const SYMBOL_CHAR_INFO_CREATE_CALLSITE: &[u8] = &[
    0xD5, 0x81, 0xAD, 0x5D, 0x4B, 0x0B, 0x1E, 0x34, 0xFD, 0xE3, 0x91, 0xB6, 0x5E, 0x68, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50,
];
const SYMBOL_EMOTE_DISPATCH_SWITCH: &[u8] = &[
    0xD3, 0x84, 0xA3, 0x5B, 0x67, 0x21, 0x11, 0x28, 0xCE, 0xF0, 0x80, 0xB4, 0x42, 0x5E, 0x17, 0x2A,
    0xD2, 0xDA, 0xF4,
];
const SYMBOL_WING_DISPLAY: &[u8] = &[
    0xC1, 0x80, 0xA2, 0x48, 0x46, 0x0C, 0x0B, 0x2B, 0xD2, 0xF0, 0x8D,
];
const SYMBOL_WING_PRE_RESOLVE: &[u8] = &[
    0xC1, 0x80, 0xA2, 0x48, 0x52, 0x17, 0x1D, 0x09, 0xDB, 0xE2, 0x9B, 0xBB, 0x5C, 0x68,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE2: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50, 0x3A,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE3: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50, 0x3B,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE4: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50, 0x3C,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE5: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50, 0x3D,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE6: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50, 0x3E,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE9: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50, 0x31,
];
const SYMBOL_MOTION_DISPATCH_CALLSITE10: &[u8] = &[
    0xDB, 0x86, 0xB8, 0x46, 0x6D, 0x0B, 0x3C, 0x32, 0xCD, 0xE1, 0x95, 0xA3, 0x49, 0x65, 0x23, 0x22,
    0xCA, 0xD5, 0xEF, 0x96, 0xA6, 0x50, 0x39, 0x5B,
];
static HOST: Lazy<ArcaneHost> = Lazy::new(ArcaneHost::default);
static CLIENT_LIFETIME_PIPE_HANDLE: Lazy<ParkingMutex<Option<OwnedWin32Handle>>> =
    Lazy::new(|| ParkingMutex::new(None));
static ROLE_DISPLAY_RUNTIME: Lazy<RoleDisplayRuntimeState> =
    Lazy::new(RoleDisplayRuntimeState::default);
static BATTLE_PASS_RUNTIME: Lazy<BattlePassRuntimeState> =
    Lazy::new(BattlePassRuntimeState::default);
static COMMUNITY_QUEST_NATIVE_RUNTIME: Lazy<CommunityQuestNativeRuntimeState> =
    Lazy::new(CommunityQuestNativeRuntimeState::default);
static COMMUNITY_QUEST_BUTTON_SYNC_FLAGS: AtomicU32 = AtomicU32::new(u32::MAX);
static COMMUNITY_QUEST_NATIVE_BUTTON_CLICK_EPOCH: Lazy<Instant> = Lazy::new(Instant::now);
static STATUS_TIMER_NATIVE_RUNTIME: Lazy<StatusTimerNativeRuntimeState> =
    Lazy::new(StatusTimerNativeRuntimeState::default);
static STATUS_TIMER_BUTTON_SYNC_FLAGS: AtomicU32 = AtomicU32::new(u32::MAX);
static STATUS_TIMER_NATIVE_BUTTON_CLICK_EPOCH: Lazy<Instant> = Lazy::new(Instant::now);
static SPECIALIST_BUILD_SET_NATIVE_RUNTIME: Lazy<SpecialistBuildSetNativeRuntimeState> =
    Lazy::new(SpecialistBuildSetNativeRuntimeState::default);
static SPECIALIST_BUILD_SET_NATIVE_BUTTON_CLICK_EPOCH: Lazy<Instant> = Lazy::new(Instant::now);
static TITLE_FAVORITE_NATIVE_RUNTIME: Lazy<TitleFavoriteNativeRuntimeState> =
    Lazy::new(TitleFavoriteNativeRuntimeState::default);
static GOLD_EATER_NATIVE_RUNTIME: Lazy<GoldEaterNativeRuntimeState> =
    Lazy::new(GoldEaterNativeRuntimeState::default);
static MAP_BOSS_WIDGET_NATIVE_RUNTIME: Lazy<MapBossWidgetNativeRuntimeState> =
    Lazy::new(MapBossWidgetNativeRuntimeState::default);
static NATIVE_UI_COMMITS: Lazy<NativeUiCommitQueue> = Lazy::new(NativeUiCommitQueue::default);
static NATIVE_UI_LAST_HOUSEKEEPING_MS: AtomicU64 = AtomicU64::new(0);
static NATIVE_SCREEN_GENERATION: AtomicU32 = AtomicU32::new(0);
static NATIVE_WORLD_GENERATION: AtomicU32 = AtomicU32::new(0);
const NATIVE_INVALIDATE_SCREEN: u32 = 1 << 0;
const NATIVE_INVALIDATE_WORLD: u32 = 1 << 1;
static NATIVE_PENDING_GENERATION_INVALIDATION: AtomicU32 = AtomicU32::new(0);
static COMPANION_SKILL_BAR_LAYOUT_RUNTIME: Lazy<CompanionSkillBarLayoutRuntimeState> =
    Lazy::new(CompanionSkillBarLayoutRuntimeState::default);
static PARTNER_AUTO_SKILL_CONFIG_RUNTIME: Lazy<PartnerAutoSkillConfigRuntimeState> =
    Lazy::new(PartnerAutoSkillConfigRuntimeState::default);
// Monotonic millisecond clock used to time the main-thread skill-bar settle windows.
static SDK_MONOTONIC_START: Lazy<Instant> = Lazy::new(Instant::now);
fn sdk_monotonic_millis() -> u64 {
    SDK_MONOTONIC_START.elapsed().as_millis() as u64
}

fn claim_native_ui_housekeeping_at(last_run_ms: &AtomicU64, now_ms: u64) -> bool {
    let now_ms = now_ms.max(1);
    let mut last_ms = last_run_ms.load(Ordering::Acquire);
    loop {
        if last_ms != 0 && now_ms.saturating_sub(last_ms) < NATIVE_UI_HOUSEKEEPING_INTERVAL_MS {
            return false;
        }

        match last_run_ms.compare_exchange_weak(
            last_ms,
            now_ms,
            Ordering::AcqRel,
            Ordering::Acquire,
        ) {
            Ok(_) => return true,
            Err(observed) => last_ms = observed,
        }
    }
}
static ANCELLOAN_SKILL_BAR_HIDE_RUNTIME: Lazy<AncelloanSkillBarHideRuntimeState> =
    Lazy::new(AncelloanSkillBarHideRuntimeState::default);
static FTPT_GAUGE_TEXT_RUNTIME: Lazy<FtptGaugeTextNativeRuntimeState> =
    Lazy::new(FtptGaugeTextNativeRuntimeState::default);
static FTPT_TYPE2_MAX_LITERAL: FtptType2MaxLiteral = FtptType2MaxLiteral::new();
static WING_DISPLAY_RUNTIME: Lazy<WingDisplayRuntimeState> =
    Lazy::new(WingDisplayRuntimeState::default);
static MOTION_RUNTIME: Lazy<MotionRuntimeState> = Lazy::new(MotionRuntimeState::default);
static EVENT_RUNTIME: Lazy<EventRuntimeState> = Lazy::new(EventRuntimeState::default);
static PACKET_CAPTURE_RUNTIME: Lazy<PacketCaptureRuntimeState> =
    Lazy::new(PacketCaptureRuntimeState::default);
static UPGRADE_BOOSTER_ENABLED: AtomicBool = AtomicBool::new(false);
static SPACE_TARGET_BLOCKS: Lazy<ParkingMutex<BTreeSet<(i32, i32)>>> =
    Lazy::new(|| ParkingMutex::new(BTreeSet::new()));
// Server-pushed id list of the Act4 faction guard monsters (Libel/Harpago) the client may talk to.
// The TargetApply asm hook injects `npc_req` on interaction clicks while still letting the original
// client target selection run, so hp/name inspection continues to behave like a normal monster target.
static ACT4_GUARD_TALKABLE_IDS: Lazy<ParkingMutex<BTreeSet<i32>>> =
    Lazy::new(|| ParkingMutex::new(BTreeSet::new()));
// Cloned packet gateway captured at bootstrap so the free `arcane_on_target_apply` export can send
// `npc_req` back to the server from the native hook.
static ACT4_GUARD_GATEWAY: Lazy<ParkingMutex<Option<ClientPacketGateway>>> =
    Lazy::new(|| ParkingMutex::new(None));
static PENDING_STANDARD_INFO_WIDGET: AtomicUsize = AtomicUsize::new(0);
static WINDOW_MESSAGE_FILTER: Lazy<WindowMessageFilterState> =
    Lazy::new(WindowMessageFilterState::default);
#[cfg(debug_assertions)]
static BOOTSTRAP_LOG_TIMERS: Lazy<ParkingMutex<BTreeMap<PathBuf, Instant>>> =
    Lazy::new(|| ParkingMutex::new(BTreeMap::new()));

const ARCANE_CLIENT_LIFETIME_PIPE_ENV: &str = "ARCANE_CLIENT_LIFETIME_PIPE_NAME";
const GENERIC_READ_ACCESS: u32 = 0x8000_0000;
const GENERIC_WRITE_ACCESS: u32 = 0x4000_0000;

struct OwnedWin32Handle(HANDLE);

unsafe impl Send for OwnedWin32Handle {}

impl Drop for OwnedWin32Handle {
    fn drop(&mut self) {
        if !self.0.is_null() && self.0 != INVALID_HANDLE_VALUE {
            unsafe {
                let _ = CloseHandle(self.0);
            }
        }
    }
}

#[cfg(debug_assertions)]
macro_rules! bootstrap_log {
    ($path:expr, $message:expr $(,)?) => {
        append_bootstrap_log($path, $message);
    };
}

#[cfg(not(debug_assertions))]
macro_rules! bootstrap_log {
    ($path:expr, $message:expr $(,)?) => {{
        let _ = &$path;
    }};
}

#[repr(C)]
struct ArcaneJumpHookHandle {
    _private: [u8; 0],
}

type CrashGuardInstaller = unsafe extern "C" fn(*mut c_void, u32) -> *mut ArcaneJumpHookHandle;

#[derive(Clone, Copy, Debug, Default)]
struct NameplateLayout {
    width: u16,
    height: u16,
    top: u16,
}

#[derive(Clone, Copy, Debug, Default)]
struct LoadedIconRenderer {
    icon_object: usize,
    image_id_slot: usize,
}

struct RuntimeSnapshotCell<T> {
    ptr: AtomicPtr<T>,
}

impl<T> Default for RuntimeSnapshotCell<T> {
    fn default() -> Self {
        Self {
            ptr: AtomicPtr::new(std::ptr::null_mut()),
        }
    }
}

impl<T> RuntimeSnapshotCell<T> {
    fn replace(&self, value: T) {
        let next = Box::into_raw(Box::new(value));
        self.ptr.store(next, Ordering::Release);
    }

    fn clear(&self) {
        self.ptr.store(std::ptr::null_mut(), Ordering::Release);
    }

    fn get(&self) -> Option<&T> {
        let ptr = self.ptr.load(Ordering::Acquire);
        if ptr.is_null() {
            return None;
        }

        Some(unsafe { &*ptr })
    }
}

#[derive(Default)]
struct RoleDisplaySnapshot {
    color_overrides: BTreeMap<u16, u32>,
    prefix_overrides: BTreeMap<u16, Box<[u16]>>,
}

impl RoleDisplaySnapshot {
    fn from_catalog(catalog: &RoleDisplayCatalog) -> Self {
        Self {
            color_overrides: catalog.color_overrides.clone(),
            prefix_overrides: catalog
                .prefix_overrides
                .iter()
                .map(|(role, prefix)| {
                    (
                        *role,
                        prefix.encode_utf16().collect::<Vec<_>>().into_boxed_slice(),
                    )
                })
                .collect(),
        }
    }
}

#[derive(Default)]
struct RoleDisplayRuntimeState {
    snapshot: RuntimeSnapshotCell<RoleDisplaySnapshot>,
    ark_image_id: AtomicI32,
    rank_icons: ParkingMutex<BTreeMap<i32, u16>>,
    exe_base: AtomicUsize,
}

impl RoleDisplayRuntimeState {
    fn replace_from_catalog(&self, exe_base: usize, catalog: &RoleDisplayCatalog) {
        self.snapshot
            .replace(RoleDisplaySnapshot::from_catalog(catalog));
        self.ark_image_id.store(-1, Ordering::Relaxed);
        self.exe_base.store(exe_base, Ordering::Relaxed);
    }

    fn clear(&self) {
        self.snapshot.clear();
        self.ark_image_id.store(-1, Ordering::Relaxed);
        self.clear_rank_icons();
        self.exe_base.store(0, Ordering::Relaxed);
    }

    fn snapshot(&self) -> Option<&RoleDisplaySnapshot> {
        self.snapshot.get()
    }

    fn exe_base(&self) -> usize {
        self.exe_base.load(Ordering::Relaxed)
    }

    fn ark_image_id(&self) -> i32 {
        self.ark_image_id.load(Ordering::Relaxed)
    }

    fn set_rank_icon(&self, character_id: i32, image_id: u16) {
        if character_id <= 0 {
            return;
        }

        let mut rank_icons = self.rank_icons.lock();
        if image_id == 0 {
            rank_icons.remove(&character_id);
            return;
        }

        if rank_icons.len() >= ROLE_RANK_ICON_MAX_ENTRIES && !rank_icons.contains_key(&character_id)
        {
            if let Some(first_character_id) = rank_icons.keys().next().copied() {
                rank_icons.remove(&first_character_id);
            }
        }

        rank_icons.insert(character_id, image_id);
    }

    fn rank_icon(&self, character_id: i32) -> Option<u16> {
        if character_id <= 0 {
            return None;
        }

        self.rank_icons.lock().get(&character_id).copied()
    }

    fn clear_rank_icons(&self) {
        self.rank_icons.lock().clear();
    }
}

#[derive(Default)]
struct BattlePassRowKey {
    community_mode: bool,
    mission_select_id: i16,
    mission_type: i16,
    mission_group: i16,
    current_value: i32,
    target_value: i32,
    param_value: i32,
    raw_status_value: i32,
    param_text: String,
}

struct BattlePassRenderFields<'a> {
    mission_select_id: i16,
    mission_type: i16,
    mission_group: i16,
    current_value: i32,
    target_value: i32,
    param_value: i32,
    raw_status_value: i32,
    param_text: &'a str,
}

impl<'a> BattlePassRenderFields<'a> {
    fn from_state_mission(mission: &'a BattlePassStateMissionRow) -> Self {
        Self {
            mission_select_id: mission.mission_select_id,
            mission_type: mission.mission_type,
            mission_group: mission.mission_group,
            current_value: battle_pass_display_current_value(mission),
            target_value: mission.target_value,
            param_value: mission.parameter.numeric_value().unwrap_or_default(),
            raw_status_value: mission.raw_status_value,
            param_text: mission.parameter.text_value().unwrap_or_default(),
        }
    }
}

impl BattlePassRowKey {
    fn matches(&self, fields: &BattlePassRenderFields<'_>, community_mode: bool) -> bool {
        self.community_mode == community_mode
            && self.mission_select_id == fields.mission_select_id
            && self.mission_type == fields.mission_type
            && self.mission_group == fields.mission_group
            && self.current_value == fields.current_value
            && self.target_value == fields.target_value
            && self.param_value == fields.param_value
            && self.raw_status_value == fields.raw_status_value
            && self.param_text == fields.param_text
    }

    fn update(&mut self, fields: &BattlePassRenderFields<'_>, community_mode: bool) {
        self.community_mode = community_mode;
        self.mission_select_id = fields.mission_select_id;
        self.mission_type = fields.mission_type;
        self.mission_group = fields.mission_group;
        self.current_value = fields.current_value;
        self.target_value = fields.target_value;
        self.param_value = fields.param_value;
        self.raw_status_value = fields.raw_status_value;
        if self.param_text != fields.param_text {
            self.param_text.clear();
            self.param_text.push_str(fields.param_text);
        }
    }
}

#[derive(Default)]
struct BattlePassRowCache {
    key: BattlePassRowKey,
    description: String,
    progress: String,
    delphi_text: Vec<u8>,
    progress_delphi_text: Vec<u8>,
    valid: bool,
}

impl BattlePassRowCache {
    fn prepare(&mut self) {
        self.valid = false;
        self.description.clear();
        self.progress.clear();
        self.delphi_text.clear();
        self.progress_delphi_text.clear();
        if self.description.capacity() < 256 {
            self.description.reserve(256 - self.description.capacity());
        }
        if self.progress.capacity() < 80 {
            self.progress.reserve(80 - self.progress.capacity());
        }
        if self.delphi_text.capacity() < 272 {
            self.delphi_text.reserve(272 - self.delphi_text.capacity());
        }
        if self.progress_delphi_text.capacity() < 96 {
            self.progress_delphi_text
                .reserve(96 - self.progress_delphi_text.capacity());
        }
    }
}

struct BattlePassRowCaches {
    rows: UnsafeCell<[BattlePassRowCache; BATTLE_PASS_VISIBLE_ROW_COUNT]>,
}

unsafe impl Sync for BattlePassRowCaches {}

impl Default for BattlePassRowCaches {
    fn default() -> Self {
        Self {
            rows: UnsafeCell::new(std::array::from_fn(|_| BattlePassRowCache::default())),
        }
    }
}

impl BattlePassRowCaches {
    fn reset(&self) {
        for row in unsafe { &mut *self.rows.get() } {
            row.prepare();
        }
    }

    fn row_mut(&self, index: usize) -> &mut BattlePassRowCache {
        unsafe { &mut (&mut *self.rows.get())[index] }
    }
}

#[derive(Default)]
struct BattlePassRuntimeState {
    catalog: RuntimeSnapshotCell<BattlePassTemplateCatalog>,
    state: RuntimeSnapshotCell<BattlePassState>,
    assign_addr: AtomicUsize,
    row_caches: BattlePassRowCaches,
}

impl BattlePassRuntimeState {
    fn replace_from_catalog(
        &self,
        assign_addr: usize,
        catalog: &BattlePassTemplateCatalog,
        state: Option<&BattlePassState>,
    ) {
        self.catalog.replace(catalog.clone());
        if let Some(state) = state {
            self.state.replace(state.clone());
        } else {
            self.state.clear();
        }
        self.assign_addr.store(assign_addr, Ordering::Relaxed);
        self.row_caches.reset();
    }

    fn replace_assign_only(&self, assign_addr: usize, state: Option<&BattlePassState>) {
        self.catalog.clear();
        if let Some(state) = state {
            self.state.replace(state.clone());
        } else {
            self.state.clear();
        }
        self.assign_addr.store(assign_addr, Ordering::Relaxed);
        self.row_caches.reset();
    }

    fn clear(&self) {
        self.catalog.clear();
        self.state.clear();
        self.assign_addr.store(0, Ordering::Relaxed);
        self.row_caches.reset();
    }

    fn catalog(&self) -> Option<&BattlePassTemplateCatalog> {
        self.catalog.get()
    }

    fn state(&self) -> Option<&BattlePassState> {
        self.state.get()
    }
}

#[derive(Default)]
struct CommunityQuestNativeRuntimeState {
    state: RuntimeSnapshotCell<CommunityQuestState>,
    pending_snapshot: RuntimeSnapshotCell<CommunityQuestSnapshot>,
    gateway: RuntimeSnapshotCell<ClientPacketGateway>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
    active: AtomicBool,
    active_tab: AtomicU32,
    render_pending: AtomicBool,
    last_native_button_click_ms: AtomicU64,
}

impl CommunityQuestNativeRuntimeState {
    fn replace(
        &self,
        state: CommunityQuestState,
        gateway: ClientPacketGateway,
        player_state: Option<PlayerCharacterState>,
    ) {
        self.state.replace(state);
        self.pending_snapshot.clear();
        self.gateway.replace(gateway);
        if let Some(player_state) = player_state {
            self.player_state.replace(player_state);
        } else {
            self.player_state.clear();
        }
        self.active.store(false, Ordering::Release);
        self.active_tab.store(0, Ordering::Release);
        self.render_pending.store(false, Ordering::Release);
        self.last_native_button_click_ms.store(0, Ordering::Release);
        COMMUNITY_QUEST_BUTTON_SYNC_FLAGS.store(u32::MAX, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_COMMUNITY);
    }

    fn clear(&self) {
        self.state.clear();
        self.pending_snapshot.clear();
        self.gateway.clear();
        self.player_state.clear();
        self.active.store(false, Ordering::Release);
        self.active_tab.store(0, Ordering::Release);
        self.render_pending.store(false, Ordering::Release);
        self.last_native_button_click_ms.store(0, Ordering::Release);
        COMMUNITY_QUEST_BUTTON_SYNC_FLAGS.store(u32::MAX, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_CLOSE_TRANSITIONS | UI_COMMIT_COMMUNITY);
    }

    fn active(&self) -> bool {
        self.active.load(Ordering::Acquire)
    }

    fn close_for_screen_exit(&self) {
        self.active.store(false, Ordering::Release);
        self.pending_snapshot.clear();
        self.render_pending.store(false, Ordering::Release);
    }

    fn player_is_in_world(&self) -> bool {
        let Some(player_state) = self.player_state.get() else {
            return false;
        };

        player_state.refresh();
        player_state.snapshot().character_id.is_some()
    }

    fn sync_button_visibility(&self) {
        let has_state = self.state.get().is_some();
        let has_gateway = self.gateway.get().is_some();
        let player_in_world = self.player_is_in_world();
        unsafe {
            let _ = arcane_set_community_quest_button_creation_enabled(player_in_world as i32);
        }
        if !has_state || !has_gateway || !player_in_world {
            unsafe {
                let _ = arcane_set_community_quest_button_visible(0);
            }
            let flags = ((has_state as u32) << 0)
                | ((has_gateway as u32) << 1)
                | ((player_in_world as u32) << 4);
            self.publish_button_sync_flags(flags);
            return;
        }

        let (create_result, sync_result) = unsafe {
            (
                arcane_try_create_community_quest_button_from_live_ui(),
                arcane_try_sync_community_quest_button_bounds(),
            )
        };
        let flags = 1
            | ((has_gateway as u32) << 1)
            | (((create_result != 0) as u32) << 2)
            | (((sync_result != 0) as u32) << 3)
            | ((player_in_world as u32) << 4);
        self.publish_button_sync_flags(flags);
    }

    fn publish_button_sync_flags(&self, flags: u32) {
        if COMMUNITY_QUEST_BUTTON_SYNC_FLAGS.swap(flags, Ordering::AcqRel) == flags {
            return;
        }

        log::warn!(
            "Community quest button sync state={} gateway={} create={} bounds={}",
            (flags & 1) != 0,
            (flags & 2) != 0,
            (flags & 4) != 0,
            (flags & 8) != 0,
        );
    }

    fn clear_active(&self) {
        if self.active.swap(false, Ordering::AcqRel) {
            self.render_pending.store(false, Ordering::Release);
            unsafe {
                let _ = arcane_hide_existing_community_quest_window();
            }
        }
    }

    fn set_active_tab(&self, tab_index: u32) {
        let tab_index = tab_index.min(1);
        if self.active_tab.swap(tab_index, Ordering::AcqRel) == tab_index {
            return;
        }
        if !self.active() {
            return;
        }
        if let Some(state) = self.state.get() {
            let snapshot = state.snapshot();
            let _ = self.render_snapshot(&snapshot);
        }
    }

    fn open_from_native_button(&self) {
        if !self.accept_native_button_click() {
            log::warn!("Community quest native button duplicate click ignored");
            return;
        }

        if self.gateway.get().is_none() || !self.player_is_in_world() {
            log::warn!("Community quest native button ignored: unavailable outside active world");
            unsafe {
                let _ = arcane_set_community_quest_button_creation_enabled(0);
                let _ = arcane_set_community_quest_button_visible(0);
            }
            return;
        }

        unsafe {
            let _ = arcane_try_create_community_quest_button_from_live_ui();
            if arcane_try_sync_community_quest_button_bounds() == 0 {
                log::warn!("Community quest native button ignored: button bounds sync failed");
                let _ = arcane_set_community_quest_button_visible(0);
                return;
            }
        }

        if self.active.swap(true, Ordering::AcqRel) {
            log::warn!("Community quest native button toggled closed");
            self.clear_active();
            return;
        }

        if let (Some(state), Some(gateway)) = (self.state.get(), self.gateway.get()) {
            log::warn!("Community quest native button opening window from cached state");
            let snapshot = state.snapshot();
            if self.render_snapshot(&snapshot) {
                let _ = gateway.send("cqopen");
            } else {
                self.active.store(false, Ordering::Release);
            }
        } else if let Some(gateway) = self.gateway.get() {
            log::warn!("Community quest native button opening loading window");
            if self.show_loading_window() {
                let _ = gateway.send("cqopen");
            } else {
                self.active.store(false, Ordering::Release);
            }
        }
    }

    fn accept_native_button_click(&self) -> bool {
        let elapsed_ms = COMMUNITY_QUEST_NATIVE_BUTTON_CLICK_EPOCH
            .elapsed()
            .as_millis()
            .min(u64::MAX as u128) as u64;
        self.accept_native_button_click_at(elapsed_ms)
    }

    fn accept_native_button_click_at(&self, now_ms: u64) -> bool {
        let now_ms = now_ms.max(1);
        let last_ms = self.last_native_button_click_ms.load(Ordering::Acquire);
        if last_ms != 0
            && now_ms.saturating_sub(last_ms) < COMMUNITY_QUEST_NATIVE_BUTTON_CLICK_DEBOUNCE_MS
        {
            return false;
        }

        self.last_native_button_click_ms
            .store(now_ms, Ordering::Release);
        true
    }

    fn handle_recv_packet(&self, packet: &str) {
        if !packet_has_header(packet, "cqst") {
            return;
        }

        let envelope = PacketEnvelope::from_raw(PacketDirection::Received, packet.to_owned());
        let Ok(snapshot) = CommunityQuestSnapshot::decode(&envelope) else {
            return;
        };
        self.pending_snapshot.replace(snapshot);
        self.render_pending.store(true, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_COMMUNITY);
    }

    fn commit_ui(&self) {
        self.sync_button_visibility();
        if !self.active() {
            return;
        }
        if !self.render_pending.swap(false, Ordering::AcqRel) {
            return;
        }
        if let Some(snapshot) = self.pending_snapshot.get() {
            let _ = self.render_snapshot(snapshot);
        }
    }

    fn commit_close(&self) {
        unsafe {
            let _ = arcane_set_community_quest_button_creation_enabled(0);
            let _ = arcane_hide_existing_community_quest_window();
            let _ = arcane_set_community_quest_button_visible(0);
        }
    }

    fn show_loading_window(&self) -> bool {
        unsafe {
            if arcane_set_community_quest_window_visible(1) == 0 {
                log::warn!("Community quest native window create/show failed");
                return false;
            }
            let _ = arcane_clear_community_quest_window_rows();
        }
        true
    }

    fn render_snapshot(&self, snapshot: &CommunityQuestSnapshot) -> bool {
        let active_tab = self.active_tab.load(Ordering::Acquire).min(1);
        let Ok(remaining) =
            CString::new(community_quest_remaining_text(snapshot.remaining_minutes))
        else {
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
            let Ok(title) = CString::new(view.title) else {
                continue;
            };
            let Ok(objective) = CString::new(view.objective) else {
                continue;
            };
            let Ok(progress) = CString::new(view.progress_text) else {
                continue;
            };
            let Ok(reward_name) = CString::new(view.reward_name) else {
                continue;
            };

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
}

#[derive(Clone, Debug)]
struct StatusTimerSnapshot {
    instant_combat_seconds: i32,
    act4_angel_percent: i32,
    act4_demon_percent: i32,
    act4_raid_element: String,
    act4_raid_seconds: i32,
    // Act6 PvP-timespace timers per faction (Angel = Zenas, Demon = Erenia). `state` is
    // 0 = not running, 1 = opening (audience running, PvP opens after it), 2 = running (PvP live).
    zenas_pvp_state: i32,
    zenas_pvp_seconds: i32,
    erenia_pvp_state: i32,
    erenia_pvp_seconds: i32,
    received_at: Instant,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum StatusTimerEventKey {
    InstantCombat,
    Act4,
    ZenasTimeSpace,
    EreniaTimeSpace,
    #[cfg(test)]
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
            phase: if seconds == 0 {
                now_phase
            } else {
                pending_phase
            },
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

#[derive(Default)]
struct StatusTimerNativeRuntimeState {
    gateway: RuntimeSnapshotCell<ClientPacketGateway>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
    snapshot: RuntimeSnapshotCell<StatusTimerSnapshot>,
    active: AtomicBool,
    tick_sequence: AtomicU64,
    last_render_ms: AtomicU64,
    last_native_button_click_ms: AtomicU64,
}

impl StatusTimerNativeRuntimeState {
    fn replace(&self, gateway: ClientPacketGateway, player_state: Option<PlayerCharacterState>) {
        self.gateway.replace(gateway);
        if let Some(player_state) = player_state {
            self.player_state.replace(player_state);
        } else {
            self.player_state.clear();
        }
        self.snapshot.clear();
        self.active.store(false, Ordering::Release);
        self.tick_sequence.fetch_add(1, Ordering::AcqRel);
        self.last_native_button_click_ms.store(0, Ordering::Release);
        STATUS_TIMER_BUTTON_SYNC_FLAGS.store(u32::MAX, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_STATUS_TIMER);
    }

    fn clear(&self) {
        self.gateway.clear();
        self.player_state.clear();
        self.snapshot.clear();
        self.active.store(false, Ordering::Release);
        self.tick_sequence.fetch_add(1, Ordering::AcqRel);
        self.last_native_button_click_ms.store(0, Ordering::Release);
        STATUS_TIMER_BUTTON_SYNC_FLAGS.store(u32::MAX, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_CLOSE_TRANSITIONS | UI_COMMIT_STATUS_TIMER);
    }

    fn close_for_screen_exit(&self) {
        self.active.store(false, Ordering::Release);
        self.tick_sequence.fetch_add(1, Ordering::AcqRel);
    }

    fn player_is_in_world(&self) -> bool {
        let Some(player_state) = self.player_state.get() else {
            return false;
        };

        player_state.refresh();
        player_state.snapshot().character_id.is_some()
    }

    fn sync_button_visibility(&self) {
        let has_gateway = self.gateway.get().is_some();
        let player_in_world = self.player_is_in_world();
        unsafe {
            let _ = arcane_set_status_timer_button_creation_enabled(player_in_world as i32);
        }
        if !has_gateway || !player_in_world {
            unsafe {
                let _ = arcane_set_status_timer_button_visible(0);
            }
            let flags = ((has_gateway as u32) << 1) | ((player_in_world as u32) << 4);
            self.publish_button_sync_flags(flags);
            return;
        }

        let (create_result, sync_result) = unsafe {
            (
                arcane_try_create_status_timer_button_from_live_ui(),
                arcane_try_sync_status_timer_button_bounds(),
            )
        };
        let flags = 1
            | ((has_gateway as u32) << 1)
            | (((create_result != 0) as u32) << 2)
            | (((sync_result != 0) as u32) << 3)
            | ((player_in_world as u32) << 4);
        self.publish_button_sync_flags(flags);
    }

    fn publish_button_sync_flags(&self, flags: u32) {
        if STATUS_TIMER_BUTTON_SYNC_FLAGS.swap(flags, Ordering::AcqRel) == flags {
            return;
        }

        log::warn!(
            "Status timer button sync gateway={} create={} bounds={} world={}",
            (flags & 2) != 0,
            (flags & 4) != 0,
            (flags & 8) != 0,
            (flags & 16) != 0,
        );
    }

    fn open_from_native_button(&self) {
        if !self.accept_native_button_click() {
            return;
        }

        if self.gateway.get().is_none() || !self.player_is_in_world() {
            unsafe {
                let _ = arcane_set_status_timer_button_creation_enabled(0);
                let _ = arcane_set_status_timer_button_visible(0);
            }
            return;
        }

        unsafe {
            let _ = arcane_try_create_status_timer_button_from_live_ui();
            if arcane_try_sync_status_timer_button_bounds() == 0 {
                let _ = arcane_set_status_timer_button_visible(0);
                return;
            }
        }

        if self.active.swap(true, Ordering::AcqRel) {
            self.clear_active();
            return;
        }

        if !self.render_current_snapshot() && !self.show_loading_window() {
            self.active.store(false, Ordering::Release);
            return;
        }

        self.last_render_ms
            .store(sdk_monotonic_millis(), Ordering::Release);
        if let Some(gateway) = self.gateway.get() {
            let _ = gateway.send("arc_timers");
        }
    }

    fn clear_active(&self) {
        self.active.store(false, Ordering::Release);
        self.tick_sequence.fetch_add(1, Ordering::AcqRel);
        unsafe {
            let _ = arcane_hide_existing_status_timer_window();
        }
    }

    fn accept_native_button_click(&self) -> bool {
        let elapsed_ms = STATUS_TIMER_NATIVE_BUTTON_CLICK_EPOCH
            .elapsed()
            .as_millis()
            .min(u64::MAX as u128) as u64;
        self.accept_native_button_click_at(elapsed_ms)
    }

    fn accept_native_button_click_at(&self, now_ms: u64) -> bool {
        let now_ms = now_ms.max(1);
        let last_ms = self.last_native_button_click_ms.load(Ordering::Acquire);
        if last_ms != 0
            && now_ms.saturating_sub(last_ms) < STATUS_TIMER_NATIVE_BUTTON_CLICK_DEBOUNCE_MS
        {
            return false;
        }

        self.last_native_button_click_ms
            .store(now_ms, Ordering::Release);
        true
    }

    fn handle_recv_packet(&self, packet: &str) {
        let Some(snapshot) = decode_status_timer_packet(packet, Instant::now()) else {
            return;
        };
        self.snapshot.replace(snapshot);
        if self.active.load(Ordering::Acquire) {
            self.last_render_ms.store(0, Ordering::Release);
        }
        NATIVE_UI_COMMITS.request(UI_COMMIT_STATUS_TIMER);
    }

    fn commit_ui(&self) {
        self.sync_button_visibility();
        self.poll_render_tick();
    }

    fn commit_close(&self) {
        unsafe {
            let _ = arcane_set_status_timer_button_creation_enabled(0);
            let _ = arcane_hide_existing_status_timer_window();
            let _ = arcane_set_status_timer_button_visible(0);
        }
    }

    fn show_loading_window(&self) -> bool {
        unsafe {
            if arcane_set_status_timer_window_visible(1) == 0 {
                return false;
            }
            arcane_begin_status_timer_window_update(STATUS_TIMER_RENDER_ROW_COUNT as u32, 1) != 0
                && arcane_commit_status_timer_window_update() != 0
        }
    }

    fn render_current_snapshot(&self) -> bool {
        let Some(snapshot) = self.snapshot.get().cloned() else {
            return false;
        };
        self.render_snapshot(&snapshot, Instant::now())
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
            let Ok(title) = CString::new(row.title) else {
                return false;
            };
            let Ok(detail) = CString::new(row.detail.replace('\0', " ")) else {
                return false;
            };
            let Ok(countdown) = CString::new(row.countdown.replace('\0', " ")) else {
                return false;
            };
            let Ok(phase) = CString::new(row.phase.label()) else {
                return false;
            };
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

    // Re-render the status-timer window from the client MAIN THREAD. Driven by the recv-packet
    // hook (which runs on the main thread), rate-limited to one render per second. This replaces
    // the former background tick thread, which called the client's live VCL widget routines off
    // the main thread and raced the client's own widget rebuilds (map change / login / char
    // select) -> heap/VCL corruption -> access violation at a random later time. Short-circuits
    // on a single atomic load when the window is closed.
    fn poll_render_tick(&self) {
        const STATUS_TIMER_RENDER_INTERVAL_MS: u64 = 1000;
        if !self.active.load(Ordering::Acquire) {
            return;
        }
        let now_ms = sdk_monotonic_millis();
        let last_ms = self.last_render_ms.load(Ordering::Acquire);
        if last_ms != 0 && now_ms.saturating_sub(last_ms) < STATUS_TIMER_RENDER_INTERVAL_MS {
            return;
        }
        if self.snapshot.get().is_none() {
            return;
        }
        self.last_render_ms.store(now_ms, Ordering::Release);
        let _ = self.render_current_snapshot();
    }
}

fn decode_status_timer_packet(packet: &str, received_at: Instant) -> Option<StatusTimerSnapshot> {
    let mut parts = packet.split_whitespace();
    if parts.next()? != "arc_tmr" {
        return None;
    }

    let instant_combat_seconds = parts.next()?.parse().ok()?;
    let act4_angel_percent = parts.next()?.parse().ok()?;
    let act4_demon_percent = parts.next()?.parse().ok()?;
    let act4_raid_element = parts.next()?.to_string();
    let act4_raid_seconds = parts.next()?.parse().ok()?;
    let zenas_pvp_state = parts.next()?.parse().ok()?;
    let zenas_pvp_seconds = parts.next()?.parse().ok()?;
    let erenia_pvp_state = parts.next()?.parse().ok()?;
    let erenia_pvp_seconds = parts.next()?.parse().ok()?;
    let _caligor_seconds = parts.next()?.parse::<i32>().ok()?;

    Some(StatusTimerSnapshot {
        instant_combat_seconds,
        act4_angel_percent,
        act4_demon_percent,
        act4_raid_element,
        act4_raid_seconds,
        zenas_pvp_state,
        zenas_pvp_seconds,
        erenia_pvp_state,
        erenia_pvp_seconds,
        received_at,
    })
}

fn status_remaining_seconds(initial_seconds: i32, received_at: Instant, now: Instant) -> i32 {
    if initial_seconds < 0 {
        return -1;
    }
    let elapsed = now
        .checked_duration_since(received_at)
        .unwrap_or_default()
        .as_secs()
        .min(i32::MAX as u64) as i32;
    initial_seconds.saturating_sub(elapsed)
}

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
    let instant_seconds =
        status_remaining_seconds(snapshot.instant_combat_seconds, snapshot.received_at, now);
    let raid_seconds =
        status_remaining_seconds(snapshot.act4_raid_seconds, snapshot.received_at, now);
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

fn format_status_timer_seconds(seconds: i32) -> String {
    if seconds < 0 {
        return "Not running".to_string();
    }
    if seconds == 0 {
        return "Ending now".to_string();
    }

    let hours = seconds / 3600;
    let minutes = (seconds % 3600) / 60;
    let seconds = seconds % 60;
    if hours > 0 {
        format!("{hours}h {minutes:02}m {seconds:02}s")
    } else if minutes > 0 {
        format!("{minutes}m {seconds:02}s")
    } else {
        format!("{seconds}s")
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
struct SpecialistBuildSetStatus {
    active_set: u32,
    success: bool,
    second_unlocked: bool,
    transport_id: u64,
}

#[derive(Default)]
struct SpecialistBuildSetNativeRuntimeState {
    gateway: RuntimeSnapshotCell<ClientPacketGateway>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
    status: RuntimeSnapshotCell<SpecialistBuildSetStatus>,
    last_native_button_click_ms: AtomicU64,
}

impl SpecialistBuildSetNativeRuntimeState {
    fn replace(&self, gateway: ClientPacketGateway, player_state: Option<PlayerCharacterState>) {
        self.gateway.replace(gateway);
        if let Some(player_state) = player_state {
            self.player_state.replace(player_state);
        } else {
            self.player_state.clear();
        }
        self.status.clear();
        self.last_native_button_click_ms.store(0, Ordering::Release);
    }

    fn clear(&self) {
        self.gateway.clear();
        self.player_state.clear();
        self.status.clear();
        self.last_native_button_click_ms.store(0, Ordering::Release);
    }

    fn player_is_in_world(&self) -> bool {
        let Some(player_state) = self.player_state.get() else {
            return false;
        };

        player_state.refresh();
        player_state.snapshot().character_id.is_some()
    }

    fn handle_recv_packet(&self, packet: &str) {
        let Some(status) = parse_specialist_build_set_status_packet(packet) else {
            return;
        };

        self.status.replace(status);
        NATIVE_UI_COMMITS.request(UI_COMMIT_SPECIALIST);
    }

    fn commit_ui(&self) {
        let Some(status) = self.status.get().copied() else {
            return;
        };
        unsafe {
            arcane_set_specialist_build_set_selector_state(
                status.active_set,
                status.second_unlocked as i32,
                status.transport_id,
            );
        }
    }

    fn select_from_native_button(&self, set_index: u32, transport_id: u64) {
        if !self.accept_native_button_click() {
            return;
        }
        if transport_id == 0 || self.gateway.get().is_none() || !self.player_is_in_world() {
            return;
        }

        let selected_set = if set_index == 2 { 2 } else { 1 };
        let packet = build_specialist_build_set_select_packet(selected_set, transport_id);
        unsafe {
            arcane_set_specialist_build_set_selector_state(selected_set, 1, transport_id);
        }
        if let Some(gateway) = self.gateway.get() {
            let _ = gateway.send(&packet);
        }
    }

    fn accept_native_button_click(&self) -> bool {
        let elapsed_ms = SPECIALIST_BUILD_SET_NATIVE_BUTTON_CLICK_EPOCH
            .elapsed()
            .as_millis()
            .min(u64::MAX as u128) as u64;
        self.accept_native_button_click_at(elapsed_ms)
    }

    fn accept_native_button_click_at(&self, now_ms: u64) -> bool {
        let now_ms = now_ms.max(1);
        let last_ms = self.last_native_button_click_ms.load(Ordering::Acquire);
        if last_ms != 0
            && now_ms.saturating_sub(last_ms) < SPECIALIST_BUILD_SET_NATIVE_BUTTON_CLICK_DEBOUNCE_MS
        {
            return false;
        }

        self.last_native_button_click_ms
            .store(now_ms, Ordering::Release);
        true
    }
}

fn parse_specialist_build_set_status_packet(packet: &str) -> Option<SpecialistBuildSetStatus> {
    if !packet_has_header(packet, "arc_spset") {
        return None;
    }

    let mut cursor = "arc_spset".len();
    let active_set = read_space_delimited_field(packet, &mut cursor)?
        .parse::<u32>()
        .ok()
        .map(|value| if value == 2 { 2 } else { 1 })?;
    let success = read_space_delimited_field(packet, &mut cursor)
        .and_then(|value| value.parse::<u32>().ok())
        .unwrap_or(0)
        != 0;
    let second_unlocked = read_space_delimited_field(packet, &mut cursor)
        .and_then(|value| value.parse::<u32>().ok())
        .map(|value| value != 0)
        .unwrap_or(true);
    let transport_id = read_space_delimited_field(packet, &mut cursor)
        .and_then(|value| value.parse::<u64>().ok())
        .unwrap_or(0);

    Some(SpecialistBuildSetStatus {
        active_set,
        success,
        second_unlocked,
        transport_id,
    })
}

fn build_specialist_build_set_select_packet(set_index: u32, transport_id: u64) -> String {
    let set_index = if set_index == 2 { 2 } else { 1 };
    format!("arc_spset {set_index} {transport_id}")
}

#[derive(Default)]
struct TitleFavoriteNativeRuntimeState {
    gateway: RuntimeSnapshotCell<ClientPacketGateway>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
    last_sync_ms: AtomicU64,
    last_character_id: AtomicI32,
}

impl TitleFavoriteNativeRuntimeState {
    fn replace(&self, gateway: ClientPacketGateway, player_state: Option<PlayerCharacterState>) {
        self.gateway.replace(gateway);
        if let Some(player_state) = player_state {
            self.player_state.replace(player_state);
        } else {
            self.player_state.clear();
        }
        self.last_sync_ms.store(0, Ordering::Release);
        self.last_character_id.store(i32::MIN, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_TITLE_FAVORITE);
    }

    fn clear(&self) {
        self.gateway.clear();
        self.player_state.clear();
        self.last_sync_ms.store(0, Ordering::Release);
        self.last_character_id.store(i32::MIN, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_CLOSE_TRANSITIONS | UI_COMMIT_TITLE_FAVORITE);
    }

    fn commit_close(&self) {
        unsafe {
            arcane_set_title_favorite_character_id(0);
        }
    }

    fn poll_sync(&self) {
        if !self.sync_character_scope() {
            return;
        }
        self.poll_pending_click();
        if !self.should_sync_at(sdk_monotonic_millis()) {
            return;
        }

        unsafe {
            let _ = arcane_sync_title_favorite_controls();
        }
    }

    fn should_sync_at(&self, now_ms: u64) -> bool {
        let mut last = self.last_sync_ms.load(Ordering::Acquire);
        loop {
            if last != 0 && now_ms.saturating_sub(last) < TITLE_FAVORITE_NATIVE_SYNC_MIN_INTERVAL_MS
            {
                return false;
            }

            match self.last_sync_ms.compare_exchange_weak(
                last,
                now_ms,
                Ordering::AcqRel,
                Ordering::Acquire,
            ) {
                Ok(_) => return true,
                Err(observed) => last = observed,
            }
        }
    }

    fn sync_character_scope(&self) -> bool {
        let character_id = if let Some(player_state) = self.player_state.get() {
            player_state.refresh();
            player_state.snapshot().character_id.unwrap_or(0)
        } else {
            0
        };

        if self.last_character_id.swap(character_id, Ordering::AcqRel) != character_id {
            unsafe {
                arcane_set_title_favorite_character_id(character_id);
            }
            self.last_sync_ms.store(0, Ordering::Release);
        }

        character_id > 0
    }

    fn poll_pending_click(&self) {
        let mut title_id = 0;
        let mut favorite = 0;
        let has_click =
            unsafe { arcane_take_title_favorite_pending_click(&mut title_id, &mut favorite) } != 0;

        if has_click && title_id >= 0 {
            let _ = self.set_favorite(title_id, favorite != 0);
        }
    }

    fn set_favorite(&self, title_id: i32, favorite: bool) -> bool {
        if !self.sync_character_scope() {
            return false;
        }
        let Some(gateway) = self.gateway.get() else {
            return false;
        };
        let favorite_value = if favorite { 1 } else { 0 };
        gateway
            .send(&format!("arc_titlefav {title_id} {favorite_value}"))
            .is_ok()
    }

    fn set_favorites_only(&self, favorites_only: bool) -> bool {
        if !self.sync_character_scope() {
            return false;
        }
        let Some(gateway) = self.gateway.get() else {
            return false;
        };
        let value = if favorites_only { 1 } else { 0 };
        gateway.send(&format!("arc_titlefavfilter {value}")).is_ok()
    }
}

#[derive(Clone, Default)]
struct GoldEaterReward {
    item_vnum: u32,
    amount: u32,
    tier: u32,
    selected: bool,
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(i32)]
enum GoldEaterActionMode {
    #[default]
    Ready = 0,
    Loading = 1,
    Success = 2,
    Error = 3,
}

#[derive(Clone, Default)]
struct GoldEaterSnapshot {
    spin_cost: u32,
    rewards: Vec<GoldEaterReward>,
    selected_index: Option<usize>,
    status: String,
    revealed: bool,
    action_mode: GoldEaterActionMode,
}

fn gold_eater_spin_total_steps(selected_index: usize) -> usize {
    GOLD_EATER_SPIN_FULL_ROTATIONS * GOLD_EATER_REWARD_COUNT
        + selected_index.min(GOLD_EATER_REWARD_COUNT - 1)
}

fn gold_eater_spin_selector_index_for_step(step: usize) -> usize {
    step % GOLD_EATER_REWARD_COUNT
}

struct GoldEaterSpinAnimation {
    snapshot: GoldEaterSnapshot,
    current_step: usize,
    total_steps: usize,
    next_tick_ms: u64,
}

#[derive(Default)]
struct GoldEaterNativeRuntimeState {
    gateway: RuntimeSnapshotCell<ClientPacketGateway>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
    snapshot: RuntimeSnapshotCell<GoldEaterSnapshot>,
    render_pending: AtomicBool,
    spin_animation: ParkingMutex<Option<GoldEaterSpinAnimation>>,
    spin_animation_active: AtomicBool,
    active: AtomicBool,
    spinning: AtomicBool,
    spin_sequence: AtomicU64,
    blocked_for_screen_transition: AtomicBool,
    spin_timer_id: AtomicUsize,
    close_sequence: AtomicU64,
    close_completed_sequence: AtomicU64,
}

impl GoldEaterNativeRuntimeState {
    fn replace(&self, gateway: ClientPacketGateway, player_state: Option<PlayerCharacterState>) {
        self.gateway.replace(gateway);
        if let Some(player_state) = player_state {
            self.player_state.replace(player_state);
        } else {
            self.player_state.clear();
        }
        self.snapshot.clear();
        self.render_pending.store(false, Ordering::Release);
        *self.spin_animation.lock() = None;
        self.spin_animation_active.store(false, Ordering::Release);
        self.active.store(false, Ordering::Release);
        self.spinning.store(false, Ordering::Release);
        self.spin_sequence.fetch_add(1, Ordering::AcqRel);
        self.blocked_for_screen_transition
            .store(false, Ordering::Release);
    }

    fn clear(&self) {
        self.gateway.clear();
        self.player_state.clear();
        self.snapshot.clear();
        self.render_pending.store(false, Ordering::Release);
        *self.spin_animation.lock() = None;
        self.spin_animation_active.store(false, Ordering::Release);
        self.active.store(false, Ordering::Release);
        self.spinning.store(false, Ordering::Release);
        self.spin_sequence.fetch_add(1, Ordering::AcqRel);
        self.blocked_for_screen_transition
            .store(true, Ordering::Release);
        if WINDOW_MESSAGE_FILTER.hook_thread_id.load(Ordering::Acquire) != 0 {
            let _ = self.queue_close_for_screen_exit();
        }
    }

    fn close_for_screen_exit(&self) {
        let _ = self.prepare_close_for_screen_exit();
    }

    fn close_for_channel_change_request(&self) {
        self.active.store(false, Ordering::Release);
        self.render_pending.store(false, Ordering::Release);
        *self.spin_animation.lock() = None;
        self.spin_animation_active.store(false, Ordering::Release);
        self.spinning.store(false, Ordering::Release);
        self.spin_sequence.fetch_add(1, Ordering::AcqRel);
        self.close_sequence.fetch_add(1, Ordering::AcqRel);
    }

    fn prepare_close_for_screen_exit(&self) -> u64 {
        self.active.store(false, Ordering::Release);
        self.render_pending.store(false, Ordering::Release);
        *self.spin_animation.lock() = None;
        self.spin_animation_active.store(false, Ordering::Release);
        self.spinning.store(false, Ordering::Release);
        self.spin_sequence.fetch_add(1, Ordering::AcqRel);
        self.blocked_for_screen_transition
            .store(true, Ordering::Release);
        self.close_sequence.fetch_add(1, Ordering::AcqRel) + 1
    }

    fn queue_close_for_screen_exit(&self) -> u64 {
        let close_sequence = self.prepare_close_for_screen_exit();
        NATIVE_UI_COMMITS.request(UI_COMMIT_CLOSE_TRANSITIONS | UI_COMMIT_GOLD_EATER);

        let thread_id = WINDOW_MESSAGE_FILTER.hook_thread_id.load(Ordering::Acquire);
        if thread_id != 0 {
            unsafe {
                let _ = PostThreadMessageW(thread_id, WM_NULL, 0, 0);
            }
        }
        close_sequence
    }

    fn close_for_runtime_shutdown(&self) -> bool {
        let close_sequence = self.queue_close_for_screen_exit();
        let hook_thread_id = WINDOW_MESSAGE_FILTER.hook_thread_id.load(Ordering::Acquire);
        if hook_thread_id == 0 {
            return false;
        }

        if unsafe { GetCurrentThreadId() } == hook_thread_id {
            apply_native_ui_commits(NATIVE_UI_COMMITS.take_for_thread(hook_thread_id));
            return self.close_completed_sequence.load(Ordering::Acquire) >= close_sequence;
        }

        let deadline = Instant::now() + Duration::from_millis(500);
        while Instant::now() < deadline {
            if self.close_completed_sequence.load(Ordering::Acquire) >= close_sequence {
                return true;
            }
            thread::sleep(Duration::from_millis(1));
        }
        false
    }

    fn clear_active(&self) {
        self.active.store(false, Ordering::Release);
        self.render_pending.store(false, Ordering::Release);
        *self.spin_animation.lock() = None;
        self.spin_animation_active.store(false, Ordering::Release);
        self.spinning.store(false, Ordering::Release);
        self.spin_sequence.fetch_add(1, Ordering::AcqRel);
        self.stop_spin_timer();
        if let Some(gateway) = self.gateway.get() {
            let _ = gateway.send("geclose");
        }
        if let Some(mut snapshot) = self.snapshot.get().cloned() {
            snapshot.rewards.clear();
            snapshot.selected_index = None;
            snapshot.status = "Spin to reveal the rewards.".to_string();
            snapshot.revealed = false;
            snapshot.action_mode = GoldEaterActionMode::Ready;
            self.snapshot.replace(snapshot);
        }
        unsafe {
            let _ = arcane_clear_gold_eater_rewards();
            let _ = arcane_set_gold_eater_action_mode(GoldEaterActionMode::Ready as i32);
            let _ = arcane_hide_existing_gold_eater_window();
        }
    }

    fn mark_render_pending(&self) {
        self.render_pending.store(true, Ordering::Release);
    }

    fn request_render(&self) {
        self.mark_render_pending();
        NATIVE_UI_COMMITS.request(UI_COMMIT_GOLD_EATER);
    }

    fn take_render_pending(&self) -> bool {
        self.render_pending.swap(false, Ordering::AcqRel)
    }

    fn fail_spin(&self, status: &str) {
        self.spinning.store(false, Ordering::Release);
        *self.spin_animation.lock() = None;
        self.spin_animation_active.store(false, Ordering::Release);
        self.spin_sequence.fetch_add(1, Ordering::AcqRel);
        if let Some(mut snapshot) = self.snapshot.get().cloned() {
            snapshot.status = status.to_string();
            snapshot.action_mode = GoldEaterActionMode::Error;
            self.snapshot.replace(snapshot);
            self.request_render();
        }
    }

    fn spin_from_native_button(&self) {
        if self.gateway.get().is_none() || self.spinning.load(Ordering::Acquire) {
            return;
        }

        if let Some(mut snapshot) = self.snapshot.get().cloned() {
            if snapshot.revealed {
                self.spin_sequence.fetch_add(1, Ordering::AcqRel);
                *self.spin_animation.lock() = None;
                self.spin_animation_active.store(false, Ordering::Release);
                snapshot.rewards.clear();
                snapshot.selected_index = None;
                snapshot.status = "Spin to reveal the rewards.".to_string();
                snapshot.revealed = false;
                snapshot.action_mode = GoldEaterActionMode::Ready;
                self.snapshot.replace(snapshot);
                self.request_render();
                return;
            }

            snapshot.status = "Requesting spin...".to_string();
            snapshot.action_mode = GoldEaterActionMode::Loading;
            self.snapshot.replace(snapshot);
            self.request_render();
        }

        if self.spinning.swap(true, Ordering::AcqRel) {
            return;
        }

        if let Some(gateway) = self.gateway.get() {
            if gateway.send("gespin").is_err() {
                self.fail_spin("Spin request failed. Try again.");
            }
        } else {
            self.fail_spin("Spin request failed. Try again.");
        }
    }

    fn handle_recv_packet(&self, packet: &str) {
        if self.blocked_for_screen_transition.load(Ordering::Acquire) {
            return;
        }

        if packet_has_header(packet, "gest") {
            if let Some(snapshot) = Self::decode_state(packet) {
                self.active.store(true, Ordering::Release);
                self.spinning.store(false, Ordering::Release);
                *self.spin_animation.lock() = None;
                self.spin_animation_active.store(false, Ordering::Release);
                self.spin_sequence.fetch_add(1, Ordering::AcqRel);
                self.snapshot.replace(snapshot);
                self.request_render();
            }
            return;
        }

        if packet_has_header(packet, "geres") {
            if let Some(snapshot) = Self::decode_result(packet) {
                if !self.spinning.load(Ordering::Acquire) {
                    let reset_snapshot = Self::empty_snapshot(snapshot.spin_cost);
                    self.active.store(true, Ordering::Release);
                    self.spin_sequence.fetch_add(1, Ordering::AcqRel);
                    self.snapshot.replace(reset_snapshot);
                    self.request_render();
                    return;
                }
                self.active.store(true, Ordering::Release);
                self.start_spin_animation(snapshot);
                self.request_render();
            } else {
                self.fail_spin("Spin result was invalid. Try again.");
            }
            return;
        }

        if packet_has_header(packet, "gefin") {
            self.spinning.store(false, Ordering::Release);
            *self.spin_animation.lock() = None;
            self.spin_animation_active.store(false, Ordering::Release);
            self.spin_sequence.fetch_add(1, Ordering::AcqRel);
            if let Some(mut snapshot) = self.snapshot.get().cloned() {
                snapshot.status = "Reward delivered to your inventory.".to_string();
                snapshot.action_mode = GoldEaterActionMode::Success;
                self.snapshot.replace(snapshot);
                self.request_render();
            }
        }
    }

    fn decode_state(packet: &str) -> Option<GoldEaterSnapshot> {
        let mut parts = packet.split_whitespace();
        if parts.next()? != "gest" {
            return None;
        }
        let spin_cost = parts
            .next()
            .and_then(|value| value.parse().ok())
            .unwrap_or(0);
        Some(Self::empty_snapshot(spin_cost))
    }

    fn empty_snapshot(spin_cost: u32) -> GoldEaterSnapshot {
        GoldEaterSnapshot {
            spin_cost,
            rewards: Vec::new(),
            selected_index: None,
            status: "Spin to reveal the rewards.".to_string(),
            revealed: false,
            action_mode: GoldEaterActionMode::Ready,
        }
    }

    fn decode_result(packet: &str) -> Option<GoldEaterSnapshot> {
        let mut parts = packet.split_whitespace();
        if parts.next()? != "geres" {
            return None;
        }

        let selected_index = parts.next()?.parse::<usize>().ok()?;
        let spin_cost = parts
            .next()
            .and_then(|value| value.parse().ok())
            .unwrap_or(0);
        let reward_count = parts.next()?.parse::<usize>().ok()?;
        let mut rewards = Vec::with_capacity(reward_count.min(10));
        for index in 0..reward_count.min(10) {
            let item_vnum = parts.next()?.parse::<u32>().ok()?;
            let amount = parts.next()?.parse::<u32>().ok()?;
            let tier = parts.next()?.parse::<u32>().ok()?;
            rewards.push(GoldEaterReward {
                item_vnum,
                amount,
                tier,
                selected: index == selected_index,
            });
        }

        Some(GoldEaterSnapshot {
            spin_cost,
            rewards,
            selected_index: Some(selected_index),
            status: "Wheel spinning...".to_string(),
            revealed: true,
            action_mode: GoldEaterActionMode::Loading,
        })
    }

    fn start_spin_animation(&self, mut snapshot: GoldEaterSnapshot) {
        let selected_index = snapshot.selected_index.unwrap_or(0).min(9);
        self.spin_sequence.fetch_add(1, Ordering::AcqRel);
        self.spinning.store(true, Ordering::Release);

        snapshot.status = "Wheel spinning...".to_string();
        snapshot.action_mode = GoldEaterActionMode::Loading;
        self.snapshot.replace(snapshot.clone());

        *self.spin_animation.lock() = Some(GoldEaterSpinAnimation {
            snapshot,
            current_step: 0,
            total_steps: gold_eater_spin_total_steps(selected_index),
            next_tick_ms: sdk_monotonic_millis(),
        });
        self.spin_animation_active.store(true, Ordering::Release);
    }

    fn allow_after_world_entry(&self) {
        self.blocked_for_screen_transition
            .store(false, Ordering::Release);
    }

    fn ensure_spin_timer(&self) {
        if self.spin_timer_id.load(Ordering::Acquire) != 0 {
            return;
        }
        let timer_id = unsafe {
            SetTimer(
                std::ptr::null_mut(),
                0,
                GOLD_EATER_SPIN_STEP_INTERVAL_MS as u32,
                None,
            )
        };
        self.spin_timer_id.store(timer_id, Ordering::Release);
        if timer_id == 0 {
            log::warn!("Fortuna UI timer could not be created");
        }
    }

    fn stop_spin_timer(&self) {
        let timer_id = self.spin_timer_id.swap(0, Ordering::AcqRel);
        if timer_id != 0 {
            unsafe {
                let _ = KillTimer(std::ptr::null_mut(), timer_id);
            }
        }
    }

    fn commit_ui(&self) {
        if !self.active.load(Ordering::Acquire) {
            self.render_pending.store(false, Ordering::Release);
            return;
        }

        if self.spin_animation_active.load(Ordering::Acquire) {
            self.ensure_spin_timer();
        }
        if self.take_render_pending() {
            if let Some(snapshot) = self.snapshot.get() {
                self.render_snapshot(snapshot);
            }
        }
        self.poll_spin_animation();
    }

    fn commit_close(&self) {
        self.render_pending.store(false, Ordering::Release);
        self.stop_spin_timer();
        unsafe {
            let _ = arcane_close_gold_eater_window_for_transition();
        }
        self.close_completed_sequence.store(
            self.close_sequence.load(Ordering::Acquire),
            Ordering::Release,
        );
    }

    fn poll_spin_animation(&self) {
        if !self.spin_animation_active.load(Ordering::Acquire) {
            self.stop_spin_timer();
            return;
        }

        let now_ms = sdk_monotonic_millis();
        let mut guard = self.spin_animation.lock();
        let Some(animation) = guard.as_mut() else {
            self.spin_animation_active.store(false, Ordering::Release);
            return;
        };
        if now_ms < animation.next_tick_ms {
            return;
        }

        animation.current_step = (animation.current_step + 1).min(animation.total_steps);
        let selector_index = gold_eater_spin_selector_index_for_step(animation.current_step);
        let finished = animation.current_step >= animation.total_steps;
        let snapshot = if finished {
            Some(animation.snapshot.clone())
        } else {
            animation.next_tick_ms = now_ms + GOLD_EATER_SPIN_STEP_INTERVAL_MS;
            None
        };
        if finished {
            *guard = None;
            self.spin_animation_active.store(false, Ordering::Release);
            self.stop_spin_timer();
        }
        drop(guard);

        unsafe {
            let _ = arcane_set_gold_eater_visual_highlight_index(selector_index as u32);
        }

        let Some(mut snapshot) = snapshot else {
            return;
        };

        snapshot.status = "Delivering reward...".to_string();
        snapshot.action_mode = GoldEaterActionMode::Loading;
        self.snapshot.replace(snapshot);
        self.request_render();

        if let Some(gateway) = self.gateway.get() {
            if gateway.send("geclaim").is_err() {
                self.fail_spin("Reward delivery failed. Try again.");
            }
        } else {
            self.fail_spin("Reward delivery failed. Try again.");
        }
    }

    fn render_snapshot(&self, snapshot: &GoldEaterSnapshot) {
        unsafe {
            let _ = arcane_set_gold_eater_window_visible(1);
            let _ = arcane_set_gold_eater_spin_cost(snapshot.spin_cost);
            let _ = arcane_set_gold_eater_action_mode(snapshot.action_mode as i32);
            if !snapshot.revealed {
                let _ = arcane_clear_gold_eater_rewards();
            }
        }

        if let Ok(status) = CString::new(snapshot.status.replace('\0', " ")) {
            unsafe {
                let _ = arcane_set_gold_eater_status(status.as_ptr());
            }
        }

        if !snapshot.revealed {
            return;
        }

        for (index, reward) in snapshot.rewards.iter().take(10).enumerate() {
            let selected = !self.spinning.load(Ordering::Acquire) && reward.selected;
            unsafe {
                let updated = arcane_update_gold_eater_reward(
                    index as u32,
                    reward.item_vnum,
                    reward.amount,
                    reward.tier,
                    selected as i32,
                    1,
                );
                if updated == 0 {
                    log::warn!(
                        "Gold Eater reward slot {index} could not render item_vnum={} amount={} tier={}",
                        reward.item_vnum,
                        reward.amount,
                        reward.tier
                    );
                }
            }
        }

        if let Some(selected_index) = snapshot.selected_index {
            log::debug!("Gold Eater selected reward slot {selected_index}");
            if !self.spinning.load(Ordering::Acquire) {
                unsafe {
                    let _ = arcane_set_gold_eater_highlight_index(selected_index as u32);
                }
            }
        }
    }
}

#[derive(Default)]
struct FtptGaugeTextNativeRuntimeState {
    client: RuntimeSnapshotCell<Arc<VerifiedClient>>,
}

struct FtptType2MaxLiteral {
    storage: UnsafeCell<[u8; FTPT_TYPE2_MAX_LITERAL_STORAGE_LEN]>,
}

unsafe impl Sync for FtptType2MaxLiteral {}

impl FtptType2MaxLiteral {
    const fn new() -> Self {
        Self {
            storage: UnsafeCell::new([
                0xFF, 0xFF, 0xFF, 0xFF, 4, 0, 0, 0, b'/', b'1', b'0', b'0', 0, 0, 0, 0, 0, 0, 0, 0,
                0, 0, 0, 0,
            ]),
        }
    }

    fn address(&self) -> usize {
        unsafe {
            (*self.storage.get())
                .as_ptr()
                .add(FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET) as usize
        }
    }

    fn set_max(&self, max: i32) {
        let text = format!("/{}", max.max(1));
        let bytes = text.as_bytes();
        if bytes.len() >= FTPT_TYPE2_MAX_LITERAL_STORAGE_LEN - FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET {
            return;
        }

        unsafe {
            let storage = &mut *self.storage.get();
            storage[..4].copy_from_slice(&(-1i32).to_le_bytes());
            storage[4..8].copy_from_slice(&(bytes.len() as i32).to_le_bytes());
            storage[FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET..].fill(0);
            storage[FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET
                ..FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET + bytes.len()]
                .copy_from_slice(bytes);
        }
    }
}

impl FtptGaugeTextNativeRuntimeState {
    fn replace(&self, client: Arc<VerifiedClient>) {
        self.client.replace(client);
    }

    fn clear(&self) {
        self.client.clear();
    }

    fn handle_recv_packet(&self, packet: &str) {
        let Some((_current, max)) = decode_holy_style_ftpt_packet(packet) else {
            return;
        };

        FTPT_TYPE2_MAX_LITERAL.set_max(max);
        self.patch_client_static_max_suffixes(max);
    }

    fn patch_client_static_max_suffixes(&self, max: i32) {
        let Some(client) = self.client.get() else {
            return;
        };
        let Some(patch) = build_ftpt_static_max_suffix_patch(max) else {
            return;
        };

        for preferred_data_address in FTPT_CLIENT_STATIC_MAX_SUFFIX_DATA_ADDRESSES {
            let Some(data_address) =
                resolve_client_preferred_va(client.as_ref(), preferred_data_address)
            else {
                continue;
            };

            let _ = unsafe { write_ftpt_static_max_suffix_literal(data_address, &patch) };
        }
    }
}

fn resolve_client_preferred_va(client: &VerifiedClient, preferred_address: usize) -> Option<usize> {
    let preferred_base = client.manifest.fingerprint.preferred_base_address as usize;
    let rva = preferred_address.checked_sub(preferred_base)?;
    client.executable.base_address.checked_add(rva)
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum CheckedDwordPatch {
    Updated { previous: u32 },
    AlreadyApplied,
}

fn patch_fps_sleep_timer(client: &VerifiedClient) -> anyhow::Result<(usize, CheckedDwordPatch)> {
    let target = client
        .resolve_symbol(FPS_SLEEP_TIMER_SYMBOL)
        .context("manifest is missing or could not resolve FpsSleepTimer")?;
    let result = unsafe {
        write_checked_dword_with_readback(
            target,
            &FPS_SLEEP_TIMER_STOCK_VALUES_MS,
            FPS_SLEEP_TIMER_UNLOCKED_MS,
        )
    }?;
    Ok((target, result))
}

unsafe fn write_checked_dword_with_readback(
    address: usize,
    expected: &[u32],
    replacement: u32,
) -> anyhow::Result<CheckedDwordPatch> {
    anyhow::ensure!(address != 0, "dword patch target is null");
    anyhow::ensure!(
        address % align_of::<u32>() == 0,
        "dword patch target 0x{address:08X} is not {}-byte aligned",
        align_of::<u32>()
    );

    let mut old_protect = 0;
    if unsafe {
        VirtualProtect(
            address as *const _,
            size_of::<u32>(),
            PAGE_EXECUTE_READWRITE,
            &mut old_protect,
        )
    } == 0
    {
        let error = std::io::Error::last_os_error();
        anyhow::bail!("VirtualProtect dword target 0x{address:08X} failed: {error}");
    }

    let patch_result: anyhow::Result<CheckedDwordPatch> = (|| {
        let current = unsafe { std::ptr::read_volatile(address as *const u32) };
        if current == replacement {
            return Ok(CheckedDwordPatch::AlreadyApplied);
        }
        anyhow::ensure!(
            expected.contains(&current),
            "dword target 0x{address:08X} expected one of {expected:?}, found {current}"
        );

        unsafe {
            std::ptr::write_volatile(address as *mut u32, replacement);
        }
        let readback = unsafe { std::ptr::read_volatile(address as *const u32) };
        anyhow::ensure!(
            readback == replacement,
            "dword target 0x{address:08X} readback expected {replacement}, found {readback}"
        );
        Ok(CheckedDwordPatch::Updated { previous: current })
    })();

    let mut restore_protect = 0;
    if unsafe {
        VirtualProtect(
            address as *const _,
            size_of::<u32>(),
            old_protect,
            &mut restore_protect,
        )
    } == 0
    {
        let error = std::io::Error::last_os_error();
        anyhow::bail!("restoring dword target protection at 0x{address:08X} failed: {error}");
    }

    patch_result
}

fn build_ftpt_static_max_suffix_patch(
    max: i32,
) -> Option<[u8; FTPT_CLIENT_STATIC_MAX_SUFFIX_PATCH_LEN]> {
    let text = format!("/{}", max.max(1));
    let bytes = text.as_bytes();
    if bytes.len() >= FTPT_CLIENT_STATIC_MAX_SUFFIX_DATA_CAPACITY {
        return None;
    }

    let mut patch = [0; FTPT_CLIENT_STATIC_MAX_SUFFIX_PATCH_LEN];
    patch[..4].copy_from_slice(&(-1i32).to_le_bytes());
    patch[4..8].copy_from_slice(&(bytes.len() as i32).to_le_bytes());
    patch[FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET..FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET + bytes.len()]
        .copy_from_slice(bytes);
    Some(patch)
}

unsafe fn write_ftpt_static_max_suffix_literal(
    data_address: usize,
    patch: &[u8; FTPT_CLIENT_STATIC_MAX_SUFFIX_PATCH_LEN],
) -> bool {
    let Some(patch_address) = data_address.checked_sub(FTPT_TYPE2_MAX_LITERAL_DATA_OFFSET) else {
        return false;
    };

    let mut old_protect = 0;
    if unsafe {
        VirtualProtect(
            patch_address as *const _,
            patch.len(),
            PAGE_EXECUTE_READWRITE,
            &mut old_protect,
        )
    } == 0
    {
        return false;
    }

    unsafe {
        std::ptr::copy_nonoverlapping(patch.as_ptr(), patch_address as *mut u8, patch.len());
    }

    let mut restore_protect = 0;
    let _ = unsafe {
        VirtualProtect(
            patch_address as *const _,
            patch.len(),
            old_protect,
            &mut restore_protect,
        )
    };
    true
}

fn decode_holy_style_ftpt_packet(packet: &str) -> Option<(i32, i32)> {
    let mut parts = packet.split_whitespace();
    if parts.next()? != "ftpt" {
        return None;
    }
    if parts.next()?.parse::<i32>().ok()? != 2 {
        return None;
    }
    let current = parts.next()?.parse::<i32>().ok()?;
    let max = parts
        .next()
        .and_then(|value| value.parse::<i32>().ok())
        .unwrap_or(100);
    Some((current, max))
}

#[derive(Debug, Clone, PartialEq, Eq)]
enum MapBossWidgetPacket {
    Show { text: String },
    Hide,
}

impl MapBossWidgetPacket {
    fn decode(packet: &str) -> anyhow::Result<Self> {
        let mut cursor = 0usize;
        let header = read_space_delimited_field(packet, &mut cursor)
            .ok_or_else(|| anyhow::anyhow!("missing map boss packet header"))?;
        anyhow::ensure!(header == "ark_boss", "expected ark_boss packet");

        let current_or_command = read_space_delimited_field(packet, &mut cursor)
            .ok_or_else(|| anyhow::anyhow!("missing map boss packet command"))?;
        if matches_ignore_ascii_case(current_or_command, "hide")
            || matches_ignore_ascii_case(current_or_command, "clear")
        {
            return Ok(Self::Hide);
        }

        let current = current_or_command
            .parse::<i32>()
            .map_err(|error| anyhow::anyhow!("invalid map boss current value: {error}"))?
            .max(0);
        let target = read_space_delimited_field(packet, &mut cursor)
            .ok_or_else(|| anyhow::anyhow!("missing map boss target value"))?
            .parse::<i32>()
            .map_err(|error| anyhow::anyhow!("invalid map boss target value: {error}"))?;
        if target <= 0 {
            return Ok(Self::Hide);
        }

        let current = current.min(target);
        let template = trim_ascii_whitespace(&packet[cursor..]);
        let text = if template.is_empty() {
            format!("Kill {current}/{target} mobs before next boss")
        } else {
            format_map_boss_template(template, current, target)
        };

        Ok(Self::Show { text })
    }
}

#[derive(Default)]
struct MapBossWidgetNativeRuntimeState {
    active: AtomicBool,
    text: ParkingMutex<String>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
}

impl MapBossWidgetNativeRuntimeState {
    fn set_player_state(&self, player_state: Option<PlayerCharacterState>) {
        match player_state {
            Some(state) => self.player_state.replace(state),
            None => self.player_state.clear(),
        }
        NATIVE_UI_COMMITS.request(UI_COMMIT_MAP_BOSS);
    }

    fn player_is_in_world(&self) -> bool {
        // Without a wired player-state service we cannot tell which screen we are on,
        // so allow rendering to preserve the widget when the state is unavailable.
        let Some(player_state) = self.player_state.get() else {
            return true;
        };
        player_state.refresh();
        player_state.snapshot().character_id.is_some()
    }

    fn handle_recv_packet(&self, packet: &str) {
        if packet_has_header(packet, "mapout") {
            self.clear();
            return;
        }
        if !packet_has_header(packet, "ark_boss") {
            return;
        }

        match MapBossWidgetPacket::decode(packet) {
            Ok(MapBossWidgetPacket::Show { text }) => self.show(text),
            Ok(MapBossWidgetPacket::Hide) => self.clear(),
            Err(error) => {
                log::warn!("Map boss widget ignored malformed ark_boss packet: {error:#}")
            }
        }
    }

    fn show(&self, text: String) {
        {
            let mut current = self.text.lock();
            current.clear();
            current.push_str(&text);
        }
        self.active.store(true, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_MAP_BOSS);
    }

    fn clear(&self) {
        self.active.store(false, Ordering::Release);
        self.text.lock().clear();
        NATIVE_UI_COMMITS.request(UI_COMMIT_MAP_BOSS);
    }

    fn commit_ui(&self) {
        if !self.active.load(Ordering::Acquire) {
            unsafe {
                let _ = arcane_hide_map_boss_widget();
            }
            return;
        }

        // The boss counter is a gameplay-only widget. If we are no longer in the game
        // world (e.g. back on the channel/character-select screen) drop it instead of
        // re-asserting the stale text on every incoming packet.
        if !self.player_is_in_world() {
            self.active.store(false, Ordering::Release);
            self.text.lock().clear();
            unsafe {
                let _ = arcane_hide_map_boss_widget();
            }
            return;
        }

        let text = self.text.lock().clone();
        if text.is_empty() {
            return;
        }
        let Ok(text) = CString::new(text.replace('\0', " ")) else {
            return;
        };

        unsafe {
            let _ = arcane_set_map_boss_widget_text(text.as_ptr(), 1);
        }
    }
}

#[derive(Default)]
struct CompanionSkillBarLayoutRuntimeState {
    client: RuntimeSnapshotCell<VerifiedClient>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
    pet_slot_mask: AtomicU8,
    partner_slot_mask: AtomicU8,
    sync_in_progress: AtomicBool,
    // Monotonic-ms deadline until which the merged layout is re-synced on the main thread
    // (0 == no settle window open), and the last main-thread sync time used to coalesce.
    settle_deadline_ms: AtomicU64,
    last_settle_sync_ms: AtomicU64,
}

impl CompanionSkillBarLayoutRuntimeState {
    fn replace(&self, client: VerifiedClient, player_state: Option<PlayerCharacterState>) {
        self.client.replace(client);
        if let Some(player_state) = player_state {
            self.player_state.replace(player_state);
        } else {
            self.player_state.clear();
        }
        self.pet_slot_mask.store(0, Ordering::Release);
        self.partner_slot_mask.store(0, Ordering::Release);
        NATIVE_UI_COMMITS.request(UI_COMMIT_COMPANION);
    }

    fn clear(&self) {
        self.client.clear();
        self.player_state.clear();
        self.pet_slot_mask.store(0, Ordering::Release);
        self.partner_slot_mask.store(0, Ordering::Release);
    }

    fn player_is_in_world(&self) -> bool {
        let Some(player_state) = self.player_state.get() else {
            return false;
        };

        player_state.refresh();
        player_state.snapshot().character_id.is_some()
    }

    fn update_slot_state_from_packet(&self, packet: &str) {
        let Some(update) = parse_companion_skill_bar_slot_update(packet) else {
            return;
        };

        match update {
            CompanionSkillBarSlotUpdate::Pet(slots) => {
                self.pet_slot_mask
                    .store(companion_skill_slot_mask(slots), Ordering::Release);
            }
            CompanionSkillBarSlotUpdate::Partner(slots) => {
                self.partner_slot_mask
                    .store(companion_skill_slot_mask(slots), Ordering::Release);
            }
        }
    }

    fn slot_activity(&self) -> CompanionSkillSlotActivity {
        CompanionSkillSlotActivity {
            pet: companion_skill_slots_from_mask(self.pet_slot_mask.load(Ordering::Acquire)),
            partner: companion_skill_slots_from_mask(
                self.partner_slot_mask.load(Ordering::Acquire),
            ),
        }
    }

    fn sync(&self) -> bool {
        if self.sync_in_progress.swap(true, Ordering::AcqRel) {
            return false;
        }
        let result = self.sync_inner();
        self.sync_in_progress.store(false, Ordering::Release);
        result
    }

    // Companion state packets (pet/partner skill bars changed): open a short settle window.
    // The widget merge runs later on the client main thread via `poll_settle_sync`/position
    // hooks, never on a background thread (reparenting Delphi VCL widgets off-thread races the
    // client's own UI rebuild and corrupts memory).
    fn request_state_settle_sync(&self) {
        self.extend_settle_window(COMPANION_SKILL_BAR_STATE_SETTLE_WINDOW_MS);
    }

    // Map/layout refresh (map change, raid teardown): open a longer settle window.
    fn request_delayed_sync_burst(&self) {
        self.extend_settle_window(COMPANION_SKILL_BAR_MAP_SETTLE_WINDOW_MS);
    }

    fn extend_settle_window(&self, window_ms: u64) {
        let deadline = sdk_monotonic_millis().saturating_add(window_ms);
        let mut current = self.settle_deadline_ms.load(Ordering::Acquire);
        while current < deadline {
            match self.settle_deadline_ms.compare_exchange_weak(
                current,
                deadline,
                Ordering::AcqRel,
                Ordering::Acquire,
            ) {
                Ok(_) => break,
                Err(observed) => current = observed,
            }
        }
    }

    // Must be called on the client main thread (packet-recv hook). While the settle window is
    // open, re-merge the companion skill bars, rate-limited so the heavy widget reparenting
    // never runs on every hot-path packet. A cheap atomic load short-circuits when no window is
    // open, so this is free on the normal packet stream.
    fn poll_settle_sync(&self) {
        let deadline = self.settle_deadline_ms.load(Ordering::Acquire);
        if deadline == 0 {
            return;
        }

        let now = sdk_monotonic_millis();
        if now >= deadline {
            // Window elapsed: perform one final main-thread sync and close it.
            self.settle_deadline_ms.store(0, Ordering::Release);
            self.last_settle_sync_ms.store(now, Ordering::Release);
            self.sync();
            return;
        }

        let last = self.last_settle_sync_ms.load(Ordering::Acquire);
        if now.saturating_sub(last) < COMPANION_SKILL_BAR_SETTLE_MIN_INTERVAL_MS {
            return;
        }
        self.last_settle_sync_ms.store(now, Ordering::Release);
        self.sync();
    }

    fn sync_inner(&self) -> bool {
        if !self.player_is_in_world() {
            return false;
        }

        let Some(client) = self.client.get() else {
            return false;
        };

        let bindings = CompanionSkillBarBindings::new(Arc::new(client.clone()));
        if let Some(result) = bindings.sync_merged_layout_with_slots(self.slot_activity()) {
            log::debug!(
                "Companion skill bars merged main=0x{:08X} partner=0x{:08X} pet=0x{:08X} partner=({},{}) pet=({},{})",
                result.main_widget,
                result.partner_widget,
                result.pet_widget,
                result.partner_after.top_left_x,
                result.partner_after.top_left_y,
                result.pet_after.top_left_x,
                result.pet_after.top_left_y,
            );
            true
        } else {
            false
        }
    }
}

#[derive(Default)]
struct PartnerAutoSkillConfigRuntimeState {
    client: RuntimeSnapshotCell<VerifiedClient>,
    config_path: ParkingMutex<Option<PathBuf>>,
    last_snapshot: ParkingMutex<Option<[u8; PARTNER_AUTO_SKILL_COUNT]>>,
    last_poll_ms: AtomicU64,
    flush_in_progress: AtomicBool,
}

impl PartnerAutoSkillConfigRuntimeState {
    fn replace(&self, client: VerifiedClient) {
        let config_path = client
            .executable()
            .path
            .parent()
            .map(|parent| parent.join(CONFIG_DAT_FILE_NAME));
        let snapshot = read_live_partner_auto_skill_snapshot(&client);

        self.client.replace(client);
        *self.config_path.lock() = config_path;
        *self.last_snapshot.lock() = snapshot;
        self.last_poll_ms.store(0, Ordering::Release);
    }

    fn clear(&self) {
        self.client.clear();
        *self.config_path.lock() = None;
        *self.last_snapshot.lock() = None;
        self.last_poll_ms.store(0, Ordering::Release);
    }

    fn poll_flush(&self) -> bool {
        let now = sdk_monotonic_millis();
        let last = self.last_poll_ms.load(Ordering::Acquire);
        if now.saturating_sub(last) < PARTNER_AUTO_SKILL_CONFIG_FLUSH_MIN_INTERVAL_MS {
            return false;
        }
        self.last_poll_ms.store(now, Ordering::Release);
        self.flush_if_changed()
    }

    fn flush_now(&self) -> bool {
        self.flush_if_changed()
    }

    fn flush_if_changed(&self) -> bool {
        if self.flush_in_progress.swap(true, Ordering::AcqRel) {
            return false;
        }
        let result = self.flush_if_changed_inner();
        self.flush_in_progress.store(false, Ordering::Release);
        result
    }

    fn flush_if_changed_inner(&self) -> bool {
        let Some(client) = self.client.get() else {
            return false;
        };
        let Some(snapshot) = read_live_partner_auto_skill_snapshot(client) else {
            return false;
        };

        let should_flush = {
            let mut last_snapshot = self.last_snapshot.lock();
            match *last_snapshot {
                Some(previous) if previous == snapshot => false,
                None => {
                    *last_snapshot = Some(snapshot);
                    false
                }
                Some(_) => {
                    *last_snapshot = Some(snapshot);
                    true
                }
            }
        };

        if !should_flush {
            return false;
        }

        let Some(config_path) = self.config_path.lock().clone() else {
            return false;
        };

        match write_partner_auto_skill_snapshot_to_config_dat(&config_path, snapshot) {
            Ok(()) => {
                log::info!(
                    "Partner auto-skill config flushed to {}",
                    config_path.display()
                );
                true
            }
            Err(error) => {
                log::warn!(
                    "Partner auto-skill config flush failed for {}: {error:#}",
                    config_path.display()
                );
                false
            }
        }
    }
}

fn read_live_partner_auto_skill_snapshot(
    client: &VerifiedClient,
) -> Option<[u8; PARTNER_AUTO_SKILL_COUNT]> {
    let address = client.resolve_symbol(PARTNER_AUTO_SKILL_CONFIG_SYMBOL)?;
    let mut snapshot = [0u8; PARTNER_AUTO_SKILL_COUNT];
    for (index, byte) in snapshot.iter_mut().enumerate() {
        *byte = client.try_read_value::<u8>(address + index)?;
    }
    Some(snapshot)
}

fn write_partner_auto_skill_snapshot_to_config_dat(
    path: &Path,
    snapshot: [u8; PARTNER_AUTO_SKILL_COUNT],
) -> anyhow::Result<()> {
    let mut file = OpenOptions::new()
        .read(true)
        .write(true)
        .open(path)
        .with_context(|| format!("failed opening {}", path.display()))?;
    let required_len = PARTNER_AUTO_SKILL_CONFIG_DAT_OFFSET + PARTNER_AUTO_SKILL_COUNT as u64;
    let actual_len = file
        .metadata()
        .with_context(|| format!("failed reading metadata for {}", path.display()))?
        .len();
    anyhow::ensure!(
        actual_len >= required_len,
        "{} is too small for partner auto-skill config: {actual_len} bytes",
        path.display()
    );

    file.seek(SeekFrom::Start(PARTNER_AUTO_SKILL_CONFIG_DAT_OFFSET))
        .with_context(|| format!("failed seeking {}", path.display()))?;
    file.write_all(&snapshot)
        .with_context(|| format!("failed writing {}", path.display()))?;
    file.flush()
        .with_context(|| format!("failed flushing {}", path.display()))?;
    Ok(())
}

#[derive(Default)]
struct AncelloanSkillBarHideRuntimeState {
    client: RuntimeSnapshotCell<VerifiedClient>,
    player_state: RuntimeSnapshotCell<PlayerCharacterState>,
    active: AtomicBool,
    settle_until_ms: AtomicU64,
    last_sync_ms: AtomicU64,
    sync_in_progress: AtomicBool,
}

impl AncelloanSkillBarHideRuntimeState {
    fn replace(&self, client: VerifiedClient, player_state: Option<PlayerCharacterState>) {
        self.client.replace(client);
        if let Some(player_state) = player_state {
            self.player_state.replace(player_state);
        } else {
            self.player_state.clear();
        }
        self.active.store(true, Ordering::Release);
        self.settle_until_ms.store(0, Ordering::Release);
        self.last_sync_ms.store(0, Ordering::Release);
        self.request_settle_sync();
    }

    fn clear(&self) {
        self.active.store(false, Ordering::Release);
        self.settle_until_ms.store(0, Ordering::Release);
        self.last_sync_ms.store(0, Ordering::Release);
        self.client.clear();
        self.player_state.clear();
    }

    fn request_settle_sync(&self) {
        if !self.active.load(Ordering::Acquire) {
            return;
        }

        let now = sdk_monotonic_millis();
        let deadline = now.saturating_add(ANCELLOAN_SKILL_BAR_HIDE_SETTLE_WINDOW_MS);
        let previous = self.settle_until_ms.fetch_max(deadline, Ordering::AcqRel);
        if previous <= now {
            self.last_sync_ms.store(0, Ordering::Release);
        }
        NATIVE_UI_COMMITS.request(UI_COMMIT_COMPANION);
    }

    // Must be called on the client main thread. Re-hide only while a map/skill UI rebuild settle
    // window is open; outside those windows this is a pair of atomic reads.
    fn poll_sync(&self) {
        if !self.should_sync_at(sdk_monotonic_millis()) {
            return;
        }
        self.sync();
    }

    fn should_sync_at(&self, now: u64) -> bool {
        if !self.active.load(Ordering::Acquire) {
            return false;
        }

        let settle_until = self.settle_until_ms.load(Ordering::Acquire);
        if settle_until == 0 {
            return false;
        }
        if now > settle_until {
            let _ = self.settle_until_ms.compare_exchange(
                settle_until,
                0,
                Ordering::AcqRel,
                Ordering::Acquire,
            );
            return false;
        }
        let last = self.last_sync_ms.load(Ordering::Acquire);
        if now.saturating_sub(last) < ANCELLOAN_SKILL_BAR_HIDE_MIN_INTERVAL_MS {
            return false;
        }
        self.last_sync_ms.store(now, Ordering::Release);
        true
    }

    fn player_is_in_world(&self) -> bool {
        let Some(player_state) = self.player_state.get() else {
            return false;
        };

        player_state.refresh();
        player_state.snapshot().character_id.is_some()
    }

    fn sync(&self) -> bool {
        if self.sync_in_progress.swap(true, Ordering::AcqRel) {
            return false;
        }
        let result = self.sync_inner();
        self.sync_in_progress.store(false, Ordering::Release);
        result
    }

    fn sync_inner(&self) -> bool {
        if !self.player_is_in_world() {
            return false;
        }

        let Some(client) = self.client.get() else {
            return false;
        };

        let bindings = CompanionSkillBarBindings::new(Arc::new(client.clone()));
        if let Some(result) = bindings.hide_ancelloan_skill_bar() {
            log::debug!(
                "Ancelloan skill bar hidden root=0x{:08X} widgets={}",
                result.root_widget,
                result.hidden_widget_count
            );
            true
        } else {
            false
        }
    }
}

fn is_companion_skill_bar_state_packet(header: &[u8]) -> bool {
    matches!(
        header,
        b"pski" | b"dpski" | b"petski" | b"sc_p" | b"sc_n" | b"sc_p_cts" | b"sc_p_stc"
    )
}

fn is_companion_skill_bar_layout_refresh_packet(header: &[u8]) -> bool {
    matches!(header, b"at" | b"c_map" | b"mapclear")
}

fn parse_space_target_block_packet(packet: &str) -> Option<(i32, i32, bool)> {
    let mut parts = packet.split_ascii_whitespace();
    if parts.next()? != SPACE_TARGET_BLOCK_PACKET_HEADER {
        return None;
    }

    let visual_type = parts.next()?.parse::<i32>().ok()?;
    let entity_id = parts.next()?.parse::<i32>().ok()?;
    let blocked = parts.next()?.parse::<i32>().ok()? != 0;
    if visual_type <= 0 || entity_id <= 0 {
        return None;
    }

    Some((visual_type, entity_id, blocked))
}

fn handle_space_target_block_packet(packet: &str) {
    let Some((visual_type, entity_id, blocked)) = parse_space_target_block_packet(packet) else {
        return;
    };

    let mut blocks = SPACE_TARGET_BLOCKS.lock();
    if blocked {
        blocks.insert((visual_type, entity_id));
    } else {
        blocks.remove(&(visual_type, entity_id));
    }
    log::warn!(
        "Space target block updated visual_type={visual_type} entity_id={entity_id} blocked={blocked}"
    );
}

fn clear_space_target_blocks() {
    SPACE_TARGET_BLOCKS.lock().clear();
}

fn parse_role_rank_icon_packet(packet: &str) -> Option<(i32, u16)> {
    let mut parts = packet.split_ascii_whitespace();
    if parts.next()? != ROLE_RANK_ICON_PACKET_HEADER {
        return None;
    }

    let character_id = parts.next()?.parse::<i32>().ok()?;
    let image_id = parts.next()?.parse::<u16>().ok()?;
    if character_id <= 0 {
        return None;
    }

    Some((character_id, image_id))
}

fn handle_role_rank_icon_packet(packet: &str) {
    let Some((character_id, image_id)) = parse_role_rank_icon_packet(packet) else {
        return;
    };

    ROLE_DISPLAY_RUNTIME.set_rank_icon(character_id, image_id);
}

fn clear_role_rank_icons() {
    ROLE_DISPLAY_RUNTIME.clear_rank_icons();
}

fn parse_guard_talkable_packet(packet: &str) -> Option<(i32, bool)> {
    let mut parts = packet.split_ascii_whitespace();
    if parts.next()? != GUARD_TALKABLE_PACKET_HEADER {
        return None;
    }

    let entity_id = parts.next()?.parse::<i32>().ok()?;
    let talkable = parts.next()?.parse::<i32>().ok()? != 0;
    if entity_id <= 0 {
        return None;
    }

    Some((entity_id, talkable))
}

fn handle_guard_talkable_packet(packet: &str) {
    let Some((entity_id, talkable)) = parse_guard_talkable_packet(packet) else {
        return;
    };

    let mut ids = ACT4_GUARD_TALKABLE_IDS.lock();
    if talkable {
        ids.insert(entity_id);
    } else {
        ids.remove(&entity_id);
    }
    log::warn!("Act4 guard talkable updated entity_id={entity_id} talkable={talkable}");
}

fn clear_guard_talkable_ids() {
    ACT4_GUARD_TALKABLE_IDS.lock().clear();
}

fn guard_talk_npc_req_packet(visual_type: i32, entity_id: i32) -> Option<String> {
    if visual_type != CLIENT_INTERNAL_MONSTER_VISUAL_TYPE || entity_id <= 0 {
        return None;
    }
    if !ACT4_GUARD_TALKABLE_IDS.lock().contains(&entity_id) {
        return None;
    }

    Some(format!("npc_req {WIRE_MONSTER_VISUAL_TYPE} {entity_id}"))
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum CompanionSkillBarSlotUpdate {
    Pet([bool; 3]),
    Partner([bool; 3]),
}

fn parse_companion_skill_bar_slot_update(packet: &str) -> Option<CompanionSkillBarSlotUpdate> {
    let mut parts = packet.split_ascii_whitespace();
    let header = parts.next()?;

    match header {
        "petski" => {
            let first = parts.next()?.parse::<i32>().ok()?;
            if first == -2 || first == -3 {
                return Some(CompanionSkillBarSlotUpdate::Pet([false, false, false]));
            }

            let mut slots = [false; 3];
            slots[0] = first > 0;
            for slot in slots.iter_mut().skip(1) {
                *slot = parts
                    .next()
                    .and_then(|value| value.parse::<i32>().ok())
                    .is_some_and(|value| value > 0);
            }
            Some(CompanionSkillBarSlotUpdate::Pet(slots))
        }
        "dpski" => {
            let first = parts.next().and_then(|value| value.parse::<i32>().ok());
            if first == Some(0) {
                Some(CompanionSkillBarSlotUpdate::Partner([false, false, false]))
            } else {
                None
            }
        }
        "pski" => {
            let mut slots = [false; 3];
            for slot in slots.iter_mut() {
                *slot = parts
                    .next()
                    .and_then(|value| value.parse::<i32>().ok())
                    .is_some_and(|value| value > 0);
            }
            Some(CompanionSkillBarSlotUpdate::Partner(slots))
        }
        _ => None,
    }
}

fn companion_skill_slot_mask(slots: [bool; 3]) -> u8 {
    slots.into_iter().enumerate().fold(
        0u8,
        |mask, (index, active)| {
            if active { mask | (1u8 << index) } else { mask }
        },
    )
}

fn companion_skill_slots_from_mask(mask: u8) -> [bool; 3] {
    [mask & 0b001 != 0, mask & 0b010 != 0, mask & 0b100 != 0]
}

#[derive(Default)]
struct WingDisplayRuntimeState {
    catalog: RuntimeSnapshotCell<WingDisplayCatalog>,
}

impl WingDisplayRuntimeState {
    fn replace_from_catalog(&self, catalog: &WingDisplayCatalog) {
        self.catalog.replace(catalog.clone());
    }

    fn clear(&self) {
        self.catalog.clear();
    }

    fn catalog(&self) -> Option<&WingDisplayCatalog> {
        self.catalog.get()
    }
}

struct MotionRuntimeSnapshot {
    verified_client: Arc<VerifiedClient>,
    motion_client: MotionEmoteClient,
}

#[derive(Default)]
struct MotionRuntimeState {
    snapshot: RuntimeSnapshotCell<MotionRuntimeSnapshot>,
}

impl MotionRuntimeState {
    fn replace(&self, verified_client: Arc<VerifiedClient>, motion_client: MotionEmoteClient) {
        self.snapshot.replace(MotionRuntimeSnapshot {
            verified_client,
            motion_client,
        });
    }

    fn clear(&self) {
        self.snapshot.clear();
    }

    fn snapshot(&self) -> Option<&MotionRuntimeSnapshot> {
        self.snapshot.get()
    }
}

#[derive(Default)]
struct EventRuntimeState {
    handle: RuntimeSnapshotCell<SdkRuntimeHandle>,
}

impl EventRuntimeState {
    fn replace(&self, handle: SdkRuntimeHandle) {
        self.handle.replace(handle);
    }

    fn clear(&self) {
        self.handle.clear();
    }

    fn handle(&self) -> Option<&SdkRuntimeHandle> {
        self.handle.get()
    }
}

#[derive(Default)]
struct PacketCaptureFilter {
    sent_headers: Vec<Box<[u8]>>,
    received_headers: Vec<Box<[u8]>>,
}

impl PacketCaptureFilter {
    fn from_subscriptions(subscriptions: &[(PacketDirection, String)]) -> Self {
        let mut filter = Self::default();
        for (direction, header) in subscriptions {
            let header = header.as_bytes().to_vec().into_boxed_slice();
            match direction {
                PacketDirection::Sent => filter.sent_headers.push(header),
                PacketDirection::Received => filter.received_headers.push(header),
            }
        }
        filter
    }

    fn matches(&self, direction: PacketDirection, packet: *const c_char) -> bool {
        let headers = match direction {
            PacketDirection::Sent => &self.sent_headers,
            PacketDirection::Received => &self.received_headers,
        };
        if headers.is_empty() || packet.is_null() {
            return false;
        }

        let Some(packet_header) = (unsafe { packet_header_bytes(packet) }) else {
            return false;
        };
        headers
            .iter()
            .any(|header| header.as_ref() == packet_header)
    }
}

#[derive(Default)]
struct PacketCaptureRuntimeState {
    filter: RuntimeSnapshotCell<PacketCaptureFilter>,
}

impl PacketCaptureRuntimeState {
    fn replace_from_subscriptions(&self, subscriptions: &[(PacketDirection, String)]) {
        self.filter
            .replace(PacketCaptureFilter::from_subscriptions(subscriptions));
    }

    fn clear(&self) {
        self.filter.clear();
    }

    fn should_capture(&self, direction: PacketDirection, packet: *const c_char) -> bool {
        self.filter
            .get()
            .map(|filter| filter.matches(direction, packet))
            .unwrap_or(true)
    }
}

unsafe extern "C" {
    fn arcane_native_safety_set_context(
        ui_thread_id: u32,
        screen_generation: u32,
        world_generation: u32,
    );
    fn arcane_packet_send_hook();
    fn arcane_packet_recv_hook();
    fn arcane_try_create_community_quest_button_from_live_ui() -> i32;
    fn arcane_install_upgrade_booster_ui() -> i32;
    fn arcane_sync_upgrade_booster_ui_now() -> i32;
    fn arcane_upgrade_booster_button_is_active() -> i32;
    fn arcane_upgrade_booster_button_reset_active();
    fn arcane_try_sync_community_quest_button_bounds() -> i32;
    fn arcane_set_community_quest_button_creation_enabled(enabled: i32) -> i32;
    fn arcane_set_community_quest_button_visible(visible: i32) -> i32;
    fn arcane_hide_existing_community_quest_window() -> i32;
    fn arcane_set_community_quest_window_visible(visible: i32) -> i32;
    fn arcane_clear_community_quest_window_rows() -> i32;
    fn arcane_begin_community_quest_window_update(active_tab: u32, remaining: *const c_char)
    -> i32;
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
    fn arcane_try_create_status_timer_button_from_live_ui() -> i32;
    fn arcane_try_sync_status_timer_button_bounds() -> i32;
    fn arcane_set_status_timer_button_creation_enabled(enabled: i32) -> i32;
    fn arcane_set_status_timer_button_visible(visible: i32) -> i32;
    fn arcane_hide_existing_status_timer_window() -> i32;
    fn arcane_set_status_timer_window_visible(visible: i32) -> i32;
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
    fn arcane_set_gold_eater_window_visible(visible: i32) -> i32;
    fn arcane_clear_gold_eater_rewards() -> i32;
    fn arcane_update_gold_eater_reward(
        reward_index: u32,
        item_vnum: u32,
        amount: u32,
        tier: u32,
        selected: i32,
        visible: i32,
    ) -> i32;
    fn arcane_hide_existing_gold_eater_window() -> i32;
    fn arcane_close_gold_eater_window_for_transition() -> i32;
    fn arcane_set_gold_eater_highlight_index(reward_index: u32) -> i32;
    fn arcane_set_gold_eater_status(status: *const c_char) -> i32;
    fn arcane_set_gold_eater_spin_cost(cost: u32) -> i32;
    fn arcane_set_gold_eater_action_mode(action_mode: i32) -> i32;
    fn arcane_set_gold_eater_visual_highlight_index(reward_index: u32) -> i32;
    fn arcane_set_map_boss_widget_text(text: *const c_char, visible: i32) -> i32;
    fn arcane_hide_map_boss_widget() -> i32;
    fn arcane_sync_minimap_selector_layout_now() -> i32;
    fn arcane_handle_community_quest_window_mouse_message(
        message: u32,
        mouse_x: i32,
        mouse_y: i32,
    ) -> i32;
    fn arcane_handle_community_quest_window_key_message(message: u32, virtual_key: u32) -> i32;
    fn arcane_handle_status_timer_window_key_message(message: u32, virtual_key: u32) -> i32;
    fn arcane_handle_gold_eater_window_key_message(message: u32, virtual_key: u32) -> i32;
    fn arcane_sync_title_favorite_controls() -> i32;
    fn arcane_set_title_favorite_character_id(character_id: i32);
    fn arcane_take_title_favorite_pending_click(title_id: *mut i32, favorite: *mut i32) -> i32;
    fn arcane_set_raid_box_drop_window_visible(visible: i32) -> i32;
    fn arcane_hide_existing_raid_box_drop_window() -> i32;
    fn arcane_clear_raid_box_drop_window_rows() -> i32;
    fn arcane_update_raid_box_drop_window_row(
        row_index: u32,
        item_vnum: u32,
        amount: u32,
        name: *const c_char,
        chance: *const c_char,
        visible: i32,
    ) -> i32;
    fn arcane_handle_raid_box_drop_window_key_message(message: u32, virtual_key: u32) -> i32;
    fn arcane_player_name_draw_hook();
    fn arcane_player_reputation_icon_draw_hook();
    fn arcane_player_role_icon_draw_hook();
    fn arcane_install_nos0577_packet_send_call_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_community_quest_button_create_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_gold_eater_npc_interaction_gate_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_family_reward_fxp_active_state_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_minimap_selector_layout_hook() -> *mut ArcaneJumpHookHandle;
    fn arcane_install_companion_partner_skill_bar_layout_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_companion_pet_skill_bar_layout_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_battle_pass_row_render_tail_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_nscli_capture_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_key_bind_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_space_target_candidate_filter_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_target_apply_block_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_hit_visual_update_guard_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_hit_visual_aux_guard_hook(
        target: *mut c_void,
        overwrite_len: u32,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_hit_visual_callback_kind4_guard_hook(
        target: *mut c_void,
        overwrite_len: u32,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_hit_visual_callback_default_guard_hook(
        target: *mut c_void,
        overwrite_len: u32,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_stale_target_status_guard_hook(
        target: *mut c_void,
        overwrite_len: u32,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_native_ui_member_refresh_guard_hook(
        target: *mut c_void,
        overwrite_len: u32,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_world_player_update_guard_hook(
        target: *mut c_void,
        overwrite_len: u32,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_missing_glyph_guard_hook(
        target: *mut c_void,
        overwrite_len: u32,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_fairy_visual_setup_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_dragon_fairy_solid_render_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_client_connection_close_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_motion_dispatch_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_standard_info_ctor_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_title_window_ctor_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_title_window_refresh_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_sl_info_update_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_sl_info_visibility_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_sync_specialist_build_set_selector_overlays();
    fn arcane_install_quickslot_mount_inventory_gate_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_quickslot_mount_inventory_early_gate_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_quickslot_mount_inventory_qset_guard_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_sp_perfection_limited_card_accept_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_sp_perfection_limited_stone_resolver_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_emote_dispatch_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_wing_pre_resolve_hook(
        target: *mut c_void,
        wing_tail_success: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_wing_display_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_native_assign_ansi_string(
        call_addr: *mut c_void,
        destination: usize,
        delphi_text: *const c_char,
    ) -> i32;
    fn arcane_try_read_player_name_ansi(
        player_object: u32,
        out_name_ptr: *mut *const i8,
        out_byte_length: *mut i32,
    ) -> i32;
    fn arcane_try_read_nameplate_layout(
        layout_pointer: u32,
        out_width: *mut u16,
        out_height: *mut u16,
        out_top: *mut u16,
    ) -> i32;
    fn arcane_try_get_visible_reputation_icon_renderer(
        exe_base: u32,
        renderer_slot_offset: u32,
        out_icon_object: *mut *mut c_void,
        out_image_id_slot: *mut *mut u16,
    ) -> i32;
    fn arcane_try_get_visible_role_icon_renderer(
        exe_base: u32,
        out_icon_object: *mut *mut c_void,
        out_image_id_slot: *mut *mut u16,
    ) -> i32;
    fn arcane_try_read_reputation_icon_tint(exe_base: u32, out_icon_tint: *mut u32) -> i32;
    fn arcane_draw_extra_left_nameplate_icon(
        exe_base: u32,
        icon_object: *mut c_void,
        image_id_slot: *mut u16,
        icon_tint: u32,
        layout_width: u16,
        layout_height: u16,
        override_image_id: u16,
        allow_unscaled_fallback: i32,
    ) -> i32;
    fn arcane_remove_jump_hook(handle: *mut ArcaneJumpHookHandle) -> i32;
    fn arcane_set_specialist_build_set_selector_state(
        active_set: u32,
        second_unlocked: i32,
        transport_id: u64,
    );
}

struct InstalledJumpHook {
    handle: NonNull<ArcaneJumpHookHandle>,
}

impl InstalledJumpHook {
    unsafe fn install_nos0577_packet_send_callsite(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_nos0577_packet_send_call_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing NoS0577 packet-send callsite hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_community_quest_button_create(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_community_quest_button_create_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing community quest button create hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_gold_eater_npc_interaction_gate(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_gold_eater_npc_interaction_gate_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing Fortuna NPC interaction gate at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_family_reward_fxp_active_state(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_family_reward_fxp_active_state_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing FXP family reward active-state hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_minimap_selector_layout() -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_minimap_selector_layout_hook() };
        let handle = NonNull::new(handle)
            .context("failed installing embedded minimap selector layout hook")?;
        Ok(Self { handle })
    }

    unsafe fn install_companion_partner_skill_bar_layout(
        target: *mut c_void,
    ) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_companion_partner_skill_bar_layout_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing companion partner skill-bar layout hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_companion_pet_skill_bar_layout(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_companion_pet_skill_bar_layout_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing companion pet skill-bar layout hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_battle_pass_row_render_tail(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_battle_pass_row_render_tail_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing battle-pass row render tail hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_nscli(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_nscli_capture_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing NScli jump hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_key_bind(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_key_bind_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing key-bind hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_space_target_candidate_filter(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_space_target_candidate_filter_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing space target candidate filter hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_target_apply_block(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_target_apply_block_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing target apply block hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_hit_visual_update_guard(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_hit_visual_update_guard_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing hit visual update guard hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_verified_crash_guard(
        target: *mut c_void,
        overwrite_len: u32,
        installer: CrashGuardInstaller,
    ) -> anyhow::Result<Self> {
        let handle = unsafe { installer(target, overwrite_len) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing verified crash guard at {target:p} length={overwrite_len}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_fairy_visual_setup(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_fairy_visual_setup_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing fairy visual setup hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_dragon_fairy_solid_render(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_dragon_fairy_solid_render_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing dragon fairy solid render hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_client_connection_close(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_client_connection_close_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing client connection-close hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_motion_dispatch(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_motion_dispatch_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing motion dispatch hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_standard_info_ctor(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_standard_info_ctor_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing standard-info ctor hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_title_window_ctor(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_title_window_ctor_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing title-window ctor hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_title_window_refresh(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_title_window_refresh_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing title-window refresh hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_sl_info_update(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_sl_info_update_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing slinfo update hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_sl_info_visibility(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_sl_info_visibility_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing slinfo visibility hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_quickslot_mount_inventory_gate(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_quickslot_mount_inventory_gate_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing quickslot mount-inventory gate hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_quickslot_mount_inventory_early_gate(
        target: *mut c_void,
    ) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_quickslot_mount_inventory_early_gate_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing quickslot mount-inventory early gate hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_quickslot_mount_inventory_qset_guard(
        target: *mut c_void,
    ) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_quickslot_mount_inventory_qset_guard_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing quickslot mount-inventory qset guard hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_sp_perfection_limited_card_accept(
        target: *mut c_void,
    ) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_sp_perfection_limited_card_accept_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing SP perfection limited-card accept hook at {target:p}")
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_sp_perfection_limited_stone_resolver(
        target: *mut c_void,
    ) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_sp_perfection_limited_stone_resolver_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!(
                "failed installing SP perfection limited-card stone resolver hook at {target:p}"
            )
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_emote_dispatch(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_emote_dispatch_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing emote dispatch hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_wing_pre_resolve(
        target: *mut c_void,
        wing_tail_success: *mut c_void,
    ) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_wing_pre_resolve_hook(target, wing_tail_success) };
        let handle = NonNull::new(handle).with_context(|| {
            format!(
                "failed installing wing pre-resolve hook at {target:p} with tail {wing_tail_success:p}"
            )
        })?;
        Ok(Self { handle })
    }

    unsafe fn install_wing_display(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_wing_display_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing wing display hook at {target:p}"))?;
        Ok(Self { handle })
    }
}

impl Drop for InstalledJumpHook {
    fn drop(&mut self) {
        unsafe {
            let _ = arcane_remove_jump_hook(self.handle.as_ptr());
        }
    }
}

unsafe impl Send for InstalledJumpHook {}
unsafe impl Sync for InstalledJumpHook {}

const HOOK_BIT_HIT_TARGET_GUARDS: usize = 0;
const HOOK_BIT_STOCK_NULL_GUARDS: usize = 1;
const HOOK_BIT_TITLE_FAVORITE: usize = 2;
const HOOK_BIT_COMPANION_LAYOUT: usize = 3;
const HOOK_BIT_WING_OVERRIDE: usize = 4;
const HOOK_BIT_QUICKSLOT_INVENTORY: usize = 5;
const HOOK_BIT_ROLE_RENDERING: usize = 6;

#[derive(Default)]
struct HookInstallTransaction {
    hooks: Vec<InstalledJumpHook>,
    bits: Vec<usize>,
}

impl HookInstallTransaction {
    fn new() -> Self {
        Self::default()
    }

    unsafe fn install(
        &mut self,
        client: &VerifiedClient,
        symbol: &str,
        installer: CrashGuardInstaller,
        bit: usize,
    ) -> anyhow::Result<()> {
        let (target, contract) = client.verify_hook_contract(symbol)?;
        unsafe { self.install_at(target as *mut c_void, &contract, installer, bit) }
            .with_context(|| format!("failed installing verified hook contract {symbol}"))
    }

    unsafe fn install_at(
        &mut self,
        target: *mut c_void,
        contract: &HookContract,
        installer: CrashGuardInstaller,
        bit: usize,
    ) -> anyhow::Result<()> {
        anyhow::ensure!(!target.is_null(), "hook transaction target is null");
        anyhow::ensure!(
            contract.overwrite_len as usize == contract.expected_bytes.len(),
            "hook transaction contract length mismatch: bytes={} overwrite_len={}",
            contract.expected_bytes.len(),
            contract.overwrite_len
        );
        let actual = unsafe {
            std::slice::from_raw_parts(target.cast::<u8>(), contract.expected_bytes.len())
        };
        anyhow::ensure!(
            actual == contract.expected_bytes,
            "hook transaction byte mismatch at {target:p}: expected {}, got {}",
            hex::encode_upper(&contract.expected_bytes),
            hex::encode_upper(actual)
        );
        let hook = unsafe {
            InstalledJumpHook::install_verified_crash_guard(
                target,
                contract.overwrite_len,
                installer,
            )
        }?;
        self.add(hook, bit);
        Ok(())
    }

    fn add(&mut self, hook: InstalledJumpHook, bit: usize) {
        self.hooks.push(hook);
        if !self.bits.contains(&bit) {
            self.bits.push(bit);
        }
    }

    fn commit(mut self) -> InstalledHookGroup {
        for &bit in &self.bits {
            crash_report::set_hook_active(bit, true);
        }
        InstalledHookGroup {
            hooks: std::mem::take(&mut self.hooks),
            bits: std::mem::take(&mut self.bits),
        }
    }
}

impl Drop for HookInstallTransaction {
    fn drop(&mut self) {
        while let Some(hook) = self.hooks.pop() {
            drop(hook);
        }
    }
}

fn install_optional_hook_group<F>(label: &str, install: F) -> InstalledHookGroup
where
    F: FnOnce(&mut HookInstallTransaction) -> anyhow::Result<()>,
{
    let mut transaction = HookInstallTransaction::new();
    match install(&mut transaction) {
        Ok(()) => transaction.commit(),
        Err(error) => {
            log::warn!("{label} unavailable; rolled back this group and continuing: {error:#}");
            InstalledHookGroup::default()
        }
    }
}

#[derive(Default)]
struct InstalledHookGroup {
    hooks: Vec<InstalledJumpHook>,
    bits: Vec<usize>,
}

impl Drop for InstalledHookGroup {
    fn drop(&mut self) {
        while let Some(hook) = self.hooks.pop() {
            drop(hook);
        }
        for &bit in &self.bits {
            crash_report::set_hook_active(bit, false);
        }
    }
}

#[derive(Default)]
struct InstalledTrampolineGroup {
    hooks: Vec<InstalledTrampoline>,
    bits: Vec<usize>,
}

impl InstalledTrampolineGroup {
    fn activate(hooks: Vec<InstalledTrampoline>, bits: impl IntoIterator<Item = usize>) -> Self {
        let mut unique = Vec::new();
        for bit in bits {
            if !unique.contains(&bit) {
                crash_report::set_hook_active(bit, true);
                unique.push(bit);
            }
        }
        Self {
            hooks,
            bits: unique,
        }
    }
}

impl Drop for InstalledTrampolineGroup {
    fn drop(&mut self) {
        while let Some(hook) = self.hooks.pop() {
            drop(hook);
        }
        for &bit in &self.bits {
            crash_report::set_hook_active(bit, false);
        }
    }
}

fn player_reputation_icon_draw_setup_hooks() -> [(&'static str, *const c_void, u32); 3] {
    [
        (
            "PlayerReputationIconDrawSetupThree",
            arcane_player_reputation_icon_draw_hook as *const c_void,
            PLAYER_REPUTATION_ICON_DRAW_HOOK_LEN,
        ),
        (
            "PlayerReputationIconDrawSetupTwo",
            arcane_player_reputation_icon_draw_hook as *const c_void,
            PLAYER_REPUTATION_ICON_DRAW_HOOK_LEN,
        ),
        (
            "PlayerReputationIconDrawSetupOne",
            arcane_player_reputation_icon_draw_hook as *const c_void,
            PLAYER_REPUTATION_ICON_DRAW_HOOK_LEN,
        ),
    ]
}

struct NativeHooks {
    _packet_send: Option<InstalledTrampoline>,
    _packet_recv: Option<InstalledTrampoline>,
    _client_connection_close: Option<InstalledJumpHook>,
    _battle_pass_render: Option<InstalledJumpHook>,
    _role_rendering_hooks: InstalledTrampolineGroup,
    _nscli_capture: Option<InstalledJumpHook>,
    _key_bind: Option<InstalledJumpHook>,
    _key_bind_release: Option<InstalledJumpHook>,
    _space_target_candidate_filter: Option<InstalledJumpHook>,
    _target_apply_block: Option<InstalledJumpHook>,
    _hit_visual_update_guard: Option<InstalledJumpHook>,
    _crash_guards: InstalledHookGroup,
    _stock_null_guards: InstalledHookGroup,
    _fairy_visual_setup: Option<InstalledJumpHook>,
    _dragon_fairy_solid_render: Option<InstalledJumpHook>,
    _motion_dispatch: Vec<InstalledJumpHook>,
    _standard_info_ctor: Option<InstalledJumpHook>,
    _title_favorite_hooks: InstalledHookGroup,
    _sl_info_update: Option<InstalledJumpHook>,
    _sl_info_visibility: Option<InstalledJumpHook>,
    _motion_skill_event: Option<InstalledJumpHook>,
    _quickslot_inventory_hooks: InstalledHookGroup,
    _sp_perfection_limited_card_accept: Option<InstalledJumpHook>,
    _sp_perfection_limited_stone_resolver: Option<InstalledJumpHook>,
    _crafting_sp_card_drop_gate: Option<InstalledExactCodePatch>,
    _custom_emote_dispatch: Option<InstalledJumpHook>,
    _wing_hooks: InstalledHookGroup,
    _window_message_filter: Option<WindowMessageFilter>,
    _community_quest_button: Option<InstalledJumpHook>,
    _minimap_selector_layout: Option<InstalledJumpHook>,
    _companion_skill_bar_layout: InstalledHookGroup,
    _gold_eater_npc_interaction_gate: Option<InstalledJumpHook>,
    _family_reward_fxp_active_state: Option<InstalledJumpHook>,
}

unsafe impl Send for NativeHooks {}
unsafe impl Sync for NativeHooks {}

struct InstalledExactCodePatch {
    address: usize,
    original: Option<Vec<u8>>,
}

impl InstalledExactCodePatch {
    unsafe fn install(
        address: usize,
        expected: &[u8],
        replacement: &[u8],
    ) -> anyhow::Result<Self> {
        anyhow::ensure!(address != 0, "code patch target is null");
        anyhow::ensure!(
            !expected.is_empty() && expected.len() == replacement.len(),
            "code patch at 0x{address:08X} has incompatible byte contracts"
        );
        let current = unsafe { std::slice::from_raw_parts(address as *const u8, expected.len()) };
        if current == replacement {
            return Ok(Self {
                address,
                original: None,
            });
        }
        anyhow::ensure!(
            current == expected,
            "code patch at 0x{address:08X} expected {expected:02X?}, found {current:02X?}"
        );

        unsafe { write_exact_code_patch(address, replacement) }?;
        Ok(Self {
            address,
            original: Some(expected.to_vec()),
        })
    }
}

impl Drop for InstalledExactCodePatch {
    fn drop(&mut self) {
        if let Some(original) = self.original.as_deref() {
            let _ = unsafe { write_exact_code_patch(self.address, original) };
        }
    }
}

unsafe impl Send for InstalledExactCodePatch {}
unsafe impl Sync for InstalledExactCodePatch {}

unsafe fn write_exact_code_patch(address: usize, bytes: &[u8]) -> anyhow::Result<()> {
    let mut old_protect = 0;
    if unsafe {
        VirtualProtect(
            address as *const _,
            bytes.len(),
            PAGE_EXECUTE_READWRITE,
            &mut old_protect,
        )
    } == 0
    {
        let error = std::io::Error::last_os_error();
        anyhow::bail!("VirtualProtect code target 0x{address:08X} failed: {error}");
    }

    unsafe {
        std::ptr::copy_nonoverlapping(bytes.as_ptr(), address as *mut u8, bytes.len());
    }
    let readback = unsafe { std::slice::from_raw_parts(address as *const u8, bytes.len()) };
    let write_result = if readback == bytes {
        Ok(())
    } else {
        anyhow::bail!(
            "code patch at 0x{address:08X} readback expected {bytes:02X?}, found {readback:02X?}"
        )
    };

    let _ = unsafe { FlushInstructionCache(GetCurrentProcess(), address as *const _, bytes.len()) };
    let mut restore_protect = 0;
    if unsafe {
        VirtualProtect(
            address as *const _,
            bytes.len(),
            old_protect,
            &mut restore_protect,
        )
    } == 0
    {
        let error = std::io::Error::last_os_error();
        anyhow::bail!("restoring code target protection at 0x{address:08X} failed: {error}");
    }

    write_result
}

#[repr(C)]
struct RawTList<T> {
    vtable: u32,
    items: *const T,
    length: u32,
    capacity: u32,
}

#[repr(C)]
struct RawNscliEntry {
    vnum: i32,
    value: *const c_char,
}

type RawNscliList = RawTList<*const RawNscliEntry>;

#[derive(Default)]
struct ArcaneHost {
    state: Mutex<HostState>,
    bootstrap_prepare_lock: ParkingMutex<()>,
}

#[derive(Clone)]
struct BootstrapState {
    bootstrap_log_path: PathBuf,
    config: SdkConfig,
    verified_client: Arc<VerifiedClient>,
    services: ServiceRegistry,
    packet_subscriptions: Vec<(PacketDirection, String)>,
    standard_info_constructor_patch_applied: bool,
}

#[derive(Default)]
struct HostState {
    module_handle: usize,
    runtime_handle: Option<SdkRuntimeHandle>,
    runtime_runner: Option<SdkRuntimeRunner>,
    pending_events: VecDeque<QueuedEvent>,
    process_attach_seen: bool,
    runtime_enabled: Option<bool>,
    runtime_started: bool,
    runtime_ready_sent: bool,
    free_phase_complete: bool,
    bootstrap: Option<BootstrapState>,
    crash_reporter: Option<crash_report::CrashReporterRuntime>,
    nscli_catalog: Option<NscliCatalog>,
    transport_hooks: Option<InstalledTransportHooks>,
    nos0577_send_hooks: Vec<InstalledJumpHook>,
    community_quest_button_hook: Option<InstalledJumpHook>,
    native_hooks: Option<NativeHooks>,
    motion_client: Option<MotionEmoteClient>,
    motion_dispatcher: Option<MotionEmoteDispatcher>,
    last_custom_keybind: Option<(u16, u8, Instant)>,
    battle_pass_templates: Option<BattlePassTemplateCatalog>,
    battle_pass_assign_ansi: Option<usize>,
    role_display_catalog: Option<RoleDisplayCatalog>,
    wing_display_catalog: Option<WingDisplayCatalog>,
}

#[derive(Default)]
struct WindowMessageFilterState {
    alt_hotkey_mask: [AtomicU64; 4],
    active_syskey: AtomicU32,
    hook_handle: AtomicUsize,
    hook_thread_id: AtomicU32,
}

impl WindowMessageFilterState {
    fn clear_alt_hotkeys(&self) {
        for word in &self.alt_hotkey_mask {
            word.store(0, Ordering::Relaxed);
        }
    }

    fn add_alt_hotkey(&self, key_code: u16) -> bool {
        if key_code >= 256 {
            return false;
        }

        let word = (key_code / 64) as usize;
        let bit = 1u64 << (key_code % 64);
        self.alt_hotkey_mask[word].fetch_or(bit, Ordering::Relaxed);
        true
    }

    fn has_alt_hotkey(&self, key_code: u16) -> bool {
        if key_code >= 256 {
            return false;
        }

        let word = (key_code / 64) as usize;
        let bit = 1u64 << (key_code % 64);
        (self.alt_hotkey_mask[word].load(Ordering::Relaxed) & bit) != 0
    }
}

struct WindowMessageFilter {
    hook_handle: usize,
}

impl Drop for WindowMessageFilter {
    fn drop(&mut self) {
        WINDOW_MESSAGE_FILTER.clear_alt_hotkeys();
        WINDOW_MESSAGE_FILTER
            .active_syskey
            .store(0, Ordering::Relaxed);
        WINDOW_MESSAGE_FILTER
            .hook_handle
            .store(0, Ordering::Relaxed);
        WINDOW_MESSAGE_FILTER
            .hook_thread_id
            .store(0, Ordering::Relaxed);
        if self.hook_handle != 0 {
            unsafe {
                UnhookWindowsHookEx(self.hook_handle as _);
            }
        }
    }
}

#[derive(Clone)]
enum QueuedEvent {
    Lifecycle(LifecycleEvent),
    Packet(PacketDirection, String),
    Hook(String),
}

impl Default for QueuedEvent {
    fn default() -> Self {
        Self::Lifecycle(LifecycleEvent::RuntimeStarted)
    }
}

fn apply_native_ui_commits(bits: u64) {
    if (bits & UI_COMMIT_CLOSE_TRANSITIONS) != 0 {
        // The stock client can destroy its widget tree before our posted UI-thread close commit
        // is drained. Invalidate every cached native lease first so close handlers only clear
        // SDK state instead of writing through a recycled widget allocation. The latter was
        // observed corrupting TNTItemList entries and failing later in FastMM FreeMem.
        commit_pending_native_generation_invalidation();
        COMMUNITY_QUEST_NATIVE_RUNTIME.commit_close();
        STATUS_TIMER_NATIVE_RUNTIME.commit_close();
        TITLE_FAVORITE_NATIVE_RUNTIME.commit_close();
        GOLD_EATER_NATIVE_RUNTIME.commit_close();
        MAP_BOSS_WIDGET_NATIVE_RUNTIME.commit_ui();
        RAID_BOX_DROP_NATIVE_RUNTIME.commit_close();
        return;
    }

    HOST.apply_deferred_standard_info_patch();
    if (bits & UI_COMMIT_COMMUNITY) != 0 {
        COMMUNITY_QUEST_NATIVE_RUNTIME.commit_ui();
    }
    if (bits & UI_COMMIT_STATUS_TIMER) != 0 {
        STATUS_TIMER_NATIVE_RUNTIME.commit_ui();
    }
    if (bits & UI_COMMIT_MAP_BOSS) != 0 {
        MAP_BOSS_WIDGET_NATIVE_RUNTIME.commit_ui();
    }
    if (bits & UI_COMMIT_MINIMAP) != 0 {
        unsafe {
            let _ = arcane_sync_minimap_selector_layout_now();
        }
    }
    if (bits & UI_COMMIT_SPECIALIST) != 0 {
        SPECIALIST_BUILD_SET_NATIVE_RUNTIME.commit_ui();
        unsafe {
            arcane_sync_specialist_build_set_selector_overlays();
        }
    }
    if (bits & UI_COMMIT_TITLE_FAVORITE) != 0 {
        TITLE_FAVORITE_NATIVE_RUNTIME.poll_sync();
    }
    if (bits & UI_COMMIT_COMPANION) != 0 {
        COMPANION_SKILL_BAR_LAYOUT_RUNTIME.poll_settle_sync();
        ANCELLOAN_SKILL_BAR_HIDE_RUNTIME.poll_sync();
        PARTNER_AUTO_SKILL_CONFIG_RUNTIME.poll_flush();
    }
    if (bits & UI_COMMIT_GOLD_EATER) != 0 {
        GOLD_EATER_NATIVE_RUNTIME.commit_ui();
    }
    if (bits & UI_COMMIT_RAID_BOX) != 0 {
        let _ = RAID_BOX_DROP_NATIVE_RUNTIME.render();
    }
    commit_pending_native_generation_invalidation();
}

unsafe extern "system" fn arcane_thread_message_filter(
    code: i32,
    w_param: usize,
    l_param: isize,
) -> isize {
    if code >= 0 && l_param != 0 {
        if claim_native_ui_housekeeping_at(&NATIVE_UI_LAST_HOUSEKEEPING_MS, sdk_monotonic_millis())
        {
            NATIVE_UI_COMMITS.request(
                UI_COMMIT_COMMUNITY
                    | UI_COMMIT_STATUS_TIMER
                    | UI_COMMIT_SPECIALIST
                    | UI_COMMIT_TITLE_FAVORITE
                    | UI_COMMIT_COMPANION
                    | UI_COMMIT_GOLD_EATER,
            );
            unsafe {
                let _ = arcane_sync_upgrade_booster_ui_now();
            }
        }
        let thread_id = unsafe { GetCurrentThreadId() };
        apply_native_ui_commits(NATIVE_UI_COMMITS.take_for_thread(thread_id));
        let message = unsafe { &mut *(l_param as *mut MSG) };
        match message.message {
            WM_SYSKEYDOWN => {
                let key_code = message.wParam as u16;
                if WINDOW_MESSAGE_FILTER.has_alt_hotkey(key_code) {
                    WINDOW_MESSAGE_FILTER
                        .active_syskey
                        .store(key_code as u32, Ordering::Relaxed);
                }
            }
            WM_SYSKEYUP => {
                let key_code = message.wParam as u16;
                if WINDOW_MESSAGE_FILTER.active_syskey.load(Ordering::Relaxed) == key_code as u32 {
                    WINDOW_MESSAGE_FILTER
                        .active_syskey
                        .store(0, Ordering::Relaxed);
                }
            }
            WM_SYSCHAR | WM_SYSDEADCHAR => {
                if WINDOW_MESSAGE_FILTER.active_syskey.load(Ordering::Relaxed) != 0 {
                    message.message = WM_NULL;
                    message.wParam = 0;
                    message.lParam = 0;
                }
            }
            WM_KEYDOWN => {
                let mut handled = unsafe {
                    arcane_handle_community_quest_window_key_message(
                        message.message,
                        message.wParam as u32,
                    )
                };
                if handled == 0 {
                    handled = unsafe {
                        arcane_handle_status_timer_window_key_message(
                            message.message,
                            message.wParam as u32,
                        )
                    };
                }
                if handled == 0 {
                    handled = unsafe {
                        arcane_handle_gold_eater_window_key_message(
                            message.message,
                            message.wParam as u32,
                        )
                    };
                }
                if handled == 0 {
                    handled = unsafe {
                        arcane_handle_raid_box_drop_window_key_message(
                            message.message,
                            message.wParam as u32,
                        )
                    };
                }
                // TEMP trigger (window-first iteration): F8 toggles the raid box drop
                // window with the last received rbxdrop rows, or test rows if none yet.
                // Replaced by the inventory right-click hook once that is RE'd.
                if handled == 0 && message.wParam as u32 == 0x77 {
                    RAID_BOX_DROP_NATIVE_RUNTIME.toggle_test();
                    handled = 1;
                }
                if handled != 0 {
                    message.message = WM_NULL;
                    message.wParam = 0;
                    message.lParam = 0;
                }
            }
            WM_LBUTTONDOWN | WM_LBUTTONUP | WM_RBUTTONDOWN | WM_RBUTTONUP | WM_MOUSEMOVE => {
                let packed = message.lParam as u32;
                let mouse_x = (packed as u16 as i16) as i32;
                let mouse_y = ((packed >> 16) as u16 as i16) as i32;
                let handled = unsafe {
                    arcane_handle_community_quest_window_mouse_message(
                        message.message,
                        mouse_x,
                        mouse_y,
                    )
                };
                if handled != 0 {
                    message.message = WM_NULL;
                    message.wParam = 0;
                    message.lParam = 0;
                }
            }
            _ => {}
        }
    }

    unsafe {
        CallNextHookEx(
            WINDOW_MESSAGE_FILTER.hook_handle.load(Ordering::Relaxed) as _,
            code,
            w_param,
            l_param,
        )
    }
}

fn install_window_message_filter(
    motion_dispatcher: Option<&MotionEmoteDispatcher>,
    force_install: bool,
) -> anyhow::Result<Option<WindowMessageFilter>> {
    WINDOW_MESSAGE_FILTER.clear_alt_hotkeys();
    let mut has_alt_hotkey = false;
    if let Some(dispatcher) = motion_dispatcher {
        for binding in dispatcher.hotkeys() {
            if (binding.modifier & 0x02) != 0 {
                has_alt_hotkey |= WINDOW_MESSAGE_FILTER.add_alt_hotkey(binding.key_code);
            }
        }
    }

    if !has_alt_hotkey && !force_install {
        return Ok(None);
    }

    let thread_id = unsafe { GetCurrentThreadId() };
    anyhow::ensure!(
        thread_id != 0,
        "failed resolving current UI thread for alt-hotkey filter"
    );
    crash_report::set_ui_thread_id(thread_id);
    NATIVE_UI_COMMITS.capture_ui_thread(thread_id);
    let screen_generation = NATIVE_SCREEN_GENERATION.load(Ordering::Acquire);
    let world_generation = NATIVE_WORLD_GENERATION.load(Ordering::Acquire);
    crash_report::set_generations(screen_generation, world_generation);
    unsafe {
        arcane_native_safety_set_context(thread_id, screen_generation, world_generation);
    }
    let hook_handle = unsafe {
        SetWindowsHookExW(
            WH_GETMESSAGE,
            Some(arcane_thread_message_filter),
            std::ptr::null_mut(),
            thread_id,
        )
    };
    anyhow::ensure!(
        !hook_handle.is_null(),
        "failed installing thread message filter for alt-hotkey"
    );

    WINDOW_MESSAGE_FILTER
        .active_syskey
        .store(0, Ordering::Relaxed);
    WINDOW_MESSAGE_FILTER
        .hook_handle
        .store(hook_handle as usize, Ordering::Relaxed);
    WINDOW_MESSAGE_FILTER
        .hook_thread_id
        .store(thread_id, Ordering::Relaxed);

    Ok(Some(WindowMessageFilter {
        hook_handle: hook_handle as usize,
    }))
}

impl ArcaneHost {
    fn process_attach(&self, module_handle: usize) {
        let mut state = self.state.lock().expect("host mutex poisoned");
        state.module_handle = module_handle;
        if state.runtime_enabled.is_none() {
            state.runtime_enabled = Some(should_enable_runtime_for_current_process());
        }
        if !state.process_attach_seen {
            state.process_attach_seen = true;
            state.pending_events.push_back(QueuedEvent::Lifecycle(
                LifecycleEvent::ProcessAttached { module_handle },
            ));
        }
    }

    fn on_show_nostale_splash(&self) {
        if !self.runtime_enabled() {
            return;
        }
        if let Err(error) = self.prepare_show_phase() {
            self.log_phase_error("show phase failed", &error);
            return;
        }
        self.enqueue_or_buffer(QueuedEvent::Lifecycle(LifecycleEvent::ShowNostaleSplash));
        if let Err(error) = self.complete_free_phase() {
            self.log_phase_error("show phase custom hook completion failed", &error);
            return;
        }
        self.enqueue_runtime_ready_if_possible();
    }

    fn on_free_nostale_splash(&self) {
        if !self.runtime_enabled() {
            return;
        }
        if let Err(error) = self.complete_free_phase() {
            self.log_phase_error("free phase failed", &error);
            return;
        }
        self.apply_post_init_fps_unlock();
        self.enqueue_or_buffer(QueuedEvent::Lifecycle(LifecycleEvent::FreeNostaleSplash));
        self.enqueue_runtime_ready_if_possible();
    }

    fn forward_packet(&self, direction: PacketDirection, raw: String) {
        if let Some(handle) = EVENT_RUNTIME.handle() {
            let _ = handle.enqueue_packet(direction, raw);
            return;
        }

        self.enqueue_or_buffer(QueuedEvent::Packet(direction, raw));
    }

    fn rewrite_nos0577_attestation(&self, raw: &str) -> Option<String> {
        let client_hash = self.nos0577_client_hash()?;
        rewrite_nos0577_raw_packet(raw, "high-level", &client_hash)
    }

    fn nos0577_client_hash(&self) -> Option<String> {
        let state = self.state.lock().expect("host mutex poisoned");
        let hash = state
            .bootstrap
            .as_ref()?
            .verified_client
            .manifest()
            .fingerprint
            .sha256
            .trim();
        if hash.is_empty() {
            return None;
        }

        Some(hash.to_ascii_lowercase())
    }

    fn forward_hook(&self, name: String) {
        if let Some(handle) = EVENT_RUNTIME.handle() {
            let _ = handle.enqueue_event(SdkEvent::HookTriggered { name });
            return;
        }

        self.enqueue_or_buffer(QueuedEvent::Hook(name));
    }

    fn handle_key_bind(&self, key_code: u16, modifier: u8) -> bool {
        let event = KeyBindEvent { key_code, modifier };
        let (runtime_handle, dispatcher) = {
            let mut state = self.state.lock().expect("host mutex poisoned");
            if !state.runtime_started {
                return false;
            }

            let Some(dispatcher) = state.motion_dispatcher.clone() else {
                return false;
            };

            if !dispatcher.matches_key_bind(event) {
                return false;
            }

            let now = Instant::now();
            if let Some((last_key, last_modifier, last_when)) = state.last_custom_keybind {
                if last_key == key_code
                    && last_modifier == modifier
                    && now.duration_since(last_when) < Duration::from_millis(250)
                {
                    return true;
                }
            }

            state.last_custom_keybind = Some((key_code, modifier, now));
            (state.runtime_handle.clone(), dispatcher)
        };

        if let Some(handle) = runtime_handle {
            let _ = handle.enqueue_key_bind(key_code, modifier);
        }

        dispatcher.try_handle_key_bind(event)
    }

    fn capture_nscli_list(&self, list: *mut c_void) {
        let catalog = {
            let state = self.state.lock().expect("host mutex poisoned");
            state.nscli_catalog.clone()
        };

        if let Some(catalog) = catalog {
            unsafe { populate_nscli_catalog(&catalog, list as *const RawNscliList) };
        }
    }

    fn enqueue_or_buffer(&self, event: QueuedEvent) {
        let handle = {
            let mut state = self.state.lock().expect("host mutex poisoned");
            if state.runtime_started {
                state.runtime_handle.clone()
            } else {
                state.pending_events.push_back(event.clone());
                None
            }
        };

        if let Some(handle) = handle {
            let _ = dispatch_event(&handle, event);
        }
    }

    fn enqueue_runtime_ready_if_possible(&self) {
        let (handle, bootstrap_log_path) = {
            let mut state = self.state.lock().expect("host mutex poisoned");
            if !state.runtime_started || !state.free_phase_complete || state.runtime_ready_sent {
                return;
            }
            state.runtime_ready_sent = true;
            (
                state.runtime_handle.clone(),
                state
                    .bootstrap
                    .as_ref()
                    .map(|bootstrap| bootstrap.bootstrap_log_path.clone()),
            )
        };

        if let Some(handle) = handle {
            let _ = handle.enqueue_lifecycle(LifecycleEvent::RuntimeReady);
        }
        if let Some(path) = bootstrap_log_path {
            bootstrap_log!(&path, "runtime ready signaled");
        }
    }

    fn prepare_show_phase(&self) -> anyhow::Result<()> {
        let _prepare_guard = self.bootstrap_prepare_lock.lock();
        let (module_handle, needs_crash_reporter) = {
            let state = self.state.lock().expect("host mutex poisoned");
            if state.bootstrap.is_some() {
                return Ok(());
            }
            (state.module_handle, state.crash_reporter.is_none())
        };

        anyhow::ensure!(
            module_handle != 0,
            "module handle is null during show phase"
        );

        let module_dir = module_directory(module_handle)?;
        let bootstrap_log_path = module_dir.join("arcane-sdk.bootstrap.log");
        bootstrap_log!(&bootstrap_log_path, "show phase begin");
        if needs_crash_reporter {
            let crash_reporter =
                crash_report::CrashReporterRuntime::install(module_handle, &module_dir);
            let capabilities = crash_reporter.capabilities();
            bootstrap_log!(
                &bootstrap_log_path,
                &format!(
                    "crash capture installed text={} minidump={}",
                    capabilities.text_enabled(),
                    capabilities.dump_enabled()
                ),
            );
            if !capabilities.text_enabled() {
                log::warn!("Crash text capture is unavailable; SDK startup continues");
            } else if !capabilities.dump_enabled() {
                log::warn!(
                    "Crash reporter helper is unavailable; SDK startup continues with text-only capture"
                );
            }
            let mut state = self.state.lock().expect("host mutex poisoned");
            if state.crash_reporter.is_none() {
                state.crash_reporter = Some(crash_reporter);
            }
        }
        connect_client_lifetime_pipe_from_env(&bootstrap_log_path);

        bootstrap_log!(&bootstrap_log_path, "loading embedded sdk config");
        let mut embedded_sdk_config = decode_embedded_utf8_blob(EMBEDDED_SDK_CONFIG)?;
        let mut config = SdkConfig::from_toml_str(&embedded_sdk_config)?;
        embedded_sdk_config.zeroize();
        if let Ok(executable_name) = std::env::var("ARCANE_CLIENT_EXECUTABLE_NAME") {
            let executable_name = executable_name.trim();
            if !executable_name.is_empty() {
                config.client.expected_executable_name = executable_name.to_owned();
            }
        }
        config.logging.path = resolve_module_relative_path(&module_dir, &config.logging.path);
        logging::init(&config.logging.path, &config.logging.level)?;
        bootstrap_log!(
            &bootstrap_log_path,
            &format!("logger initialized at {}", config.logging.path.display()),
        );

        // panic = "abort" + console_enabled=false means an unhandled panic in any hook
        // kills the client with no WER dump and no log line (the default hook only writes
        // stderr, which is discarded). Install a hook that records the panic location +
        // payload so otherwise-silent random crashes name themselves. location() is
        // embedded by the compiler and survives strip = "symbols". We write through a
        // dedicated file handle (not the shared logger mutex, which may be held by the
        // thread that is panicking) and flush before returning -> abort.
        {
            let panic_log_path = module_dir.join("arcane-sdk.panic.log");
            let default_hook = panic::take_hook();
            panic::set_hook(Box::new(move |info| {
                let location = info
                    .location()
                    .map(|l| format!("{}:{}:{}", l.file(), l.line(), l.column()))
                    .unwrap_or_else(|| "<unknown location>".to_owned());
                let payload = info
                    .payload()
                    .downcast_ref::<&str>()
                    .copied()
                    .or_else(|| info.payload().downcast_ref::<String>().map(String::as_str))
                    .unwrap_or("<non-string panic payload>");
                let thread = thread::current();
                let thread_name = thread.name().unwrap_or("<unnamed>");
                let line =
                    format!("[PANIC] thread '{thread_name}' panicked at {location}: {payload}\n");
                if let Ok(mut file) = std::fs::OpenOptions::new()
                    .create(true)
                    .append(true)
                    .open(&panic_log_path)
                {
                    use std::io::Write as _;
                    let _ = file.write_all(line.as_bytes());
                    let _ = file.flush();
                }
                log::error!("{}", line.trim_end());
                default_hook(info);
            }));
        }

        let loaded_manifest = load_manifest(&module_dir, config.client.manifest_path.clone())?;
        config.client.manifest_path = loaded_manifest.path.clone();
        bootstrap_log!(
            &bootstrap_log_path,
            &format!("manifest source={}", loaded_manifest.source),
        );
        bootstrap_log!(
            &bootstrap_log_path,
            &format!("target module={}", config.client.expected_executable_name),
        );

        let verified_client = Arc::new(
            ClientBindings::new(loaded_manifest.manifest)
                .verify_loaded_module(Some(&config.client.expected_executable_name))
                .context("client executable does not match the configured manifest")?,
        );
        bootstrap_log!(
            &bootstrap_log_path,
            &format!(
                "client manifest verified path={} base=0x{:08X}",
                verified_client.executable().path.display(),
                verified_client.executable().base_address,
            ),
        );
        crash_report::set_client_image(
            verified_client.executable().base_address,
            verified_client.executable().image_size,
        );
        NATIVE_SCREEN_GENERATION.store(0, Ordering::Release);
        NATIVE_WORLD_GENERATION.store(0, Ordering::Release);
        NATIVE_PENDING_GENERATION_INVALIDATION.store(0, Ordering::Release);
        crash_report::set_generations(0, 0);
        crash_report::clear_hook_activity();
        let executable_hash =
            decode_sha256(&verified_client.executable().sha256).unwrap_or([0; 32]);
        let sdk_hash = module_file_path(module_handle)
            .and_then(|path| sha256_file(&path))
            .unwrap_or([0; 32]);
        crash_report::set_release_hashes(executable_hash, sdk_hash);

        LayoutValidator::new(verified_client.manifest())
            .validate_ported_core_layouts()
            .context("ported layout validation failed")?;

        if config.features.ui.enabled {
            let installed = unsafe { arcane_install_upgrade_booster_ui() } != 0;
            let message = if installed {
                "show phase upgrade booster UI hook installed"
            } else {
                "show phase upgrade booster UI hook unavailable"
            };
            bootstrap_log!(&bootstrap_log_path, message);
            if installed {
                log::info!("{message}");
            } else {
                log::warn!("{message}");
            }
        }

        let nos0577_send_hooks = install_nos0577_send_callsite_hooks(verified_client.as_ref())?;
        bootstrap_log!(
            &bootstrap_log_path,
            &format!(
                "show phase NoS0577 packet-send callsite hooks installed={}",
                nos0577_send_hooks.len()
            ),
        );

        let transport_hooks = install_transport_hooks(verified_client.as_ref())?;
        let community_quest_button_hook = if config.features.community_quests.enabled
            || config.features.ui.enabled
        {
            match install_community_quest_button_hook(verified_client.as_ref()) {
                Ok(hook) => {
                    bootstrap_log!(
                        &bootstrap_log_path,
                        "show phase bottom button hook installed",
                    );
                    Some(hook)
                }
                Err(error) => {
                    bootstrap_log!(
                        &bootstrap_log_path,
                        &format!(
                            "show phase community quest bottom button hook unavailable: {error:#}"
                        ),
                    );
                    log::warn!("Bottom button hook unavailable: {error:#}");
                    None
                }
            }
        } else {
            None
        };

        if config.features.ui.enabled {
            let self_visibility_label =
                SelfServerVisibilityLabelBindings::new(verified_client.clone());
            if let Some(result) = self_visibility_label.patch_bottom_label_clear_branch() {
                let message = format!(
                    "show phase self server visibility bottom label patch patched={} already_patched={}",
                    result.patched_count, result.already_patched_count
                );
                bootstrap_log!(&bootstrap_log_path, &message);
                log::info!("{message}");
            } else {
                let message = "show phase self server visibility bottom label patch failed: missing symbol, signature mismatch, or code already differs";
                bootstrap_log!(&bootstrap_log_path, message);
                log::warn!("{message}");
            }

            let character_creation = CharacterCreationBindings::new(verified_client.clone());
            if let Some(result) = character_creation.patch_level_badge_literals_to_56() {
                let message = format!(
                    "show phase character creation badge literals forced to Lv.56 patched={} already_patched={}",
                    result.patched_count, result.already_patched_count
                );
                bootstrap_log!(&bootstrap_log_path, &message);
                log::info!("{message}");
            } else {
                bootstrap_log!(
                    &bootstrap_log_path,
                    "show phase character creation badge literal patch pending manifest symbols or literal mismatch",
                );
            }

            if let Some(result) = character_creation.patch_creation_requirements_to_56() {
                let message = format!(
                    "show phase character creation requirements forced to Lv.56 patched={} already_patched={}",
                    result.patched_count, result.already_patched_count
                );
                bootstrap_log!(&bootstrap_log_path, &message);
                log::info!("{message}");
            } else {
                bootstrap_log!(
                    &bootstrap_log_path,
                    "show phase character creation requirement patch pending signature mismatch",
                );
            }

            if let Some(result) = character_creation.patch_special_class_button_unlocked() {
                let message = format!(
                    "show phase character creation special class button unlocked patched={} already_patched={}",
                    result.patched_count, result.already_patched_count
                );
                bootstrap_log!(&bootstrap_log_path, &message);
                log::info!("{message}");
            } else {
                bootstrap_log!(
                    &bootstrap_log_path,
                    "show phase character creation special class button unlock patch pending signature mismatch",
                );
            }

            match character_creation.patch_martial_artist_delete_warning_bypass() {
                Some(true) => {
                    let message = "show phase Martial Artist delete warning bypass patch applied";
                    bootstrap_log!(&bootstrap_log_path, message);
                    log::info!("{message}");
                }
                Some(false) => {
                    let message = "show phase Martial Artist delete warning bypass already applied";
                    bootstrap_log!(&bootstrap_log_path, message);
                    log::info!("{message}");
                }
                None => {
                    bootstrap_log!(
                        &bootstrap_log_path,
                        "show phase Martial Artist delete warning bypass pending manifest symbol or branch mismatch",
                    );
                }
            }

            let ftpt_gauge = FtptGaugeBindings::new(verified_client.clone());
            FTPT_GAUGE_TEXT_RUNTIME.replace(verified_client.clone());
            FTPT_TYPE2_MAX_LITERAL.set_max(100);
            FTPT_GAUGE_TEXT_RUNTIME.patch_client_static_max_suffixes(100);
            if let Some(result) =
                ftpt_gauge.patch_holy_style_dynamic_max(FTPT_TYPE2_MAX_LITERAL.address())
            {
                let message = format!(
                    "show phase ftpt Holy-style gauge dynamic max patch patched={} already_patched={}",
                    result.patched_count, result.already_patched_count
                );
                bootstrap_log!(&bootstrap_log_path, &message);
                log::info!("{message}");
            } else {
                let message = "show phase ftpt Holy-style gauge dynamic max patch failed: missing symbols, signature mismatch, or code already differs";
                bootstrap_log!(&bootstrap_log_path, message,);
                log::warn!("{message}");
            }
        } else {
            FTPT_GAUGE_TEXT_RUNTIME.clear();
        }

        let mut standard_info_constructor_patch_applied = false;
        if config.features.ui.enabled && config.features.ui.standard_info_resize_enabled {
            let standard_info = StandardInfoBindings::new(verified_client.clone());
            if standard_info.patch_character_standard_info_constructor_layout() {
                let message = "show phase standard info constructor layout patch prepared";
                bootstrap_log!(&bootstrap_log_path, message);
                log::info!("{message}");
                standard_info_constructor_patch_applied = true;
            } else {
                bootstrap_log!(
                    &bootstrap_log_path,
                    "show phase standard info constructor layout patch pending manifest symbols",
                );
            }
        }

        let mut builder = SdkAppBuilder::new(config.clone(), verified_client.clone());
        install_core_features(&mut builder, &config);
        install_example_addons(&mut builder, &config);
        install_security(&mut builder, &config);
        let (handle, runner) = builder.build()?;
        let services = runner.context().services().clone();
        let packet_subscriptions = runner.context().packet_bus().subscriptions();

        let bootstrap = BootstrapState {
            bootstrap_log_path: bootstrap_log_path.clone(),
            config,
            verified_client,
            services,
            packet_subscriptions,
            standard_info_constructor_patch_applied,
        };

        let mut state = self.state.lock().expect("host mutex poisoned");
        if state.bootstrap.is_none() {
            state.transport_hooks = transport_hooks;
            state.nos0577_send_hooks = nos0577_send_hooks;
            state.community_quest_button_hook = community_quest_button_hook;
            state.bootstrap = Some(bootstrap);
            state.runtime_handle = Some(handle);
            state.runtime_runner = Some(runner);
        }

        bootstrap_log!(&bootstrap_log_path, "show phase prepared");
        Ok(())
    }

    fn apply_post_init_fps_unlock(&self) {
        let bootstrap = {
            let state = self.state.lock().expect("host mutex poisoned");
            state.bootstrap.clone()
        };
        let Some(bootstrap) = bootstrap else {
            return;
        };

        match patch_fps_sleep_timer(bootstrap.verified_client.as_ref()) {
            Ok((target, CheckedDwordPatch::Updated { previous })) => {
                let message = format!(
                    "post-init FPS sleep timer unlocked at 0x{target:08X}: {previous}ms -> {FPS_SLEEP_TIMER_UNLOCKED_MS}ms"
                );
                bootstrap_log!(&bootstrap.bootstrap_log_path, &message);
                log::info!("{message}");
            }
            Ok((target, CheckedDwordPatch::AlreadyApplied)) => {
                let message = format!(
                    "post-init FPS sleep timer already unlocked at 0x{target:08X}: {FPS_SLEEP_TIMER_UNLOCKED_MS}ms"
                );
                bootstrap_log!(&bootstrap.bootstrap_log_path, &message);
                log::info!("{message}");
            }
            Err(error) => {
                let message = format!("post-init FPS sleep timer unlock failed: {error:#}");
                bootstrap_log!(&bootstrap.bootstrap_log_path, &message);
                log::warn!("{message}");
            }
        }
    }

    fn complete_free_phase(&self) -> anyhow::Result<()> {
        self.prepare_show_phase()?;

        let (
            bootstrap,
            install_packet_hooks,
            nscli_catalog,
            motion_client,
            motion_dispatcher,
            packet_gateway,
            battle_pass_templates,
            battle_pass_state,
            community_quest_state,
            player_character_state,
            role_display_catalog,
            wing_display_catalog,
        ) = {
            let state = self.state.lock().expect("host mutex poisoned");
            if state.free_phase_complete {
                return Ok(());
            }

            let bootstrap = state
                .bootstrap
                .clone()
                .context("show phase did not prepare bootstrap state")?;
            bootstrap_log!(&bootstrap.bootstrap_log_path, "free phase begin");

            let install_packet_hooks = should_install_packet_hooks(&bootstrap.config);
            let services = bootstrap.services.clone();

            let packet_gateway = if install_packet_hooks {
                let gateway = ClientPacketGateway::from_client(bootstrap.verified_client.as_ref())
                    .context("failed preparing packet gateway")?;
                services.insert(gateway.clone());
                *ACT4_GUARD_GATEWAY.lock() = Some(gateway.clone());
                Some(gateway)
            } else {
                bootstrap_log!(
                    &bootstrap.bootstrap_log_path,
                    "packet hooks disabled by configuration",
                );
                None
            };

            let motion_dispatcher = if bootstrap.config.addons.motion_emote.enabled {
                match (
                    packet_gateway.clone(),
                    services.get::<PlayerCharacterState>(),
                    services.get::<MotionEmoteCatalog>(),
                ) {
                    (Some(packet_gateway), Some(player_state), Some(motion_catalog)) => {
                        let client = MotionEmoteClient::new(
                            packet_gateway,
                            player_state.as_ref().clone(),
                            motion_catalog.definitions(),
                        );
                        let dispatcher =
                            MotionEmoteDispatcher::new(client.clone(), motion_catalog.hotkeys());
                        services.insert(client);
                        services.insert(dispatcher.clone());
                        Some(dispatcher)
                    }
                    _ => {
                        log::warn!(
                            "Motion emote hotkey requested but PlayerCharacterState is unavailable"
                        );
                        None
                    }
                }
            } else {
                None
            };

            let nscli_catalog = services
                .get::<NscliCatalog>()
                .map(|service| service.as_ref().clone());
            let motion_client = services
                .get::<MotionEmoteClient>()
                .map(|service| service.as_ref().clone());
            let battle_pass_templates = services
                .get::<BattlePassTemplateCatalog>()
                .map(|service| service.as_ref().clone());
            let battle_pass_state = services
                .get::<BattlePassState>()
                .map(|service| service.as_ref().clone());
            let community_quest_state = services
                .get::<CommunityQuestState>()
                .map(|service| service.as_ref().clone());
            let player_character_state = services
                .get::<PlayerCharacterState>()
                .map(|service| service.as_ref().clone());
            let role_display_catalog = services
                .get::<RoleDisplayCatalog>()
                .map(|service| service.as_ref().clone());
            let wing_display_catalog = services
                .get::<WingDisplayCatalog>()
                .map(|service| service.as_ref().clone());

            (
                bootstrap,
                install_packet_hooks,
                nscli_catalog,
                motion_client,
                motion_dispatcher,
                packet_gateway,
                battle_pass_templates,
                battle_pass_state,
                community_quest_state,
                player_character_state,
                role_display_catalog,
                wing_display_catalog,
            )
        };

        if install_packet_hooks {
            PACKET_CAPTURE_RUNTIME.replace_from_subscriptions(&bootstrap.packet_subscriptions);
        } else {
            PACKET_CAPTURE_RUNTIME.clear();
        }

        if bootstrap.config.features.community_quests.enabled {
            if let (Some(state), Some(gateway)) =
                (community_quest_state.clone(), packet_gateway.clone())
            {
                COMMUNITY_QUEST_NATIVE_RUNTIME.replace(
                    state,
                    gateway,
                    player_character_state.clone(),
                );
            } else {
                COMMUNITY_QUEST_NATIVE_RUNTIME.clear();
            }
        } else {
            COMMUNITY_QUEST_NATIVE_RUNTIME.clear();
        }

        if let Some(gateway) = packet_gateway.clone() {
            STATUS_TIMER_NATIVE_RUNTIME.replace(gateway.clone(), player_character_state.clone());
            GOLD_EATER_NATIVE_RUNTIME.replace(gateway.clone(), player_character_state.clone());
            TITLE_FAVORITE_NATIVE_RUNTIME.replace(gateway.clone(), player_character_state.clone());
            SPECIALIST_BUILD_SET_NATIVE_RUNTIME
                .replace(gateway.clone(), player_character_state.clone());
        } else {
            STATUS_TIMER_NATIVE_RUNTIME.clear();
            GOLD_EATER_NATIVE_RUNTIME.clear();
            TITLE_FAVORITE_NATIVE_RUNTIME.clear();
            SPECIALIST_BUILD_SET_NATIVE_RUNTIME.clear();
        }

        // Gate the map-boss counter on the in-world state so it never lingers on the
        // channel/character-select screen.
        MAP_BOSS_WIDGET_NATIVE_RUNTIME.set_player_state(player_character_state.clone());

        let mut native_hooks = install_native_hooks(
            bootstrap.verified_client.as_ref(),
            install_packet_hooks,
            nscli_catalog.is_some(),
            motion_dispatcher.is_some(),
            battle_pass_templates
                .as_ref()
                .is_some_and(|catalog| !catalog.templates.is_empty())
                || bootstrap.config.features.community_quests.enabled,
            role_display_catalog.is_some()
                && bootstrap
                    .config
                    .features
                    .character
                    .role_name_override_enabled,
            // Character Info child mutation stays constructor-time only. The
            // Rust post-create callback does not enqueue the old deferred
            // resize mutator.
            bootstrap.config.features.ui.enabled,
            motion_client.is_some(),
            motion_client.is_some(),
            bootstrap.config.features.ui.enabled,
            false,
            wing_display_catalog.is_some()
                && bootstrap.config.features.character.wing_override_enabled,
            false,
            bootstrap.config.features.ui.enabled
                && bootstrap
                    .config
                    .features
                    .ui
                    .companion_skill_bar_merge_enabled,
            packet_gateway.is_some(),
        )?;
        let requires_native_ui = bootstrap.config.features.ui.enabled
            || bootstrap.config.features.community_quests.enabled
            || bootstrap.config.features.battle_pass.enabled
            || packet_gateway.is_some();
        let filter = install_window_message_filter(motion_dispatcher.as_ref(), requires_native_ui)?;
        anyhow::ensure!(
            !requires_native_ui || filter.is_some(),
            "native UI commit plane could not capture the client UI thread"
        );
        native_hooks._window_message_filter = filter;
        bootstrap_log!(&bootstrap.bootstrap_log_path, "native hooks installed");

        if let Some(catalog) = role_display_catalog.as_ref() {
            ROLE_DISPLAY_RUNTIME
                .replace_from_catalog(bootstrap.verified_client.executable().base_address, catalog);
        } else {
            ROLE_DISPLAY_RUNTIME.clear();
        }
        if let Some(catalog) = wing_display_catalog.as_ref() {
            WING_DISPLAY_RUNTIME.replace_from_catalog(catalog);
        } else {
            WING_DISPLAY_RUNTIME.clear();
        }
        if bootstrap.config.features.ui.enabled
            && bootstrap
                .config
                .features
                .ui
                .companion_skill_bar_merge_enabled
        {
            COMPANION_SKILL_BAR_LAYOUT_RUNTIME.replace(
                bootstrap.verified_client.as_ref().clone(),
                player_character_state.clone(),
            );
        } else {
            COMPANION_SKILL_BAR_LAYOUT_RUNTIME.clear();
        }
        PARTNER_AUTO_SKILL_CONFIG_RUNTIME.replace(bootstrap.verified_client.as_ref().clone());
        if bootstrap.config.features.ui.enabled {
            ANCELLOAN_SKILL_BAR_HIDE_RUNTIME.replace(
                bootstrap.verified_client.as_ref().clone(),
                player_character_state.clone(),
            );
        } else {
            ANCELLOAN_SKILL_BAR_HIDE_RUNTIME.clear();
        }
        if let Some(motion_client) = motion_client.as_ref() {
            MOTION_RUNTIME.replace(bootstrap.verified_client.clone(), motion_client.clone());
        } else {
            MOTION_RUNTIME.clear();
        }
        if nscli_catalog.is_some() {
            bootstrap_log!(
                &bootstrap.bootstrap_log_path,
                "NScli catalog capture armed via NScliDataNOS hook",
            );
        }
        if battle_pass_templates
            .as_ref()
            .is_some_and(|catalog| !catalog.templates.is_empty())
            || bootstrap.config.features.community_quests.enabled
        {
            let battle_pass_ansi_assign =
                decode_runtime_symbol_name(SYMBOL_BATTLE_PASS_ANSI_ASSIGN);
            let assign_addr = bootstrap
                .verified_client
                .resolve_symbol(&battle_pass_ansi_assign)
                .unwrap_or_default();
            if let (Some(catalog), true) = (
                battle_pass_templates
                    .as_ref()
                    .filter(|catalog| !catalog.templates.is_empty()),
                assign_addr != 0,
            ) {
                BATTLE_PASS_RUNTIME.replace_from_catalog(
                    assign_addr,
                    catalog,
                    battle_pass_state.as_ref(),
                );
            } else if assign_addr != 0 {
                BATTLE_PASS_RUNTIME.replace_assign_only(assign_addr, battle_pass_state.as_ref());
            } else {
                BATTLE_PASS_RUNTIME.clear();
            }
        } else {
            BATTLE_PASS_RUNTIME.clear();
        }

        self.apply_free_phase_ui_patches(&bootstrap);

        let mut state = self.state.lock().expect("host mutex poisoned");
        state.nscli_catalog = nscli_catalog;
        state.motion_client = motion_client;
        state.native_hooks = Some(native_hooks);
        state.motion_dispatcher = motion_dispatcher;
        state.battle_pass_templates = battle_pass_templates;
        let battle_pass_ansi_assign = decode_runtime_symbol_name(SYMBOL_BATTLE_PASS_ANSI_ASSIGN);
        state.battle_pass_assign_ansi = bootstrap
            .verified_client
            .resolve_symbol(&battle_pass_ansi_assign);
        state.role_display_catalog = role_display_catalog;
        state.wing_display_catalog = wing_display_catalog;
        state.free_phase_complete = true;
        bootstrap_log!(&bootstrap.bootstrap_log_path, "free phase prepared");
        Ok(())
    }

    fn apply_free_phase_ui_patches(&self, bootstrap: &BootstrapState) {
        if !bootstrap.config.features.ui.enabled {
            return;
        }

        if bootstrap.config.features.ui.standard_info_resize_enabled
            && !bootstrap.standard_info_constructor_patch_applied
        {
            let bindings = StandardInfoBindings::new(bootstrap.verified_client.clone());
            if bindings.patch_character_standard_info_constructor_layout() {
                let message = "free phase standard info constructor layout patch prepared";
                bootstrap_log!(&bootstrap.bootstrap_log_path, message);
                log::info!("{message}");
            } else {
                bootstrap_log!(
                    &bootstrap.bootstrap_log_path,
                    "free phase standard info constructor layout patch pending manifest symbols",
                );
            }
        }
    }

    fn apply_deferred_standard_info_patch(&self) {
        let widget = PENDING_STANDARD_INFO_WIDGET.swap(0, Ordering::AcqRel);
        if widget == 0 {
            return;
        }

        let verified_client = {
            let state = self.state.lock().expect("host mutex poisoned");
            state
                .bootstrap
                .as_ref()
                .map(|bootstrap| bootstrap.verified_client.clone())
        };
        let Some(verified_client) = verified_client else {
            PENDING_STANDARD_INFO_WIDGET.store(widget, Ordering::Release);
            return;
        };

        let bindings = StandardInfoBindings::new(verified_client);
        let result = bindings
            .patch_character_standard_info_widget(widget)
            .or_else(|| {
                bindings
                    .find_widget()
                    .and_then(|fallback| bindings.patch_character_standard_info_widget(fallback))
            });

        if let Some(result) = result {
            log::info!(
                "Standard info widget deferred patch widget=0x{:X} width={}=>{} shifted={} grown={}",
                result.widget_address,
                result.width_before,
                result.width_after,
                result.shifted_widget_count,
                result.grown_widget_count,
            );
        }
    }

    fn log_phase_error(&self, prefix: &str, error: &anyhow::Error) {
        let log_path = {
            let state = self.state.lock().expect("host mutex poisoned");
            state
                .bootstrap
                .as_ref()
                .map(|bootstrap| bootstrap.bootstrap_log_path.clone())
                .or_else(|| {
                    module_directory(state.module_handle)
                        .ok()
                        .map(|module_dir| module_dir.join("arcane-sdk.bootstrap.log"))
                })
        };

        if let Some(path) = log_path {
            bootstrap_log!(&path, &format!("{prefix}: {error:#}"));
        } else {
            eprintln!("{prefix}: {error:#}");
        }
    }

    fn run_main_thread(&self, module_handle: usize) -> u32 {
        match self.run_main_thread_inner(module_handle) {
            Ok(()) => 0,
            Err(error) => {
                self.log_phase_error("runtime failed", &error);
                eprintln!("Arcane SDK runtime failed: {error:#}");
                1
            }
        }
    }

    fn run_main_thread_inner(&self, module_handle: usize) -> anyhow::Result<()> {
        if module_handle != 0 {
            self.process_attach(module_handle);
        }
        if !self.runtime_enabled() {
            return Ok(());
        }

        self.prepare_show_phase()?;

        let wait_for_runtime_bootstrap =
            || -> Option<(PathBuf, SdkRuntimeHandle, SdkRuntimeRunner, VecDeque<QueuedEvent>, bool)> {
            for _ in 0..500 {
                let has_bootstrap = {
                    let mut state = self.state.lock().expect("host mutex poisoned");
                    if let (Some(bootstrap), Some(handle), Some(runner)) = (
                        state.bootstrap.clone(),
                        state.runtime_handle.clone(),
                        state.runtime_runner.take(),
                    ) {
                        let pending_events = std::mem::take(&mut state.pending_events);
                        state.runtime_started = true;
                        let free_phase_complete = state.free_phase_complete;
                        return Some((
                            bootstrap.bootstrap_log_path.clone(),
                            handle,
                            runner,
                            pending_events,
                            free_phase_complete,
                        ));
                    }
                    state.bootstrap.is_some()
                };

                if has_bootstrap {
                    thread::sleep(Duration::from_millis(10));
                    continue;
                }

                thread::sleep(Duration::from_millis(10));
            }
            None
        };

        let (bootstrap_log_path, handle, runner, pending_events, free_phase_complete) = {
            wait_for_runtime_bootstrap()
                .context("show phase was not completed before main thread start")?
        };

        EVENT_RUNTIME.replace(handle.clone());
        for event in pending_events {
            let _ = dispatch_event(&handle, event);
        }
        let _ = handle.enqueue_lifecycle(LifecycleEvent::RuntimeStarted);
        if free_phase_complete {
            {
                let mut state = self.state.lock().expect("host mutex poisoned");
                state.runtime_ready_sent = true;
            }
            let _ = handle.enqueue_lifecycle(LifecycleEvent::RuntimeReady);
            bootstrap_log!(&bootstrap_log_path, "runtime ready signaled");
        } else {
            bootstrap_log!(
                &bootstrap_log_path,
                "runtime started before free phase completion; waiting to signal ready",
            );
        }
        bootstrap_log!(&bootstrap_log_path, "runtime loop starting");

        let result = runner.run();
        if !GOLD_EATER_NATIVE_RUNTIME.close_for_runtime_shutdown() {
            log::warn!("Fortuna UI did not acknowledge runtime-shutdown cleanup");
        }
        let mut state = self.state.lock().expect("host mutex poisoned");
        state.runtime_started = false;
        state.runtime_ready_sent = false;
        state.free_phase_complete = false;
        state.bootstrap = None;
        state.runtime_handle = None;
        state.runtime_runner = None;
        state.nscli_catalog = None;
        state.motion_client = None;
        state.transport_hooks = None;
        state.community_quest_button_hook = None;
        state.native_hooks = None;
        state.motion_dispatcher = None;
        state.battle_pass_templates = None;
        state.battle_pass_assign_ansi = None;
        state.role_display_catalog = None;
        state.wing_display_catalog = None;
        ROLE_DISPLAY_RUNTIME.clear();
        BATTLE_PASS_RUNTIME.clear();
        WING_DISPLAY_RUNTIME.clear();
        COMPANION_SKILL_BAR_LAYOUT_RUNTIME.clear();
        PARTNER_AUTO_SKILL_CONFIG_RUNTIME.flush_now();
        PARTNER_AUTO_SKILL_CONFIG_RUNTIME.clear();
        ANCELLOAN_SKILL_BAR_HIDE_RUNTIME.clear();
        MOTION_RUNTIME.clear();
        EVENT_RUNTIME.clear();
        PACKET_CAPTURE_RUNTIME.clear();
        COMMUNITY_QUEST_NATIVE_RUNTIME.clear();
        STATUS_TIMER_NATIVE_RUNTIME.clear();
        TITLE_FAVORITE_NATIVE_RUNTIME.clear();
        SPECIALIST_BUILD_SET_NATIVE_RUNTIME.clear();
        GOLD_EATER_NATIVE_RUNTIME.clear();
        bootstrap_log!(&bootstrap_log_path, "runtime shut down");
        result
    }

    fn runtime_enabled(&self) -> bool {
        let state = self.state.lock().expect("host mutex poisoned");
        state.runtime_enabled.unwrap_or(true)
    }
}

fn module_directory(module_handle: usize) -> anyhow::Result<PathBuf> {
    let module_path = module_file_path(module_handle)?;
    let module_dir = module_path
        .parent()
        .map(Path::to_path_buf)
        .context("module path has no parent directory")?;
    Ok(module_dir)
}

fn module_file_path(module_handle: usize) -> anyhow::Result<PathBuf> {
    let module = module_handle as HMODULE;
    anyhow::ensure!(module != std::ptr::null_mut(), "module handle is null");

    let mut buffer = vec![0u16; 260];
    let len = unsafe { GetModuleFileNameW(module, buffer.as_mut_ptr(), buffer.len() as u32) };
    anyhow::ensure!(len != 0, "GetModuleFileNameW failed for module handle");
    buffer.truncate(len as usize);
    Ok(PathBuf::from(String::from_utf16_lossy(&buffer)))
}

fn decode_sha256(encoded: &str) -> Option<[u8; 32]> {
    let bytes = hex::decode(encoded.trim()).ok()?;
    bytes.try_into().ok()
}

fn sha256_file(path: &Path) -> anyhow::Result<[u8; 32]> {
    let mut file = std::fs::File::open(path)
        .with_context(|| format!("open hash source {}", path.display()))?;
    let mut hasher = Sha256::new();
    let mut buffer = [0u8; 64 * 1024];
    loop {
        let count = file
            .read(&mut buffer)
            .with_context(|| format!("read hash source {}", path.display()))?;
        if count == 0 {
            break;
        }
        hasher.update(&buffer[..count]);
    }
    Ok(hasher.finalize().into())
}

fn resolve_module_relative_path(module_dir: &Path, path: &Path) -> PathBuf {
    if path.is_absolute() {
        path.to_path_buf()
    } else {
        module_dir.join(path)
    }
}

fn current_command_line() -> String {
    std::env::args_os()
        .map(|arg| arg.to_string_lossy().into_owned())
        .collect::<Vec<_>>()
        .join(" ")
}

fn client_lifetime_pipe_path(pipe_name: &str) -> Option<String> {
    let pipe_name = pipe_name.trim();
    if pipe_name.is_empty() || pipe_name.len() > 240 {
        return None;
    }

    if pipe_name
        .chars()
        .any(|character| character == '\\' || character == '/' || character == '\0')
    {
        return None;
    }

    Some(format!(r"\\.\pipe\{pipe_name}"))
}

fn connect_client_lifetime_pipe_from_env(bootstrap_log_path: &Path) {
    let Ok(pipe_name) = std::env::var(ARCANE_CLIENT_LIFETIME_PIPE_ENV) else {
        return;
    };
    let Some(pipe_path) = client_lifetime_pipe_path(&pipe_name) else {
        bootstrap_log!(
            bootstrap_log_path,
            "client lifetime pipe env ignored: invalid name"
        );
        return;
    };

    let mut guard = CLIENT_LIFETIME_PIPE_HANDLE.lock();
    if guard.is_some() {
        return;
    }

    let wide_pipe_path = wide_null(&pipe_path);
    for attempt in 0..50 {
        let handle = unsafe {
            CreateFileW(
                wide_pipe_path.as_ptr(),
                GENERIC_READ_ACCESS | GENERIC_WRITE_ACCESS,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                std::ptr::null_mut(),
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                std::ptr::null_mut(),
            )
        };

        if handle != INVALID_HANDLE_VALUE {
            *guard = Some(OwnedWin32Handle(handle));
            bootstrap_log!(
                bootstrap_log_path,
                &format!("client lifetime pipe connected: {pipe_name}"),
            );
            return;
        }

        if attempt < 49 {
            thread::sleep(Duration::from_millis(100));
        }
    }

    bootstrap_log!(
        bootstrap_log_path,
        &format!("client lifetime pipe connection failed: {pipe_name}"),
    );
}

fn should_enable_runtime_for_current_process() -> bool {
    let command_line = current_command_line();
    if command_line.is_empty() {
        return true;
    }

    let lower = command_line.to_ascii_lowercase();
    !lower.contains("--type=") && !lower.contains("--utility-sub-type=")
}

#[cfg(debug_assertions)]
fn append_bootstrap_log(path: &Path, message: &str) {
    if let Some(parent) = path.parent() {
        let _ = std::fs::create_dir_all(parent);
    }

    let now = Instant::now();
    let elapsed_ms = {
        let mut timers = BOOTSTRAP_LOG_TIMERS.lock();
        let start = timers.entry(path.to_path_buf()).or_insert(now);
        if message == "show phase begin" {
            *start = now;
            0
        } else {
            now.duration_since(*start).as_millis()
        }
    };
    let formatted = format!("[+{elapsed_ms:>6} ms] {message}");

    eprintln!("{formatted}");
    if let Ok(mut file) = OpenOptions::new().create(true).append(true).open(path) {
        let _ = writeln!(file, "{formatted}");
    }

    let mut message_bytes = formatted.as_bytes().to_vec();
    message_bytes.push(b'\n');
    message_bytes.push(0);
    unsafe {
        OutputDebugStringA(message_bytes.as_ptr());
    }
}

fn decode_embedded_utf8_blob(blob: &[u8]) -> anyhow::Result<String> {
    let mut decoded = blob.to_vec();
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= embedded_blob_mask(index);
    }
    let text = String::from_utf8(decoded.clone()).context("embedded blob was not valid utf-8")?;
    decoded.zeroize();
    Ok(text)
}

fn embedded_blob_mask(index: usize) -> u8 {
    0xC3 ^ (((index.wrapping_mul(73)).wrapping_add(0x5A)) & 0xFF) as u8
}

fn decode_runtime_symbol_name(encoded: &[u8]) -> String {
    let mut decoded = encoded.to_vec();
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= runtime_symbol_mask(index);
    }
    let text = String::from_utf8(decoded.clone()).expect("obfuscated runtime symbol must be utf-8");
    decoded.zeroize();
    text
}

fn runtime_symbol_mask(index: usize) -> u8 {
    0xA7 ^ (((index.wrapping_mul(29)).wrapping_add(0x31)) & 0xFF) as u8
}

struct LoadedManifest {
    manifest: ClientManifest,
    path: Option<PathBuf>,
    #[cfg(debug_assertions)]
    source: String,
}

fn load_manifest(
    module_dir: &Path,
    configured_path: Option<PathBuf>,
) -> anyhow::Result<LoadedManifest> {
    if let Some(configured_path) = configured_path {
        let manifest_path = resolve_module_relative_path(module_dir, &configured_path);
        let manifest = ClientManifest::load(&manifest_path).with_context(|| {
            format!(
                "failed loading configured client manifest {}",
                manifest_path.display()
            )
        })?;
        return Ok(LoadedManifest {
            manifest,
            path: Some(manifest_path.clone()),
            #[cfg(debug_assertions)]
            source: manifest_path.display().to_string(),
        });
    }

    let mut embedded_manifest = decode_embedded_utf8_blob(EMBEDDED_MANIFEST)?;
    let manifest = ClientManifest::from_toml_str(&embedded_manifest)?;
    embedded_manifest.zeroize();
    Ok(LoadedManifest {
        manifest,
        path: None,
        #[cfg(debug_assertions)]
        source: "<embedded>".to_owned(),
    })
}

fn dispatch_event(handle: &SdkRuntimeHandle, event: QueuedEvent) -> bool {
    match event {
        QueuedEvent::Lifecycle(event) => handle.enqueue_lifecycle(event),
        QueuedEvent::Packet(direction, raw) => handle.enqueue_packet(direction, raw),
        QueuedEvent::Hook(name) => handle.enqueue_event(SdkEvent::HookTriggered { name }),
    }
}

fn nos0577_send_callsite_symbols() -> &'static [&'static str] {
    &NOS0577_PACKET_SEND_CALLSITE_SYMBOLS
}

fn install_nos0577_send_callsite_hooks(
    client: &VerifiedClient,
) -> anyhow::Result<Vec<InstalledJumpHook>> {
    let mut hooks = Vec::new();
    let mut found_symbols = 0;

    for symbol in nos0577_send_callsite_symbols() {
        let Some(target) = client.resolve_symbol(symbol) else {
            continue;
        };

        found_symbols += 1;
        let hook = unsafe {
            InstalledJumpHook::install_nos0577_packet_send_callsite(target as *mut c_void)
        }
        .with_context(|| {
            format!("failed installing NoS0577 send callsite hook {symbol} at 0x{target:08X}")
        })?;
        log::warn!("NoS0577 send callsite hook installed symbol={symbol} at 0x{target:08X}");
        hooks.push(hook);
    }

    if found_symbols > 0 {
        anyhow::ensure!(
            hooks.len() == nos0577_send_callsite_symbols().len(),
            "manifest has incomplete NoS0577 send callsite hooks"
        );
    } else {
        log::info!("NoS0577 send callsite hooks unavailable in manifest");
    }

    Ok(hooks)
}

fn install_transport_hooks(
    client: &VerifiedClient,
) -> anyhow::Result<Option<InstalledTransportHooks>> {
    if std::env::var_os("ARCANE_SKIP_TRANSPORT").is_some() {
        return Ok(None);
    }

    let winsock_send = decode_runtime_symbol_name(SYMBOL_WINSOCK_SEND);
    let winsock_recv = decode_runtime_symbol_name(SYMBOL_WINSOCK_RECV);
    let winsock_select = decode_runtime_symbol_name(SYMBOL_WINSOCK_SELECT);
    let send_wrapper = client
        .resolve_symbol(&winsock_send)
        .context("manifest is missing WinsockSend")?;
    let recv_wrapper = client
        .resolve_symbol(&winsock_recv)
        .context("manifest is missing WinsockRecv")?;
    let select_wrapper = client
        .resolve_symbol(&winsock_select)
        .context("manifest is missing WinsockSelect")?;

    Ok(Some(
        install_transport_crypto(
            send_wrapper,
            recv_wrapper,
            select_wrapper,
            Some(rewrite_nos0577_transport_plaintext),
        )
        .context("failed installing Rust transport crypto hooks")?,
    ))
}

fn install_community_quest_button_hook(
    client: &VerifiedClient,
) -> anyhow::Result<InstalledJumpHook> {
    let target = client
        .resolve_symbol("CommunityQuestButtonCreateHook")
        .context("manifest is missing CommunityQuestButtonCreateHook")?;
    anyhow::ensure!(
        COMMUNITY_QUEST_BUTTON_CREATE_HOOK_LEN == 9,
        "community quest button hook length must cover the stock visible call"
    );
    unsafe { InstalledJumpHook::install_community_quest_button_create(target as *mut c_void) }
        .context("failed installing community quest button hook")
}

fn install_companion_skill_bar_layout_hooks(
    client: &VerifiedClient,
) -> anyhow::Result<InstalledHookGroup> {
    const PARTNER_POSITION_CALLSITES: &[&str] = &[
        "PartnerSkillBarPositionCallsiteCreate",
        "PartnerSkillBarPositionCallsiteMainLayout",
        "PartnerSkillBarPositionCallsiteResize",
        "PartnerSkillBarPositionCallsiteFallback",
    ];
    const PET_POSITION_CALLSITES: &[&str] = &[
        "PetSkillBarPositionCallsiteCreate",
        "PetSkillBarPositionCallsiteMainLayout",
        "PetSkillBarPositionCallsiteResize",
        "PetSkillBarPositionCallsiteFallback",
    ];

    let mut transaction = HookInstallTransaction::new();
    for symbol in PARTNER_POSITION_CALLSITES {
        let target = client
            .resolve_symbol(symbol)
            .with_context(|| format!("manifest is missing {symbol}"))?;
        let hook = unsafe {
            InstalledJumpHook::install_companion_partner_skill_bar_layout(target as *mut c_void)
        }
        .with_context(|| {
            format!("failed installing partner skill-bar layout hook {symbol} at 0x{target:08X}")
        })?;
        transaction.add(hook, HOOK_BIT_COMPANION_LAYOUT);
    }

    for symbol in PET_POSITION_CALLSITES {
        let target = client
            .resolve_symbol(symbol)
            .with_context(|| format!("manifest is missing {symbol}"))?;
        let hook = unsafe {
            InstalledJumpHook::install_companion_pet_skill_bar_layout(target as *mut c_void)
        }
        .with_context(|| {
            format!("failed installing pet skill-bar layout hook {symbol} at 0x{target:08X}")
        })?;
        transaction.add(hook, HOOK_BIT_COMPANION_LAYOUT);
    }

    Ok(transaction.commit())
}

fn nt_data_archive_contains_entry_id(path: &Path, entry_id: u32) -> bool {
    const NT_DATA_HEADER_SIZE: usize = 0x15;
    const NT_DATA_ENTRY_SIZE: usize = 0x08;
    const NT_DATA_ENTRY_COUNT_OFFSET: usize = 0x10;

    let Ok(data) = std::fs::read(path) else {
        return false;
    };
    if data.len() < NT_DATA_HEADER_SIZE || !data.starts_with(b"NT Data") {
        return false;
    }

    let count = u32::from_le_bytes([
        data[NT_DATA_ENTRY_COUNT_OFFSET],
        data[NT_DATA_ENTRY_COUNT_OFFSET + 1],
        data[NT_DATA_ENTRY_COUNT_OFFSET + 2],
        data[NT_DATA_ENTRY_COUNT_OFFSET + 3],
    ]) as usize;
    let Some(entry_table_bytes) = count.checked_mul(NT_DATA_ENTRY_SIZE) else {
        return false;
    };
    let Some(table_size) = NT_DATA_HEADER_SIZE.checked_add(entry_table_bytes) else {
        return false;
    };
    if table_size > data.len() {
        return false;
    }

    for index in 0..count {
        let cursor = NT_DATA_HEADER_SIZE + index * NT_DATA_ENTRY_SIZE;
        let current_id = u32::from_le_bytes([
            data[cursor],
            data[cursor + 1],
            data[cursor + 2],
            data[cursor + 3],
        ]);
        if current_id == entry_id {
            return true;
        }
    }

    false
}

fn missing_dragon_fairy_visual_assets_in_client_dir(client_dir: &Path) -> Vec<String> {
    let data_dir = client_dir.join("NostaleData");
    DRAGON_FAIRY_REQUIRED_VISUAL_ASSETS
        .iter()
        .filter_map(|(archive, entry_id)| {
            let path = data_dir.join(archive);
            if nt_data_archive_contains_entry_id(&path, *entry_id) {
                None
            } else {
                Some(format!("{archive}:0x{entry_id:08X}"))
            }
        })
        .collect()
}

#[cfg(test)]
fn dragon_fairy_visual_assets_available_in_client_dir(client_dir: &Path) -> bool {
    missing_dragon_fairy_visual_assets_in_client_dir(client_dir).is_empty()
}

fn install_native_hooks(
    client: &VerifiedClient,
    install_packet_hooks: bool,
    install_nscli_capture: bool,
    install_key_bind: bool,
    install_battle_pass_render: bool,
    install_role_name_draw: bool,
    install_standard_info_ctor: bool,
    install_motion_dispatch: bool,
    install_motion_skill_event: bool,
    install_quickslot_mount_inventory_gate: bool,
    install_custom_emote_dispatch: bool,
    install_wing_display: bool,
    install_community_quest_button: bool,
    install_companion_skill_bar_layout: bool,
    install_gold_eater_npc_interaction_gate: bool,
) -> anyhow::Result<NativeHooks> {
    const TEW_FORM_SET_VISIBLE_RVA: usize = 0x000A6DE8;

    let (packet_send, packet_recv) = if install_packet_hooks {
        let packet_send_symbol = decode_runtime_symbol_name(SYMBOL_PACKET_SEND);
        let packet_recv_symbol = decode_runtime_symbol_name(SYMBOL_PACKET_RECV);
        let packet_send_target = client
            .resolve_symbol(&packet_send_symbol)
            .context("manifest is missing PacketSend")?;
        let packet_recv_target = client
            .resolve_symbol(&packet_recv_symbol)
            .context("manifest is missing PacketRecv")?;

        let packet_send = unsafe {
            InstalledTrampoline::install(
                packet_send_target as *mut c_void,
                arcane_packet_send_hook as *const c_void,
                6,
                true,
            )
        }
        .context("failed installing packet send hook")?;

        let packet_recv = unsafe {
            InstalledTrampoline::install(
                packet_recv_target as *mut c_void,
                arcane_packet_recv_hook as *const c_void,
                6,
                true,
            )
        }
        .context("failed installing packet receive hook")?;

        (Some(packet_send), Some(packet_recv))
    } else {
        (None, None)
    };

    let client_connection_close = if install_packet_hooks {
        let target = client
            .resolve_symbol("WinsockClose")
            .context("manifest is missing WinsockClose")?;
        Some(
            unsafe { InstalledJumpHook::install_client_connection_close(target as *mut c_void) }
                .with_context(|| {
                    format!("failed installing client connection-close hook at 0x{target:08X}")
                })?,
        )
    } else {
        None
    };

    let nscli_capture = if install_nscli_capture {
        let nscli_data_nos = decode_runtime_symbol_name(SYMBOL_NSCLI_DATA_NOS);
        let target = client
            .resolve_symbol(&nscli_data_nos)
            .context("manifest is missing NScliDataNOS")?;
        Some(
            unsafe { InstalledJumpHook::install_nscli(target as *mut c_void) }
                .context("failed installing NScli capture hook")?,
        )
    } else {
        None
    };

    let (key_bind, key_bind_release) = if install_key_bind {
        let key_bind_symbol = decode_runtime_symbol_name(SYMBOL_KEY_BIND);
        let target = client
            .resolve_symbol(&key_bind_symbol)
            .context("manifest is missing KeyBind")?;
        let key_bind = match unsafe { InstalledJumpHook::install_key_bind(target as *mut c_void) } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!("Key-bind capture hook unavailable at 0x{target:08X}: {error:#}");
                None
            }
        };
        (key_bind, None)
    } else {
        (None, None)
    };

    let space_target_candidate_filter = match client.resolve_symbol("SpaceTargetCandidateFilter") {
        Some(target) => match unsafe {
            InstalledJumpHook::install_space_target_candidate_filter(target as *mut c_void)
        } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!(
                    "Space target candidate filter hook unavailable at 0x{target:08X}: {error:#}"
                );
                None
            }
        },
        None => {
            log::warn!(
                "Space target candidate filter hook unavailable: manifest is missing SpaceTargetCandidateFilter"
            );
            None
        }
    };

    let target_apply_block = match client.resolve_symbol("TargetApply") {
        Some(target) => {
            match unsafe { InstalledJumpHook::install_target_apply_block(target as *mut c_void) } {
                Ok(hook) => {
                    log::warn!("Target apply block hook installed at 0x{target:08X}");
                    Some(hook)
                }
                Err(error) => {
                    log::warn!("Target apply block hook unavailable at 0x{target:08X}: {error:#}");
                    None
                }
            }
        }
        None => {
            log::warn!("Target apply block hook unavailable: manifest is missing TargetApply");
            None
        }
    };

    let hit_visual_update_guard = match client.resolve_symbol("HitVisualUpdate") {
        Some(target) => {
            match unsafe {
                InstalledJumpHook::install_hit_visual_update_guard(target as *mut c_void)
            } {
                Ok(hook) => {
                    log::warn!("Hit visual update guard hook installed at 0x{target:08X}");
                    Some(hook)
                }
                Err(error) => {
                    log::warn!(
                        "Hit visual update guard hook unavailable at 0x{target:08X}: {error:#}"
                    );
                    None
                }
            }
        }
        None => {
            log::warn!(
                "Hit visual update guard hook unavailable: manifest is missing HitVisualUpdate"
            );
            None
        }
    };

    let crash_guards = install_optional_hook_group("Crash guard hook group", |transaction| {
        unsafe {
            transaction.install(
                client,
                "HitVisualAuxBranch",
                arcane_install_hit_visual_aux_guard_hook,
                HOOK_BIT_HIT_TARGET_GUARDS,
            )?;
            transaction.install(
                client,
                "HitVisualCallbackKind4",
                arcane_install_hit_visual_callback_kind4_guard_hook,
                HOOK_BIT_HIT_TARGET_GUARDS,
            )?;
            transaction.install(
                client,
                "HitVisualCallbackDefault",
                arcane_install_hit_visual_callback_default_guard_hook,
                HOOK_BIT_HIT_TARGET_GUARDS,
            )?;
            transaction.install(
                client,
                "StaleTargetStatusEntry",
                arcane_install_stale_target_status_guard_hook,
                HOOK_BIT_HIT_TARGET_GUARDS,
            )?;
        }
        Ok(())
    });

    let stock_null_guards =
        install_optional_hook_group("Stock null guard hook group", |transaction| {
            unsafe {
                transaction.install(
                    client,
                    "NativeUiMemberRefreshGuard",
                    arcane_install_native_ui_member_refresh_guard_hook,
                    HOOK_BIT_STOCK_NULL_GUARDS,
                )?;
                transaction.install(
                    client,
                    "WorldPlayerUpdateGuard",
                    arcane_install_world_player_update_guard_hook,
                    HOOK_BIT_STOCK_NULL_GUARDS,
                )?;
                transaction.install(
                    client,
                    "MissingGlyphGuard",
                    arcane_install_missing_glyph_guard_hook,
                    HOOK_BIT_STOCK_NULL_GUARDS,
                )?;
            }
            Ok(())
        });

    let fairy_visual_setup = match client.resolve_symbol("FairyVisualSetupCallsite") {
        Some(target) => {
            let missing_assets = client
                .executable()
                .path
                .parent()
                .map(missing_dragon_fairy_visual_assets_in_client_dir)
                .unwrap_or_else(|| vec!["NostaleData:<unknown client directory>".to_owned()]);
            if !missing_assets.is_empty() {
                log::warn!(
                    "Arcane dragon fairy visual hook disabled at 0x{target:08X}: missing {}",
                    missing_assets.join(", ")
                );
                None
            } else {
                match unsafe {
                    InstalledJumpHook::install_fairy_visual_setup(target as *mut c_void)
                } {
                    Ok(hook) => {
                        log::warn!("Arcane dragon fairy visual hook installed at 0x{target:08X}");
                        Some(hook)
                    }
                    Err(error) => {
                        log::warn!(
                            "Arcane dragon fairy visual hook unavailable at 0x{target:08X}: {error:#}"
                        );
                        None
                    }
                }
            }
        }
        None => {
            log::warn!(
                "Arcane dragon fairy visual hook unavailable: manifest is missing FairyVisualSetupCallsite"
            );
            None
        }
    };

    // Only force the dragon body onto the solid blend when the visual hook is actually live
    // (custom fairy assets deployed); otherwise geometry key 0x4FB09103 never renders and the
    // hook would add a no-op branch to every effect draw for nothing.
    let dragon_fairy_solid_render = if fairy_visual_setup.is_some() {
        match client.resolve_symbol("DragonFairyEffectRenderPrologue") {
            Some(target) => match unsafe {
                InstalledJumpHook::install_dragon_fairy_solid_render(target as *mut c_void)
            } {
                Ok(hook) => {
                    log::warn!("Arcane dragon fairy solid-render hook installed at 0x{target:08X}");
                    Some(hook)
                }
                Err(error) => {
                    log::warn!(
                        "Arcane dragon fairy solid-render hook unavailable at 0x{target:08X}: {error:#}"
                    );
                    None
                }
            },
            None => {
                log::warn!(
                    "Arcane dragon fairy solid-render hook unavailable: manifest is missing DragonFairyEffectRenderPrologue"
                );
                None
            }
        }
    } else {
        None
    };

    let battle_pass_render = if install_battle_pass_render {
        let battle_pass_row_render = decode_runtime_symbol_name(SYMBOL_BATTLE_PASS_ROW_RENDER);
        let target = client
            .resolve_symbol(&battle_pass_row_render)
            .context("manifest is missing BattlePassRowRender")?;
        match unsafe {
            InstalledJumpHook::install_battle_pass_row_render_tail(target as *mut c_void)
        } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!("Battle-pass row render hook unavailable at 0x{target:08X}: {error:#}");
                None
            }
        }
    } else {
        None
    };

    let role_rendering_hooks = if install_role_name_draw {
        let player_name_color_draw_setup =
            decode_runtime_symbol_name(SYMBOL_PLAYER_NAME_COLOR_DRAW_SETUP);
        let target = client
            .resolve_symbol(&player_name_color_draw_setup)
            .context("manifest is missing PlayerNameColorDrawSetup")?;
        let role_name_draw = unsafe {
            InstalledTrampoline::install(
                target as *mut c_void,
                arcane_player_name_draw_hook as *const c_void,
                PLAYER_NAME_DRAW_HOOK_LEN,
                true,
            )
        }
        .with_context(|| format!("failed installing role-name draw hook at 0x{target:08X}"))?;

        let mut role_reputation_icon_draw = Vec::new();
        for (symbol, hook_fn, hook_len) in player_reputation_icon_draw_setup_hooks() {
            let target = client
                .resolve_symbol(symbol)
                .with_context(|| format!("manifest is missing {symbol}"))?;
            let hook = unsafe {
                InstalledTrampoline::install(target as *mut c_void, hook_fn, hook_len, true)
            }
            .with_context(|| {
                format!("failed installing reputation icon hook {symbol} at 0x{target:08X}")
            })?;
            role_reputation_icon_draw.push(hook);
        }

        let target = client
            .resolve_symbol("PlayerRoleIconDrawSetup")
            .context("manifest is missing PlayerRoleIconDrawSetup")?;
        let role_icon_draw = unsafe {
            InstalledTrampoline::install(
                target as *mut c_void,
                arcane_player_role_icon_draw_hook as *const c_void,
                PLAYER_ROLE_ICON_DRAW_HOOK_LEN,
                true,
            )
        }
        .with_context(|| format!("failed installing role icon fallback hook at 0x{target:08X}"))?;
        let mut hooks = Vec::with_capacity(role_reputation_icon_draw.len() + 2);
        hooks.push(role_name_draw);
        hooks.extend(role_reputation_icon_draw);
        hooks.push(role_icon_draw);
        InstalledTrampolineGroup::activate(hooks, [HOOK_BIT_ROLE_RENDERING])
    } else {
        InstalledTrampolineGroup::default()
    };

    let motion_dispatch = if install_motion_dispatch {
        const MOTION_DISPATCH_SYMBOLS: &[&[u8]] = &[
            SYMBOL_MOTION_DISPATCH_CALLSITE,
            SYMBOL_MOTION_DISPATCH_CALLSITE2,
            SYMBOL_MOTION_DISPATCH_CALLSITE3,
            SYMBOL_MOTION_DISPATCH_CALLSITE4,
            SYMBOL_MOTION_DISPATCH_CALLSITE5,
            SYMBOL_MOTION_DISPATCH_CALLSITE6,
            // MotionDispatchCallsite7 resolves to FUN_00627a48+0x13, the partner
            // skill icon callback. Hooking it prevents the stock FUN_0072f2b8/u_ps path.
            // MotionDispatchCallsite8 resolves to FUN_006295ec+0x13, the pet skill icon
            // callback. Hooking it prevents the stock FUN_0072f310/u_pet path.
            SYMBOL_MOTION_DISPATCH_CALLSITE9,
            SYMBOL_MOTION_DISPATCH_CALLSITE10,
        ];

        let mut seen_targets = BTreeSet::new();
        let mut hooks = Vec::new();
        for encoded_symbol in MOTION_DISPATCH_SYMBOLS {
            let symbol = decode_runtime_symbol_name(encoded_symbol);
            let Some(target) = client.resolve_symbol(&symbol) else {
                continue;
            };
            if !seen_targets.insert(target) {
                continue;
            }

            match unsafe { InstalledJumpHook::install_motion_dispatch(target as *mut c_void) } {
                Ok(hook) => hooks.push(hook),
                Err(error) => {
                    log::warn!(
                        "Motion dispatch hook unavailable for {symbol} at 0x{target:08X}: {error:#}"
                    );
                }
            }
        }

        if hooks.is_empty() {
            log::warn!(
                "Motion dispatch hooks unavailable: manifest is missing MotionDispatchCallsite or all callsites failed"
            );
        } else {
            log::info!("Installed {} motion dispatch hook callsite(s)", hooks.len());
        }
        hooks
    } else {
        Vec::new()
    };

    let standard_info_ctor = if install_standard_info_ctor {
        let char_info_create_callsite =
            decode_runtime_symbol_name(SYMBOL_CHAR_INFO_CREATE_CALLSITE);
        let target = client
            .resolve_symbol(&char_info_create_callsite)
            .context("manifest is missing CharInfoCreateCallsite")?;
        match unsafe { InstalledJumpHook::install_standard_info_ctor(target as *mut c_void) } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!("Standard-info ctor hook unavailable at 0x{target:08X}: {error:#}");
                None
            }
        }
    } else {
        None
    };

    let title_favorite_hooks = if install_standard_info_ctor {
        let mut transaction = HookInstallTransaction::new();
        let target = client
            .resolve_symbol("TitleWindowCreateCallsite")
            .context("manifest is missing TitleWindowCreateCallsite")?;
        let hook = unsafe { InstalledJumpHook::install_title_window_ctor(target as *mut c_void) }
            .with_context(|| {
            format!("failed installing title-window ctor hook at 0x{target:08X}")
        })?;
        transaction.add(hook, HOOK_BIT_TITLE_FAVORITE);

        for symbol in [
            "TitleWindowRefreshCallsiteReset",
            "TitleWindowRefreshCallsitePopulate",
            "TitleWindowRefreshCallsiteScroll",
            "TitleWindowRefreshCallsitePacketUpdate",
        ] {
            let target = client
                .resolve_symbol(symbol)
                .with_context(|| format!("manifest is missing {symbol}"))?;
            let hook =
                unsafe { InstalledJumpHook::install_title_window_refresh(target as *mut c_void) }
                    .with_context(|| {
                    format!(
                        "failed installing title-window refresh hook {symbol} at 0x{target:08X}"
                    )
                })?;
            transaction.add(hook, HOOK_BIT_TITLE_FAVORITE);
        }
        transaction.commit()
    } else {
        InstalledHookGroup::default()
    };

    let sl_info_update = if install_packet_hooks {
        match client.resolve_symbol("SlInfoUpdateCallsite") {
            Some(target) => {
                match unsafe { InstalledJumpHook::install_sl_info_update(target as *mut c_void) } {
                    Ok(hook) => Some(hook),
                    Err(error) => {
                        log::warn!(
                            "SP build-set selector slinfo hook unavailable at 0x{target:08X}: {error:#}"
                        );
                        None
                    }
                }
            }
            None => {
                log::warn!(
                    "SP build-set selector unavailable: manifest is missing SlInfoUpdateCallsite"
                );
                None
            }
        }
    } else {
        None
    };

    let sl_info_visibility = if install_packet_hooks {
        match client
            .executable
            .base_address
            .checked_add(TEW_FORM_SET_VISIBLE_RVA)
        {
            Some(target) => match unsafe {
                InstalledJumpHook::install_sl_info_visibility(target as *mut c_void)
            } {
                Ok(hook) => Some(hook),
                Err(error) => {
                    log::warn!(
                        "SP build-set selector visibility hook unavailable at 0x{target:08X}: {error:#}"
                    );
                    None
                }
            },
            None => {
                log::warn!("SP build-set selector visibility hook unavailable: target overflow");
                None
            }
        }
    } else {
        None
    };

    let motion_skill_event = if install_motion_skill_event {
        log::warn!(
            "Motion skill event hook disabled pending live-client revalidation of the fastcall register contract"
        );
        None
    } else {
        None
    };

    let quickslot_inventory_hooks = if install_quickslot_mount_inventory_gate {
        let drop_target = client
            .resolve_symbol("QuickSlotMountInventoryDropGate")
            .context("manifest is missing QuickSlotMountInventoryDropGate")?;
        let early_target = client
            .resolve_symbol("QuickSlotMountInventoryEarlyDropGate")
            .context("manifest is missing QuickSlotMountInventoryEarlyDropGate")?;
        let qset_target = client
            .resolve_symbol("QuickSlotMountInventoryQsetItemGuard")
            .context("manifest is missing QuickSlotMountInventoryQsetItemGuard")?;
        let mut transaction = HookInstallTransaction::new();
        let hook = unsafe {
            InstalledJumpHook::install_quickslot_mount_inventory_gate(drop_target as *mut c_void)
        }
        .with_context(|| {
            format!("failed installing quickslot inventory gate at 0x{drop_target:08X}")
        })?;
        transaction.add(hook, HOOK_BIT_QUICKSLOT_INVENTORY);
        let hook = unsafe {
            InstalledJumpHook::install_quickslot_mount_inventory_early_gate(
                early_target as *mut c_void,
            )
        }
        .with_context(|| {
            format!("failed installing quickslot early gate at 0x{early_target:08X}")
        })?;
        transaction.add(hook, HOOK_BIT_QUICKSLOT_INVENTORY);
        let hook = unsafe {
            InstalledJumpHook::install_quickslot_mount_inventory_qset_guard(
                qset_target as *mut c_void,
            )
        }
        .with_context(|| {
            format!("failed installing quickslot qset guard at 0x{qset_target:08X}")
        })?;
        transaction.add(hook, HOOK_BIT_QUICKSLOT_INVENTORY);
        transaction.commit()
    } else {
        InstalledHookGroup::default()
    };

    let sp_perfection_limited_card_accept = match client
        .resolve_symbol("SpPerfectionLimitedCardAcceptGate")
    {
        Some(target) => match unsafe {
            InstalledJumpHook::install_sp_perfection_limited_card_accept(target as *mut c_void)
        } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!(
                    "SP perfection limited-card accept hook unavailable at 0x{target:08X}: {error:#}"
                );
                None
            }
        },
        None => {
            log::warn!(
                "SP perfection limited-card accept hook unavailable: manifest is missing SpPerfectionLimitedCardAcceptGate"
            );
            None
        }
    };

    let sp_perfection_limited_stone_resolver = match client
        .resolve_symbol("SpPerfectionStoneResolver")
    {
        Some(target) => match unsafe {
            InstalledJumpHook::install_sp_perfection_limited_stone_resolver(target as *mut c_void)
        } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!(
                    "SP perfection limited-card stone resolver hook unavailable at 0x{target:08X}: {error:#}"
                );
                None
            }
        },
        None => {
            log::warn!(
                "SP perfection limited-card stone resolver hook unavailable: manifest is missing SpPerfectionStoneResolver"
            );
            None
        }
    };

    // Ghidra's stock combine-slot callback accepts equipment subtypes 0..=3. Specialist
    // cards are subtype 4, so they are rejected client-side before a pdtse packet exists.
    // Change only the unsigned `>= 4` branch to `> 4`; the surrounding inventory-type and
    // exact-required-VNUM checks remain stock and continue to reject unrelated equipment.
    let crafting_sp_card_drop_gate = match client.resolve_symbol(CRAFTING_SP_CARD_DROP_GATE_SYMBOL) {
        Some(target) => match unsafe {
            InstalledExactCodePatch::install(
                target,
                &CRAFTING_SP_CARD_DROP_GATE_STOCK,
                &CRAFTING_SP_CARD_DROP_GATE_PATCHED,
            )
        } {
            Ok(patch) => {
                log::warn!("SP-card crafting drop gate widened at 0x{target:08X}");
                Some(patch)
            }
            Err(error) => {
                log::warn!(
                    "SP-card crafting drop gate unavailable at 0x{target:08X}: {error:#}"
                );
                None
            }
        },
        None => {
            log::warn!(
                "SP-card crafting drop gate unavailable: manifest is missing {CRAFTING_SP_CARD_DROP_GATE_SYMBOL}"
            );
            None
        }
    };

    let custom_emote_dispatch = if install_custom_emote_dispatch {
        let emote_dispatch_switch = decode_runtime_symbol_name(SYMBOL_EMOTE_DISPATCH_SWITCH);
        let target = client
            .resolve_symbol(&emote_dispatch_switch)
            .context("manifest is missing EmoteDispatchSwitch")?;
        Some(
            unsafe { InstalledJumpHook::install_emote_dispatch(target as *mut c_void) }
                .context("failed installing custom emote dispatch hook")?,
        )
    } else {
        None
    };

    let wing_hooks = if install_wing_display {
        let wing_display_symbol = decode_runtime_symbol_name(SYMBOL_WING_DISPLAY);
        let wing_display_target = client
            .resolve_symbol(&wing_display_symbol)
            .context("manifest is missing WingDisplay")?;
        let wing_pre_resolve_symbol = decode_runtime_symbol_name(SYMBOL_WING_PRE_RESOLVE);
        let wing_pre_resolve_target = client
            .resolve_symbol(&wing_pre_resolve_symbol)
            .context("manifest is missing WingPreResolve")?;
        let mut transaction = HookInstallTransaction::new();
        let hook =
            unsafe { InstalledJumpHook::install_wing_display(wing_display_target as *mut c_void) }
                .with_context(|| {
                    format!("failed installing wing display hook at 0x{wing_display_target:08X}")
                })?;
        transaction.add(hook, HOOK_BIT_WING_OVERRIDE);
        let hook = unsafe {
            InstalledJumpHook::install_wing_pre_resolve(
                wing_pre_resolve_target as *mut c_void,
                wing_display_target as *mut c_void,
            )
        }
        .with_context(|| {
            format!("failed installing wing pre-resolve hook at 0x{wing_pre_resolve_target:08X}")
        })?;
        transaction.add(hook, HOOK_BIT_WING_OVERRIDE);
        transaction.commit()
    } else {
        InstalledHookGroup::default()
    };

    let community_quest_button = if install_community_quest_button {
        let target = client
            .resolve_symbol("CommunityQuestButtonCreateHook")
            .context("manifest is missing CommunityQuestButtonCreateHook")?;
        Some(
            unsafe {
                InstalledJumpHook::install_community_quest_button_create(target as *mut c_void)
            }
            .context("failed installing community quest button hook")?,
        )
    } else {
        None
    };

    let minimap_selector_layout =
        match unsafe { InstalledJumpHook::install_minimap_selector_layout() } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!("Minimap selector layout hook unavailable: {error:#}");
                None
            }
        };

    let companion_skill_bar_layout = if install_companion_skill_bar_layout {
        install_companion_skill_bar_layout_hooks(client)
            .context("failed installing companion skill-bar layout hooks")?
    } else {
        InstalledHookGroup::default()
    };

    let gold_eater_npc_interaction_gate = if install_gold_eater_npc_interaction_gate {
        match client.resolve_symbol("GoldEaterNpcInteractionGate") {
            Some(target) => match unsafe {
                InstalledJumpHook::install_gold_eater_npc_interaction_gate(target as *mut c_void)
            } {
                Ok(hook) => Some(hook),
                Err(error) => {
                    log::warn!(
                        "Fortuna NPC interaction gate unavailable at 0x{target:08X}: {error:#}"
                    );
                    None
                }
            },
            None => {
                log::warn!(
                    "Fortuna NPC interaction gate unavailable: manifest is missing GoldEaterNpcInteractionGate"
                );
                None
            }
        }
    } else {
        None
    };

    let family_reward_fxp_active_state = match client
        .resolve_symbol("FamilyRewardFxpActiveStateNormalize")
    {
        Some(target) => match unsafe {
            InstalledJumpHook::install_family_reward_fxp_active_state(target as *mut c_void)
        } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!(
                    "FXP family reward active-state hook unavailable at 0x{target:08X}: {error:#}"
                );
                None
            }
        },
        None => {
            log::warn!(
                "FXP family reward active-state hook unavailable: manifest is missing FamilyRewardFxpActiveStateNormalize"
            );
            None
        }
    };

    Ok(NativeHooks {
        _packet_send: packet_send,
        _packet_recv: packet_recv,
        _client_connection_close: client_connection_close,
        _battle_pass_render: battle_pass_render,
        _role_rendering_hooks: role_rendering_hooks,
        _nscli_capture: nscli_capture,
        _key_bind: key_bind,
        _key_bind_release: key_bind_release,
        _space_target_candidate_filter: space_target_candidate_filter,
        _target_apply_block: target_apply_block,
        _hit_visual_update_guard: hit_visual_update_guard,
        _crash_guards: crash_guards,
        _stock_null_guards: stock_null_guards,
        _fairy_visual_setup: fairy_visual_setup,
        _dragon_fairy_solid_render: dragon_fairy_solid_render,
        _motion_dispatch: motion_dispatch,
        _standard_info_ctor: standard_info_ctor,
        _title_favorite_hooks: title_favorite_hooks,
        _sl_info_update: sl_info_update,
        _sl_info_visibility: sl_info_visibility,
        _motion_skill_event: motion_skill_event,
        _quickslot_inventory_hooks: quickslot_inventory_hooks,
        _sp_perfection_limited_card_accept: sp_perfection_limited_card_accept,
        _sp_perfection_limited_stone_resolver: sp_perfection_limited_stone_resolver,
        _crafting_sp_card_drop_gate: crafting_sp_card_drop_gate,
        _custom_emote_dispatch: custom_emote_dispatch,
        _wing_hooks: wing_hooks,
        _window_message_filter: None,
        _community_quest_button: community_quest_button,
        _minimap_selector_layout: minimap_selector_layout,
        _companion_skill_bar_layout: companion_skill_bar_layout,
        _gold_eater_npc_interaction_gate: gold_eater_npc_interaction_gate,
        _family_reward_fxp_active_state: family_reward_fxp_active_state,
    })
}

fn should_install_packet_hooks(config: &SdkConfig) -> bool {
    config.features.packet.enabled
        || config.features.battle_pass.enabled
        || config.features.community_quests.enabled
        || config.features.raid_list.enabled
        || config.features.ui.enabled
        || config.addons.ranked_widget.enabled
        || config.addons.motion_emote.enabled
}

fn c_string(value: *const c_char) -> Option<String> {
    if value.is_null() {
        return None;
    }
    Some(
        unsafe { CStr::from_ptr(value) }
            .to_string_lossy()
            .into_owned(),
    )
}

fn packet_token_spans(packet: &str) -> Vec<Range<usize>> {
    let bytes = packet.as_bytes();
    let mut spans = Vec::new();
    let mut cursor = 0;

    while cursor < bytes.len() {
        while cursor < bytes.len() && is_nos0577_separator(bytes[cursor]) {
            cursor += 1;
        }

        if cursor >= bytes.len() {
            break;
        }

        let start = cursor;
        while cursor < bytes.len() && !is_nos0577_separator(bytes[cursor]) {
            cursor += 1;
        }
        spans.push(start..cursor);
    }

    spans
}

fn rewrite_upgrade_booster_packet(raw: &str, enabled: bool) -> Option<String> {
    let token_spans = packet_token_spans(raw);
    if token_spans.len() < 4 || &raw[token_spans[0].clone()] != "up_gr" {
        return None;
    }

    let upgrade_type = raw[token_spans[1].clone()].parse::<u8>().ok()?;
    if !matches!(upgrade_type, 1 | 9 | 20 | 25 | 26 | 43) {
        return None;
    }

    const BOOSTER_TOKEN_INDEX: usize = 7;
    let booster_flag = if enabled { "1" } else { "0" };

    // The upgrade callsite and generic transport hooks both see this packet. Once the
    // dedicated flag has been appended, the second pass must preserve the first result.
    if token_spans.len() > BOOSTER_TOKEN_INDEX {
        return Some(raw.to_owned());
    }

    let mut rewritten = raw.to_owned();
    let mut token_count = token_spans.len();
    while token_count <= BOOSTER_TOKEN_INDEX {
        if !rewritten
            .as_bytes()
            .last()
            .is_some_and(|byte| is_nos0577_separator(*byte))
        {
            rewritten.push(' ');
        }
        rewritten.push_str(if token_count == BOOSTER_TOKEN_INDEX {
            booster_flag
        } else {
            "0"
        });
        token_count += 1;
    }

    Some(rewritten)
}

fn is_upgrade_booster_packet(raw: &str) -> bool {
    let token_spans = packet_token_spans(raw);
    if token_spans.len() < 4 || &raw[token_spans[0].clone()] != "up_gr" {
        return false;
    }

    raw[token_spans[1].clone()]
        .parse::<u8>()
        .ok()
        .is_some_and(|upgrade_type| matches!(upgrade_type, 1 | 9 | 20 | 25 | 26 | 43))
}

fn is_nos0577_separator(byte: u8) -> bool {
    byte == b' ' || byte == b'\x0B'
}

fn nos0577_attestation_proof(
    packet: &str,
    token_spans: &[Range<usize>],
    machine_tag: &str,
) -> Option<String> {
    let mut message = Vec::new();
    message.extend_from_slice(NOS0577_ATTESTATION_SCHEME.as_bytes());
    message.push(0x1F);
    message.extend_from_slice(machine_tag.as_bytes());

    for span in token_spans.iter().take(8) {
        message.push(0x1F);
        message.extend_from_slice(packet[span.clone()].as_bytes());
    }

    let mut secret = nos0577_attestation_secret();
    let mac = hmac_sha256(&secret, &message);
    secret.zeroize();
    message.zeroize();

    Some(hex::encode(&mac[..8]))
}

fn packed_nos0577_attestation(raw: &str, token_spans: &[Range<usize>]) -> Option<String> {
    let machine_tag = client_machine_tag()?;
    let proof = nos0577_attestation_proof(raw, token_spans, &machine_tag)?;
    Some(machine_tag + &proof)
}

fn rewrite_nos0577_raw_packet(raw: &str, context: &str, client_hash: &str) -> Option<String> {
    let token_spans = packet_token_spans(raw);
    if token_spans.len() < 7 || &raw[token_spans[0].clone()] != "NoS0577" {
        return None;
    }

    if token_spans.len() == 7 {
        log::warn!("NoS0577 {context} attestation rewrite skipped: missing client hash token");
        return None;
    }

    if token_spans.len() == 8 {
        let mut rewritten = rewrite_nos0577_client_hash(raw, &token_spans, client_hash)?;
        let rewritten_spans = packet_token_spans(&rewritten);
        let packed_attestation = packed_nos0577_attestation(&rewritten, &rewritten_spans)?;
        if !rewritten
            .as_bytes()
            .last()
            .is_some_and(|byte| is_nos0577_separator(*byte))
        {
            rewritten.push(' ');
        }
        rewritten.push_str(&packed_attestation);
        log::warn!("NoS0577 {context} attestation appended");
        return Some(rewritten);
    }

    if token_spans.len() != 9 {
        log::warn!(
            "NoS0577 {context} attestation rewrite skipped tokens={}",
            token_spans.len()
        );
        return None;
    }

    let mut rewritten = rewrite_nos0577_client_hash(raw, &token_spans, client_hash)?;
    let rewritten_spans = packet_token_spans(&rewritten);
    if rewritten_spans.len() != 9 {
        log::warn!(
            "NoS0577 {context} attestation rewrite skipped after client hash replacement tokens={}",
            rewritten_spans.len()
        );
        return None;
    }

    let attestation_span = rewritten_spans[8].clone();
    if attestation_span.len() != NOS0577_PROOF_HEX_LEN {
        log::warn!(
            "NoS0577 {context} attestation rewrite skipped tokens={} attestation_len={}",
            rewritten_spans.len(),
            attestation_span.len()
        );
        return None;
    }

    let packed_attestation = packed_nos0577_attestation(&rewritten, &rewritten_spans)?;
    rewritten.replace_range(attestation_span, &packed_attestation);
    log::warn!("NoS0577 {context} attestation rewrite applied");
    Some(rewritten)
}

fn rewrite_nos0577_client_hash(
    raw: &str,
    token_spans: &[Range<usize>],
    client_hash: &str,
) -> Option<String> {
    let normalized_hash = normalize_nos0577_client_hash(client_hash)?;
    let client_hash_span = token_spans.get(7)?.clone();
    let mut rewritten = raw.to_owned();
    rewritten.replace_range(client_hash_span, &normalized_hash);
    Some(rewritten)
}

fn normalize_nos0577_client_hash(client_hash: &str) -> Option<String> {
    let normalized = client_hash.trim().to_ascii_lowercase();
    if normalized.is_empty() {
        return None;
    }

    Some(normalized)
}

fn rewrite_nos0577_transport_plaintext(plaintext: &[u8]) -> Option<Vec<u8>> {
    let raw = std::str::from_utf8(plaintext).ok()?;
    let client_hash = HOST.nos0577_client_hash()?;
    rewrite_nos0577_raw_packet(raw, "transport", &client_hash).map(String::into_bytes)
}

fn client_machine_tag() -> Option<String> {
    let hypervisor_vendor = detect_hypervisor_vendor();
    let mut components = Vec::new();
    components.extend_from_slice(b"arcane-machine-v1");
    components.push(0x1F);
    components.extend_from_slice(cpu_identity().as_bytes());
    components.push(0x1F);
    components.extend_from_slice(system_volume_serial().unwrap_or(0).to_string().as_bytes());
    components.push(0x1F);
    if let Ok(parallelism) = std::thread::available_parallelism() {
        components.extend_from_slice(parallelism.get().to_string().as_bytes());
    }
    components.push(0x1F);
    if let Some(vendor) = hypervisor_vendor {
        components.extend_from_slice(b"hv:");
        components.extend_from_slice(vendor.as_bytes());
    } else {
        components.extend_from_slice(b"hv:none");
    }

    let mut secret = nos0577_attestation_secret();
    let mac = hmac_sha256(&secret, &components);
    secret.zeroize();
    components.zeroize();

    Some(hex::encode(&mac[..8]))
}

#[cfg(target_arch = "x86")]
fn cpu_identity() -> String {
    use std::arch::x86::__cpuid;
    cpu_identity_from_cpuid(|leaf| unsafe { __cpuid(leaf) })
}

#[cfg(target_arch = "x86_64")]
fn cpu_identity() -> String {
    use std::arch::x86_64::__cpuid;
    cpu_identity_from_cpuid(|leaf| unsafe { __cpuid(leaf) })
}

#[cfg(any(target_arch = "x86", target_arch = "x86_64"))]
fn cpu_identity_from_cpuid<F>(cpuid: F) -> String
where
    F: Fn(u32) -> std::arch::x86::CpuidResult,
{
    let leaf0 = cpuid(0);
    let leaf1 = cpuid(1);
    let mut bytes = Vec::new();
    bytes.extend_from_slice(&leaf0.ebx.to_le_bytes());
    bytes.extend_from_slice(&leaf0.edx.to_le_bytes());
    bytes.extend_from_slice(&leaf0.ecx.to_le_bytes());
    bytes.extend_from_slice(&leaf1.eax.to_le_bytes());
    bytes.extend_from_slice(&leaf1.ebx.to_le_bytes());
    bytes.extend_from_slice(&leaf1.ecx.to_le_bytes());
    bytes.extend_from_slice(&leaf1.edx.to_le_bytes());

    let max_extended = cpuid(0x8000_0000).eax;
    if max_extended >= 0x8000_0004 {
        for leaf in 0x8000_0002..=0x8000_0004 {
            let result = cpuid(leaf);
            bytes.extend_from_slice(&result.eax.to_le_bytes());
            bytes.extend_from_slice(&result.ebx.to_le_bytes());
            bytes.extend_from_slice(&result.ecx.to_le_bytes());
            bytes.extend_from_slice(&result.edx.to_le_bytes());
        }
    }

    String::from_utf8_lossy(&bytes)
        .trim_matches('\0')
        .trim()
        .to_owned()
}

#[cfg(not(any(target_arch = "x86", target_arch = "x86_64")))]
fn cpu_identity() -> String {
    "unknown-cpu".to_owned()
}

#[cfg(any(target_arch = "x86", target_arch = "x86_64"))]
fn detect_hypervisor_vendor() -> Option<String> {
    #[cfg(target_arch = "x86")]
    use std::arch::x86::__cpuid;
    #[cfg(target_arch = "x86_64")]
    use std::arch::x86_64::__cpuid;

    let feature_leaf = unsafe { __cpuid(1) };
    if (feature_leaf.ecx & (1 << 31)) == 0 {
        return None;
    }

    let vendor_leaf = unsafe { __cpuid(0x4000_0000) };
    let mut vendor = [0u8; 12];
    vendor[..4].copy_from_slice(&vendor_leaf.ebx.to_le_bytes());
    vendor[4..8].copy_from_slice(&vendor_leaf.ecx.to_le_bytes());
    vendor[8..12].copy_from_slice(&vendor_leaf.edx.to_le_bytes());

    let vendor = String::from_utf8_lossy(&vendor);
    let vendor = vendor.trim_matches('\0').trim().to_owned();
    (!vendor.is_empty()).then_some(vendor)
}

#[cfg(not(any(target_arch = "x86", target_arch = "x86_64")))]
fn detect_hypervisor_vendor() -> Option<String> {
    None
}

fn system_volume_serial() -> Option<u32> {
    let drive = std::env::var("SystemDrive").unwrap_or_else(|_| "C:".to_owned());
    let root = if drive.ends_with('\\') {
        drive
    } else {
        format!("{drive}\\")
    };
    let root = wide_null(&root);
    let mut serial = 0u32;
    let ok = unsafe {
        GetVolumeInformationW(
            root.as_ptr(),
            std::ptr::null_mut(),
            0,
            &mut serial,
            std::ptr::null_mut(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
            0,
        )
    };
    (ok != 0).then_some(serial)
}

fn wide_null(input: &str) -> Vec<u16> {
    input.encode_utf16().chain(std::iter::once(0)).collect()
}

fn nos0577_attestation_secret() -> Vec<u8> {
    if let Some(secret) = option_env!("ARCANE_NOS0577_SECRET") {
        if !secret.is_empty() {
            return secret.as_bytes().to_vec();
        }
    }

    let mut secret = NOS0577_SECRET_OBFUSCATED.to_vec();
    for (index, byte) in secret.iter_mut().enumerate() {
        *byte ^= nos0577_secret_mask(index);
    }
    secret
}

fn nos0577_secret_mask(index: usize) -> u8 {
    0x5D ^ (((index.wrapping_mul(37)).wrapping_add(0xA9)) & 0xFF) as u8
}

fn hmac_sha256(key: &[u8], message: &[u8]) -> [u8; 32] {
    let mut normalized_key = [0u8; NOS0577_HMAC_BLOCK_SIZE];
    if key.len() > NOS0577_HMAC_BLOCK_SIZE {
        let digest = Sha256::digest(key);
        normalized_key[..digest.len()].copy_from_slice(&digest);
    } else {
        normalized_key[..key.len()].copy_from_slice(key);
    }

    let mut inner_pad = [0x36u8; NOS0577_HMAC_BLOCK_SIZE];
    let mut outer_pad = [0x5Cu8; NOS0577_HMAC_BLOCK_SIZE];
    for index in 0..NOS0577_HMAC_BLOCK_SIZE {
        inner_pad[index] ^= normalized_key[index];
        outer_pad[index] ^= normalized_key[index];
    }

    let mut inner = Sha256::new();
    inner.update(inner_pad);
    inner.update(message);
    let inner_hash = inner.finalize();

    let mut outer = Sha256::new();
    outer.update(outer_pad);
    outer.update(inner_hash);
    let digest = outer.finalize();

    normalized_key.zeroize();
    inner_pad.zeroize();
    outer_pad.zeroize();

    let mut output = [0u8; 32];
    output.copy_from_slice(&digest);
    output
}

unsafe fn packet_header_bytes<'a>(packet: *const c_char) -> Option<&'a [u8]> {
    if packet.is_null() {
        return None;
    }

    let bytes = packet as *const u8;
    let starts_with_hash = unsafe { *bytes == b'#' };
    let mut len = 0usize;
    loop {
        let byte = unsafe { *bytes.add(len) };
        if byte == 0 || byte == b' ' || (starts_with_hash && byte == b'^') {
            break;
        }
        len += 1;
    }

    if len == 0 {
        return None;
    }
    Some(unsafe { std::slice::from_raw_parts(bytes, len) })
}

fn recv_packet_requires_owned_text(header: &[u8], should_capture: bool) -> bool {
    should_capture
        || matches!(
            header,
            b"cqst"
                | b"arc_tmr"
                | b"arc_spset"
                | b"gest"
                | b"geres"
                | b"gefin"
                | b"ark_boss"
                | b"mapout"
                | b"rbxdrop"
                | b"ftpt"
                | b"arc_tblk"
                | b"arc_gtalk"
                | b"ark_ico"
                | b"c_map"
                | b"mapclear"
                | b"at"
                | b"NsTeST"
                | b"failc"
                | b"pski"
                | b"dpski"
                | b"petski"
                | b"sc_p"
                | b"sc_n"
                | b"sc_p_cts"
                | b"sc_p_stc"
        )
}

fn packet_has_header(packet: &str, header: &str) -> bool {
    let bytes = packet.as_bytes();
    let header = header.as_bytes();
    if !bytes.starts_with(header) {
        return false;
    }
    match bytes.get(header.len()) {
        Some(byte) => *byte == b' ' || *byte == b'^' || *byte == 0,
        None => true,
    }
}

fn read_space_delimited_field<'a>(packet: &'a str, cursor: &mut usize) -> Option<&'a str> {
    while *cursor < packet.len() && packet.as_bytes()[*cursor] == b' ' {
        *cursor += 1;
    }
    if *cursor >= packet.len() {
        return None;
    }

    let end = packet[*cursor..]
        .find(' ')
        .map(|offset| *cursor + offset)
        .unwrap_or(packet.len());
    let field = &packet[*cursor..end];
    *cursor = if end < packet.len() { end + 1 } else { end };
    Some(field)
}

fn trim_ascii_whitespace(value: &str) -> &str {
    value.trim_matches(|character: char| character.is_ascii_whitespace())
}

fn matches_ignore_ascii_case(value: &str, expected: &str) -> bool {
    value.eq_ignore_ascii_case(expected)
}

fn format_map_boss_template(template: &str, current: i32, target: i32) -> String {
    template
        .replace("{current}", &current.to_string())
        .replace("{target}", &target.to_string())
        .replace("{x}", &current.to_string())
        .replace("{y}", &target.to_string())
}

fn packet_closes_native_windows(direction: PacketDirection, packet: &str) -> bool {
    match direction {
        PacketDirection::Sent => packet_has_header(packet, "NoS0577"),
        PacketDirection::Received => {
            packet_has_header(packet, "NsTeST") || packet_has_header(packet, "failc")
        }
    }
}

fn packet_requests_channel_change(direction: PacketDirection, packet: &str) -> bool {
    matches!(direction, PacketDirection::Sent) && packet_has_header(packet, "arc_ch")
}

fn packet_clears_map_boss_widget(direction: PacketDirection, packet: &str) -> bool {
    if !matches!(direction, PacketDirection::Received) {
        return false;
    }

    packet_has_header(packet, "at")
        || packet_has_header(packet, "c_map")
        || packet_has_header(packet, "mapclear")
        || packet_has_header(packet, "mapout")
}

fn packet_clears_role_rank_icons(direction: PacketDirection, packet: &str) -> bool {
    if !matches!(direction, PacketDirection::Received) {
        return false;
    }

    packet_has_header(packet, "mapclear") || packet_has_header(packet, "mapout")
}

fn advance_native_generation(generation: &AtomicU32) -> u32 {
    let previous = generation
        .fetch_update(Ordering::AcqRel, Ordering::Acquire, |current| {
            Some(current.wrapping_add(1).max(1))
        })
        .unwrap_or_else(|current| current);
    previous.wrapping_add(1).max(1)
}

fn apply_native_generation_invalidation(flags: u32) {
    if (flags & NATIVE_INVALIDATE_SCREEN) != 0 {
        advance_native_generation(&NATIVE_SCREEN_GENERATION);
    }
    if (flags & NATIVE_INVALIDATE_WORLD) != 0 {
        advance_native_generation(&NATIVE_WORLD_GENERATION);
    }

    let screen_generation = NATIVE_SCREEN_GENERATION.load(Ordering::Acquire);
    let world_generation = NATIVE_WORLD_GENERATION.load(Ordering::Acquire);
    let ui_thread_id = WINDOW_MESSAGE_FILTER.hook_thread_id.load(Ordering::Acquire);
    crash_report::set_generations(screen_generation, world_generation);
    unsafe {
        arcane_native_safety_set_context(ui_thread_id, screen_generation, world_generation);
    }
}

fn commit_pending_native_generation_invalidation() {
    let flags = NATIVE_PENDING_GENERATION_INVALIDATION.swap(0, Ordering::AcqRel);
    if flags != 0 {
        apply_native_generation_invalidation(flags);
    }
}

fn invalidate_native_generations_for_packet(direction: PacketDirection, packet: &str) {
    let screen_transition = packet_closes_native_windows(direction, packet);
    let world_transition = screen_transition
        || (matches!(direction, PacketDirection::Received)
            && (packet_has_header(packet, "at")
                || packet_has_header(packet, "c_map")
                || packet_has_header(packet, "mapclear")
                || packet_has_header(packet, "mapout")));
    if !screen_transition && !world_transition {
        return;
    }

    if screen_transition {
        // Screen transitions are staged atomically by close_native_windows_for_screen_packet.
        // Advancing here would invalidate the cached window leases before their UI-thread close.
        return;
    }

    // Keep the old generation alive until the UI thread has hidden root-level widgets. Clearing
    // generations here would discard their leases before commit_ui can reach the live controls.
    NATIVE_PENDING_GENERATION_INVALIDATION.fetch_or(
        NATIVE_INVALIDATE_SCREEN | NATIVE_INVALIDATE_WORLD,
        Ordering::AcqRel,
    );
}

fn close_native_windows_for_screen_packet(direction: PacketDirection, packet: &str) {
    if !packet_closes_native_windows(direction, packet) {
        return;
    }

    close_native_windows_for_confirmed_screen_exit();
}

fn close_native_windows_for_confirmed_screen_exit() {
    COMMUNITY_QUEST_NATIVE_RUNTIME.close_for_screen_exit();
    STATUS_TIMER_NATIVE_RUNTIME.close_for_screen_exit();
    GOLD_EATER_NATIVE_RUNTIME.close_for_screen_exit();
    MAP_BOSS_WIDGET_NATIVE_RUNTIME.clear();
    RAID_BOX_DROP_NATIVE_RUNTIME.clear_active();
    // All window state is now staged. The close commit advances both generations before it
    // touches native controls, because the stock transition may already have freed its tree by
    // the time the posted UI-thread commit is drained.
    NATIVE_PENDING_GENERATION_INVALIDATION.fetch_or(
        NATIVE_INVALIDATE_SCREEN | NATIVE_INVALIDATE_WORLD,
        Ordering::AcqRel,
    );
    NATIVE_UI_COMMITS.request(UI_COMMIT_CLOSE_TRANSITIONS);

    dispatch_native_close_commit();
}

fn close_native_windows_for_channel_change_request(direction: PacketDirection, packet: &str) {
    if !packet_requests_channel_change(direction, packet) {
        return;
    }

    // arc_ch is emitted by the channel selector at click time, before the server-side redirect.
    // Hide immediately, but keep generations valid until the confirmed screen transition so a
    // rejected request can safely return to the current world and reopen its native windows.
    COMMUNITY_QUEST_NATIVE_RUNTIME.close_for_screen_exit();
    STATUS_TIMER_NATIVE_RUNTIME.close_for_screen_exit();
    GOLD_EATER_NATIVE_RUNTIME.close_for_channel_change_request();
    MAP_BOSS_WIDGET_NATIVE_RUNTIME.clear();
    RAID_BOX_DROP_NATIVE_RUNTIME.clear_active();
    NATIVE_UI_COMMITS.request(UI_COMMIT_CLOSE_TRANSITIONS);

    dispatch_native_close_commit();
}

fn dispatch_native_close_commit() {
    let ui_thread_id = WINDOW_MESSAGE_FILTER.hook_thread_id.load(Ordering::Acquire);
    if ui_thread_id == 0 {
        return;
    }

    if unsafe { GetCurrentThreadId() } == ui_thread_id {
        apply_native_ui_commits(NATIVE_UI_COMMITS.take_for_thread(ui_thread_id));
    } else {
        unsafe {
            let _ = PostThreadMessageW(ui_thread_id, WM_NULL, 0, 0);
        }
    }
}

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

fn community_quest_remaining_text(remaining_minutes: i32) -> String {
    format_remaining_minutes(remaining_minutes)
}

fn format_remaining_minutes(remaining_minutes: i32) -> String {
    let remaining_minutes = remaining_minutes.max(0);
    let days = remaining_minutes / 1440;
    let hours = (remaining_minutes % 1440) / 60;
    let minutes = remaining_minutes % 60;
    if days > 0 {
        format!("{days}d, {hours}h, {minutes}m")
    } else if hours > 0 {
        format!("{hours}h, {minutes}m")
    } else {
        format!("{minutes}m")
    }
}

fn battle_pass_progress_text(
    current_value: i32,
    target_value: i32,
    remaining_minutes: Option<i32>,
) -> String {
    let mut progress = format!("({current_value}/{target_value})");
    if let Some(remaining_minutes) = remaining_minutes {
        let _ = write!(
            progress,
            "    Time remaining: {}",
            format_remaining_minutes(remaining_minutes)
        );
    }
    progress
}

unsafe fn populate_nscli_catalog(catalog: &NscliCatalog, list: *const RawNscliList) {
    if list.is_null() {
        return;
    }

    let length = unsafe { (*list).length as usize };
    if length == 0 || length > 65_536 {
        return;
    }

    let items = unsafe { (*list).items };
    if items.is_null() {
        return;
    }

    for index in 0..length {
        let entry = unsafe { *items.add(index) };
        if entry.is_null() {
            continue;
        }

        let vnum = unsafe { (*entry).vnum };
        let value = unsafe { (*entry).value };
        let text = if value.is_null() {
            String::new()
        } else {
            unsafe { read_client_delphi_ansi_string_lossy(value) }
        };
        catalog.insert(vnum, text);
    }
}

unsafe fn read_client_delphi_ansi_string_lossy(value: *const c_char) -> String {
    if value.is_null() {
        return String::new();
    }

    let length_ptr = unsafe { value.cast::<u8>().sub(size_of::<u32>()).cast::<u32>() };
    let length = unsafe { *length_ptr as usize };
    if length > 1_048_576 {
        return unsafe { CStr::from_ptr(value) }
            .to_string_lossy()
            .into_owned();
    }

    let bytes = unsafe { std::slice::from_raw_parts(value.cast::<u8>(), length) };
    if !bytes.contains(&0) {
        return String::from_utf8_lossy(bytes).into_owned();
    }

    let mut normalized = Vec::with_capacity(bytes.len());
    normalized.extend(
        bytes
            .iter()
            .map(|byte| if *byte == 0 { b' ' } else { *byte }),
    );
    String::from_utf8_lossy(&normalized).into_owned()
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_process_attach(module_handle: *mut c_void) {
    HOST.process_attach(module_handle as usize);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_on_show_nostale_splash(module_handle: *mut c_void) {
    HOST.process_attach(module_handle as usize);
    HOST.on_show_nostale_splash();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_on_free_nostale_splash(module_handle: *mut c_void) {
    HOST.process_attach(module_handle as usize);
    HOST.on_free_nostale_splash();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_show_stock_splash() {
    stock_splash::show();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_free_stock_splash() {
    stock_splash::free();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_forward_packet(direction: u8, packet: *const c_char) {
    let direction = match direction {
        0 => PacketDirection::Sent,
        _ => PacketDirection::Received,
    };

    if let Some(packet) = c_string(packet) {
        HOST.forward_packet(direction, packet);
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_forward_hook_event(name: *const c_char) {
    if let Some(name) = c_string(name) {
        HOST.forward_hook(name);
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_community_quest_native_button_clicked() {
    log::warn!("Community quest native button clicked");
    COMMUNITY_QUEST_NATIVE_RUNTIME.open_from_native_button();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_community_quest_native_window_closed() {
    COMMUNITY_QUEST_NATIVE_RUNTIME.clear_active();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_community_quest_native_tab_changed(tab_index: u32) {
    COMMUNITY_QUEST_NATIVE_RUNTIME.set_active_tab(tab_index);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_status_timer_native_button_clicked() {
    STATUS_TIMER_NATIVE_RUNTIME.open_from_native_button();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_specialist_build_set_native_button_clicked(
    set_index: u32,
    transport_id: u64,
) {
    SPECIALIST_BUILD_SET_NATIVE_RUNTIME.select_from_native_button(set_index, transport_id);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_status_timer_native_window_closed() {
    STATUS_TIMER_NATIVE_RUNTIME.clear_active();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_title_favorite_native_clicked(title_id: i32, favorite: i32) -> i32 {
    if title_id < 0 {
        return 0;
    }
    TITLE_FAVORITE_NATIVE_RUNTIME.set_favorite(title_id, favorite != 0) as i32
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_title_favorite_filter_native_clicked(favorites_only: i32) -> i32 {
    TITLE_FAVORITE_NATIVE_RUNTIME.set_favorites_only(favorites_only != 0) as i32
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_gold_eater_native_spin_clicked() {
    GOLD_EATER_NATIVE_RUNTIME.spin_from_native_button();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_gold_eater_native_window_closed() {
    GOLD_EATER_NATIVE_RUNTIME.clear_active();
}

// ===================== Raid box drop-preview window =====================
// Drives the native VCL form built in bridge.c. Decodes the server `rbxdrop`
// packet and pushes icon/name/chance rows. Trigger is temporary (F8 toggle)
// until the inventory right-click hook is RE'd.
const RAID_BOX_DROP_MAX_ROWS: usize = 8;

struct RaidBoxDropDisplayRow {
    item_vnum: u32,
    amount: u32,
    name: CString,
    chance: CString,
}

#[derive(Default)]
struct RaidBoxDropNativeRuntimeState {
    rows: ParkingMutex<Vec<RaidBoxDropDisplayRow>>,
    visible: std::sync::atomic::AtomicBool,
}

static RAID_BOX_DROP_NATIVE_RUNTIME: Lazy<RaidBoxDropNativeRuntimeState> =
    Lazy::new(RaidBoxDropNativeRuntimeState::default);

impl RaidBoxDropNativeRuntimeState {
    fn handle_recv_packet(&self, packet: &str) {
        let Some(rows) = parse_raid_box_drop_packet(packet) else {
            return;
        };
        *self.rows.lock() = rows;
        NATIVE_UI_COMMITS.request(UI_COMMIT_RAID_BOX);
    }

    fn render(&self) -> bool {
        unsafe {
            if arcane_set_raid_box_drop_window_visible(1) == 0 {
                return false;
            }
            let _ = arcane_clear_raid_box_drop_window_rows();
        }
        let rows = self.rows.lock();
        for (index, row) in rows.iter().take(RAID_BOX_DROP_MAX_ROWS).enumerate() {
            unsafe {
                let _ = arcane_update_raid_box_drop_window_row(
                    index as u32,
                    row.item_vnum,
                    row.amount,
                    row.name.as_ptr(),
                    row.chance.as_ptr(),
                    1,
                );
            }
        }
        self.visible.store(true, Ordering::Release);
        true
    }

    fn hide(&self) {
        unsafe {
            let _ = arcane_hide_existing_raid_box_drop_window();
        }
        self.visible.store(false, Ordering::Release);
    }

    fn toggle_test(&self) {
        if self.visible.load(Ordering::Acquire) {
            self.hide();
            return;
        }
        if self.rows.lock().is_empty() {
            *self.rows.lock() = raid_box_drop_test_rows();
        }
        let _ = self.render();
    }

    fn clear_active(&self) {
        self.visible.store(false, Ordering::Release);
    }

    fn commit_close(&self) {
        unsafe {
            let _ = arcane_hide_existing_raid_box_drop_window();
        }
        self.visible.store(false, Ordering::Release);
    }
}

fn raid_box_drop_make_row(
    item_vnum: u32,
    amount: u32,
    chance_basis_points: i32,
) -> RaidBoxDropDisplayRow {
    let name = if amount > 1 {
        format!("#{item_vnum} x{amount}")
    } else {
        format!("#{item_vnum}")
    };
    let chance = format!("{:.2}%", chance_basis_points as f64 / 100.0);
    RaidBoxDropDisplayRow {
        item_vnum,
        amount,
        name: CString::new(name).unwrap_or_default(),
        chance: CString::new(chance).unwrap_or_default(),
    }
}

fn parse_raid_box_drop_packet(packet: &str) -> Option<Vec<RaidBoxDropDisplayRow>> {
    let tokens: Vec<&str> = packet.split_whitespace().collect();
    if tokens.len() < 5 || tokens[0] != "rbxdrop" {
        return None;
    }
    let count: usize = tokens[4].parse().ok()?;
    let mut rows = Vec::with_capacity(count);
    for token in tokens.iter().skip(5).take(count) {
        let mut fields = token.split('.');
        let item_vnum: u32 = fields.next()?.parse().ok()?;
        let amount: u32 = fields.next()?.parse().ok()?;
        let _upgrade: i32 = fields.next()?.parse().ok()?;
        let chance_basis_points: i32 = fields.next()?.parse().ok()?;
        rows.push(raid_box_drop_make_row(
            item_vnum,
            amount,
            chance_basis_points,
        ));
    }
    Some(rows)
}

fn raid_box_drop_test_rows() -> Vec<RaidBoxDropDisplayRow> {
    [
        (1024u32, 1u32, 2500i32),
        (4779, 1, 1500),
        (2282, 10, 4000),
        (1030, 5, 1000),
    ]
    .iter()
    .map(|(vnum, amount, bp)| raid_box_drop_make_row(*vnum, *amount, *bp))
    .collect()
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_raid_box_drop_native_window_closed() {
    RAID_BOX_DROP_NATIVE_RUNTIME.clear_active();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_upgrade_booster_native_toggle_clicked() -> i32 {
    let enabled = UPGRADE_BOOSTER_ENABLED.fetch_xor(true, Ordering::AcqRel) ^ true;
    i32::from(enabled)
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_upgrade_booster_native_is_enabled() -> i32 {
    i32::from(UPGRADE_BOOSTER_ENABLED.load(Ordering::Acquire))
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_upgrade_booster_native_reset() {
    UPGRADE_BOOSTER_ENABLED.store(false, Ordering::Release);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_rewrite_sent_packet(packet: *mut c_char) -> i32 {
    if packet.is_null() {
        return 0;
    }

    let Some(raw) = c_string(packet) else {
        return 0;
    };
    let is_nos0577 = packet_has_header(&raw, "NoS0577");
    let Some(rewritten) = HOST.rewrite_nos0577_attestation(&raw) else {
        if is_nos0577 {
            let token_spans = packet_token_spans(&raw);
            let md5_len = token_spans.get(7).map_or(0, Range::len);
            if token_spans.len() == 7 {
                log::warn!("NoS0577 high-level attestation append deferred to transport layer");
            } else {
                log::warn!(
                    "NoS0577 attestation rewrite skipped tokens={} md5_len={}",
                    token_spans.len(),
                    md5_len
                );
            }
        }
        return 0;
    };
    if rewritten.len() != raw.len() {
        if is_nos0577 {
            log::warn!(
                "NoS0577 attestation rewrite skipped length mismatch old={} new={}",
                raw.len(),
                rewritten.len()
            );
        }
        return 0;
    }

    unsafe {
        std::ptr::copy_nonoverlapping(rewritten.as_ptr(), packet.cast::<u8>(), rewritten.len());
    }
    if is_nos0577 {
        log::warn!("NoS0577 attestation rewrite applied");
    }
    1
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_rewrite_sent_packet_alloc(packet: *const c_char) -> *mut c_char {
    if packet.is_null() {
        return std::ptr::null_mut();
    }

    let Some(raw) = c_string(packet) else {
        return std::ptr::null_mut();
    };
    let mut rewritten = HOST
        .rewrite_nos0577_attestation(&raw)
        .unwrap_or_else(|| raw.clone());

    if is_upgrade_booster_packet(&rewritten) {
        let enabled = UPGRADE_BOOSTER_ENABLED.swap(false, Ordering::AcqRel);
        let button_active = unsafe { arcane_upgrade_booster_button_is_active() != 0 };
        unsafe { arcane_upgrade_booster_button_reset_active() };
        if let Some(upgrade_packet) =
            rewrite_upgrade_booster_packet(&rewritten, enabled && button_active)
        {
            rewritten = upgrade_packet;
        }
    }

    if rewritten == raw {
        return std::ptr::null_mut();
    }

    CString::new(rewritten)
        .map(CString::into_raw)
        .unwrap_or(std::ptr::null_mut())
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_free_rust_c_string(value: *mut c_char) {
    if !value.is_null() {
        unsafe {
            let _ = CString::from_raw(value);
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_sync_companion_skill_bar_layout_now() -> i32 {
    i32::from(COMPANION_SKILL_BAR_LAYOUT_RUNTIME.sync())
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_is_space_target_blocked(visual_type: i32, entity_id: i32) -> i32 {
    if visual_type <= 0 || entity_id <= 0 {
        return 0;
    }

    i32::from(
        SPACE_TARGET_BLOCKS
            .lock()
            .contains(&(visual_type, entity_id)),
    )
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_is_space_target_entity_blocked(visual_type: i32, entity_id: i32) -> i32 {
    if visual_type <= 0 || entity_id <= 0 {
        return 0;
    }

    let blocks = SPACE_TARGET_BLOCKS.lock();
    if blocks.contains(&(visual_type, entity_id)) {
        return 1;
    }

    i32::from(
        blocks
            .iter()
            .any(|(_, blocked_entity_id)| *blocked_entity_id == entity_id),
    )
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_on_target_apply(visual_type: i32, entity_id: i32) {
    if let Some(packet) = guard_talk_npc_req_packet(visual_type, entity_id) {
        if let Some(gateway) = ACT4_GUARD_GATEWAY.lock().as_ref() {
            let _ = gateway.send(&packet);
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_on_client_connection_closing() {
    UPGRADE_BOOSTER_ENABLED.store(false, Ordering::Release);
    close_native_windows_for_confirmed_screen_exit();
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_capture_sent_packet(packet: *const c_char) {
    let sent_header = unsafe { packet_header_bytes(packet) };
    let closes_native_windows = sent_header.is_some_and(|header| header == b"NoS0577");
    let requests_channel_change = sent_header.is_some_and(|header| header == b"arc_ch");
    let should_capture = PACKET_CAPTURE_RUNTIME.should_capture(PacketDirection::Sent, packet);
    if !closes_native_windows && !requests_channel_change && !should_capture {
        return;
    }
    if let Some(packet) = c_string(packet) {
        close_native_windows_for_channel_change_request(PacketDirection::Sent, packet.as_str());
        invalidate_native_generations_for_packet(PacketDirection::Sent, packet.as_str());
        close_native_windows_for_screen_packet(PacketDirection::Sent, packet.as_str());
        if should_capture {
            HOST.forward_packet(PacketDirection::Sent, packet);
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_capture_recv_packet(packet: *const c_char) {
    let received_header = unsafe { packet_header_bytes(packet) };
    let is_minimap_layout_state = received_header.is_some_and(|header| header == b"at");
    let is_community_quest_state = received_header.is_some_and(|header| header == b"cqst");
    let is_status_timer_state = received_header.is_some_and(|header| header == b"arc_tmr");
    let is_specialist_build_set_state =
        received_header.is_some_and(|header| header == b"arc_spset");
    let is_gold_eater_state = received_header
        .is_some_and(|header| header == b"gest" || header == b"geres" || header == b"gefin");
    let is_map_boss_widget_state =
        received_header.is_some_and(|header| header == b"ark_boss" || header == b"mapout");
    let is_raid_box_drop_state = received_header.is_some_and(|header| header == b"rbxdrop");
    let is_ftpt_state = received_header.is_some_and(|header| header == b"ftpt");
    let is_space_target_block_state = received_header.is_some_and(|header| header == b"arc_tblk");
    let is_guard_talkable = received_header.is_some_and(|header| header == b"arc_gtalk");
    let is_role_rank_icon_state = received_header.is_some_and(|header| header == b"ark_ico");
    let is_space_target_block_clear =
        received_header.is_some_and(|header| header == b"c_map" || header == b"mapclear");
    let is_companion_skill_bar_state =
        received_header.is_some_and(is_companion_skill_bar_state_packet);
    let is_companion_skill_bar_layout_refresh =
        received_header.is_some_and(is_companion_skill_bar_layout_refresh_packet);
    if is_minimap_layout_state {
        GOLD_EATER_NATIVE_RUNTIME.allow_after_world_entry();
    }
    let should_capture = PACKET_CAPTURE_RUNTIME.should_capture(PacketDirection::Received, packet);
    let packet_text = if received_header
        .is_some_and(|header| recv_packet_requires_owned_text(header, should_capture))
        || (received_header.is_none() && should_capture)
    {
        c_string(packet)
    } else {
        None
    };
    if let Some(packet) = packet_text.as_deref() {
        if packet_clears_map_boss_widget(PacketDirection::Received, packet) {
            MAP_BOSS_WIDGET_NATIVE_RUNTIME.clear();
            NATIVE_UI_COMMITS.request(UI_COMMIT_MAP_BOSS | UI_COMMIT_MINIMAP);
        }
        invalidate_native_generations_for_packet(PacketDirection::Received, packet);
        if packet_clears_role_rank_icons(PacketDirection::Received, packet) {
            clear_role_rank_icons();
        }
    }
    if is_companion_skill_bar_state {
        if let Some(packet) = packet_text.as_deref() {
            COMPANION_SKILL_BAR_LAYOUT_RUNTIME.update_slot_state_from_packet(packet);
        }
        COMPANION_SKILL_BAR_LAYOUT_RUNTIME.request_state_settle_sync();
        NATIVE_UI_COMMITS.request(UI_COMMIT_COMPANION);
    }
    if is_companion_skill_bar_layout_refresh {
        COMPANION_SKILL_BAR_LAYOUT_RUNTIME.request_delayed_sync_burst();
        NATIVE_UI_COMMITS.request(UI_COMMIT_COMPANION | UI_COMMIT_MINIMAP);
    }
    if is_companion_skill_bar_state || is_companion_skill_bar_layout_refresh {
        ANCELLOAN_SKILL_BAR_HIDE_RUNTIME.request_settle_sync();
    }
    if is_minimap_layout_state {
        NATIVE_UI_COMMITS.request(UI_COMMIT_MINIMAP);
    }
    if let Some(packet) = packet_text {
        close_native_windows_for_screen_packet(PacketDirection::Received, packet.as_str());
        if !should_capture
            && !is_community_quest_state
            && !is_status_timer_state
            && !is_specialist_build_set_state
            && !is_gold_eater_state
            && !is_map_boss_widget_state
            && !is_raid_box_drop_state
            && !is_ftpt_state
            && !is_space_target_block_state
            && !is_guard_talkable
            && !is_role_rank_icon_state
            && !is_space_target_block_clear
            && !is_companion_skill_bar_state
            && !is_companion_skill_bar_layout_refresh
        {
            return;
        }
        if should_capture {
            HOST.forward_packet(PacketDirection::Received, packet.clone());
        }
        if is_community_quest_state {
            COMMUNITY_QUEST_NATIVE_RUNTIME.handle_recv_packet(packet.as_str());
        }
        if is_status_timer_state {
            STATUS_TIMER_NATIVE_RUNTIME.handle_recv_packet(packet.as_str());
        }
        if is_specialist_build_set_state {
            SPECIALIST_BUILD_SET_NATIVE_RUNTIME.handle_recv_packet(packet.as_str());
        }
        if is_gold_eater_state {
            GOLD_EATER_NATIVE_RUNTIME.handle_recv_packet(packet.as_str());
        }
        if is_map_boss_widget_state {
            MAP_BOSS_WIDGET_NATIVE_RUNTIME.handle_recv_packet(packet.as_str());
        }
        if is_raid_box_drop_state {
            RAID_BOX_DROP_NATIVE_RUNTIME.handle_recv_packet(packet.as_str());
        }
        if is_ftpt_state {
            FTPT_GAUGE_TEXT_RUNTIME.handle_recv_packet(packet.as_str());
        }
        if is_space_target_block_state {
            handle_space_target_block_packet(packet.as_str());
        }
        if is_guard_talkable {
            handle_guard_talkable_packet(packet.as_str());
        }
        if is_role_rank_icon_state {
            handle_role_rank_icon_packet(packet.as_str());
        }
        if is_space_target_block_clear {
            clear_space_target_blocks();
            clear_guard_talkable_ids();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[repr(C)]
    #[derive(Clone, Copy, Default)]
    struct ArcaneNativeLease {
        object: usize,
        expected_vtable: usize,
        owner: usize,
        expected_owner_vtable: usize,
        identity_address: usize,
        identity_value: usize,
        generation: u32,
        ui_thread_id: u32,
    }

    unsafe extern "C" {
        fn arcane_native_lease_validate(
            lease: *const ArcaneNativeLease,
            current_generation: u32,
            current_thread_id: u32,
            required_size: usize,
            require_write: i32,
        ) -> i32;
        fn arcane_native_lease_clear(lease: *mut ArcaneNativeLease);
        fn arcane_native_safety_set_context(
            ui_thread_id: u32,
            screen_generation: u32,
            world_generation: u32,
        );
        fn arcane_crash_guard_test_hit_aux_branch(entity: usize, read_count: *mut u32) -> i32;
        fn arcane_crash_guard_test_hit_callback(
            visual: usize,
            entity: usize,
            visual_kind: u32,
            callback_count: *mut u32,
        ) -> i32;
        fn arcane_crash_guard_test_target_entry(
            context: usize,
            entity: usize,
            out_context: *mut usize,
            out_entity: *mut usize,
        ) -> i32;
        fn arcane_stock_null_guard_test_native_ui_member(window: usize, out_value: *mut i32)
        -> i32;
        fn arcane_stock_null_guard_test_world_player(manager_root_address: usize) -> i32;
        fn arcane_stock_null_guard_test_glyph(
            glyph: usize,
            font_global_address: usize,
            out_glyph: *mut usize,
            out_font: *mut usize,
        ) -> i32;
        fn arcane_install_hook_transaction_test_hook(
            target: *mut c_void,
            overwrite_len: u32,
        ) -> *mut ArcaneJumpHookHandle;
    }

    extern "C" fn native_lease_test_vtable_marker() {}

    #[test]
    fn native_lease_rejects_generation_vtable_and_thread_changes() {
        use windows_sys::Win32::System::Memory::{
            MEM_COMMIT, MEM_RELEASE, MEM_RESERVE, PAGE_READWRITE, VirtualAlloc, VirtualFree,
        };

        let page = unsafe {
            VirtualAlloc(
                std::ptr::null(),
                4096,
                MEM_COMMIT | MEM_RESERVE,
                PAGE_READWRITE,
            )
        };
        assert!(!page.is_null(), "VirtualAlloc failed");
        let object = page as usize;
        let vtable = native_lease_test_vtable_marker as usize;
        unsafe {
            std::ptr::write(object as *mut usize, vtable);
        }
        let thread_id = unsafe { GetCurrentThreadId() };
        unsafe {
            arcane_native_safety_set_context(thread_id, 7, 9);
        }
        let mut lease = ArcaneNativeLease {
            object,
            expected_vtable: vtable,
            generation: 7,
            ui_thread_id: thread_id,
            ..Default::default()
        };

        assert_eq!(
            unsafe { arcane_native_lease_validate(&lease, 7, thread_id, 16, 1) },
            1
        );
        assert_eq!(
            unsafe { arcane_native_lease_validate(&lease, 8, thread_id, 16, 1) },
            0
        );
        unsafe {
            std::ptr::write(object as *mut usize, vtable.wrapping_add(1));
        }
        assert_eq!(
            unsafe { arcane_native_lease_validate(&lease, 7, thread_id, 16, 1) },
            0
        );
        unsafe {
            std::ptr::write(object as *mut usize, vtable);
        }
        let thread_lease = lease;
        assert_eq!(
            std::thread::spawn(move || unsafe {
                arcane_native_lease_validate(&thread_lease, 7, GetCurrentThreadId(), 16, 1)
            })
            .join()
            .unwrap(),
            0
        );

        unsafe {
            arcane_native_lease_clear(&mut lease);
        }
        assert_eq!(lease.object, 0);
        assert_eq!(lease.expected_vtable, 0);
        unsafe {
            VirtualFree(page, 0, MEM_RELEASE);
        }
    }

    fn production_lib_source() -> &'static str {
        let source = include_str!("lib.rs");
        source
            .split_once("\n#[cfg(test)]\r\nmod tests")
            .or_else(|| source.split_once("\n#[cfg(test)]\nmod tests"))
            .map(|(production, _)| production)
            .unwrap_or(source)
    }

    static ROLE_RANK_ICON_TEST_LOCK: std::sync::OnceLock<std::sync::Mutex<()>> =
        std::sync::OnceLock::new();

    fn role_rank_icon_test_guard() -> std::sync::MutexGuard<'static, ()> {
        ROLE_RANK_ICON_TEST_LOCK
            .get_or_init(|| std::sync::Mutex::new(()))
            .lock()
            .expect("role rank icon test lock should not be poisoned")
    }

    #[test]
    fn wing_raw_override_keeps_owner_guard_but_pre_resolve_uses_style_level_only() {
        let catalog = WingDisplayCatalog {
            source: Some("test".to_owned()),
            raw_overrides_by_raw_id: BTreeMap::from([(12_345, 54_321)]),
            style_level_overrides: BTreeMap::from([(222, BTreeMap::from([(10, 65_432)]))]),
        };
        WING_DISPLAY_RUNTIME.replace_from_catalog(&catalog);

        let mut wing = [0i32; 5];
        wing[4] = 12_345;
        let wing_ptr = wing.as_mut_ptr().cast::<c_void>();

        let mut player_owner = [0u8; ROLE_VISUAL_ENTITY_TYPE_OFFSET + 1];
        player_owner[ROLE_VISUAL_ENTITY_TYPE_OFFSET] = ROLE_VISUAL_ENTITY_PLAYER_TYPE;
        let player_owner_ptr = player_owner.as_mut_ptr().cast::<c_void>();

        let mut monster_owner = [0u8; ROLE_VISUAL_ENTITY_TYPE_OFFSET + 1];
        monster_owner[ROLE_VISUAL_ENTITY_TYPE_OFFSET] = 3;
        let monster_owner_ptr = monster_owner.as_mut_ptr().cast::<c_void>();

        assert_eq!(
            arcane_resolve_wing_override(wing_ptr, player_owner_ptr),
            54_321
        );
        assert_eq!(
            arcane_resolve_wing_pre_override(wing_ptr, player_owner_ptr, 222, 10),
            65_432
        );
        assert_eq!(
            arcane_resolve_wing_override(wing_ptr, monster_owner_ptr),
            i32::MIN
        );
        assert_eq!(
            arcane_resolve_wing_pre_override(wing_ptr, monster_owner_ptr, 222, 10),
            65_432
        );
    }

    #[test]
    fn native_wing_hooks_pass_visual_owner_to_resolver() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");

        assert!(
            bridge.contains(
                "extern int arcane_resolve_wing_pre_override(void* wing, void* owner, int style_id, int level);"
            ) && bridge.contains("extern int arcane_resolve_wing_override(void* wing, void* owner);"),
            "native wing resolver declarations must include the visual owner"
        );
        assert!(
            bridge
                .contains("push esi\n        push ebx\n        call arcane_dispatch_wing_override"),
            "wing display hook must pass ESI owner before the wing pointer"
        );
        assert!(
            bridge.contains(
                "push ecx\n        push eax\n        push esi\n        push ebx\n        call arcane_dispatch_wing_pre_override"
            ),
            "wing pre-resolve hook must pass ESI owner with style and level"
        );
    }

    #[test]
    fn space_target_block_packet_explicitly_toggles_candidate_filter() {
        clear_space_target_blocks();

        assert_eq!(arcane_is_space_target_blocked(3, 2000), 0);
        handle_space_target_block_packet("arc_tblk 3 2000 1");
        assert_eq!(arcane_is_space_target_blocked(3, 2000), 1);
        assert_eq!(arcane_is_space_target_blocked(2, 2000), 0);
        assert_eq!(arcane_is_space_target_blocked(3, 2001), 0);

        handle_space_target_block_packet("arc_tblk 3 2000 0");
        assert_eq!(arcane_is_space_target_blocked(3, 2000), 0);

        handle_space_target_block_packet("arc_tblk 3 2000 1");
        assert_eq!(arcane_is_space_target_blocked(3, 2000), 1);
        clear_space_target_blocks();
        assert_eq!(arcane_is_space_target_blocked(3, 2000), 0);
    }

    #[test]
    fn space_target_native_hook_blocks_by_entity_id_after_packet_toggle() {
        clear_space_target_blocks();

        handle_space_target_block_packet("arc_tblk 3 2000 1");

        assert_eq!(arcane_is_space_target_entity_blocked(3, 2000), 1);
        assert_eq!(arcane_is_space_target_entity_blocked(2, 2000), 1);
        assert_eq!(arcane_is_space_target_entity_blocked(3, 2001), 0);
        assert_eq!(arcane_is_space_target_entity_blocked(0, 2000), 0);
        assert_eq!(arcane_is_space_target_entity_blocked(3, 0), 0);
    }

    #[test]
    fn space_target_native_hooks_use_entity_id_fallback() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            bridge.contains("extern int arcane_is_space_target_entity_blocked")
                && bridge.contains("call arcane_is_space_target_entity_blocked"),
            "native target hooks must use the entity-id fallback checker"
        );
        assert!(
            !bridge.contains("cmp byte ptr [edx + 0x4], 0x3"),
            "TargetApply must not skip blocked entities just because the client visual type is not 3"
        );
    }

    #[test]
    fn specialist_build_set_status_packet_parses_extended_server_state() {
        let status = parse_specialist_build_set_status_packet("arc_spset 2 1 1 100002")
            .expect("extended specialist build-set status should parse");

        assert_eq!(status.active_set, 2);
        assert!(status.success);
        assert!(status.second_unlocked);
        assert_eq!(status.transport_id, 100002);

        let legacy = parse_specialist_build_set_status_packet("arc_spset 1 0")
            .expect("legacy specialist build-set status should remain accepted");
        assert_eq!(legacy.active_set, 1);
        assert!(!legacy.success);
        assert!(legacy.second_unlocked);
        assert_eq!(legacy.transport_id, 0);

        let explicit_lock = parse_specialist_build_set_status_packet("arc_spset 1 0 0 100002")
            .expect("extended specialist build-set status should be able to lock the second set");
        assert_eq!(explicit_lock.active_set, 1);
        assert!(!explicit_lock.success);
        assert!(!explicit_lock.second_unlocked);
        assert_eq!(explicit_lock.transport_id, 100002);
    }

    #[test]
    fn specialist_build_set_native_click_builds_transport_scoped_packet() {
        assert_eq!(
            build_specialist_build_set_select_packet(2, 100002),
            "arc_spset 2 100002"
        );
        assert_eq!(
            build_specialist_build_set_select_packet(9, 100002),
            "arc_spset 1 100002"
        );
    }

    #[test]
    fn specialist_build_set_native_bridge_hooks_slinfo_and_adds_selector_buttons() {
        let production = production_lib_source();
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            manifest.contains("[symbols.SlInfoUpdateCallsite]")
                && manifest.contains("resolved_va = 0x00722346"),
            "manifest must expose the verified slinfo update callsite"
        );
        assert!(
            production.contains("arcane_install_sl_info_update_hook")
                && production.contains("arcane_install_sl_info_visibility_hook")
                && production.contains("arcane_sync_specialist_build_set_selector_overlays")
                && production.contains("TEW_FORM_SET_VISIBLE_RVA")
                && production.contains("SpecialistBuildSetNativeRuntimeState")
                && production.contains("SPECIALIST_BUILD_SET_NATIVE_RUNTIME.handle_recv_packet"),
            "Rust runtime must install the slinfo update/visibility hooks and consume arc_spset status packets"
        );
        assert!(
            production.contains("let selected_set = if set_index == 2 { 2 } else { 1 };")
                && production.contains(
                    "arcane_set_specialist_build_set_selector_state(selected_set, 1, transport_id)"
                )
                && production.contains(
                    "build_specialist_build_set_select_packet(selected_set, transport_id)"
                ),
            "native build-set clicks must keep the selected page active while the server slinfo refresh is in flight"
        );
        assert!(
            bridge.contains("ARCANE_SLINFO_TRANSPORT_ID_OFFSET 0x1A0u")
                && bridge.contains("ARCANE_SLINFO_POINT_PAGE_REFRESH_RVA 0x00368EB0u")
                && bridge.contains("ARCANE_SLINFO_POINT_PAGE_CHILD_COUNT")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_SIDE_OFFSET 0x00")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_SIZE 0x1Cu")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_SIZE 0x18u")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_GAP 0x00")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_SLOT_COUNT")
                && bridge.contains("ArcaneSpecialistBuildSetSelector")
                && bridge.contains("g_specialist_build_set_selectors")
                && bridge.contains("g_specialist_build_set_cached_state_valid")
                && bridge.contains("arcane_specialist_build_set_try_apply_cached_state")
                && bridge.contains("arcane_specialist_build_set_selector_for_window")
                && bridge.contains("arcane_specialist_build_set_selector_from_context")
                && bridge.contains("click_context_token")
                && bridge.contains("g_specialist_build_set_next_click_context_token")
                && bridge.contains("arcane_specialist_build_set_root_parent_for_window")
                && !bridge.contains("g_specialist_build_set_window")
                && !bridge.contains("g_specialist_build_set_selector_parent")
                && !bridge.contains("g_specialist_build_set_transport_id")
                && !bridge.contains("g_specialist_build_set_buttons")
                && bridge.contains("arcane_install_sl_info_draw_hook(widget)")
                && !bridge.contains("g_specialist_build_set_panels")
                && !bridge.contains("arcane_specialist_build_set_create_panel")
                && bridge.contains("ARCANE_TEW_TEXT_BUTTON_CLASS_RVA")
                && bridge.contains("ARCANE_TEW_TEXT_BUTTON_CTOR_RVA")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_SHEET")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_DESC_PTR_RVA")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_BUTTON_ALPHA 0x03u")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_TINT 0xFFFFC24Au")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_TINT 0xFF4E8BDAu")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_BORDER_DARK 0xFF8A4A0Eu")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_BORDER_DARK 0xFF143A66u")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_BUTTON_BORDER_LIGHT 0xFFFFD978u")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_BUTTON_BORDER_LIGHT 0xFF7EB5FFu")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_TEXT_COLOR 0xFFFFFFFFu")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_COLOR 0xFF000000u")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_TEXT_FONT 0x04u")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_MODE 0x03u")
                && bridge.contains("ARCANE_WIDGET_CHILD_LIST_OFFSET 0x20u")
                && bridge.contains("ARCANE_WIDGET_CHILD_LIST_INDEX_OF_RVA 0x0001CD50u")
                && bridge.contains("ARCANE_WIDGET_CHILD_LIST_MOVE_RVA 0x0001CDE8u")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_STALE_DRAW_MS")
                && bridge.contains("arcane_specialist_build_set_assign_button_text(button")
                && bridge.contains("last_draw_tick_ms")
                && bridge.contains("arcane_specialist_build_set_mark_window_drawn(selector)")
                && bridge.contains("arcane_specialist_build_set_window_is_recently_drawn(selector)")
                && bridge.contains("arcane_specialist_build_set_selector_for_existing_window")
                && bridge.contains("arcane_dispatch_sl_info_visibility_changed")
                && bridge.contains("arcane_sl_info_visibility_hook")
                && bridge.contains("arcane_install_sl_info_visibility_hook")
                && bridge.contains("arcane_specialist_build_set_hide_selector_buttons(selector)")
                && bridge.contains("selector->last_draw_tick_ms = 0")
                && bridge.contains(
                    "arcane_specialist_build_set_move_widget_after(ARCANE_LEASE_OBJECT(selector->parent)"
                )
                && bridge.contains("arcane_specialist_build_set_sync_button_z_order(selector)")
                && bridge.contains("arcane_capture_sl_info_update_stock_page_state")
                && bridge.contains("arcane_restore_sl_info_update_stock_page_state")
                && bridge.contains("arcane_refresh_sl_info_point_page")
                && !bridge.contains("arcane_specialist_build_set_raise_button")
                && !bridge.contains("arcane_draw_widget_if_visible(exe_base, button)")
                && !bridge.contains("arcane_specialist_build_set_create_label")
                && !bridge.contains("selector->labels")
                && bridge.contains("descriptor_base = *(uintptr_t*)(exe_base + ARCANE_SLINFO_BUILD_SELECTOR_TEXT_BUTTON_DESC_PTR_RVA)")
                && bridge.contains("*(uint8_t*)(button + 0xE8) = 0")
                && bridge.contains("*(uint32_t*)(button + 0xE0) = border_dark")
                && bridge.contains("*(uint32_t*)(button + 0xE4) = border_light")
                && bridge.contains("*(uint32_t*)(button + 0xEC) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_COLOR")
                && bridge.contains("*(uint32_t*)(button + 0xF0) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_COLOR")
                && bridge.contains("*(uint8_t*)(button + 0xEB) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_FONT")
                && bridge.contains("*(uint8_t*)(button + 0xF4) = ARCANE_SLINFO_BUILD_SELECTOR_TEXT_SHADOW_MODE")
                && bridge.contains("*(uint8_t*)(button + 0xC8) = 0")
                && bridge.contains("*(uint8_t*)(button + 0x40) = ARCANE_SLINFO_BUILD_SELECTOR_BUTTON_ALPHA")
                && bridge.contains("arcane_specialist_build_set_update_tab_bounds")
                && bridge.contains("arcane_specialist_build_set_create_button(selector, 1)")
                && bridge.contains("arcane_specialist_build_set_create_button(selector, 2)")
                && bridge.contains("interactive = visible != 0;")
                && !bridge.contains("!(index == 1 && selector->second_unlocked == 0)")
                && bridge.contains("selector->parent")
                && bridge.contains("ARCANE_LEASE_OBJECT(selector->parent) = arcane_specialist_build_set_root_parent_for_window(widget)")
                && bridge.contains("if (!arcane_specialist_build_set_try_apply_cached_state(selector, transport_id))")
                && bridge.contains("arcane_specialist_build_set_button_one_click_handler")
                && bridge.contains("arcane_specialist_build_set_button_two_click_handler")
                && bridge.contains("arcane_dispatch_specialist_build_set_button_clicked")
                && bridge.contains("arcane_install_sl_info_update_hook")
                && bridge.contains("*(uintptr_t*)(button + 0xBC) = selector->click_context_token")
                && !bridge.contains("*(uintptr_t*)(button + 0xBC) = (uintptr_t)selector")
                && bridge.contains("selector->transport_id")
                && !bridge.contains("*(uintptr_t*)(button + 0xEC) = (uintptr_t)selector")
                && !bridge.contains("*(uintptr_t*)(button + 0xE8) = (uintptr_t)arcane_specialist_build_set_button_noop_handler")
                && !bridge.contains("*(uintptr_t*)(button + 0xF4) = (uintptr_t)selector")
                && !bridge.contains("*(uintptr_t*)(button + 0xF0) = (uintptr_t)arcane_specialist_build_set_button_noop_handler")
                && bridge.contains("g_specialist_build_set_cached_active = active_set == 2 ? 2 : 1")
                && bridge.contains("g_specialist_build_set_cached_transport_id = transport_id")
                && bridge.contains("ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_WIDTH")
                && bridge.contains("selector->active == 1\n                ? ARCANE_SLINFO_BUILD_SELECTOR_ACTIVE_SIZE\n                : ARCANE_SLINFO_BUILD_SELECTOR_INACTIVE_SIZE")
                && !bridge.contains("+ (active != 0 ? 0 : 2)")
                && !bridge.contains("slot_top + 2")
                && !bridge.contains("selector_parent = *(uintptr_t*)(widget + 0x08)")
                && !bridge.contains("arcane_specialist_build_set_clamp_tab_bounds_to_parent")
                && !bridge.contains("arcane_community_quest_expand_parent_for_child_rect(g_specialist_build_set_window, rect)")
                && !bridge.contains("arcane_community_quest_expand_parent_for_child_rect(g_specialist_build_set_selector_parent, rect)")
                && !bridge.contains("g_specialist_build_set_labels"),
            "native bridge must attach native-looking side buttons to each slinfo root parent without a singleton overlay or clipped child widgets"
        );
        let shortcut_draw = bridge
            .split("static void __stdcall arcane_dispatch_community_quest_shortcut_draw(uintptr_t widget)")
            .nth(1)
            .expect("shortcut draw dispatcher should exist")
            .split("static uintptr_t arcane_community_quest_create_panel")
            .next()
            .expect("shortcut draw dispatcher should end before panel helpers");
        assert!(
            shortcut_draw.contains("arcane_specialist_build_set_sync_overlay_from_draw();"),
            "a global draw path must hide root-parented slinfo selector buttons after their slinfo window stops drawing"
        );
        let message_filter = production
            .split("unsafe extern \"system\" fn arcane_thread_message_filter")
            .nth(1)
            .and_then(|tail| tail.split("fn install_window_message_filter").next())
            .expect("main-thread message filter should exist");
        let native_ui_commit_dispatch = production
            .split("fn apply_native_ui_commits")
            .nth(1)
            .and_then(|tail| {
                tail.split("unsafe extern \"system\" fn arcane_thread_message_filter")
                    .next()
            })
            .expect("native UI commit dispatcher should exist");
        assert!(
            message_filter.contains("UI_COMMIT_SPECIALIST")
                && message_filter.contains(
                    "apply_native_ui_commits(NATIVE_UI_COMMITS.take_for_thread(thread_id));"
                )
                && native_ui_commit_dispatch
                    .contains("arcane_sync_specialist_build_set_selector_overlays();"),
            "main-thread UI messages must sweep stale root-parented slinfo selector buttons through the sole native UI commit plane"
        );
        let style_button = bridge
            .split("static void arcane_specialist_build_set_style_button(")
            .nth(1)
            .and_then(|tail| {
                tail.split("static void arcane_specialist_build_set_update_visual_state")
                    .next()
            })
            .expect("selector style helper should exist");
        assert!(
            !style_button.contains("button + 0xB0") && !style_button.contains("button + 0xB1"),
            "selector visual sync must not clear TEWCustomButton mouse press tracking; stock mouse-up checks 0xB0 before firing OnClick"
        );
        let slinfo_hook = bridge
            .split("__declspec(naked) void arcane_sl_info_update_call_hook(void)")
            .nth(1)
            .expect("slinfo hook should exist")
            .split("__declspec(naked) void arcane_motion_skill_event_hook(void)")
            .next()
            .expect("slinfo hook should end before the next hook");
        assert!(
            slinfo_hook.contains("call arcane_capture_sl_info_update_rect")
                && slinfo_hook.contains("call arcane_restore_sl_info_update_rect")
                && slinfo_hook.contains("call arcane_capture_sl_info_update_page_state")
                && slinfo_hook.contains("call arcane_restore_sl_info_update_page_state")
                && slinfo_hook.contains("call arcane_capture_sl_info_update_stock_page_state")
                && slinfo_hook.contains("call arcane_restore_sl_info_update_stock_page_state")
                && slinfo_hook.find("call arcane_capture_sl_info_update_rect")
                    < slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                && slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                    < slinfo_hook.find("call arcane_restore_sl_info_update_rect")
                && slinfo_hook.find("call arcane_capture_sl_info_update_page_state")
                    < slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                && slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                    < slinfo_hook.find("call arcane_restore_sl_info_update_page_state")
                && slinfo_hook.find("call arcane_capture_sl_info_update_stock_page_state")
                    < slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                && slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                    < slinfo_hook.find("call arcane_restore_sl_info_update_stock_page_state"),
            "slinfo refresh must preserve the current window rect, selector page, and stock point page around the stock updater"
        );
        let click_one = bridge
            .split(
                "__declspec(naked) void arcane_specialist_build_set_button_one_click_handler(void)",
            )
            .nth(1)
            .expect("button one click hook should exist")
            .split(
                "__declspec(naked) void arcane_specialist_build_set_button_two_click_handler(void)",
            )
            .next()
            .expect("button one hook should end before button two hook");
        assert!(
            click_one.contains("mov g_specialist_build_set_click_context, eax")
                && click_one.contains("push dword ptr [g_specialist_build_set_click_context]")
                && click_one.contains("push 1"),
            "button click hooks must preserve the stock EAX owner/context so each open slinfo uses its own transport id"
        );
    }

    #[test]
    fn specialist_build_set_native_bridge_drops_stale_selectors_without_touching_freed_widgets() {
        let bridge = include_str!("../native/bridge.c");
        let update_visual_state = bridge
            .split("static void arcane_specialist_build_set_update_visual_state(")
            .nth(1)
            .expect("selector visual state helper should exist")
            .split("static void arcane_specialist_build_set_sync_overlay_from_draw")
            .next()
            .expect("selector visual state helper should end before global sweep");
        let overlay_sweep = bridge
            .split("static void arcane_specialist_build_set_sync_overlay_from_draw(void)")
            .nth(1)
            .expect("selector overlay sweep should exist")
            .split("__declspec(dllexport) void arcane_sync_specialist_build_set_selector_overlays")
            .next()
            .expect("selector overlay sweep should end before its exported wrapper");
        let visibility_changed = bridge
            .split("static void __stdcall arcane_dispatch_sl_info_visibility_changed")
            .nth(1)
            .expect("slinfo visibility dispatcher should exist")
            .split("static void __stdcall arcane_dispatch_community_quest_window_closed")
            .next()
            .expect("slinfo visibility dispatcher should end before next dispatcher");
        let drop_selector = bridge
            .split("static void arcane_specialist_build_set_drop_selector(")
            .nth(1)
            .expect("selector drop helper should exist")
            .split("static void arcane_specialist_build_set_hide_selector_buttons")
            .next()
            .expect("selector drop helper should end before button hide helper");
        let button_live = bridge
            .split("static uint8_t arcane_specialist_build_set_button_is_live(")
            .last()
            .expect("selector button identity guard should exist")
            .split("static uint8_t arcane_specialist_build_set_window_is_visible")
            .next()
            .expect("selector button identity guard should end before visibility helper");
        let slinfo_hook = bridge
            .split("__declspec(naked) void arcane_sl_info_update_call_hook(void)")
            .nth(1)
            .expect("slinfo update hook should exist")
            .split("__declspec(naked) void arcane_motion_skill_event_hook(void)")
            .next()
            .expect("slinfo update hook should end before the next hook");
        let identity_capture = bridge
            .split("static void __stdcall arcane_capture_sl_info_update_identity(")
            .nth(1)
            .expect("slinfo identity capture helper should exist")
            .split("static uint8_t arcane_sl_info_update_widget_is_live")
            .next()
            .expect("identity capture helper should end before live helper");
        let restore_rect = bridge
            .split("static void __stdcall arcane_restore_sl_info_update_rect(")
            .last()
            .expect("slinfo rect restore helper should exist")
            .split("static uint16_t arcane_sl_info_stock_page_child_offset")
            .next()
            .expect("slinfo rect restore helper should end before stock page helpers");
        let restore_stock_page = bridge
            .split("static void __stdcall arcane_restore_sl_info_update_stock_page_state(")
            .nth(1)
            .expect("slinfo stock page restore helper should exist")
            .split("static void __stdcall arcane_capture_sl_info_update_page_state")
            .next()
            .expect("stock page restore helper should end before page state capture");
        let restore_page_state = bridge
            .split("static void __stdcall arcane_restore_sl_info_update_page_state(")
            .last()
            .expect("slinfo page restore helper should exist")
            .split("static void __stdcall arcane_dispatch_sl_info_updated")
            .next()
            .expect("page restore helper should end before update dispatcher");
        let dispatch_updated = bridge
            .split("static void __stdcall arcane_dispatch_sl_info_updated(")
            .nth(1)
            .expect("slinfo update dispatcher should exist")
            .split("static void __stdcall arcane_dispatch_role_name_override")
            .next()
            .expect("update dispatcher should end before role-name dispatcher");

        assert!(
            bridge.contains("static void arcane_specialist_build_set_drop_selector(")
                && update_visual_state
                    .contains("!arcane_specialist_build_set_window_is_recently_drawn(selector)")
                && update_visual_state
                    .contains("!arcane_specialist_build_set_live_window_is_visible(window)")
                && update_visual_state
                    .contains("arcane_specialist_build_set_drop_selector(selector);")
                && overlay_sweep
                    .contains("!arcane_specialist_build_set_live_window_is_visible(window)")
                && overlay_sweep.contains("arcane_specialist_build_set_drop_selector(selector);")
                && visibility_changed
                    .contains("arcane_specialist_build_set_drop_selector(selector);"),
            "stale or hidden slinfo selectors must be dropped on the per-frame sweep instead of waiting for the stale-draw timeout or styling cached widget pointers after the stock window is gone"
        );
        let hide_before_reset = drop_selector
            .find("arcane_specialist_build_set_hide_selector_buttons(selector);")
            .expect(
                "selector drop helper should hide root-parented buttons before clearing pointers",
            );
        let reset_after_hide = drop_selector
            .find("arcane_specialist_build_set_reset_selector(selector);")
            .expect("selector drop helper should clear cached selector state");
        assert!(
            hide_before_reset < reset_after_hide,
            "dropping a selector must hide live root-parented buttons before losing their widget pointers"
        );
        assert!(
            button_live.contains("ArcaneSpecialistBuildSetSelector* selector")
                && button_live.contains(
                    "*(uintptr_t*)(button + 0x08) != ARCANE_LEASE_OBJECT(selector->parent)"
                )
                && button_live.contains("selector->click_context_token == 0")
                && button_live
                    .contains("*(uintptr_t*)(button + 0xBC) != selector->click_context_token"),
            "selector button writes must verify both the parent widget and the stored selector context, not only the click handler address"
        );
        assert!(
            identity_capture.contains("g_sl_info_update_identity_valid = 0")
                && identity_capture.contains("g_sl_info_update_widget_vtable = 0")
                && identity_capture
                    .contains("arcane_sl_info_window_matches_vtable(widget, vtable)")
                && identity_capture.contains("g_sl_info_window_vtable = vtable")
                && slinfo_hook.find("call arcane_capture_sl_info_update_identity")
                    < slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                && slinfo_hook.find("call dword ptr [g_sl_info_update_original]")
                    < slinfo_hook.find("call arcane_clear_sl_info_update_identity"),
            "slinfo update hook must capture the live widget vtable before stock refresh and clear it after SDK post-processing"
        );
        assert!(
            restore_rect.contains("!arcane_sl_info_update_widget_is_live(widget)")
                && restore_stock_page.contains("!arcane_sl_info_update_widget_is_live(widget)")
                && restore_page_state.contains("!arcane_sl_info_update_widget_is_live(widget)")
                && dispatch_updated.contains("!arcane_sl_info_update_widget_is_live(widget)"),
            "post-stock slinfo rect/page restore and selector sync must fail closed if the stock refresh invalidated the widget pointer"
        );
    }

    #[test]
    fn specialist_build_set_native_bridge_hardens_click_context_and_widget_reads() {
        let bridge = include_str!("../native/bridge.c");
        let selector = bridge
            .split("typedef struct ArcaneSpecialistBuildSetSelector")
            .last()
            .expect("selector struct should exist")
            .split("} ArcaneSpecialistBuildSetSelector;")
            .next()
            .expect("selector struct should end before typedef name");
        let selector_from_context = bridge
            .split("static ArcaneSpecialistBuildSetSelector* arcane_specialist_build_set_selector_from_context(")
            .last()
            .expect("selector context resolver should exist")
            .split("static ArcaneSpecialistBuildSetSelector* arcane_specialist_build_set_selector_for_existing_window")
            .next()
            .expect("selector context resolver should end before existing-window resolver");
        let create_button = bridge
            .split("static uintptr_t arcane_specialist_build_set_create_button(")
            .nth(1)
            .expect("selector button factory should exist")
            .split("static void arcane_sync_specialist_build_set_selector")
            .next()
            .expect("selector button factory should end before sync helper");
        let dispatch_click = bridge
            .split("static void __stdcall arcane_dispatch_specialist_build_set_button_clicked(")
            .last()
            .expect("selector click dispatcher should exist")
            .split("static void __stdcall arcane_capture_sl_info_update_identity")
            .next()
            .expect("selector click dispatcher should end before slinfo update helpers");
        let button_live = bridge
            .split("static uint8_t arcane_specialist_build_set_button_is_live(")
            .last()
            .expect("selector button identity guard should exist")
            .split("static uint8_t arcane_specialist_build_set_window_is_visible")
            .next()
            .expect("selector button identity guard should end before visibility helper");
        let move_widget_after = bridge
            .split("static void arcane_specialist_build_set_move_widget_after(")
            .nth(1)
            .expect("selector z-order helper should exist")
            .split("static void arcane_specialist_build_set_sync_button_z_order")
            .next()
            .expect("selector z-order helper should end before z-order sync");
        let read_absolute_rect = bridge
            .split("static uint8_t arcane_community_quest_read_widget_absolute_rect(")
            .nth(1)
            .expect("widget absolute rect reader should exist")
            .split("static uint8_t arcane_community_quest_read_widget_parent_absolute_origin")
            .next()
            .expect("widget absolute rect reader should end before parent origin reader");

        assert!(
            selector.contains("uintptr_t click_context_token;")
                && bridge.contains("g_specialist_build_set_next_click_context_token")
                && selector_from_context.contains(
                    "g_specialist_build_set_selectors[index].click_context_token == selector_context"
                )
                && create_button.contains("*(uintptr_t*)(button + 0xBC) = selector->click_context_token")
                && !create_button.contains("*(uintptr_t*)(button + 0xBC) = (uintptr_t)selector"),
            "selector click context must be a generation token, not the reusable selector slot address"
        );
        assert!(
            dispatch_click.contains("selector->transport_id == 0")
                && dispatch_click.contains(
                    "!arcane_specialist_build_set_window_is_live(ARCANE_LEASE_OBJECT(selector->window))"
                )
                && dispatch_click
                    .contains("!arcane_specialist_build_set_window_is_recently_drawn(selector)"),
            "native selector clicks must reject stale, hidden, or no-longer-drawn slinfo windows before sending"
        );
        assert!(
            button_live.contains("selector->click_context_token == 0")
                && button_live.contains("!arcane_native_pointer_is_writable_object(button, 0x104)")
                && button_live
                    .contains("*(uintptr_t*)(button + 0xBC) != selector->click_context_token"),
            "button liveness must validate the token and cover every offset the selector styling/text path writes"
        );
        assert!(
            move_widget_after.contains("!arcane_native_pointer_is_writable_object(parent, 0x20)")
                && move_widget_after
                    .contains("!arcane_native_pointer_is_writable_object(widget, 0x104)")
                && move_widget_after
                    .contains("!arcane_native_pointer_is_writable_object(anchor, 0x20)")
                && read_absolute_rect
                    .contains("!arcane_native_pointer_is_writable_object(current, 0x0C)")
                && read_absolute_rect
                    .contains("!arcane_native_pointer_is_writable_object(parent, 0x0C)"),
            "selector placement must not dereference parent/widget pointers before checking their memory range"
        );
    }

    #[test]
    fn target_apply_injects_guard_npc_req_without_blocking_original_selection() {
        let bridge = include_str!("../native/bridge.c");
        let hook = bridge
            .split("__declspec(naked) void arcane_target_apply_block_hook(void)")
            .nth(1)
            .expect("target apply hook should exist")
            .split("__declspec(naked) void arcane_hit_visual_update_guard_hook(void)")
            .next()
            .expect("target apply hook should end before hit visual update hook");
        assert!(
            !hook.contains("ret 0x0C") && !hook.contains("xor eax, eax"),
            "TargetApply hook must not swallow normal target selection; the client needs it for ncif/hp/name"
        );
        assert!(
            !hook.contains("call arcane_is_space_target_entity_blocked"),
            "space-target blocking is handled by SpaceTargetCandidateFilter, not by normal click TargetApply"
        );
        let interaction_flag = hook
            .find("cmp byte ptr [esp + 0x18], 0")
            .expect("TargetApply hook should only inject npc_req on the client interaction flag");
        let notify = hook
            .find("call arcane_on_target_apply")
            .expect("talkable guard target should notify Rust");
        let allow_target = hook
            .find("arcane_target_apply_allow_target:")
            .expect("target apply hook must keep an allow branch");

        assert!(
            interaction_flag < notify && notify < allow_target,
            "TargetApply should inject npc_req before continuing the original client selection path"
        );
    }

    #[test]
    fn hit_visual_update_guard_drops_stale_entity_pointers_before_stock_deref() {
        let bridge = include_str!("../native/bridge.c");
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            manifest.contains("[symbols.HitVisualUpdate]")
                && manifest.contains("resolved_va = 0x005A08F8"),
            "manifest must expose the stock hit visual update routine at the faulting address"
        );
        assert!(
            bridge.contains("__declspec(naked) void arcane_hit_visual_update_guard_hook(void)")
                && bridge.contains("arcane_install_hit_visual_update_guard_hook"),
            "SDK must install a native guard before the hit visual updater dereferences entity state"
        );
        assert!(
            bridge.contains("0x53")
                && bridge.contains("0x56")
                && bridge.contains("0x57")
                && bridge.contains("0x83")
                && bridge.contains("0xC4")
                && bridge.contains("0xF8"),
            "guard hook must byte-check the stock 005A08F8 prologue before patching it"
        );
        assert!(
            bridge.contains("visual + 0x10") && bridge.contains("entity + 0x08"),
            "guard must compare the queued visual cached entity id with the current entity id"
        );
        assert!(
            bridge.contains("entity + 0xBC") && bridge.contains("vtable + 0x48"),
            "guard must validate the exact fields used by crash sites 005A0941 and 005A0AE6"
        );
        assert!(
            bridge.contains("visual + 0x0C) = 0xFF"),
            "stale visuals should be marked complete so the queue does not retry the bad pointer"
        );
    }

    #[test]
    fn crash_guard_hit_aux_branch_rejects_stale_and_preserves_stock_decisions() {
        let mut read_count = 0u32;
        assert_eq!(
            unsafe { arcane_crash_guard_test_hit_aux_branch(1, &mut read_count) },
            0
        );
        assert_eq!(
            read_count, 0,
            "stale aux pointers must never be dereferenced"
        );

        let mut entity = vec![0u8; 0xC0];
        let mut aux = vec![0u8; 8];
        unsafe {
            std::ptr::write_unaligned(
                entity.as_mut_ptr().add(0xBC).cast::<usize>(),
                aux.as_mut_ptr() as usize,
            );
            std::ptr::write_unaligned(aux.as_mut_ptr().add(4).cast::<i32>(), 7);
        }
        assert_eq!(
            unsafe {
                arcane_crash_guard_test_hit_aux_branch(
                    entity.as_mut_ptr() as usize,
                    &mut read_count,
                )
            },
            2,
            "positive aux state must select the stock 0x005A0D50 branch"
        );

        unsafe {
            std::ptr::write_unaligned(aux.as_mut_ptr().add(4).cast::<i32>(), 0);
        }
        assert_eq!(
            unsafe {
                arcane_crash_guard_test_hit_aux_branch(
                    entity.as_mut_ptr() as usize,
                    &mut read_count,
                )
            },
            1,
            "non-positive aux state must select the stock 0x005A094B branch"
        );
    }

    #[test]
    fn crash_guard_invalid_hit_callback_completes_without_virtual_dispatch() {
        let mut visual = vec![0u8; 0x14];
        let mut callback_count = 0u32;
        unsafe {
            std::ptr::write_unaligned(visual.as_mut_ptr().add(8).cast::<usize>(), 1);
            *visual.as_mut_ptr().add(0x0C) = 4;
        }

        assert_eq!(
            unsafe {
                arcane_crash_guard_test_hit_callback(
                    visual.as_mut_ptr() as usize,
                    1,
                    4,
                    &mut callback_count,
                )
            },
            0,
            "invalid callback state must select 0x005A0D4C"
        );
        assert_eq!(callback_count, 0);
        assert_eq!(unsafe { *visual.as_ptr().add(0x0C) }, 0xFF);
        assert_eq!(
            unsafe { std::ptr::read_unaligned(visual.as_ptr().add(8).cast::<usize>()) },
            0
        );
    }

    #[test]
    fn crash_guard_target_entry_rejects_stale_and_preserves_valid_register_contract() {
        let mut out_context = usize::MAX;
        let mut out_entity = usize::MAX;
        assert_eq!(
            unsafe {
                arcane_crash_guard_test_target_entry(0x1234, 1, &mut out_context, &mut out_entity)
            },
            0,
            "stale target entities must return the stock zero result"
        );

        let mut entity = vec![0u8; 0x1D0];
        unsafe {
            std::ptr::write_unaligned(
                entity.as_mut_ptr().cast::<usize>(),
                arcane_crash_guard_test_target_entry as usize,
            );
            *entity.as_mut_ptr().add(4) = 1;
            std::ptr::write_unaligned(entity.as_mut_ptr().add(8).cast::<u32>(), 42);
        }
        let context = 0x1234usize;
        assert_eq!(
            unsafe {
                arcane_crash_guard_test_target_entry(
                    context,
                    entity.as_mut_ptr() as usize,
                    &mut out_context,
                    &mut out_entity,
                )
            },
            1,
            "valid targets must enter the stock 0x007331F5 body"
        );
        assert_eq!(out_context, context, "EAX context must be preserved");
        assert_eq!(
            out_entity,
            entity.as_mut_ptr() as usize,
            "EDX entity must be preserved"
        );

        unsafe {
            *entity.as_mut_ptr().add(4) = 3;
            std::ptr::write_unaligned(entity.as_mut_ptr().add(0x1C4).cast::<usize>(), 0);
        }
        assert_eq!(
            unsafe {
                arcane_crash_guard_test_target_entry(
                    context,
                    entity.as_mut_ptr() as usize,
                    &mut out_context,
                    &mut out_entity,
                )
            },
            0,
            "type-3 targets need the nested +0x1C4 state used later by stock code"
        );
    }

    #[test]
    fn crash_guard_hooks_use_verified_manifest_contracts() {
        let production = production_lib_source();
        let bridge = include_str!("../native/bridge.c");
        for symbol in [
            "HitVisualAuxBranch",
            "HitVisualCallbackKind4",
            "HitVisualCallbackDefault",
            "StaleTargetStatusEntry",
        ] {
            assert!(
                production.contains(&format!("\"{symbol}\""))
                    && production.contains("client.verify_hook_contract(symbol)?;"),
                "{symbol} must be verified immediately before hook installation"
            );
        }
        for hook in [
            "arcane_hit_visual_aux_guard_hook",
            "arcane_hit_visual_callback_kind4_guard_hook",
            "arcane_hit_visual_callback_default_guard_hook",
            "arcane_stale_target_status_guard_hook",
        ] {
            assert!(bridge.contains(hook), "missing crash guard hook {hook}");
        }
        assert!(
            bridge.contains("ARCANE_OBJECT_MANAGER_ROOT_RVA 0x0038C484u")
                && bridge.contains("arcane_native_world_generation()"),
            "target guards must bind entity identity to the live object manager and world generation"
        );
    }

    #[test]
    fn stock_null_guard_native_ui_member_preserves_signed_value_or_skips() {
        let mut window = vec![0u8; 0xEC];
        let mut value = -123i16;
        let mut observed = i32::MAX;
        assert_eq!(
            unsafe {
                arcane_stock_null_guard_test_native_ui_member(
                    window.as_mut_ptr() as usize,
                    &mut observed,
                )
            },
            0,
            "null window+0xE8 must select 0x005800B0"
        );

        unsafe {
            std::ptr::write_unaligned(
                window.as_mut_ptr().add(0xE8).cast::<usize>(),
                (&mut value as *mut i16) as usize,
            );
        }
        assert_eq!(
            unsafe {
                arcane_stock_null_guard_test_native_ui_member(
                    window.as_mut_ptr() as usize,
                    &mut observed,
                )
            },
            1,
            "readable window+0xE8 must select 0x0058008D"
        );
        assert_eq!(
            observed, -123,
            "valid branch must preserve MOVSX EAX,word ptr [member]"
        );
    }

    #[test]
    fn stock_null_guard_world_player_requires_live_state_eight() {
        let mut manager = vec![0u8; 0x24];
        let mut player = vec![0u8; 0x1BD];
        let mut manager_wrapper = manager.as_mut_ptr() as usize;
        let manager_root_address = (&mut manager_wrapper as *mut usize) as usize;

        assert_eq!(
            unsafe { arcane_stock_null_guard_test_world_player(0) },
            0,
            "null manager root must select 0x0057013C"
        );
        unsafe {
            std::ptr::write_unaligned(
                manager.as_mut_ptr().add(0x20).cast::<usize>(),
                player.as_mut_ptr() as usize,
            );
            *player.as_mut_ptr().add(0xA9) = 7;
        }
        assert_eq!(
            unsafe { arcane_stock_null_guard_test_world_player(manager_root_address) },
            0,
            "non-world player state must select 0x0057013C"
        );
        unsafe {
            *player.as_mut_ptr().add(0xA9) = 8;
        }
        assert_eq!(
            unsafe { arcane_stock_null_guard_test_world_player(manager_root_address) },
            1,
            "live player state eight must select 0x005700B3"
        );
    }

    #[test]
    fn stock_null_guard_missing_glyph_skips_or_preserves_renderer_registers() {
        let mut glyph = vec![0u8; 0x10];
        let mut font_object = vec![0u8; 0x80];
        let mut font = font_object.as_mut_ptr() as usize;
        let mut out_glyph = usize::MAX;
        let mut out_font = usize::MAX;

        assert_eq!(
            unsafe {
                arcane_stock_null_guard_test_glyph(
                    0,
                    (&mut font as *mut usize) as usize,
                    &mut out_glyph,
                    &mut out_font,
                )
            },
            0,
            "missing glyph must select the stock 0x004804C3 loop continuation"
        );
        assert_eq!(
            unsafe {
                arcane_stock_null_guard_test_glyph(
                    glyph.as_mut_ptr() as usize,
                    (&mut font as *mut usize) as usize,
                    &mut out_glyph,
                    &mut out_font,
                )
            },
            1,
            "valid glyph must select 0x00480229"
        );
        assert_eq!(
            out_glyph,
            glyph.as_mut_ptr() as usize,
            "EDI must retain the glyph"
        );
        assert_eq!(out_font, font, "EAX must reload the font global");
    }

    #[test]
    fn stock_null_guard_hooks_use_verified_manifest_contracts() {
        let production = production_lib_source();
        let bridge = include_str!("../native/bridge.c");
        for symbol in [
            "NativeUiMemberRefreshGuard",
            "WorldPlayerUpdateGuard",
            "MissingGlyphGuard",
        ] {
            assert!(
                production.contains(&format!("\"{symbol}\""))
                    && production.contains("client.verify_hook_contract(symbol)?;"),
                "{symbol} must be verified immediately before hook installation"
            );
        }
        for hook in [
            "arcane_native_ui_member_refresh_guard_hook",
            "arcane_world_player_update_guard_hook",
            "arcane_missing_glyph_guard_hook",
        ] {
            assert!(bridge.contains(hook), "missing stock null guard {hook}");
        }
        let missing_glyph_hook = bridge
            .split("void arcane_missing_glyph_guard_hook(void)")
            .nth(1)
            .and_then(|source| {
                source
                    .split("static void __stdcall arcane_apply_dragon_fairy_visual")
                    .next()
            })
            .expect("missing glyph guard body");
        assert!(
            missing_glyph_hook.contains("test eax, eax")
                && missing_glyph_hook.contains("mov edi, eax")
                && missing_glyph_hook.contains("g_missing_glyph_font_global_address"),
            "missing glyph guard must preserve the verified stock register contract"
        );
        assert!(
            !missing_glyph_hook.contains("arcane_missing_glyph_registers"),
            "per-glyph rendering must not enter the VirtualQuery-backed pointer validator"
        );
    }

    fn hook_transaction_contract(bytes: &[u8]) -> HookContract {
        HookContract {
            expected_bytes: bytes.to_vec(),
            overwrite_len: bytes.len() as u32,
            abi: "synthetic hook transaction test".to_string(),
        }
    }

    static HOOK_TRANSACTION_TEST_LOCK: std::sync::Mutex<()> = std::sync::Mutex::new(());

    #[test]
    fn hook_transaction_rolls_back_prior_targets_when_a_later_contract_fails() {
        let _guard = HOOK_TRANSACTION_TEST_LOCK.lock().unwrap();
        crash_report::clear_hook_activity();
        let mut buffer = vec![0x90u8; 24];
        let original_buffer = buffer.clone();
        let mut transaction = HookInstallTransaction::new();
        unsafe {
            transaction
                .install_at(
                    buffer.as_mut_ptr().cast(),
                    &hook_transaction_contract(&original_buffer[0..8]),
                    arcane_install_hook_transaction_test_hook,
                    3,
                )
                .unwrap();
        }

        let mut mismatched = original_buffer[8..16].to_vec();
        mismatched[2] ^= 0x01;
        let result = unsafe {
            transaction.install_at(
                buffer.as_mut_ptr().add(8).cast(),
                &hook_transaction_contract(&mismatched),
                arcane_install_hook_transaction_test_hook,
                35,
            )
        };
        assert!(result.is_err());
        drop(transaction);

        assert_eq!(buffer, original_buffer);
        assert_eq!(crash_report::active_hook_words(), [0; 4]);
    }

    #[test]
    fn optional_hook_group_failure_rolls_back_and_allows_later_feature_installation() {
        let _guard = HOOK_TRANSACTION_TEST_LOCK.lock().unwrap();
        crash_report::clear_hook_activity();
        let mut buffer = vec![0x90u8; 24];
        let original_buffer = buffer.clone();
        let mut mismatched = original_buffer[8..16].to_vec();
        mismatched[2] ^= 0x01;

        let failed_group = install_optional_hook_group(
            "synthetic crash guards",
            |transaction: &mut HookInstallTransaction| {
                unsafe {
                    transaction.install_at(
                        buffer.as_mut_ptr().cast(),
                        &hook_transaction_contract(&original_buffer[0..8]),
                        arcane_install_hook_transaction_test_hook,
                        3,
                    )?;
                    transaction.install_at(
                        buffer.as_mut_ptr().add(8).cast(),
                        &hook_transaction_contract(&mismatched),
                        arcane_install_hook_transaction_test_hook,
                        3,
                    )?;
                }
                Ok(())
            },
        );

        assert!(failed_group.hooks.is_empty());
        assert_eq!(buffer, original_buffer);
        assert_eq!(crash_report::active_hook_words(), [0; 4]);

        let mut later_transaction = HookInstallTransaction::new();
        unsafe {
            later_transaction
                .install_at(
                    buffer.as_mut_ptr().add(16).cast(),
                    &hook_transaction_contract(&original_buffer[16..24]),
                    arcane_install_hook_transaction_test_hook,
                    35,
                )
                .unwrap();
        }
        let later_group = later_transaction.commit();
        assert_ne!(&buffer[16..24], &original_buffer[16..24]);
        assert_eq!(crash_report::active_hook_words(), [0, 1 << 3, 0, 0]);
        drop(later_group);
        assert_eq!(buffer, original_buffer);
    }

    #[test]
    fn hook_transaction_sets_assigned_bits_and_restores_before_clearing_them() {
        let _guard = HOOK_TRANSACTION_TEST_LOCK.lock().unwrap();
        crash_report::clear_hook_activity();
        let mut buffer = vec![0xCCu8; 16];
        let original_buffer = buffer.clone();
        let mut transaction = HookInstallTransaction::new();
        unsafe {
            transaction
                .install_at(
                    buffer.as_mut_ptr().cast(),
                    &hook_transaction_contract(&original_buffer[0..8]),
                    arcane_install_hook_transaction_test_hook,
                    3,
                )
                .unwrap();
            transaction
                .install_at(
                    buffer.as_mut_ptr().add(8).cast(),
                    &hook_transaction_contract(&original_buffer[8..16]),
                    arcane_install_hook_transaction_test_hook,
                    35,
                )
                .unwrap();
        }

        let group = transaction.commit();
        assert_ne!(buffer, original_buffer);
        assert_eq!(crash_report::active_hook_words(), [1 << 3, 1 << 3, 0, 0]);
        drop(group);
        assert_eq!(buffer, original_buffer);
        assert_eq!(crash_report::active_hook_words(), [0; 4]);
    }

    #[test]
    fn hook_transaction_owns_every_multi_hook_feature_group() {
        let production = production_lib_source();
        for token in [
            "_crash_guards: InstalledHookGroup",
            "_stock_null_guards: InstalledHookGroup",
            "_title_favorite_hooks: InstalledHookGroup",
            "_quickslot_inventory_hooks: InstalledHookGroup",
            "_wing_hooks: InstalledHookGroup",
            "_companion_skill_bar_layout: InstalledHookGroup",
            "_role_rendering_hooks: InstalledTrampolineGroup",
            "HOOK_BIT_HIT_TARGET_GUARDS",
            "HOOK_BIT_STOCK_NULL_GUARDS",
            "HOOK_BIT_TITLE_FAVORITE",
            "HOOK_BIT_COMPANION_LAYOUT",
            "HOOK_BIT_WING_OVERRIDE",
            "HOOK_BIT_QUICKSLOT_INVENTORY",
            "HOOK_BIT_ROLE_RENDERING",
        ] {
            assert!(
                production.contains(token),
                "multi-hook transaction wiring is missing {token}"
            );
        }
    }

    #[test]
    fn arcane_dragon_fairy_visual_uses_custom_render_key_after_stock_setup() {
        let bridge = include_str!("../native/bridge.c");
        let manifest = include_str!("../../../manifests/client.toml");
        let production = include_str!("../src/lib.rs");

        assert!(
            manifest.contains("[symbols.FairyVisualSetupCallsite]")
                && manifest.contains("resolved_va = 0x005A4836"),
            "manifest must expose the FUN_005A4700 default visual setup callsite proven from the pairy path"
        );
        assert!(
            bridge.contains("ARCANE_DRAGON_FAIRY_CUSTOM_VISUAL_ID 67")
                && bridge.contains("ARCANE_DRAGON_FAIRY_STOCK_VISUAL_ID 66")
                && bridge.contains("ARCANE_DRAGON_FAIRY_RENDER_KEY 0x4FB09103u"),
            "bridge must keep the custom item id while reusing the proven stock visual/movement id"
        );
        assert!(
            bridge.contains("__declspec(naked) void arcane_fairy_visual_setup_call_hook(void)")
                && bridge.contains("arcane_install_fairy_visual_setup_hook"),
            "SDK must install a call hook that preserves the stock FUN_005A3C20 setup"
        );
        assert!(
            bridge.contains("call dword ptr [g_fairy_visual_setup_original]")
                && bridge.contains("call arcane_apply_dragon_fairy_visual")
                && bridge.contains("*visual_id = ARCANE_DRAGON_FAIRY_STOCK_VISUAL_ID")
                && bridge.contains("*main_key = ARCANE_DRAGON_FAIRY_RENDER_KEY")
                && bridge.contains("*scale_bits = ARCANE_DRAGON_FAIRY_SCALE_BITS")
                && bridge.contains("ARCANE_DRAGON_FAIRY_SCALE_BITS 0x3FC00000u")
                && bridge.contains("ARCANE_DRAGON_FAIRY_WATER_EFFECT_TEXTURE_KEY 0x4FB09113u")
                && bridge.contains("ARCANE_DRAGON_FAIRY_WATER_EFFECT_GEOMETRY_KEY 0x4FB09199u")
                && bridge.contains("*effect_front = ARCANE_DRAGON_FAIRY_WATER_EFFECT_TEXTURE_KEY")
                && bridge.contains("*effect_back = ARCANE_DRAGON_FAIRY_WATER_EFFECT_GEOMETRY_KEY")
                && !bridge.contains("ARCANE_DRAGON_FAIRY_ORBIT_SPEED_BITS")
                && !bridge.contains("*orbit_speed_bits =")
                && !bridge.contains("*hover_height_bits =")
                && !bridge.contains("*orbit_displacement_bits =")
                && !bridge.contains("*owner_offset_bits ="),
            "hook must preserve the complete stock water-fairy movement contract while replacing only its body and trail"
        );
        assert!(
            production.contains("install_fairy_visual_setup")
                && production.contains("FairyVisualSetupCallsite")
                && production.contains("missing_dragon_fairy_visual_assets_in_client_dir"),
            "Rust installer must keep the fairy visual hook under manifest, fingerprint, and live-asset control"
        );
        assert!(
            bridge.contains("__declspec(naked) void arcane_dragon_fairy_solid_render_hook(void)")
                && bridge.contains("arcane_install_dragon_fairy_solid_render_hook")
                && bridge.contains("cmp dword ptr [eax + 0x10], 0x4FB09103")
                && bridge.contains("mov byte ptr [eax + 5], 0x04")
                && bridge.contains("mov dword ptr [eax + 8], 0x00000302")
                && bridge.contains("mov dword ptr [eax + 0x0C], 0x00000303"),
            "bridge must force the custom dragon body onto the complete solid draw state: selector 0x04 with SRCALPHA/INVSRCALPHA blending"
        );
        assert!(
            manifest.contains("[symbols.DragonFairyEffectRenderPrologue]")
                && manifest.contains("resolved_va = 0x00498C14"),
            "manifest must expose the FUN_00498C14 effect render prologue used by the solid-render hook"
        );
        assert!(
            production.contains("install_dragon_fairy_solid_render")
                && production.contains("DragonFairyEffectRenderPrologue"),
            "Rust installer must install the dragon fairy solid-render hook behind the fairy visual gate"
        );
    }

    fn write_test_nt_data_archive(path: &Path, ids: &[u32]) {
        let mut data = vec![0u8; 0x15 + ids.len() * 8];
        let payload_offset = data.len() as u32;
        data[0..7].copy_from_slice(b"NT Data");
        data[0x10..0x14].copy_from_slice(&(ids.len() as u32).to_le_bytes());
        for (index, id) in ids.iter().enumerate() {
            let cursor = 0x15 + index * 8;
            data[cursor..cursor + 4].copy_from_slice(&id.to_le_bytes());
            data[cursor + 4..cursor + 8].copy_from_slice(&payload_offset.to_le_bytes());
        }
        std::fs::write(path, data).expect("test archive write");
    }

    #[test]
    fn nt_data_archive_checker_accepts_real_client_header_layout() {
        let root =
            std::env::temp_dir().join(format!("arcane-real-ntdata-header-{}", std::process::id()));
        std::fs::create_dir_all(&root).expect("test dir create");
        let archive_path = root.join("NStgeData.NOS");
        let ids = [DRAGON_FAIRY_RENDER_KEY];
        let mut data = vec![0u8; 0x15 + ids.len() * 8];
        let payload_offset = data.len() as u32;
        data[0..7].copy_from_slice(b"NT Data");
        data[0x10..0x14].copy_from_slice(&(ids.len() as u32).to_le_bytes());
        for (index, id) in ids.iter().enumerate() {
            let cursor = 0x15 + index * 8;
            data[cursor..cursor + 4].copy_from_slice(&id.to_le_bytes());
            data[cursor + 4..cursor + 8].copy_from_slice(&payload_offset.to_le_bytes());
        }
        std::fs::write(&archive_path, data).expect("test archive write");

        assert!(
            nt_data_archive_contains_entry_id(&archive_path, DRAGON_FAIRY_RENDER_KEY),
            "real client NT Data archives put the entry table immediately after the 0x15-byte header"
        );

        std::fs::remove_dir_all(root).ok();
    }

    #[test]
    fn dragon_fairy_visual_hook_requires_live_custom_render_records() {
        let root =
            std::env::temp_dir().join(format!("arcane-dragon-fairy-assets-{}", std::process::id()));
        let data_dir = root.join("NostaleData");
        std::fs::create_dir_all(&data_dir).expect("test data dir create");

        write_test_nt_data_archive(
            &data_dir.join("NStgeData.NOS"),
            &[
                DRAGON_FAIRY_RENDER_KEY,
                DRAGON_FAIRY_WATER_EFFECT_GEOMETRY_KEY,
            ],
        );
        write_test_nt_data_archive(
            &data_dir.join("NStpeData03.NOS"),
            &[
                DRAGON_FAIRY_RENDER_KEY,
                DRAGON_FAIRY_WATER_EFFECT_TEXTURE_KEY,
            ],
        );
        assert!(
            dragon_fairy_visual_assets_available_in_client_dir(&root),
            "the custom body, aligned water aura, and albedo should allow the hook"
        );

        write_test_nt_data_archive(&data_dir.join("NStgeData.NOS"), &[DRAGON_FAIRY_RENDER_KEY]);
        assert!(
            !dragon_fairy_visual_assets_available_in_client_dir(&root),
            "missing aligned water aura geometry must disable the hook"
        );

        write_test_nt_data_archive(
            &data_dir.join("NStgeData.NOS"),
            &[
                DRAGON_FAIRY_RENDER_KEY,
                DRAGON_FAIRY_WATER_EFFECT_GEOMETRY_KEY,
            ],
        );
        write_test_nt_data_archive(&data_dir.join("NStpeData03.NOS"), &[]);
        assert!(
            !dragon_fairy_visual_assets_available_in_client_dir(&root),
            "missing custom body texture record must disable the hook"
        );

        std::fs::remove_dir_all(root).ok();
    }

    #[test]
    fn guard_talk_npc_req_is_only_built_for_internal_monster_targets() {
        clear_guard_talkable_ids();
        handle_guard_talkable_packet("arc_gtalk 1234 1");

        assert_eq!(
            guard_talk_npc_req_packet(2, 1234).as_deref(),
            Some("npc_req 3 1234")
        );
        assert_eq!(guard_talk_npc_req_packet(1, 1234), None);
        assert_eq!(guard_talk_npc_req_packet(3, 1234), None);
        assert_eq!(guard_talk_npc_req_packet(4, 1234), None);
        assert_eq!(guard_talk_npc_req_packet(2, 4321), None);
        assert_eq!(guard_talk_npc_req_packet(2, 0), None);

        clear_guard_talkable_ids();
    }

    #[test]
    fn role_rank_icon_packet_tracks_per_character_icons_and_clear_packets_remove_stale_state() {
        let _guard = role_rank_icon_test_guard();
        clear_role_rank_icons();

        handle_role_rank_icon_packet("ark_ico 42 40057");
        handle_role_rank_icon_packet("ark_ico 77 40051");

        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(42), Some(40057));
        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(77), Some(40051));

        handle_role_rank_icon_packet("ark_ico 42 0");
        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(42), None);
        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(77), Some(40051));

        clear_role_rank_icons();
        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(77), None);
    }

    #[test]
    fn role_rank_icon_state_is_not_cleared_by_c_map_after_join_packet() {
        let _guard = role_rank_icon_test_guard();
        clear_role_rank_icons();

        handle_role_rank_icon_packet("ark_ico 42 40057");
        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(42), Some(40057));

        for join_packet in ["at 1 1 1", "c_map 1 1 1"] {
            if packet_clears_role_rank_icons(PacketDirection::Received, join_packet) {
                clear_role_rank_icons();
            }
        }

        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(42), Some(40057));

        assert!(packet_clears_role_rank_icons(
            PacketDirection::Received,
            "mapclear"
        ));
        assert!(packet_clears_role_rank_icons(
            PacketDirection::Received,
            "mapout"
        ));
        assert!(!packet_clears_role_rank_icons(
            PacketDirection::Sent,
            "mapout"
        ));
        clear_role_rank_icons();
    }

    #[test]
    fn role_display_catalog_refresh_preserves_packet_rank_icons() {
        let _guard = role_rank_icon_test_guard();
        clear_role_rank_icons();

        handle_role_rank_icon_packet("ark_ico 42 40057");
        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(42), Some(40057));

        ROLE_DISPLAY_RUNTIME.replace_from_catalog(0x0040_0000, &RoleDisplayCatalog::default());

        assert_eq!(ROLE_DISPLAY_RUNTIME.rank_icon(42), Some(40057));
        ROLE_DISPLAY_RUNTIME.clear();
    }

    #[test]
    fn role_rank_icon_packet_ignores_malformed_or_non_positive_character_ids() {
        assert_eq!(parse_role_rank_icon_packet("ark_ico 40057"), None);
        assert_eq!(parse_role_rank_icon_packet("ark_ico 0 40057"), None);
        assert_eq!(parse_role_rank_icon_packet("ark_ico abc 40057"), None);
        assert_eq!(parse_role_rank_icon_packet("ark_ico 42 abc"), None);
    }

    #[test]
    fn role_rank_icon_state_is_bounded() {
        let _guard = role_rank_icon_test_guard();
        clear_role_rank_icons();

        for character_id in 1..=(ROLE_RANK_ICON_MAX_ENTRIES as i32 + 5) {
            ROLE_DISPLAY_RUNTIME.set_rank_icon(character_id, 40050);
        }

        assert!(ROLE_DISPLAY_RUNTIME.rank_icons.lock().len() <= ROLE_RANK_ICON_MAX_ENTRIES);
        clear_role_rank_icons();
    }

    #[test]
    fn nameplate_hook_only_handles_role_name_override_after_rank_icon_moved_to_stock_draw_hook() {
        let bridge = include_str!("../native/bridge.c");
        let hook = bridge
            .split("__declspec(naked) void arcane_player_name_draw_hook(void)")
            .nth(1)
            .expect("player name draw hook should exist")
            .split("__declspec(naked) void arcane_player_reputation_icon_draw_hook(void)")
            .next()
            .expect("player name hook should end before the legacy icon hook");

        assert!(
            !hook.contains("call arcane_dispatch_reputation_icon_draw"),
            "rank icons are drawn from the stock reputation icon callsite; drawing again from the name hook duplicates the icon path"
        );
        assert!(
            hook.contains("call arcane_dispatch_role_name_override"),
            "player name hook should keep the role name override"
        );
    }

    #[test]
    fn reputation_icon_hooks_pass_saved_layout_player_and_renderer_slot() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");

        let hook_name = "__declspec(naked) void arcane_player_reputation_icon_draw_hook(void)";
        let hook = bridge
            .split(hook_name)
            .nth(1)
            .unwrap_or_else(|| panic!("{hook_name} should exist"))
            .split("call arcane_dispatch_reputation_icon_draw")
            .next()
            .unwrap_or_else(|| panic!("{hook_name} should call the rank icon dispatcher"));
        let player_load = hook
            .find("mov edx, [esp + 0x18]")
            .unwrap_or_else(|| panic!("{hook_name} should load saved EBX player_object"));
        let layout_load = hook
            .find("mov eax, [esp + 0x0c]")
            .unwrap_or_else(|| panic!("{hook_name} should load saved ESI layout_pointer"));
        let slot_load = hook
            .find("push 8")
            .unwrap_or_else(|| panic!("{hook_name} should pass renderer slot +8"));

        assert!(
            player_load < layout_load && layout_load < slot_load,
            "{hook_name} must read saved EBX/ESI before pushing the renderer slot"
        );
    }

    #[test]
    fn rank_icon_bridge_uses_ghidra_confirmed_stock_reputation_globals() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            bridge.contains(
                "#define ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_PTR_RVA 0x0038FABCu"
            ),
            "FUN_0056b1e0 reads PTR_DAT_0078fabc, which points to the DAT_0091e634 reputation icon object array"
        );
        assert!(
            bridge.contains("#define ARCANE_ROLE_REPUTATION_ICON_TINT_VALUE_RVA 0x0038A55Cu"),
            "FUN_0056b1e0 passes DAT_0078a55c to FUN_00491c18 as stock reputation tint state before drawing icons"
        );
        assert!(
            bridge.contains(
                "#define ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_MAX_SLOT_OFFSET 0x0Cu"
            ) && bridge.contains("uint32_t renderer_slot_offset"),
            "the rank icon renderer must use the same reputation renderer slot as the hooked stock draw site"
        );
    }

    #[test]
    fn manifest_contains_reputation_icon_draw_hook_callsite_from_ghidra() {
        let manifest = include_str!("../../../manifests/client.toml");

        for (symbol, address) in [
            (
                "[symbols.PlayerReputationIconDrawSetupThree]",
                "resolved_va = 0x0056B6DC",
            ),
            (
                "[symbols.PlayerReputationIconDrawSetupTwo]",
                "resolved_va = 0x0056BC3B",
            ),
            (
                "[symbols.PlayerReputationIconDrawSetupOne]",
                "resolved_va = 0x0056C074",
            ),
        ] {
            assert!(
                manifest.contains(symbol),
                "the extra rank icon must hook every stock first reputation icon setup path"
            );
            assert!(
                manifest.contains(address),
                "Ghidra FUN_0056b1e0 loads the actual stock reputation star renderer at this setup site"
            );
        }
    }

    #[test]
    fn rank_icon_installs_dedicated_stock_reputation_draw_trampoline() {
        let source = production_lib_source();

        assert!(
            source.contains("player_reputation_icon_draw_setup_hooks"),
            "rank icon drawing must resolve the Ghidra-confirmed stock reputation star setup symbols"
        );
        assert!(
            source
                .matches("arcane_player_reputation_icon_draw_hook as *const c_void")
                .count()
                >= 3
                && source.contains("PLAYER_REPUTATION_ICON_DRAW_HOOK_LEN"),
            "each first stock reputation star callsite must install the slot+8 rank icon hook"
        );
        assert!(
            source.contains("_role_rendering_hooks: InstalledTrampolineGroup"),
            "all branch-specific rank icon trampolines must be owned until unload"
        );
    }

    #[test]
    fn manifest_contains_role_icon_draw_hook_callsite_from_ghidra() {
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            manifest.contains("[symbols.PlayerRoleIconDrawSetup]")
                && manifest.contains("resolved_va = 0x0056C1BA"),
            "live player objects with flags224-226 == 0 skip the stock reputation branch; rank icons must also hook the role/admin icon setup path"
        );
    }

    #[test]
    fn rank_icon_installs_role_icon_fallback_trampoline() {
        let source = production_lib_source();

        assert!(
            source.contains("PlayerRoleIconDrawSetup")
                && source.contains("arcane_player_role_icon_draw_hook as *const c_void")
                && source.contains("_role_rendering_hooks: InstalledTrampolineGroup"),
            "rank icons need a role/admin icon fallback hook for players with no stock reputation flags"
        );
    }

    #[test]
    fn rank_icon_bridge_uses_role_icon_renderer_for_zero_reputation_flags() {
        let bridge = include_str!("../native/bridge.c");
        let source = include_str!("lib.rs");

        assert!(
            bridge.contains("#define ARCANE_ROLE_VISIBLE_ROLE_ICON_RENDERER_PTR_RVA 0x0038F2DCu")
                && bridge.contains("arcane_try_get_visible_role_icon_renderer")
                && source.contains("player_has_stock_reputation_icon_flags")
                && source.contains("arcane_draw_extra_left_role_icon"),
            "Ghidra shows the visible admin/role icon uses PTR_DAT_0078f2dc and must be the fallback anchor only when stock reputation flags are absent"
        );
    }

    #[test]
    fn rank_icon_renderer_uses_stock_reputation_slot_drawn_by_hook() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            bridge.contains("renderer_storage + renderer_slot_offset")
                && bridge.contains("if (renderer_slot_offset > renderer_max_slot_offset")
                && bridge.contains("ARCANE_ROLE_VISIBLE_REPUTATION_ICON_RENDERER_MAX_SLOT_OFFSET"),
            "Ghidra shows the actual reputation star is slot +0/+4/+8 depending on nameplate layout"
        );
    }

    #[test]
    fn rank_icon_renderer_does_not_fallback_to_duplicate_stock_reputation_icon() {
        let source = include_str!("lib.rs");
        let renderer_start = source
            .find("#[unsafe(no_mangle)]\r\npub extern \"C\" fn arcane_draw_extra_left_reputation_icon")
            .or_else(|| {
                source.find(
                    "#[unsafe(no_mangle)]\npub extern \"C\" fn arcane_draw_extra_left_reputation_icon",
                )
            })
            .expect("rank icon renderer should exist");
        let renderer = &source[renderer_start..];
        let renderer_end = renderer
            .find("arcane_set_role_ark_image_id")
            .expect("rank icon renderer should end before ark image setter");
        let renderer = &renderer[..renderer_end];

        assert!(
            !renderer
                .contains("draw_extra_left_nameplate_icon(exe_base, renderer, layout, None, true)"),
            "rank icon renderer must not duplicate the stock reputation icon when no rank packet was received"
        );
        assert!(
            renderer.contains("rank_icon(character_id)"),
            "rank icon renderer should resolve the image id per player"
        );
    }

    #[test]
    fn rank_icon_renderer_allows_stock_unscaled_fallback_for_custom_nsip_icons() {
        let source = include_str!("lib.rs");
        let renderer_start = source
            .find("#[unsafe(no_mangle)]\r\npub extern \"C\" fn arcane_draw_extra_left_reputation_icon")
            .or_else(|| {
                source.find(
                    "#[unsafe(no_mangle)]\npub extern \"C\" fn arcane_draw_extra_left_reputation_icon",
                )
            })
            .expect("rank icon renderer should exist");
        let renderer = &source[renderer_start..];
        let renderer_end = renderer
            .find("arcane_set_role_ark_image_id")
            .expect("rank icon renderer should end before ark image setter");
        let renderer = &renderer[..renderer_end];

        assert!(
            renderer.contains("image_id,\n            1,"),
            "Ghidra FUN_0056b1e0 falls back to the stock unscaled draw when dimensions are unavailable; custom NSip rank icons need the same fallback"
        );
    }

    #[test]
    fn free_phase_does_not_start_eager_nscli_global_scan() {
        let production = production_lib_source();

        assert!(
            !production.contains("capture_live_nscli_list_if_present(client.as_ref(), &catalog)"),
            "free phase should rely on the NScliDataNOS hook instead of starting an eager global vtable scan during launch"
        );
    }

    #[test]
    fn title_favorite_controls_use_confirmed_title_window_layout() {
        let bridge = include_str!("../native/bridge.c");

        for token in [
            "#define ARCANE_TITLE_WINDOW_TITLE_LIST_OFFSET 0xBCu",
            "#define ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET 0xC0u",
            "#define ARCANE_TITLE_WINDOW_TITLE_BUTTON_OFFSET 0xC4u",
            "#define ARCANE_TITLE_WINDOW_SELECTED_ROW_FRAME_OFFSET 0xC8u",
            "#define ARCANE_TITLE_WINDOW_TITLE_TEXT_LAYER_OFFSET 0xCCu",
            "#define ARCANE_TITLE_WINDOW_FIRST_STOCK_BUTTONS_OFFSET 0xD0u",
            "#define ARCANE_TITLE_WINDOW_SECOND_STOCK_BUTTONS_OFFSET 0x100u",
            "#define ARCANE_TITLE_RECORD_CLIENT_ID_OFFSET 0x04u",
            "#define ARCANE_TITLE_RECORD_STATUS_OFFSET 0x18u",
            "#define ARCANE_TITLE_RECORD_DISPLAY_INDEX_OFFSET 0x1Cu",
            "#define ARCANE_TITLE_FAVORITE_STATE_FLAG 0x08u",
            "#define ARCANE_TITLE_FAVORITE_FIRST_STOCK_COLUMN_LEFT 0x0Du",
            "#define ARCANE_TITLE_FAVORITE_SECOND_STOCK_COLUMN_LEFT 0x2Bu",
            "#define ARCANE_TITLE_FAVORITE_BUTTON_LEFT 0x49u",
            "#define ARCANE_TITLE_FAVORITE_BUTTON_SIZE 0x0Fu",
            "#define ARCANE_TITLE_FAVORITE_BUTTON_ROW_TOP 0x39u",
            "#define ARCANE_TITLE_FAVORITE_BUTTON_ROW_HEIGHT 0x18u",
            "#define ARCANE_TITLE_FAVORITE_HEADER_ICON_LEFT 0x49u",
            "#define ARCANE_TITLE_FAVORITE_HEADER_ICON_TOP 0x1Fu",
            "#define ARCANE_TITLE_FAVORITE_HEADER_ICON_SIZE 0x0Fu",
            "#define ARCANE_TITLE_FAVORITE_HEADER_STAR_IMAGE_SHEET 0x5F000108u",
            "#define ARCANE_TITLE_FAVORITE_TEXT_FRAME_LEFT 0x5Eu",
            "#define ARCANE_TITLE_FAVORITE_TEXT_LAYER_LEFT 0x62u",
            "#define ARCANE_TITLE_FAVORITE_CHECK_DESC_PTR_RVA 0x0038D168u",
            "#define ARCANE_TITLE_FAVORITE_ACTIVE_CHECK_DESC_PTR_RVA 0x0038F79Cu",
            "#define ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT 0x61u",
            "#define ARCANE_TITLE_SEPARATOR_CLASS_RVA 0x0009DD20u",
            "#define ARCANE_TITLE_SEPARATOR_CTOR_RVA 0x000A1090u",
            "#define ARCANE_TITLE_SEPARATOR_DESC_PTR_RVA 0x0038F3D4u",
            "ARCANE_TITLE_LIST_GET_RVA 0x0001CCF4u",
            "arcane_title_favorite_is_title_window",
            "arcane_title_favorite_note_candidate",
            "arcane_title_favorite_try_attach_pending",
            "arcane_title_favorite_reflow_stock_title_list",
            "arcane_title_favorite_record_for_display_index",
            "arcane_title_favorite_button_click_handler",
            "arcane_title_window_ctor_hook",
            "arcane_dispatch_title_window_created",
            "arcane_install_title_window_ctor_hook",
            "arcane_queue_title_favorite_pending_click(title_id, favorite)",
            "arcane_take_title_favorite_pending_click",
        ] {
            assert!(
                bridge.contains(token),
                "title favorite native bridge is missing {token}"
            );
        }

        assert!(
            bridge.contains("*(int32_t*)(button + 0x60) = display_index")
                && bridge.contains("visible = (masked_status & 1u) != 0 ? 1 : 0")
                && bridge.contains("status & ARCANE_TITLE_FAVORITE_STATE_FLAG")
                && bridge.contains("masked_status = status & ~ARCANE_TITLE_FAVORITE_STATE_FLAG"),
            "favorite controls must track favorite flags while reading stock title status values",
        );
        assert!(
            !bridge.contains(
                "*(uint32_t*)(record + ARCANE_TITLE_RECORD_STATUS_OFFSET) = masked_status"
            ),
            "favorite sync must not mutate the stock title status word; the native title refresh owns that field",
        );
    }

    #[test]
    fn title_favorite_adds_custom_star_header_icon_for_third_column() {
        let bridge = include_str!("../native/bridge.c");
        let patch_script =
            include_str!("../../../scripts/modding/patch_title_favorite_header_star.py");
        let header_function = bridge
            .split("static void arcane_title_favorite_configure_header_icon")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_reflow_widget")
                    .next()
            })
            .expect("title favorite header icon configuration should exist");
        let attach_controls = bridge
            .split("static int arcane_title_favorite_attach_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_try_attach_pending")
                    .next()
            })
            .expect("title favorite attach function should exist");
        let clear_controls = bridge
            .split("static void arcane_title_favorite_clear_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_note_candidate")
                    .next()
            })
            .expect("title favorite clear function should exist");

        for token in [
            "ARCANE_COMMUNITY_QUEST_SLOT_CLASS_RVA",
            "ARCANE_COMMUNITY_QUEST_SLOT_CTOR_RVA",
            "ARCANE_COMMUNITY_QUEST_SHORTCUT_BUTTON_SET_PRIMARY_IMAGE_RVA",
            "ARCANE_TITLE_FAVORITE_HEADER_STAR_IMAGE_SHEET",
            "g_title_favorite_header_star_descriptor",
            "arcane_title_favorite_configure_header_icon",
        ] {
            assert!(
                header_function.contains(token) || attach_controls.contains(token),
                "title favorite header icon path is missing {token}"
            );
        }
        assert!(
            bridge.contains(
                "static const uint16_t g_title_favorite_header_star_descriptor[4] = {490, 454, 15, 15};"
            ) && header_function
                .contains("descriptor = (uintptr_t)&g_title_favorite_header_star_descriptor[0]")
                && header_function.contains(
                    "*(uint32_t*)(icon + 0x51) = ARCANE_TITLE_FAVORITE_HEADER_STAR_IMAGE_SHEET"
                )
                && !header_function.contains("ARCANE_TITLE_FAVORITE_HEADER_ICON_DESC_PTR_RVA")
                && !header_function.contains("ARCANE_TITLE_FAVORITE_HEADER_ICON_KIND")
                && !header_function.contains("ARCANE_TITLE_FAVORITE_HEADER_ICON_ID"),
            "favorite header icon must use our own star atlas descriptor, not a reused stock item icon",
        );
        assert!(
            attach_controls.contains("g_title_favorite_header_icon")
                && attach_controls
                    .contains("left_panel_x + ARCANE_TITLE_FAVORITE_HEADER_ICON_LEFT")
                && attach_controls.contains("left_panel_y + ARCANE_TITLE_FAVORITE_HEADER_ICON_TOP")
                && attach_controls.contains("ARCANE_TITLE_FAVORITE_HEADER_ICON_SIZE"),
            "favorite attach must align the third header icon over the third checkbox column",
        );
        assert!(
            bridge.contains("#define ARCANE_TITLE_FAVORITE_HEADER_ICON_LEFT 0x49u")
                && bridge.contains("#define ARCANE_TITLE_FAVORITE_BUTTON_LEFT 0x49u"),
            "favorite header icon and row checkbox must share the same x offset",
        );
        assert!(
            patch_script.contains("DEFAULT_ICON = Path(__file__).resolve().parents[2] / \"config\" / \"title_favorite_star.png\"")
                && patch_script.contains("TARGET_ENTRY_ID = 0x5F000108")
                && patch_script.contains("TARGET_RECT = (490, 454, 15, 15)")
                && patch_script.contains("atlas.paste")
                && patch_script.contains("atlas.paste((0, 0, 0, 0), (x, y, x + width, y + height))")
                && patch_script.contains("NStpuData*00.NOS")
                && !patch_script.contains("ARCANE_TITLE_FAVORITE_HEADER_ICON_DESC_PTR_RVA"),
            "title favorite header star patcher must populate the exact custom atlas descriptor used by the native header",
        );
        assert!(
            !bridge.contains("#define ARCANE_TITLE_FAVORITE_HEADER_ICON_KIND")
                && !bridge.contains("#define ARCANE_TITLE_FAVORITE_HEADER_ICON_ID")
                && !bridge.contains("#define ARCANE_TITLE_FAVORITE_HEADER_ICON_DESC_PTR_RVA"),
            "favorite header star must not keep the old stock icon constants",
        );
        assert!(
            clear_controls.contains("g_title_favorite_header_icon = 0"),
            "favorite header icon must be reset with the title window owner",
        );
    }

    #[test]
    fn title_favorite_controls_use_stock_checkbox_geometry() {
        let bridge = include_str!("../native/bridge.c");
        let attach_controls = bridge
            .split("static int arcane_title_favorite_attach_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_try_attach_pending")
                    .next()
            })
            .expect("title favorite attach function should exist");

        assert!(
            attach_controls.contains("left_panel_x + ARCANE_TITLE_FAVORITE_BUTTON_LEFT")
                && attach_controls.contains("left_panel_y + ARCANE_TITLE_FAVORITE_BUTTON_ROW_TOP"),
            "favorite controls must use the same left-panel-relative frame as the stock title checkboxes",
        );
        assert!(
            attach_controls.contains("ARCANE_TITLE_FAVORITE_BUTTON_LEFT")
                && attach_controls.contains("ARCANE_TITLE_FAVORITE_BUTTON_ROW_TOP")
                && attach_controls.contains("ARCANE_TITLE_FAVORITE_BUTTON_ROW_HEIGHT"),
            "favorite controls must use the stock title-list row geometry recovered from Ghidra",
        );
        assert!(
            bridge.contains("#define ARCANE_TITLE_FAVORITE_BUTTON_LEFT 0x49u")
                && bridge.contains("#define ARCANE_TITLE_FAVORITE_FIRST_STOCK_COLUMN_LEFT 0x0Du")
                && bridge.contains("#define ARCANE_TITLE_FAVORITE_SECOND_STOCK_COLUMN_LEFT 0x2Bu")
                && bridge.contains("#define ARCANE_TITLE_FAVORITE_BUTTON_SIZE 0x0Fu")
                && bridge.contains("#define ARCANE_TITLE_FAVORITE_BUTTON_ROW_TOP 0x39u")
                && bridge.contains("#define ARCANE_TITLE_FAVORITE_BUTTON_ROW_HEIGHT 0x18u")
                && !bridge.contains("#define ARCANE_TITLE_FAVORITE_BUTTON_LEFT 0xE4u"),
            "favorite controls must be the third stock checkbox column, not a far-right overlay",
        );
        assert!(
            attach_controls.contains("ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA")
                && attach_controls.contains("ARCANE_COMMUNITY_QUEST_BUTTON_CTOR_RVA")
                && bridge.contains("checked_descriptor = *(uintptr_t*)(exe_base + ARCANE_TITLE_FAVORITE_CHECK_DESC_PTR_RVA)")
                && bridge.contains("unchecked_descriptor = checked_descriptor + 8"),
            "favorite controls must use the same generic graphic checkbox class and descriptors as the client title checkboxes",
        );
    }

    #[test]
    fn title_favorite_visible_rows_use_stock_active_checkbox_skin() {
        let bridge = include_str!("../native/bridge.c");
        let skin_function = bridge
            .split("static void arcane_title_favorite_apply_button_skin")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_configure_button")
                    .next()
            })
            .expect("title favorite checkbox skin function should exist");
        let sync_function = bridge
            .split("__declspec(dllexport) int arcane_sync_title_favorite_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_handle_click")
                    .next()
            })
            .expect("title favorite native sync should exist");

        assert!(
            skin_function.contains("ARCANE_TITLE_FAVORITE_ACTIVE_CHECK_DESC_PTR_RVA")
                && skin_function.contains("active_descriptor + 8")
                && skin_function.contains("ARCANE_TITLE_FAVORITE_CHECK_DESC_PTR_RVA")
                && skin_function.contains("inactive_descriptor + 8"),
            "visible favorite checkboxes must switch to the same active yellow descriptor sequence as stock title rows",
        );
        assert!(
            sync_function.contains("arcane_title_favorite_apply_button_skin(button, visible)"),
            "favorite sync must apply the stock active checkbox skin when a title row is visible/unlocked",
        );
    }

    #[test]
    fn title_favorite_sync_uses_cached_click_state_before_packet_flag() {
        let bridge = include_str!("../native/bridge.c");
        let sync_function = bridge
            .split("__declspec(dllexport) int arcane_sync_title_favorite_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_handle_click")
                    .next()
            })
            .expect("title favorite native sync should exist");
        let lookup_pos = sync_function
            .find("if (arcane_title_favorite_state_lookup(title_id, &favorite))")
            .expect("sync should check cached favorite state first");
        let packet_flag_pos = sync_function
            .find("(status & ARCANE_TITLE_FAVORITE_STATE_FLAG) != 0")
            .expect("sync should still initialize from packet favorite flags");

        assert!(
            lookup_pos < packet_flag_pos,
            "favorite sync must let click cache override stale packet flags until the window is rebuilt",
        );
        assert!(
            sync_function.contains(
                "else if (record != 0 && (status & ARCANE_TITLE_FAVORITE_STATE_FLAG) != 0)"
            ),
            "packet favorite flags should only initialize rows when there is no cached click state",
        );
    }

    #[test]
    fn title_favorite_cached_click_state_is_scoped_to_active_character() {
        let production = production_lib_source();
        let bridge = include_str!("../native/bridge.c");

        assert!(
            production.contains("player_state: RuntimeSnapshotCell<PlayerCharacterState>")
                && production.contains(
                    "TITLE_FAVORITE_NATIVE_RUNTIME.replace(gateway.clone(), player_character_state.clone())"
                )
                && production.contains("fn sync_character_scope(&self) -> bool")
                && production.contains("arcane_set_title_favorite_character_id(character_id)"),
            "title favorite runtime must publish the active player character id into native state",
        );
        assert!(
            bridge.contains("static int32_t g_title_favorite_character_id = 0;")
                && bridge.contains("static int32_t g_title_favorite_state_character_id = 0;")
                && bridge.contains(
                    "__declspec(dllexport) void arcane_set_title_favorite_character_id(int32_t character_id)"
                )
                && bridge.contains(
                    "if (g_title_favorite_state_character_id != g_title_favorite_character_id)"
                )
                && bridge.contains("arcane_title_favorite_state_clear();"),
            "native favorite cache must be invalidated when the active character changes",
        );
    }

    #[test]
    fn title_favorite_sync_applies_checked_state_only_when_it_changes() {
        let bridge = include_str!("../native/bridge.c");
        let sync_function = bridge
            .split("__declspec(dllexport) int arcane_sync_title_favorite_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_handle_click")
                    .next()
            })
            .expect("title favorite native sync should exist");
        let click_handler = bridge
            .split("static int arcane_title_favorite_handle_click")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_community_quest_apply_panel_skin")
                    .next()
            })
            .expect("title favorite row click handler should exist");

        assert!(
            bridge.contains("static uint8_t g_title_favorite_button_checked_state[ARCANE_TITLE_FAVORITE_ROW_COUNT];")
                && bridge.contains("memset(g_title_favorite_button_checked_state, 0xFF, sizeof(g_title_favorite_button_checked_state));"),
            "favorite rows need a last-applied checked-state cache so sync does not restart the stock checkbox visual state every tick",
        );
        assert!(
            bridge.contains("static void arcane_title_favorite_set_button_checked_if_changed(")
                && bridge.contains(
                    "g_title_favorite_button_checked_state[row_index] == desired_checked"
                )
                && bridge
                    .contains("g_title_favorite_button_checked_state[row_index] = desired_checked"),
            "favorite rows must only call the stock checked-state setter when the desired checked value changes",
        );
        assert!(
            sync_function.contains("g_title_favorite_button_checked_state[row_index] = 0xFFu;")
                && sync_function.contains("arcane_title_favorite_set_button_checked_if_changed(row_index, button, favorite);")
                && !sync_function.contains("arcane_title_favorite_set_button_checked(button, favorite);"),
            "sync must invalidate the checked cache after row skin changes and otherwise use the guarded setter",
        );
        assert!(
            click_handler.contains("row_index = arcane_title_favorite_row_index_for_button(button);")
                && click_handler.contains("arcane_title_favorite_set_button_checked_if_changed((uint32_t)row_index, button, favorite != 0 ? 1 : 0);"),
            "click handling must update the same checked-state cache as the poll sync path",
        );
    }

    #[test]
    fn title_favorite_sync_runs_after_stock_title_window_refresh() {
        let production = production_lib_source();
        let bridge = include_str!("../native/bridge.c");

        for token in [
            "fn arcane_install_title_window_refresh_hook",
            "TitleWindowRefreshCallsiteReset",
            "TitleWindowRefreshCallsitePopulate",
            "TitleWindowRefreshCallsiteScroll",
            "TitleWindowRefreshCallsitePacketUpdate",
            "_title_favorite_hooks: InstalledHookGroup",
            "HOOK_BIT_TITLE_FAVORITE",
        ] {
            assert!(
                production.contains(token),
                "title favorite runtime must install stock refresh hook path token {token}",
            );
        }

        assert!(
            bridge.contains("arcane_title_window_refresh_call_hook")
                && bridge.contains("g_title_window_refresh_original")
                && bridge.contains("arcane_dispatch_title_window_refreshed")
                && bridge.contains("arcane_sync_title_favorite_controls();"),
            "native bridge must sync the favorite column immediately after the stock title refresh call returns",
        );
        assert!(
            production.contains("TITLE_FAVORITE_NATIVE_RUNTIME.poll_sync();"),
            "the slow poll may remain as a fallback, but it must not be the only scroll refresh path",
        );
    }

    #[test]
    fn title_favorite_refresh_sync_is_reentrant_and_allocation_safe() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let refresh_hook = bridge
            .split("__declspec(naked) void arcane_title_window_refresh_call_hook")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\n__declspec(naked) void arcane_motion_skill_event_hook")
                    .next()
            })
            .expect("title-window refresh call hook should exist");
        let refresh_dispatch = bridge
            .split("static void __stdcall arcane_dispatch_title_window_refreshed(void)\n{")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void __stdcall arcane_dispatch_gold_eater_spin_clicked")
                    .next()
            })
            .expect("title-window refresh dispatch should exist");
        let sync_function = bridge
            .split("__declspec(dllexport) int arcane_sync_title_favorite_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_handle_click")
                    .next()
            })
            .expect("title favorite native sync should exist");

        assert!(
            bridge.contains("static volatile LONG g_title_favorite_sync_running = 0;")
                && sync_function.contains("InterlockedExchange(&g_title_favorite_sync_running, 1)")
                && sync_function.contains("InterlockedExchange(&g_title_favorite_sync_running, 0)"),
            "refresh-driven title favorite sync needs an interlocked reentrancy guard",
        );

        for forbidden in [
            "HeapAlloc",
            "malloc",
            "calloc",
            "arcane_community_quest_construct_widget",
            "arcane_title_favorite_attach_controls",
        ] {
            assert!(
                !refresh_hook.contains(forbidden) && !refresh_dispatch.contains(forbidden),
                "the stock title refresh hook/dispatch must not allocate or construct widgets on the scroll path: {forbidden}",
            );
        }
    }

    #[test]
    fn title_favorite_scroll_sync_reads_visible_list_slots_without_full_scan() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let sync_function = bridge
            .split("__declspec(dllexport) int arcane_sync_title_favorite_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_handle_click")
                    .next()
            })
            .expect("title favorite native sync should exist");

        assert!(
            bridge.contains("#define ARCANE_TITLE_LIST_ITEMS_OFFSET 0x04u")
                && bridge.contains("static uintptr_t arcane_title_favorite_visible_record_at("),
            "title favorite scroll sync should read visible rows directly from the backing title list slots",
        );
        assert!(
            sync_function.contains(
                "record = arcane_title_favorite_visible_record_at(title_window, display_index);"
            ) && !sync_function.contains("arcane_title_favorite_collect_visible_records")
                && !sync_function
                    .contains("uintptr_t visible_records[ARCANE_TITLE_FAVORITE_ROW_COUNT];"),
            "scroll sync must touch only the 12 visible title slots instead of scanning the whole title list",
        );
        assert!(
            !sync_function.contains(
                "arcane_title_favorite_record_for_display_index(title_window, display_index)"
            ),
            "scroll sync must not rescan the full title list once for every visible row",
        );
    }

    #[test]
    fn title_favorite_refresh_orders_favorites_before_stock_paint() {
        let bridge = include_str!("../native/bridge.c");
        let order_helper = bridge
            .split("static int arcane_title_favorite_apply_favorite_order")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_set_button_checked")
                    .next()
            })
            .expect("favorite-first display-index ordering helper should exist");
        let refresh_hook = bridge
            .split("__declspec(naked) void arcane_title_window_refresh_call_hook")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\n__declspec(naked) void arcane_motion_skill_event_hook")
                    .next()
            })
            .expect("title-window refresh call hook should exist");
        let pre_refresh_pos = refresh_hook
            .find("call arcane_dispatch_title_window_refreshing")
            .expect("refresh hook should apply favorite order before stock paint");
        let stock_refresh_pos = refresh_hook
            .find("call dword ptr [g_title_window_refresh_original]")
            .expect("refresh hook should still call the stock title refresh");
        let post_refresh_pos = refresh_hook
            .find("call arcane_dispatch_title_window_refreshed")
            .expect("refresh hook should sync custom controls after stock paint");

        assert!(
            order_helper.contains("uintptr_t* item_slots;")
                && order_helper.contains(
                    "uintptr_t ordered_records[ARCANE_TITLE_FAVORITE_STATE_CACHE_CAPACITY];"
                )
                && order_helper.contains("desired_favorite = 1")
                && order_helper.contains("desired_favorite = 0")
                && order_helper.contains("item_slots[write_index] = ordered_records[write_index];"),
            "favorite ordering must stable-partition the backing title list slots, not only transient display indices",
        );
        assert!(
            pre_refresh_pos < stock_refresh_pos && stock_refresh_pos < post_refresh_pos,
            "favorite order must be applied before the stock title list paints, then custom controls sync after",
        );
    }

    #[test]
    fn title_favorite_pre_refresh_dispatch_matches_hook_stack_cleanup() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let refresh_hook = bridge
            .split("__declspec(naked) void arcane_title_window_refresh_call_hook")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\n__declspec(naked) void arcane_motion_skill_event_hook")
                    .next()
            })
            .expect("title-window refresh call hook should exist");

        assert!(
            bridge.contains(
                "static void __cdecl arcane_dispatch_title_window_refreshing(void* widget);"
            ) && bridge.contains(
                "static void __cdecl arcane_dispatch_title_window_refreshing(void* widget)\n{"
            ),
            "refreshing dispatch takes one stack argument and the naked hook cleans it, so it must use cdecl",
        );
        assert!(
            refresh_hook.contains("push eax")
                && refresh_hook.contains("call arcane_dispatch_title_window_refreshing")
                && refresh_hook.contains("add esp, 4"),
            "the naked pre-refresh dispatch must clean exactly the one argument it pushed",
        );
        assert!(
            !bridge.contains(
                "static void __stdcall arcane_dispatch_title_window_refreshing(void* widget)"
            ),
            "one-argument stdcall dispatch would also pop the argument and corrupt the hook's saved register frame",
        );
    }

    #[test]
    fn title_favorite_ordering_stays_allocation_free_and_linear() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let order_helper = bridge
            .split("static int arcane_title_favorite_apply_favorite_order")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_set_button_checked")
                    .next()
            })
            .expect("favorite-first display-index ordering helper should exist");
        let sync_function = bridge
            .split("__declspec(dllexport) int arcane_sync_title_favorite_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_handle_click")
                    .next()
            })
            .expect("title favorite native sync should exist");
        for forbidden in [
            "malloc",
            "calloc",
            "HeapAlloc",
            "qsort",
            "arcane_title_favorite_record_for_display_index(title_window, display_index)",
        ] {
            assert!(
                !order_helper.contains(forbidden),
                "favorite-first ordering must not allocate, sort through libc, or rescan per row: {forbidden}",
            );
        }
        assert!(
            !sync_function.contains("arcane_title_favorite_apply_favorite_order(title_window);"),
            "scroll sync must not run full-list favorite ordering on the hot path",
        );
    }

    #[test]
    fn title_favorite_order_cache_is_bound_to_backing_list_slots() {
        let bridge = include_str!("../native/bridge.c");
        let order_helper = bridge
            .split("static int arcane_title_favorite_apply_favorite_order")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_set_button_checked")
                    .next()
            })
            .expect("favorite-first display-index ordering helper should exist");
        let items_pos = order_helper
            .find("item_slots = arcane_title_list_items(list, count);")
            .expect("ordering helper should read the backing list slot array");
        let clean_pos = order_helper
            .find("g_title_favorite_order_dirty == 0")
            .expect("ordering helper should skip clean order work");

        assert!(
            items_pos < clean_pos,
            "the clean-order fast path must know which backing list array it is validating",
        );
        assert!(
            order_helper
                .contains("g_title_favorite_order_signature == (uint32_t)(uintptr_t)item_slots")
                && order_helper.contains(
                    "g_title_favorite_order_signature = (uint32_t)(uintptr_t)item_slots;"
                ),
            "favorite order cache must invalidate when the title window swaps in a same-sized backing list",
        );
    }

    #[test]
    fn title_favorite_click_refreshes_sorted_rows_without_waiting_for_packet() {
        let bridge = include_str!("../native/bridge.c");
        let click_handler = bridge
            .split("static int arcane_title_favorite_handle_click")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_community_quest_apply_panel_skin")
                    .next()
            })
            .expect("title favorite row click handler should exist");
        let refresh_helper = bridge
            .split("static int arcane_title_favorite_refresh_title_window")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_try_attach_pending")
                    .next()
            })
            .expect("manual title refresh helper should exist");
        let cache_pos = click_handler
            .find("arcane_title_favorite_state_set(title_id, favorite != 0 ? 1 : 0);")
            .expect("click handler should cache the new favorite state");
        let queue_pos = click_handler
            .find("arcane_queue_title_favorite_pending_click(title_id, favorite)")
            .expect("click handler should queue the server packet");
        let refresh_pos = click_handler
            .find("arcane_title_favorite_refresh_title_window(title_window);")
            .expect("click handler should repaint sorted title rows immediately");

        assert!(
            cache_pos < queue_pos && queue_pos < refresh_pos,
            "click handling must cache the state, queue the packet, then refresh the sorted list immediately",
        );
        assert!(
            refresh_helper.contains("arcane_title_favorite_apply_favorite_order(title_window);")
                && refresh_helper.contains("call refresh_fn")
                && refresh_helper.contains("arcane_sync_title_favorite_controls();"),
            "manual click refresh must reuse the stock title refresh and then sync the favorite column",
        );
        assert!(
            !click_handler.contains("arcane_title_favorite_native_clicked"),
            "native row clicks must not enter Rust packet sending from the client release callback",
        );
    }

    #[test]
    fn title_favorite_sync_repairs_stock_checkbox_display_indices() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let helper = bridge
            .split("static void arcane_title_favorite_sync_stock_button_display_index")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_try_attach_pending")
                    .next()
            })
            .expect("stock checkbox display-index repair helper should exist");
        let sync_function = bridge
            .split("__declspec(dllexport) int arcane_sync_title_favorite_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_handle_click")
                    .next()
            })
            .expect("title favorite native sync should exist");

        assert!(
            helper.contains("ARCANE_TITLE_WINDOW_FIRST_STOCK_BUTTONS_OFFSET")
                && helper.contains("ARCANE_TITLE_WINDOW_SECOND_STOCK_BUTTONS_OFFSET")
                && helper.contains("*(int32_t*)(stock_button + 0x60) = display_index"),
            "favorite sync must be able to repair stock checkbox row ids before stock hover handlers run",
        );
        assert!(
            sync_function.contains("arcane_title_favorite_sync_stock_button_display_index(\n                title_window,\n                ARCANE_TITLE_WINDOW_FIRST_STOCK_BUTTONS_OFFSET,\n                row_index,\n                display_index)")
                && sync_function.contains("arcane_title_favorite_sync_stock_button_display_index(\n                title_window,\n                ARCANE_TITLE_WINDOW_SECOND_STOCK_BUTTONS_OFFSET,\n                row_index,\n                display_index)"),
            "favorite sync must keep both stock checkbox columns on the same display-index contract as the favorite column",
        );
    }

    #[test]
    fn title_favorite_adds_stock_separator_before_shifted_name_column() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let separator_function = bridge
            .split("static void arcane_title_favorite_configure_separator")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_reflow_widget")
                    .next()
            })
            .expect("title favorite separator configuration should exist");
        let attach_controls = bridge
            .split("static int arcane_title_favorite_attach_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_try_attach_pending")
                    .next()
            })
            .expect("title favorite attach function should exist");

        for token in [
            "ARCANE_TITLE_SEPARATOR_CLASS_RVA",
            "ARCANE_TITLE_SEPARATOR_CTOR_RVA",
            "ARCANE_TITLE_SEPARATOR_SET_STATE_COUNT_RVA",
            "ARCANE_TITLE_SEPARATOR_DESC_PTR_RVA",
            "ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT",
            "ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_HEIGHT",
        ] {
            assert!(
                separator_function.contains(token) || attach_controls.contains(token),
                "title favorite separator path is missing {token}"
            );
        }
        assert!(
            attach_controls.contains("g_title_favorite_name_separator")
                && attach_controls.contains("arcane_title_favorite_configure_separator")
                && attach_controls.contains("ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT"),
            "favorite attach must create the third stock separator between favorite and title name",
        );
        assert!(
            attach_controls.contains("g_title_favorite_name_separator,\n            (int16_t)ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT")
                && attach_controls.contains("ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_LEFT + ARCANE_TITLE_FAVORITE_NAME_SEPARATOR_WIDTH"),
            "the third separator must use the same absolute title-window X coordinate model as the stock 0x26/0x43 separators",
        );
    }

    #[test]
    fn title_favorite_reflows_stock_title_text_after_third_checkbox_column() {
        let bridge = include_str!("../native/bridge.c");
        let reflow = bridge
            .split("static void arcane_title_favorite_reflow_stock_title_list")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_attach_controls")
                    .next()
            })
            .expect("title favorite stock-list reflow function should exist");
        let attach_controls = bridge
            .split("static int arcane_title_favorite_attach_controls")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic int arcane_title_favorite_try_attach_pending")
                    .next()
            })
            .expect("title favorite attach function should exist");

        for token in [
            "ARCANE_TITLE_WINDOW_SELECTED_ROW_FRAME_OFFSET",
            "ARCANE_TITLE_WINDOW_TITLE_BUTTON_OFFSET",
            "ARCANE_TITLE_WINDOW_SCROLL_LIST_OFFSET",
            "ARCANE_TITLE_WINDOW_TITLE_TEXT_LAYER_OFFSET",
            "ARCANE_TITLE_FAVORITE_TEXT_FRAME_LEFT",
            "ARCANE_TITLE_FAVORITE_TEXT_FRAME_RIGHT",
            "ARCANE_TITLE_FAVORITE_TEXT_LAYER_LEFT",
            "ARCANE_TITLE_FAVORITE_TEXT_LAYER_RIGHT",
        ] {
            assert!(
                reflow.contains(token),
                "title favorite stock-list reflow is missing {token}"
            );
        }
        assert!(
            attach_controls.contains(
                "arcane_title_favorite_reflow_stock_title_list(title_window, left_panel_x, left_panel_y)"
            ),
            "favorite attach must move the existing title text/list widgets before adding the third checkbox column",
        );
    }

    #[test]
    fn title_favorite_does_not_create_overlay_filter_controls() {
        let bridge = include_str!("../native/bridge.c");

        for forbidden in [
            "g_title_favorite_filter_label",
            "g_title_favorite_filter_button",
            "ARCANE_TITLE_FAVORITE_FILTER",
            "\"Fav\"",
            "arcane_title_favorite_configure_filter_button",
            "arcane_title_favorite_handle_filter_click",
            "arcane_title_favorite_filter_button_click_handler",
            "arcane_dispatch_title_favorite_filter_clicked",
            "arcane_title_favorite_filter_native_clicked",
        ] {
            assert!(
                !bridge.contains(forbidden),
                "title favorite bridge must not keep the old overlay/filter control path: {forbidden}",
            );
        }
    }

    #[test]
    fn title_favorite_row_click_updates_clicked_checkbox_without_full_sync() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let click_handler = bridge
            .split("static int arcane_title_favorite_handle_click")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_community_quest_apply_panel_skin")
                    .next()
            })
            .expect("title favorite row click handler should exist");
        let row_dispatch = bridge
            .split("static void __stdcall arcane_dispatch_title_favorite_clicked(void)\n{")
            .nth(1)
            .and_then(|tail| {
                tail.split("static void __stdcall arcane_dispatch_title_window_refreshed")
                    .next()
            })
            .expect("title favorite row dispatch should exist");

        assert!(
            click_handler.contains(
                "arcane_title_favorite_set_button_checked_if_changed((uint32_t)row_index, button, favorite != 0 ? 1 : 0)"
            ),
            "row toggles must update the clicked checkbox through the owned-button checked-state guard",
        );
        assert!(
            !row_dispatch.contains("arcane_sync_title_favorite_controls"),
            "row toggles must not run the full title-list sync on the UI click path",
        );
        assert!(
            !click_handler.contains("arcane_title_favorite_apply_button_skin(button, 1)"),
            "row toggles must not re-skin the checkbox while the client is processing hover/release state",
        );
    }

    #[test]
    fn title_favorite_buttons_only_handle_release_clicks() {
        let bridge = include_str!("../native/bridge.c");
        let row_configure = bridge
            .split("static void arcane_title_favorite_configure_button")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_reflow_widget")
                    .next()
            })
            .expect("title favorite row button configuration should exist");

        assert!(
            row_configure.contains("*(uintptr_t*)(button + 0xBC) = title_window")
                && row_configure.contains(
                    "*(uintptr_t*)(button + 0xB8) = (uintptr_t)arcane_title_favorite_button_click_handler"
                ),
            "row favorite must use the title-window button release callback contract",
        );
        assert!(
            !row_configure.contains(
                "*(uintptr_t*)(button + 0xD8) = (uintptr_t)arcane_title_favorite_button_click_handler"
            ) && !row_configure.contains(
                "*(uintptr_t*)(button + 0xD0) = (uintptr_t)arcane_title_favorite_button_click_handler"
            ),
            "row favorite must not bind hover/down callbacks because that toggles while hovering",
        );
    }

    #[test]
    fn title_favorite_pending_attach_survives_delayed_title_packet() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            !bridge.contains("ARCANE_TITLE_FAVORITE_MAX_PENDING_ATTACH_ATTEMPTS"),
            "title favorite controls must keep retrying until the server title list arrives; the live window is created before records are populated",
        );
    }

    #[test]
    fn title_favorite_checked_state_calls_client_setter_with_button_self() {
        let bridge = include_str!("../native/bridge.c");
        let validator = bridge
            .split("static uint8_t arcane_title_favorite_button_has_expected_class")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic uint8_t arcane_title_favorite_button_is_owned")
                    .next()
            })
            .expect("title favorite button class validator should exist");
        let owned_validator = bridge
            .split("static uint8_t arcane_title_favorite_button_is_owned")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_set_button_checked")
                    .next()
            })
            .expect("title favorite owned-button validator should exist");
        let function = bridge
            .split("static void arcane_title_favorite_set_button_checked")
            .nth(1)
            .and_then(|tail| {
                tail.split("\n}\n\nstatic void arcane_title_favorite_clear_controls")
                    .next()
            })
            .expect("title favorite checked-state bridge should exist");

        assert!(
            validator.contains("arcane_native_pointer_is_executable(button)")
                && validator.contains("arcane_native_pointer_is_writable_object(button, 0xE4)")
                && validator.contains("expected_vtable = *(uintptr_t*)(exe_base + ARCANE_COMMUNITY_QUEST_BUTTON_CLASS_RVA);")
                && validator.contains("vtable != expected_vtable"),
            "title favorite buttons must reject executable/class pointers and require the exact custom button VMT",
        );
        assert!(
            owned_validator.contains("button + 0xB8")
                && owned_validator.contains("arcane_title_favorite_button_click_handler")
                && owned_validator.contains("button + 0xBC")
                && owned_validator.contains("g_title_favorite_owner"),
            "title favorite checked state must only touch buttons owned by the current title window hook",
        );
        assert!(
            function.contains("arcane_title_favorite_button_is_owned(button)"),
            "the client selected-state setter writes button+0xC8, so the bridge must reject stale or class-address pointers before calling it",
        );
        assert!(
            function.contains("mov eax, button")
                && function.contains("mov ecx, dword ptr [eax]")
                && function.contains("call dword ptr [ecx + 0x50]"),
            "0x004A5558 expects eax=this and dl=checked; only the vtable lookup should use ecx",
        );
        assert!(
            !function.contains("mov eax, dword ptr [eax]\n        mov edx, checked_value"),
            "loading the vtable into eax before the virtual call makes the client write selected state into the vtable and crash",
        );
    }

    #[test]
    fn title_favorite_runtime_sends_server_packet_without_standard_info_title_mutation() {
        let full_source = include_str!("lib.rs");
        let production = production_lib_source();
        let post_create = full_source
            .split("pub extern \"C\" fn arcane_post_create_standard_info_widget")
            .nth(1)
            .and_then(|section| section.split("\n}\n\n#[unsafe(no_mangle)]").next())
            .expect("standard info post-create export should exist");

        assert!(
            production.contains("fn arcane_sync_title_favorite_controls() -> i32;")
                && production.contains("fn arcane_take_title_favorite_pending_click")
                && production.contains("TITLE_FAVORITE_NATIVE_RUNTIME.poll_sync();")
                && production.contains("self.poll_pending_click();")
                && production.contains("TITLE_FAVORITE_NATIVE_SYNC_MIN_INTERVAL_MS")
                && production.contains("fn arcane_install_title_window_ctor_hook")
                && production.contains("TitleWindowCreateCallsite")
                && production.contains(
                    "TITLE_FAVORITE_NATIVE_RUNTIME.replace(gateway.clone(), player_character_state.clone())"
                )
                && production.contains("TITLE_FAVORITE_NATIVE_RUNTIME.clear()"),
            "SDK must install and poll the title favorite native runtime",
        );
        assert!(
            post_create.contains("PENDING_STANDARD_INFO_WIDGET.store(widget, Ordering::Release)")
                && !post_create.contains("arcane_title_favorite"),
            "the standard-info hook may queue its verified resize pass but must not attach title favorite controls",
        );
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let standard_info_dispatch = bridge
            .split("static void __cdecl arcane_dispatch_standard_info_created")
            .nth(1)
            .and_then(|section| section.split("\n}\n\nstatic void __cdecl").next())
            .expect("standard info creation dispatch should exist");
        let title_window_dispatch = bridge
            .split("static void __cdecl arcane_dispatch_title_window_created")
            .nth(1)
            .and_then(|section| section.split("\n}\n\nstatic void __cdecl").next())
            .expect("title-window creation dispatch should exist");
        assert!(
            !standard_info_dispatch.contains("arcane_title_favorite_note_candidate")
                && title_window_dispatch.contains("arcane_title_favorite_note_candidate")
                && title_window_dispatch.contains("arcane_title_favorite_try_attach_pending")
                && !title_window_dispatch
                    .contains("arcane_title_favorite_attach_controls((uintptr_t)widget)"),
            "title favorite controls must attach from the real title-window constructor, not the parent Character Info widget",
        );
        assert!(
            production.contains(".send(&format!(\"arc_titlefav {title_id} {favorite_value}\"))"),
            "favorite clicks must use the existing Arcane title favorite packet",
        );
        assert!(
            bridge.contains("arcane_queue_title_favorite_pending_click(title_id, favorite)")
                && bridge.contains("InterlockedExchange(&g_title_favorite_pending_click_ready, 1)")
                && bridge.contains("InterlockedExchange(&g_title_favorite_pending_click_ready, 0)")
                && !bridge.contains("extern int arcane_title_favorite_native_clicked"),
            "native title-favorite clicks must be queued and drained from Rust polling instead of sent from the UI callback",
        );
    }

    fn minimal_manifest(sha256: &str) -> String {
        format!(
            r#"[metadata]
sdk_name = "Arcane SDK"
generator = "test"
generated_at_utc = "2026-05-06T00:00:00Z"
target_triple = "i686-pc-windows-msvc"

[fingerprint]
executable_name = "localhost.exe"
file_version = "0.9.3.3250"
sha256 = "{sha256}"
disk_size = 4067840
preferred_base_address = 0x00400000
"#
        )
    }

    fn battle_pass_test_mission(
        mission_select_id: i16,
        current_value: i32,
        target_value: i32,
    ) -> BattlePassStateMissionRow {
        BattlePassStateMissionRow {
            mission_select_id,
            mission_type: 37,
            mission_group: 1,
            row_state: BattlePassMissionRowState::InProgress,
            current_value,
            target_value,
            parameter: BattlePassMissionParameter::Number(30),
            aux_icon_value: 10,
            aux_icon_variant: 0,
            raw_status_value: 60,
        }
    }

    #[test]
    fn battle_pass_rows_match_native_select_id() {
        let missions = [
            battle_pass_test_mission(4, 5, 5),
            battle_pass_test_mission(5, 0, 3),
        ];

        let resolved = find_battle_pass_state_mission(&missions, 4, 5)
            .expect("row should bind by native mission select id");

        assert_eq!(resolved.mission_select_id, 4);
    }

    #[test]
    fn battle_pass_progress_text_includes_remaining_minutes() {
        assert_eq!(
            battle_pass_progress_text(0, 10, Some(986)),
            "(0/10)    Time remaining: 16h, 26m"
        );
        assert_eq!(battle_pass_progress_text(0, 10, None), "(0/10)");
    }

    #[test]
    fn nscli_delphi_reader_keeps_embedded_resolution_tokens() {
        let mut storage = Vec::new();
        let value = store_delphi_string_bytes(&mut storage, b"1024\0x\0768");

        let text = unsafe { read_client_delphi_ansi_string_lossy(value) };

        assert_eq!(text, "1024 x 768");
    }

    #[test]
    fn load_manifest_prefers_configured_module_relative_path() {
        let mut module_dir = std::env::temp_dir();
        module_dir.push(format!("arcane-sdk-manifest-test-{}", std::process::id()));
        let manifest_dir = module_dir.join("manifests");
        std::fs::create_dir_all(&manifest_dir).expect("test manifest dir");
        let manifest_path = manifest_dir.join("client.toml");
        std::fs::write(&manifest_path, minimal_manifest("EXTERNAL")).expect("test manifest write");

        let loaded = load_manifest(&module_dir, Some(PathBuf::from("manifests/client.toml")))
            .expect("configured manifest should load");
        let loaded_path = loaded
            .path
            .as_ref()
            .and_then(|path| std::fs::canonicalize(path).ok());
        let manifest_path = std::fs::canonicalize(&manifest_path).expect("canonical manifest path");

        assert_eq!(loaded.manifest.fingerprint.sha256, "EXTERNAL");
        assert_eq!(loaded_path.as_ref(), Some(&manifest_path));
        #[cfg(debug_assertions)]
        assert!(loaded.source.ends_with("manifests/client.toml"));

        std::fs::remove_dir_all(&module_dir).ok();
    }

    #[test]
    fn load_manifest_ignores_stale_local_manifest_without_explicit_configuration() {
        let mut module_dir = std::env::temp_dir();
        module_dir.push(format!(
            "arcane-sdk-local-manifest-test-{}",
            std::process::id()
        ));
        let manifest_dir = module_dir.join("manifests");
        std::fs::create_dir_all(&manifest_dir).expect("test manifest dir");
        let manifest_path = manifest_dir.join("client.toml");
        std::fs::write(&manifest_path, minimal_manifest("LOCAL")).expect("test manifest write");

        let loaded = load_manifest(&module_dir, None).expect("embedded manifest should load");

        assert_ne!(loaded.manifest.fingerprint.sha256, "LOCAL");
        assert!(loaded.path.is_none());
        #[cfg(debug_assertions)]
        assert_eq!(loaded.source, "<embedded>");

        std::fs::remove_dir_all(&module_dir).ok();
    }

    #[test]
    fn load_manifest_uses_embedded_payload_without_configured_path() {
        let mut module_dir = std::env::temp_dir();
        module_dir.push(format!(
            "arcane-sdk-embedded-manifest-test-{}",
            std::process::id()
        ));

        let loaded = load_manifest(&module_dir, None).expect("embedded manifest should load");

        assert!(loaded.path.is_none());
        assert_eq!(loaded.manifest.fingerprint.executable_name, "Arcane.exe");
        #[cfg(debug_assertions)]
        assert_eq!(loaded.source, "<embedded>");
    }

    #[test]
    fn client_lifetime_pipe_path_uses_windows_named_pipe_namespace() {
        let path = client_lifetime_pipe_path("ArcaneClientLifetime-account-123")
            .expect("valid pipe name should build a path");

        assert_eq!(path, r"\\.\pipe\ArcaneClientLifetime-account-123");
    }

    #[test]
    fn client_lifetime_pipe_path_rejects_path_separator_in_pipe_name() {
        assert!(client_lifetime_pipe_path(r"Arcane\bad").is_none());
        assert!(client_lifetime_pipe_path("../bad").is_none());
    }

    #[test]
    fn nos0577_attestation_proof_matches_server_format() {
        let client_hash = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        let packet = format!(
            "NoS0577 61757468 EU install-1 nonce-1 1.2.3.4 0 {client_hash} 0123456789abcdef0123456789abcdef"
        );
        let packet = packet.as_str();
        let spans = packet_token_spans(packet);

        assert_eq!(spans.len(), 9);
        assert_eq!(
            nos0577_attestation_proof(packet, &spans, "0011223344556677").as_deref(),
            Some("118592bdf40876d8")
        );
    }

    #[test]
    fn upgrade_booster_rewrite_appends_dedicated_data6_flag() {
        assert_eq!(
            rewrite_upgrade_booster_packet("up_gr 9 1 42", true).as_deref(),
            Some("up_gr 9 1 42 0 0 0 1")
        );
        assert_eq!(
            rewrite_upgrade_booster_packet("up_gr 43 3 7\x0B", true).as_deref(),
            Some("up_gr 43 3 7\x0B0 0 0 1")
        );
    }

    #[test]
    fn upgrade_booster_rewrite_preserves_stock_fields_and_existing_data6() {
        assert_eq!(
            rewrite_upgrade_booster_packet("up_gr 20 3 7 1 88 99 0 123", true).as_deref(),
            Some("up_gr 20 3 7 1 88 99 0 123")
        );
        assert_eq!(
            rewrite_upgrade_booster_packet("up_gr 25 0 62 1 0 0 1", false).as_deref(),
            Some("up_gr 25 0 62 1 0 0 1")
        );
    }

    #[test]
    fn upgrade_booster_rewrite_is_idempotent_across_both_send_hooks() {
        let first_pass = rewrite_upgrade_booster_packet("up_gr 25 0 62 1 0", true)
            .expect("the upgrade callsite pass should append the booster field");
        let second_pass = rewrite_upgrade_booster_packet(&first_pass, false)
            .expect("the generic transport pass should recognize the upgrade packet");

        assert_eq!(first_pass, "up_gr 25 0 62 1 0 0 1");
        assert_eq!(second_pass, first_pass);
    }

    #[test]
    fn upgrade_booster_rewrite_keeps_inactive_flag_across_both_send_hooks() {
        let first_pass = rewrite_upgrade_booster_packet("up_gr 25 0 62 1 0", false)
            .expect("the upgrade callsite pass should append the inactive booster field");
        let second_pass = rewrite_upgrade_booster_packet(&first_pass, false)
            .expect("the generic transport pass should recognize the upgrade packet");

        assert_eq!(first_pass, "up_gr 25 0 62 1 0 0 0");
        assert_eq!(second_pass, first_pass);
    }

    #[test]
    fn upgrade_booster_rewrite_writes_disabled_flag_and_ignores_unrelated_packets() {
        assert_eq!(
            rewrite_upgrade_booster_packet("up_gr 25 0 62 1 0", false).as_deref(),
            Some("up_gr 25 0 62 1 0 0 0")
        );
        assert!(rewrite_upgrade_booster_packet("up_gr 83 1 42", true).is_none());
        assert!(rewrite_upgrade_booster_packet("u_s 1 2 3", true).is_none());
        assert!(is_upgrade_booster_packet("up_gr 9 1 42"));
        assert!(!is_upgrade_booster_packet("up_gr 83 1 42"));
        assert!(!is_upgrade_booster_packet("u_s 1 2 3"));
    }

    #[test]
    fn upgrade_booster_native_ui_uses_verified_upgrade_widget_layout() {
        let bridge = include_str!("../native/bridge.c");

        for contract in [
            "#define ARCANE_UPGRADE_WIDGET_GLOBAL_RVA 0x0051E110u",
            "#define ARCANE_UPGRADE_WIDGET_VTABLE_RVA 0x0028E178u",
            "#define ARCANE_UPGRADE_WIDGET_OPEN_VTABLE_OFFSET 0x48u",
            "#define ARCANE_UPGRADE_WIDGET_SELECTED_SLOT_OFFSET 0xD8u",
            "#define ARCANE_UPGRADE_WIDGET_STOCK_BUTTON_OFFSET 0x124u",
            "#define ARCANE_UPGRADE_WIDGET_BUSY_OFFSET 0x12Du",
            "#define ARCANE_UPGRADE_PACKET_SEND_CALLSITE_RVA 0x003313EBu",
            "#define ARCANE_UPGRADE_PACKET_SEND_RVA 0x000EB078u",
            "#define ARCANE_EQUIPMENT_UPGRADE_WIDGET_GLOBAL_RVA 0x0051DE58u",
            "#define ARCANE_EQUIPMENT_UPGRADE_WIDGET_VTABLE_RVA 0x0028D410u",
            "#define ARCANE_UPGRADE_SCROLL_SELECTOR_GLOBAL_RVA 0x0051E00Cu",
            "#define ARCANE_UPGRADE_SCROLL_SELECTOR_VTABLE_RVA 0x001AB13Cu",
            "#define ARCANE_UPGRADE_NAVIGATION_GLOBAL_RVA 0x0051E0DCu",
            "#define ARCANE_UPGRADE_NAVIGATION_VTABLE_RVA 0x0028EFD0u",
            "#define ARCANE_UPGRADE_NAVIGATION_BET_MENU_ID 25u",
            "arcane_upgrade_widget_open_hook",
            "arcane_equipment_upgrade_widget_open_hook",
            "arcane_upgrade_scroll_selector_open_hook",
            "arcane_upgrade_scroll_suppress_bet_navigation",
            "arcane_upgrade_widget_draw_hook",
            "arcane_upgrade_booster_packet_send_call_hook",
            "arcane_install_upgrade_booster_packet_send_hook",
            "arcane_sync_upgrade_booster_ui_now",
            "arcane_upgrade_card_find_direct_child_by_bounds",
            "#define ARCANE_UPGRADE_BOOSTER_INFO_COLOR 0xFFF38C30u",
            "Success chance x1.30",
            "Possible boost: +30%",
        ] {
            assert!(
                bridge.contains(contract),
                "missing native upgrade contract: {contract}"
            );
        }

        assert!(include_str!("lib.rs").contains("let _ = arcane_sync_upgrade_booster_ui_now();"));
    }

    #[test]
    fn upgrade_booster_icon_validates_its_slot_with_an_initialized_module_base() {
        let bridge = include_str!("../native/bridge.c");
        let row_icon = bridge
            .split("static int arcane_raid_box_drop_set_row_icon(")
            .nth(1)
            .and_then(|body| {
                body.split("static const ArcaneUpgradeBoosterMaterial")
                    .next()
            })
            .expect("upgrade booster row-icon helper should exist");

        let module_base = row_icon
            .find("exe_base = arcane_main_module_base();")
            .expect("row-icon helper must resolve the module base");
        let ownership_check = row_icon
            .find("arcane_reward_slot_is_owned(exe_base")
            .expect("row-icon helper must validate the slot owner");
        let item_lookup = row_icon
            .find("item_data = arcane_gold_eater_lookup_item(item_vnum);")
            .expect("row-icon helper must resolve the item record");
        let slot_init = row_icon
            .find("init_slot_fn = exe_base + ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA;")
            .expect("row-icon helper must initialize the stock item slot");

        assert!(
            module_base < ownership_check
                && ownership_check < item_lookup
                && item_lookup < slot_init,
            "module base and item data must be valid before the stock slot initializer is called"
        );
    }

    #[test]
    fn upgrade_booster_toggle_rejects_foreign_button_callbacks() {
        let bridge = include_str!("../native/bridge.c");

        for contract in [
            "callback_parent != g_upgrade_booster_owner",
            "callback_button != g_upgrade_booster_toggle_button",
            "arcane_upgrade_booster_click_is_current(",
            "*(uintptr_t*)(callback_button + 0xB8)",
            "*(uintptr_t*)(callback_button + 0xBC) != g_upgrade_booster_owner",
            "mov dword ptr [g_upgrade_booster_click_parent_lease], eax",
            "mov dword ptr [g_upgrade_booster_click_button_lease], edx",
        ] {
            assert!(
                bridge.contains(contract),
                "missing guarded booster click contract: {contract}"
            );
        }
    }

    #[test]
    fn upgrade_booster_packet_requires_active_rendered_button_state() {
        let source = include_str!("lib.rs");
        let bridge = include_str!("../native/bridge.c");

        assert!(source.contains("enabled && button_active"));
        assert!(source.contains("UPGRADE_BOOSTER_ENABLED.swap(false, Ordering::AcqRel)"));
        assert!(
            bridge.contains(
                "g_upgrade_booster_button_active = enabled != 0 && available != 0 ? 1 : 0;"
            )
        );
        assert!(bridge.contains("arcane_upgrade_booster_button_reset_active"));
    }

    #[test]
    fn nos0577_attestation_treats_vertical_tab_like_server_space() {
        let packet = "NoS0577 61757468 install-1 nonce-1 0\x0B1.2.3.4 0 aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa 0123456789abcdef0123456789abcdef";
        let normalized = "NoS0577 61757468 install-1 nonce-1 0 1.2.3.4 0 aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa 0123456789abcdef0123456789abcdef";
        let spans = packet_token_spans(packet);
        let normalized_spans = packet_token_spans(normalized);

        assert_eq!(spans.len(), 9);
        assert_eq!(
            nos0577_attestation_proof(packet, &spans, "0011223344556677"),
            nos0577_attestation_proof(normalized, &normalized_spans, "0011223344556677")
        );
    }

    #[test]
    fn nos0577_transport_rewrite_requires_client_hash_token() {
        let packet = b"NoS0577 61757468 EU install-1 nonce-1 1.2.3.4 0";
        let localhost_hash = "a013f47a0fc77cb422ec1448304e19b643309db89d5cf9acb35484b622d56a9f";

        assert!(
            rewrite_nos0577_raw_packet(
                std::str::from_utf8(packet).unwrap(),
                "test",
                localhost_hash
            )
            .is_none()
        );
    }

    #[test]
    fn nos0577_transport_rewrite_replaces_stock_hash_with_verified_localhost_fingerprint() {
        let stock_hash = "eba29b09e6bace18ed8927170f1fcd7b";
        let localhost_hash = "a013f47a0fc77cb422ec1448304e19b643309db89d5cf9acb35484b622d56a9f";
        let packet = format!("NoS0577 61757468 EU install-1 nonce-1 1.2.3.4 0 {stock_hash}");
        let rewritten =
            rewrite_nos0577_raw_packet(&packet, "test", localhost_hash).expect("rewrite");
        let spans = packet_token_spans(&rewritten);

        assert_eq!(spans.len(), 9);
        assert_eq!(&rewritten[spans[0].clone()], "NoS0577");
        assert_eq!(&rewritten[spans[7].clone()], localhost_hash);
        assert_eq!(spans[8].len(), NOS0577_PROOF_HEX_LEN);
    }

    #[test]
    fn nos0577_send_callsite_symbols_cover_extra_and_base_paths() {
        assert_eq!(
            nos0577_send_callsite_symbols(),
            ["NoS0577PacketSendExtra", "NoS0577PacketSendBase"]
        );
    }

    #[test]
    fn community_quest_button_uses_battle_pass_anchor_rect() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            !bridge_source
                .contains("arcane_community_quest_pack_shortcut_custom_button_rect(rect);"),
            "community quest button placement must keep the BP-relative rect instead of replacing it with fixed shortcut-bar coordinates",
        );
    }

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
        let rows =
            status_timer_agenda_rows(&status_timer_agenda_test_snapshot(received_at), received_at);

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
        assert!(
            !rows[4].highlighted,
            "stable order must break equal-time ties"
        );
    }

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

    #[test]
    fn status_timer_packet_decodes_first_slice_and_ignores_deferred_timers() {
        let received_at = Instant::now();
        let snapshot = decode_status_timer_packet(
            "arc_tmr 180 20 80 Hatus 900 2 1500 1 2700 600 720 300 45",
            received_at,
        )
        .expect("arc_tmr packet should decode");

        let rows = status_timer_agenda_rows(&snapshot, received_at + Duration::from_secs(60));

        assert_eq!(rows[0].countdown, "2m 00s");
        assert_eq!(rows[0].phase, StatusTimerAgendaPhase::StartsIn);
        assert_eq!(rows[1].detail, "Angel 20% | Demon 80% | Hatus");
        assert_eq!(rows[1].countdown, "14m 00s");
        assert_eq!(rows[2].countdown, "24m 00s");
        assert_eq!(rows[2].phase, StatusTimerAgendaPhase::EndsIn);
        assert_eq!(rows[3].countdown, "44m 00s");
        assert_eq!(rows[3].phase, StatusTimerAgendaPhase::OpensIn);
        assert!(
            rows.iter()
                .all(|row| !matches!(row.title, "Amarok" | "Asgobas IC" | "Clol")),
            "first slice must not render deferred event timers",
        );
    }

    #[test]
    fn status_timer_packet_formats_missing_timers_without_raid_element() {
        let received_at = Instant::now();
        let snapshot =
            decode_status_timer_packet("arc_tmr -1 101 -5 Morcos -1 0 -1 0 -1 -1", received_at)
                .expect("arc_tmr packet should decode");

        let rows = status_timer_agenda_rows(&snapshot, received_at);

        assert!(rows.iter().all(|row| row.inactive));
        assert!(rows.iter().all(|row| row.countdown == "-"));
        assert_eq!(rows[1].detail, "Angel 100% | Demon 0%");
        assert_eq!(rows[1].phase, StatusTimerAgendaPhase::NoActiveRaid);
    }

    #[test]
    fn status_timer_bridge_adds_left_of_shop_button_window_and_packet_route() {
        let bridge = include_str!("../native/bridge.c");
        let source = include_str!("lib.rs");

        for expected in [
            "arcane_status_timer_calculate_button_rect",
            "button_left = anchor_left - button_size - 2;",
            "button_top = anchor_top + anchor_height + 2;",
            "arcane_status_timer_button_click_handler",
            "arcane_set_status_timer_window_visible",
            "arcane_handle_status_timer_window_key_message",
        ] {
            assert!(
                bridge.contains(expected),
                "status timer bridge should contain {expected}",
            );
        }
        assert!(source.contains("gateway.send(\"arc_timers\")"));
        assert!(source.contains("header == b\"arc_tmr\""));
    }

    #[test]
    fn community_quest_hover_manager_is_validated_before_native_writes() {
        let bridge = include_str!("../native/bridge.c");
        let clear_hover = bridge
            .split("static void arcane_community_quest_clear_reward_buff_hover_info(void)")
            .nth(2)
            .and_then(|section| {
                section
                    .split("static void arcane_community_quest_update_reward_slot_hover")
                    .next()
            })
            .expect("hover-info clear helper should exist");

        assert!(
            bridge.contains("arcane_native_pointer_is_writable_object"),
            "native bridge needs a reusable writable-object guard for client-owned pointers",
        );
        assert!(
            clear_hover
                .contains("arcane_native_pointer_is_writable_object(hover_info_manager, 0xE2)"),
            "hover manager pointer must be validated before writes to +0x60/+0xE0/+0xE1",
        );
        assert!(
            clear_hover.contains("arcane_native_pointer_is_writable_object(slot_manager, 0x04)"),
            "slot manager pointer must be validated before calling the stock refresh method",
        );
    }

    #[test]
    fn status_timer_window_is_non_modal_and_keeps_gold_eater_modal() {
        let bridge = include_str!("../native/bridge.c");
        let status_window = bridge
            .split("__declspec(dllexport) int arcane_set_status_timer_window_visible")
            .nth(1)
            .and_then(|section| {
                section
                    .split("__declspec(dllexport) int arcane_hide_existing_status_timer_window")
                    .next()
            })
            .expect("status timer window section should exist");
        let gold_eater_window = bridge
            .split("__declspec(dllexport) int arcane_set_gold_eater_window_visible")
            .nth(1)
            .and_then(|section| {
                section
                    .split("__declspec(dllexport) int arcane_hide_existing_gold_eater_window")
                    .next()
            })
            .expect("gold eater window section should exist");

        assert!(
            !status_window.contains("arcane_gold_eater_show_native_modal_cover"),
            "status timer window must not install a modal cover because players still need movement and normal UI input",
        );
        assert!(
            gold_eater_window.contains("arcane_gold_eater_show_native_modal_cover"),
            "existing modal gold eater flow should stay modal",
        );
    }

    #[test]
    fn status_timer_window_preserves_dragged_position_after_close() {
        let bridge = include_str!("../native/bridge.c");
        let create_window = bridge
            .split("static uintptr_t arcane_create_status_timer_window")
            .nth(1)
            .and_then(|section| {
                section
                    .split("__declspec(dllexport) int arcane_set_status_timer_window_visible")
                    .next()
            })
            .expect("status timer creation section should exist");
        let show_window = bridge
            .split("__declspec(dllexport) int arcane_set_status_timer_window_visible")
            .nth(1)
            .and_then(|section| {
                section
                    .split("__declspec(dllexport) int arcane_hide_existing_status_timer_window")
                    .next()
            })
            .expect("status timer show section should exist");

        assert!(
            create_window.contains("arcane_status_timer_center_window("),
            "new status timer windows should still open centered the first time",
        );
        assert!(
            !show_window.contains("arcane_status_timer_center_window("),
            "reopening a hidden status timer window must keep its existing dragged position",
        );
    }

    #[test]
    fn native_caption_titles_use_stock_font_and_left_vertical_alignment() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");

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
        assert!(title_style.contains("style[0] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_SCALE;"));
        assert!(title_style.contains("style[1] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_FONT;"));
        assert!(title_style.contains("style[10] = ARCANE_NATIVE_CAPTION_TITLE_TEXT_ALIGNMENT;"));

        let community_title = bridge
            .split("g_community_quest_window_title = arcane_community_quest_create_label(")
            .nth(1)
            .and_then(|section| section.split("close_button =").next())
            .expect("Community Mission caption title construction should exist");
        assert!(community_title.contains("g_community_quest_window,\n        8,\n        5,"));
        assert!(community_title.contains("ARCANE_COMMUNITY_QUEST_WINDOW_WIDTH - 34,\n        24,"));
        assert!(
            community_title.contains(
                "arcane_native_style_window_caption_title(g_community_quest_window_title);"
            )
        );

        let status_title = bridge
            .split("g_status_timer_window_title = arcane_community_quest_create_label(")
            .nth(1)
            .and_then(|section| section.split("close_button =").next())
            .expect("Event Timers caption title construction should exist");
        assert!(status_title.contains("g_status_timer_window,\n        12, 5,"));
        assert!(status_title.contains("ARCANE_STATUS_TIMER_WINDOW_WIDTH - 34, 28,"));
        assert!(
            status_title
                .contains("arcane_native_style_window_caption_title(g_status_timer_window_title);")
        );
        assert!(
            !status_title.contains(
                "arcane_status_timer_style_large_label_text(g_status_timer_window_title);"
            )
        );

        let body_style = bridge
            .split("static void arcane_status_timer_style_large_label_text")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static void arcane_status_timer_style_countdown_text")
                    .next()
            })
            .expect("Event Timers body-label helper should exist");
        assert!(body_style.contains("style[0] = ARCANE_STATUS_TIMER_TEXT_SCALE;"));
        assert!(body_style.contains("style[1] = ARCANE_STATUS_TIMER_TEXT_FONT;"));
        assert!(body_style.contains("style[10] = ARCANE_STATUS_TIMER_TEXT_SHADOW_MODE;"));
    }

    #[test]
    fn status_timer_window_disables_native_resize_border() {
        let bridge = include_str!("../native/bridge.c");
        let status_header = bridge
            .split("static void arcane_status_timer_configure_native_form_header")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static void arcane_gold_eater_show_native_modal_cover")
                    .next()
            })
            .expect("status timer form header section should exist");
        let gold_eater_header = bridge
            .split("static void arcane_gold_eater_configure_native_form_header")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static void arcane_status_timer_style_native_caption_bar")
                    .next()
            })
            .expect("gold eater form header section should exist");

        assert!(
            status_header.contains("*(uint8_t*)(form + 0xB6) = 0;"),
            "status timer form should disable native resize handles",
        );
        assert!(
            !status_header.contains("*(uint8_t*)(form + 0xB6) = 7;"),
            "status timer form must not keep the resizable border from the modal form",
        );
        assert!(
            gold_eater_header.contains("*(uint8_t*)(form + 0xB6) = 7;"),
            "gold eater modal should keep its existing native form behavior",
        );
    }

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
            assert!(
                bridge.contains(expected),
                "missing Stable Agenda contract: {expected}"
            );
        }
        assert!(!bridge.contains("ArcaneNativeLease value_label;"));
    }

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
            assert!(
                bridge.contains(expected),
                "missing transaction guard: {expected}"
            );
        }
        assert!(bridge.contains("strcmp(row->committed.title, row->staged.title) != 0"));
        assert!(bridge.contains("visible_row_count > ARCANE_STATUS_TIMER_ROW_CAPACITY"));
        assert!(
            bridge
                .contains("g_status_timer_committed_row_count != g_status_timer_update_row_count")
        );
        assert!(
            bridge.contains("g_status_timer_committed_loading != g_status_timer_update_loading")
        );
    }

    #[test]
    fn status_timer_agenda_hide_resets_without_constructing_a_window() {
        let bridge = include_str!("../native/bridge.c");
        let visible = bridge
            .split("__declspec(dllexport) int arcane_set_status_timer_window_visible")
            .nth(1)
            .and_then(|section| {
                section
                    .split("__declspec(dllexport) int arcane_hide_existing_status_timer_window")
                    .next()
            })
            .expect("status timer visible export exists");
        let hide = bridge
            .split("__declspec(dllexport) int arcane_hide_existing_status_timer_window")
            .nth(1)
            .and_then(|section| {
                section
                    .split("__declspec(dllexport) int arcane_begin_status_timer_window_update")
                    .next()
            })
            .expect("status timer hide export exists");
        let create = bridge
            .split("static uintptr_t arcane_create_status_timer_window")
            .nth(1)
            .and_then(|section| {
                section
                    .split("__declspec(dllexport) int arcane_set_status_timer_window_visible")
                    .next()
            })
            .expect("status timer constructor exists");

        assert!(bridge.contains("arcane_status_timer_reset_local_window_state"));
        assert!(
            visible.find("if (visible == 0)").unwrap()
                < visible
                    .find("arcane_community_quest_live_root_widget")
                    .unwrap()
        );
        assert!(hide.contains("arcane_status_timer_reset_local_window_state();"));
        assert!(!hide.contains("arcane_create_status_timer_window"));
        assert!(create.contains("arcane_status_timer_reset_local_window_state();"));
        assert!(bridge.contains("row->committed.visible = 2u;"));
    }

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
        let compact_status_window: String = status_window.split_whitespace().collect();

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
            compact_status_window.contains(
                "g_status_timer_window,8,33,ARCANE_STATUS_TIMER_WINDOW_WIDTH-8,ARCANE_STATUS_TIMER_WINDOW_HEIGHT-8"
            ),
            "status timer body should retain the stock form body inset",
        );
        assert!(
            !bridge.contains("ARCANE_STATUS_TIMER_VALUE_TEXT_COLOR 0xFFC8F6B0u")
                && !bridge.contains("ARCANE_STATUS_TIMER_TITLE_TEXT_COLOR 0xFFFFD46Au"),
            "status timer window should not restore the old green/yellow debug palette",
        );
    }

    #[test]
    fn status_timer_button_uses_loaded_ui_sheet_without_replacing_reputation_icons() {
        let bridge = include_str!("../native/bridge.c");
        let patch_script = include_str!("../../../scripts/modding/patch_status_timer_icon.py");
        let status_button = bridge
            .split("static uintptr_t arcane_create_status_timer_button")
            .nth(1)
            .and_then(|section| {
                section
                    .split(
                        "__declspec(dllexport) int arcane_set_status_timer_button_creation_enabled",
                    )
                    .next()
            })
            .expect("status timer button section should exist");

        assert!(
            bridge.contains("ARCANE_STATUS_TIMER_BUTTON_IMAGE_SHEET 0x5F000108u")
                && patch_script.contains("TARGET_ENTRY_ID = 0x5F000108"),
            "status timer button must use the client-loaded NStpu UI atlas while leaving reputation NSip data alone",
        );
        assert!(
            bridge.contains("{0, 0, 30, 30}")
                && bridge.contains("{30, 0, 30, 30}")
                && bridge.contains("{60, 0, 30, 30}")
                && !bridge.contains("{490, 454, 30, 30}")
                && !bridge.contains("{520, 454, 30, 30}")
                && !bridge.contains("{550, 454, 30, 30}"),
            "status timer button should draw the three patched crossed-sword state slots",
        );
        assert!(
            patch_script.contains("TARGET_RECTS")
                && patch_script
                    .contains("DEFAULT_ICON = Path(__file__).resolve().parents[2] / \"config\" / \"status_timer_icon.png\"")
                && patch_script.contains("(60, 0, 30, 30)")
                && patch_script.contains("atlas.paste")
                && patch_script.contains("verify.crop((0, 0, 90, 30))")
                && patch_script.contains("NStpuData*00.NOS")
                && !patch_script.contains("NSipData.NOS"),
            "status timer patcher should replace only the normal/hover/pressed slots in NStpu, not touch NSip reputation data",
        );
        assert!(
            status_button.contains("ARCANE_STATUS_TIMER_BUTTON_IMAGE_SHEET")
                && status_button.contains("g_status_timer_button_descriptors")
                && !status_button.contains("set_image_size_fn"),
            "status timer button should mirror the community quest button atlas descriptor path",
        );
        assert!(
            !bridge.contains("g_status_timer_button_overlay_label")
                && !bridge.contains("arcane_status_timer_sync_button_overlay")
                && !bridge.contains("\"00\""),
            "status timer button must use the provided icon asset, not the temporary text overlay",
        );
    }

    #[test]
    fn community_quest_button_icon_patcher_replaces_all_state_slots_from_project_asset() {
        let bridge = include_str!("../native/bridge.c");
        let patch_script =
            include_str!("../../../scripts/modding/patch_community_quest_button_icon.py");

        assert!(
            bridge.contains("ARCANE_COMMUNITY_QUEST_BUTTON_IMAGE_SHEET 0x5F000108u")
                && patch_script.contains("TARGET_ENTRY_ID = 0x5F000108"),
            "community quest button should stay on the known-loaded NStpu UI atlas",
        );
        assert!(
            bridge.contains("{400, 454, 30, 30}")
                && bridge.contains("{430, 454, 30, 30}")
                && bridge.contains("{460, 454, 30, 30}"),
            "community quest button should draw the three patched normal/hover/pressed slots",
        );
        assert!(
            patch_script.contains(
                "DEFAULT_ICON = Path(__file__).resolve().parents[2] / \"config\" / \"community_quest_icon.png\""
            ) && patch_script.contains("atlas.paste")
                && patch_script.contains("(460, 454, 30, 30)")
                && patch_script.contains("NStpuData*00.NOS")
                && !patch_script.contains("NSipData.NOS"),
            "community quest icon patcher should replace all state pixels from the project source PNG",
        );
    }

    #[test]
    fn community_quest_button_keeps_hook_provided_battle_pass_layer() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            !bridge_source
                .contains("parent_widget = arcane_community_quest_live_shortcut_widget(exe_base);"),
            "community quest button creation must not force the hidden shortcut strip when the stock BP button was passed by the hook",
        );
    }

    #[test]
    fn community_quest_button_anchors_to_stock_bottom_button_owner() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_BOTTOM_BUTTON_OWNER_GLOBAL_RVA"),
            "community quest button must anchor to the same owner as BP/shop/settings",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_BATTLE_PASS_BUTTON_OFFSET"),
            "community quest button must use the stock bottom-owner BP field as the anchor",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CLASS_RVA")
                && bridge_source.contains("ARCANE_COMMUNITY_QUEST_BOTTOM_ICON_BUTTON_CTOR_RVA"),
            "community quest button must be constructed as the same root-layer icon button class as BP/shop/settings",
        );
        assert!(
            bridge_source.contains("using_bottom_button_layer"),
            "community quest button creation must keep separate stock bottom-layer handling",
        );
    }

    #[test]
    fn custom_bottom_buttons_follow_stock_cinematic_hud_visibility() {
        let bridge_source = include_str!("../native/bridge.c");
        let visibility = bridge_source
            .split("static int arcane_community_quest_button_should_be_visible")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static int arcane_community_quest_anchor_button_looks_valid")
                    .next()
            })
            .expect("shared custom bottom-button visibility predicate should exist");

        assert!(
            bridge_source.contains("ARCANE_STOCK_HUD_VISIBLE_STATE_RVA 0x0038A620u")
                && bridge_source.contains("static int arcane_stock_hud_is_visible")
                && visibility.contains("!arcane_stock_hud_is_visible(exe_base)"),
            "custom bottom buttons must hide when the stock cinematic HUD controller is off"
        );
        assert!(
            visibility.contains("!arcane_widget_is_visible(battle_pass_button)"),
            "stock HUD state must supplement rather than replace Battle Pass visibility"
        );
    }

    #[test]
    fn native_widget_validation_rejects_sentinel_pointers_before_deref() {
        let bridge_source = include_str!("../native/bridge.c");
        let validator = bridge_source
            .split("static int arcane_widget_pointer_looks_valid")
            .nth(1)
            .and_then(|section| section.split("static int arcane_widget_is_visible").next())
            .expect("widget pointer validator should exist");

        assert!(
            validator.contains("widget < 0x10000u"),
            "widget validator must reject low sentinel pointers like 0x1 before reading the vtable",
        );
        assert!(
            validator.contains("arcane_native_pointer_is_writable_object(widget, 0x1A)"),
            "widget validator must prove the widget object range is mapped before reading native fields",
        );
        assert!(
            validator.contains("__except (EXCEPTION_EXECUTE_HANDLER)"),
            "widget validator must fail closed if the client frees or invalidates a native widget mid-sync",
        );
    }

    #[test]
    fn bottom_owner_button_creation_uses_guarded_native_slot_reads() {
        let bridge_source = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let community_creation = bridge_source
            .split("static uintptr_t arcane_create_community_quest_button")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static int arcane_try_create_community_quest_button")
                    .next()
            })
            .expect("community quest button creation should exist");
        let status_creation = bridge_source
            .split("static uintptr_t arcane_create_status_timer_button")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static int arcane_try_create_status_timer_button")
                    .next()
            })
            .expect("status timer button creation should exist");

        assert!(
            bridge_source.contains("static uintptr_t arcane_community_quest_bottom_owner_battle_pass_button")
                && bridge_source.contains("arcane_native_pointer_is_writable_object(\n            bottom_button_owner,\n            ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_BATTLE_PASS_BUTTON_OFFSET + sizeof(uintptr_t))"),
            "bottom-owner BP slot reads must validate the high owner offset before dereferencing it",
        );
        assert!(
            community_creation.contains("arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner)")
                && !community_creation.contains("*(uintptr_t*)(bottom_button_owner + ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_BATTLE_PASS_BUTTON_OFFSET)"),
            "community quest button creation must not directly dereference the bottom-owner BP slot",
        );
        assert!(
            status_creation.contains("arcane_community_quest_bottom_owner_battle_pass_button(exe_base, bottom_button_owner)")
                && !status_creation.contains("*(uintptr_t*)(bottom_button_owner + ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_BATTLE_PASS_BUTTON_OFFSET)"),
            "status timer button creation must not directly dereference the bottom-owner BP slot",
        );
    }

    #[test]
    fn status_timer_button_sync_rejects_stale_cached_widget_before_stock_calls() {
        let bridge_source = include_str!("../native/bridge.c");
        let sync = bridge_source
            .split("__declspec(dllexport) int arcane_try_sync_status_timer_button_bounds")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static void __stdcall arcane_dispatch_community_quest_button_create")
                    .next()
            })
            .expect("status timer sync function should exist");

        assert!(
            bridge_source.contains("static void arcane_status_timer_clear_button_cache(void)")
                && bridge_source.contains(
                    "static int arcane_status_timer_cached_button_is_live(uintptr_t exe_base)"
                )
                && bridge_source.contains(
                    "static int arcane_status_timer_hide_cached_button(uintptr_t exe_base)"
                ),
            "status timer cached button lifecycle needs explicit live-widget validation helpers",
        );
        assert!(
            sync.contains("if (!arcane_status_timer_cached_button_is_live(exe_base))")
                && sync.contains("button = g_status_timer_button;"),
            "status timer sync must validate the cached native button before reusing it",
        );
        assert!(
            sync.contains("arcane_status_timer_hide_cached_button(exe_base)")
                && !sync.contains("mov eax, g_status_timer_button")
                && !sync.contains("*(uint32_t*)(g_status_timer_button + 0x10)"),
            "status timer sync must not call stock SetVisible or read bounds through a stale global button pointer",
        );
    }

    #[test]
    fn qnaml_prompt_icons_are_repositioned_above_event_timer_when_it_exists() {
        let bridge_source = include_str!("../native/bridge.c");
        let prompt_positioning = bridge_source
            .split("static void arcane_community_quest_position_qnaml_prompts_above_status_timer_button")
            .nth(1)
            .and_then(|section| {
                section
                    .split("static int arcane_community_quest_button_should_be_visible")
                    .next()
            })
            .expect("qnaml prompt positioning helper should exist");

        assert!(
            bridge_source
                .contains("ARCANE_COMMUNITY_QUEST_BOTTOM_OWNER_QNAML_PROMPT_STRIP_OFFSET 0xB4u"),
            "community quest button must know the stock qnaml prompt strip under the bottom button owner",
        );
        assert!(
            bridge_source
                .contains("arcane_community_quest_position_qnaml_prompts_above_status_timer_button(exe_base, battle_pass_button);"),
            "qnaml prompt strip must be moved when the stock instant/rainbow prompt icons appear",
        );
        assert!(
            prompt_positioning.contains("anchor_button = g_status_timer_button;")
                && prompt_positioning.contains("!arcane_widget_is_visible(anchor_button)")
                && prompt_positioning.contains(
                    "arcane_widget_parent_if_valid(exe_base, anchor_button) != battle_pass_parent"
                )
                && prompt_positioning.contains("anchor_button = battle_pass_button;"),
            "qnaml prompt strip should anchor above the event timer button when available and fall back to BP otherwise",
        );
        assert!(
            prompt_positioning.contains("next_left = (int16_t)(anchor_left - button_left);")
                && prompt_positioning
                    .contains("next_top = (int16_t)(anchor_top - (button_bottom - button_top + 2) - button_top);"),
            "qnaml prompt strip must place its first visible stock icon one icon row above the chosen anchor",
        );
        assert!(
            !bridge_source.contains("g_instant_battle_button_descriptors")
                && !bridge_source.contains("g_rainbow_battle_button_descriptors")
                && !bridge_source.contains("instant_battle_icon.png")
                && !bridge_source.contains("rainbow_battle_icon.png"),
            "native code must reposition the existing stock icons, not replace their artwork or create extra buttons",
        );
    }

    #[test]
    fn community_quest_native_button_creation_is_disabled_until_runtime_allows_it() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            bridge_source.contains("static uint8_t g_community_quest_button_creation_enabled = 0;"),
            "native BP hook must not create the custom button during login before Rust marks the player as in-world",
        );
        assert!(
            bridge_source.contains("arcane_set_community_quest_button_creation_enabled"),
            "Rust runtime needs a native gate to enable/disable button creation",
        );
        assert!(
            bridge_source.contains("if (g_community_quest_button_creation_enabled == 0)"),
            "native creation path must bail while login/character-select UI is active",
        );
    }

    #[test]
    fn community_quest_button_sync_requires_in_world_player_state() {
        let production_source = production_lib_source();

        assert!(
            production_source.contains("fn player_is_in_world(&self) -> bool"),
            "community quest sync must use the native player-character state as the lifecycle gate",
        );
        assert!(
            production_source.contains("let player_in_world = self.player_is_in_world();"),
            "button sync must evaluate whether the player is actually in world",
        );
        assert!(
            production_source.contains(
                "arcane_set_community_quest_button_creation_enabled(player_in_world as i32)"
            ),
            "native creation must only be enabled after the runtime sees an in-world character",
        );
    }

    #[test]
    fn community_quest_rows_render_only_after_a_new_snapshot() {
        let production_source = production_lib_source();
        let runtime = production_source
            .split("impl CommunityQuestNativeRuntimeState")
            .nth(1)
            .and_then(|chunk| {
                chunk
                    .split("#[derive(Clone, Debug)]\nstruct StatusTimerSnapshot")
                    .next()
            })
            .expect("community quest native runtime implementation should exist");
        let recv = runtime
            .split("fn handle_recv_packet(&self, packet: &str)")
            .nth(1)
            .and_then(|chunk| chunk.split("fn commit_ui(&self)").next())
            .expect("community quest receive handler should exist");
        let commit = runtime
            .split("fn commit_ui(&self)")
            .nth(1)
            .and_then(|chunk| chunk.split("fn commit_close(&self)").next())
            .expect("community quest UI commit should exist");

        assert!(
            production_source.contains("render_pending: AtomicBool")
                && recv.contains("self.render_pending.store(true, Ordering::Release);")
                && commit.contains("self.render_pending.swap(false, Ordering::AcqRel)"),
            "community quest row rendering must consume a one-shot dirty flag set by cqst packets",
        );
        assert!(
            !commit.contains("else if let Some(state) = self.state.get()"),
            "the per-message button sync must not rebuild rows from the cached state when no new cqst snapshot exists",
        );
    }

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

    #[test]
    fn community_quest_native_button_debounces_duplicate_callbacks() {
        let production_source = production_lib_source();

        assert!(
            production_source.contains("COMMUNITY_QUEST_NATIVE_BUTTON_CLICK_DEBOUNCE_MS"),
            "native root-layer button callbacks can arrive twice per physical click and must be debounced",
        );
        assert!(
            production_source.contains("Community quest native button duplicate click ignored"),
            "duplicate native button callbacks must be ignored instead of toggling the just-opened window closed",
        );
    }

    #[test]
    fn community_quest_native_button_accepts_later_click_after_debounce_window() {
        let runtime = CommunityQuestNativeRuntimeState::default();

        assert!(runtime.accept_native_button_click_at(1_000));
        assert!(!runtime.accept_native_button_click_at(
            1_000 + COMMUNITY_QUEST_NATIVE_BUTTON_CLICK_DEBOUNCE_MS - 1
        ));
        assert!(runtime.accept_native_button_click_at(
            1_000 + COMMUNITY_QUEST_NATIVE_BUTTON_CLICK_DEBOUNCE_MS
        ));
    }

    #[test]
    fn community_quest_window_uses_real_screen_root_not_icon_parent_sentinel() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_BOTTOM_SHORTCUT_ROOT_WIDGET_OFFSET"),
            "community quest window creation must resolve the real screen root from the bottom shortcut object instead of using root-layer icon parent sentinel 1",
        );
        assert!(
            bridge_source.contains("arcane_community_quest_root_widget_looks_valid"),
            "community quest window creation must validate real screen roots separately from bottom icon parents",
        );
    }

    #[test]
    fn community_quest_window_uses_stock_panel_descriptor_slots() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_FRAME_SHEET 0x5F000041u"),
            "community quest window panels must use the same sheet id as the stock TEW constructor that owns these descriptor slots",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_FRAME_DESC_PTR_RVA 0x0038E4E0u"),
            "community quest window frame image must use the stock panel descriptor slot",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA 0x0038F9ECu"),
            "community quest window frame stretch must not use DAT_0078BBC4, which is an indexed integer table in the live client",
        );
        assert!(
            bridge_source.contains("descriptor = *(uintptr_t*)(exe_base + descriptor_ptr_rva);")
                && bridge_source
                    .contains("stretch_descriptor = *(uintptr_t*)(exe_base + stretch_ptr_rva);"),
            "panel skin descriptors must dereference the stock descriptor slots before calling TEW image/stretch setters",
        );
        assert!(
            !bridge_source.contains("ARCANE_COMMUNITY_QUEST_FRAME_STRETCH_PTR_RVA 0x0038BBC4u"),
            "the old frame stretch slot dereferenced to 0x2 in live memory and must not be used",
        );
    }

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

    #[test]
    fn community_quest_reward_interaction_targets_selected_detail_slot() {
        let bridge = include_str!("../native/bridge.c");

        assert!(bridge.contains("ArcaneCommunityQuestDetailReward"));
        assert!(bridge.contains("g_community_quest_detail_reward"));
        assert!(bridge.contains("g_community_quest_selected_row"));
        assert!(bridge.contains("arcane_community_quest_configure_detail_reward_slot"));
        assert!(bridge.contains("arcane_community_quest_clear_detail_reward_slot"));
        assert!(
            !bridge.contains(
                "ArcaneNativeLease reward_slot;\n    ArcaneNativeLease reward_slot_data;"
            )
        );
        assert!(!bridge.contains("arcane_community_quest_stock_fallback_buff_card_id"));
    }

    #[test]
    fn native_reward_slot_payload_lifetime_remains_stock_owned() {
        let bridge = include_str!("../native/bridge.c");
        let community_clear = bridge
            .split("static void arcane_community_quest_clear_detail_reward_slot(void)")
            .nth(2)
            .and_then(|body| {
                body.split("static int arcane_community_quest_configure_detail_reward_slot")
                    .next()
            })
            .expect("community reward-slot clear helper should exist");
        let gold_eater_clear = bridge
            .split("static void arcane_gold_eater_clear_reward_slot(")
            .nth(1)
            .and_then(|body| body.split("static int arcane_gold_eater_configure_reward_slot").next())
            .expect("gold-eater reward-slot clear helper should exist");
        let raid_box_clear = bridge
            .split("static void arcane_raid_box_drop_clear_row_icon(")
            .nth(1)
            .and_then(|body| body.split("static int arcane_raid_box_drop_set_row_icon").next())
            .expect("raid-box reward-slot clear helper should exist");

        assert!(
            !bridge.contains("ARCANE_COMMUNITY_QUEST_SLOT_RELEASE_RVA")
                && !bridge.contains("arcane_community_quest_release_reward_slot"),
            "stock item-slot payloads must be released only by their owning widget destructor"
        );
        for clear_helper in [community_clear, gold_eater_clear, raid_box_clear] {
            assert!(
                !clear_helper.contains("memset(slot"),
                "clearing an injected reward slot must preserve its stock-owned payload"
            );
        }
        assert!(
            community_clear.contains("arcane_gold_eater_cached_widget_is_owned"),
            "a stale community reward-slot lease must not mutate a recycled stock widget"
        );
        assert!(
            gold_eater_clear.contains("arcane_reward_slot_is_owned")
                && raid_box_clear.contains("arcane_reward_slot_is_owned"),
            "every reward-slot clear path must verify the exact stock class and parent before writing"
        );
    }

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
        assert!(
            handler.find("arcane_community_quest_select_row").unwrap()
                < handler
                    .find("g_community_quest_window_dragging = 1")
                    .unwrap()
        );
    }

    #[test]
    fn community_quest_split_journal_resets_selection_and_reward_on_screen_exit() {
        let bridge = include_str!("../native/bridge.c").replace("\r\n", "\n");
        let reset = bridge
            .split("static void arcane_community_quest_reset_local_window_state(void)\n{")
            .nth(1)
            .and_then(|chunk| {
                chunk
                    .split("__declspec(dllexport) int arcane_set_community_quest_window_visible")
                    .next()
            })
            .expect("community mission local reset helper exists");
        let hide = bridge
            .split("__declspec(dllexport) int arcane_hide_existing_community_quest_window")
            .nth(1)
            .and_then(|chunk| {
                chunk
                    .split("__declspec(dllexport) int arcane_set_community_quest_window_tab")
                    .next()
            })
            .expect("community mission hide export exists");
        let create = bridge
            .split("static uintptr_t arcane_create_community_quest_window")
            .nth(1)
            .and_then(|chunk| {
                chunk
                    .split("static void arcane_gold_eater_configure_close_button")
                    .next()
            })
            .expect("community mission constructor exists");

        assert!(
            reset.contains("g_community_quest_selected_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW")
        );
        assert!(reset.contains("arcane_community_quest_clear_detail_reward_slot();"));
        assert!(
            reset.contains(
                "g_community_quest_hover_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW"
            )
        );
        assert!(reset.contains(
            "g_community_quest_pressed_reward_row = ARCANE_COMMUNITY_QUEST_NO_REWARD_ROW"
        ));
        assert!(reset.contains("g_community_quest_window_dragging = 0"));
        assert!(reset.contains("g_community_quest_remaining_text[0] = '\\0'"));
        assert!(hide.contains("arcane_community_quest_reset_local_window_state();"));
        assert!(create.contains("arcane_community_quest_reset_local_window_state();"));
    }

    #[test]
    fn community_quest_window_uses_tnt_icon_widget_for_reward_slots() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_SLOT_CLASS_RVA 0x00334CE8u"),
            "reward slots must use the live TNTIconWidget class metadata slot",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_SLOT_CTOR_RVA 0x0033ED34u"),
            "reward slots must use the TNTIconWidget constructor, not nearby icon helper code",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA 0x0033EE58u"),
            "reward hover handling must dispatch through the TNTIconWidget mouse entrypoint",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RELEASE_RVA 0x0033EF5Cu"),
            "right-click reward info must dispatch the matching TNTIconWidget mouse-up entrypoint",
        );
        assert!(
            bridge_source.contains("g_community_quest_pressed_reward_row")
                && bridge_source.contains("arcane_community_quest_release_reward_buff_mouse"),
            "right-click reward info must release the pressed reward slot on WM_RBUTTONUP",
        );
        assert!(
            !bridge_source.contains("ARCANE_COMMUNITY_QUEST_SLOT_CLASS_RVA 0x0032DB8Cu")
                && !bridge_source.contains("ARCANE_COMMUNITY_QUEST_SLOT_CTOR_RVA 0x00337BD8u")
                && !bridge_source.contains("ARCANE_COMMUNITY_QUEST_SLOT_MOUSE_RVA 0x00337CFCu"),
            "old reward-slot RVAs point at code bytes/helper code in the live client and break window creation",
        );
    }

    #[test]
    fn community_quest_reward_slots_use_stock_icon_data_initializer() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_CARD_DATA_LIST_RVA 0x0038D198u"),
            "reward buff cards must be resolved from the stock card data list global used by the native community mission renderer",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_CARD_LOOKUP_RVA 0x000D3B88u"),
            "reward buff cards must use the stock card lookup entrypoint",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA 0x000CEA00u"),
            "reward slot data must be populated through the stock TNTIconWidget data initializer",
        );
        assert!(
            bridge_source.contains("mov edx, slot")
                && bridge_source.contains("mov ecx, card_data")
                && bridge_source.contains("call init_slot_fn"),
            "reward slot initialization must pass widget+0xB0 and the resolved card data to the native initializer",
        );
        assert!(
            !bridge_source.contains("ARCANE_COMMUNITY_QUEST_CARD_DATA_LIST_RVA 0x0038C188u")
                && !bridge_source.contains("ARCANE_COMMUNITY_QUEST_CARD_LOOKUP_RVA 0x000D3ACCu")
                && !bridge_source.contains("ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA 0x000CE944u"),
            "old reward card constants point at the wrong data global or inside native functions",
        );
    }

    #[test]
    fn community_quest_window_uses_stock_close_button_descriptor_states() {
        let bridge_source = include_str!("../native/bridge.c");

        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_CLOSE_NORMAL_DESC_PTR_RVA 0x0038D6ECu"),
            "close button normal state must use the stock descriptor slot from the native constructor",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_CLOSE_HOVER_DESC_PTR_RVA 0x0038D948u"),
            "close button hover state must use the stock descriptor slot from the native constructor",
        );
        assert!(
            bridge_source.contains("ARCANE_COMMUNITY_QUEST_CLOSE_DOWN_DESC_PTR_RVA 0x0038C408u"),
            "close button down state must use the stock descriptor slot from the native constructor",
        );
        assert!(
            bridge_source.contains("close_descriptor_rvas")
                && bridge_source.contains(
                    "descriptor = *(uintptr_t*)(exe_base + close_descriptor_rvas[state_index]);"
                ),
            "close button state images must dereference each stock descriptor slot individually",
        );
        assert!(
            !bridge_source.contains("ARCANE_COMMUNITY_QUEST_CLOSE_DESC_PTR_RVA 0x0038E92Cu"),
            "the old close descriptor base points at unrelated data and must not drive close button states",
        );
    }

    #[test]
    fn map_boss_widget_packet_formats_default_text() {
        let update =
            MapBossWidgetPacket::decode("ark_boss 7 20").expect("boss widget packet should parse");

        assert_eq!(
            update,
            MapBossWidgetPacket::Show {
                text: "Kill 7/20 mobs before next boss".to_owned()
            }
        );
    }

    #[test]
    fn map_boss_widget_packet_supports_custom_template() {
        let update = MapBossWidgetPacket::decode(
            "ark_boss 3 12 Defeat {current}/{target} monsters to call the boss",
        )
        .expect("boss widget packet should parse");

        assert_eq!(
            update,
            MapBossWidgetPacket::Show {
                text: "Defeat 3/12 monsters to call the boss".to_owned()
            }
        );
    }

    #[test]
    fn map_boss_widget_packet_hides_explicitly() {
        let update =
            MapBossWidgetPacket::decode("ark_boss hide").expect("boss widget packet should parse");

        assert_eq!(update, MapBossWidgetPacket::Hide);
    }

    #[test]
    fn map_boss_widget_clears_on_map_transition_packets() {
        for packet in ["at 1 2 3", "c_map 1 2 3", "mapclear", "mapout"] {
            assert!(
                packet_clears_map_boss_widget(PacketDirection::Received, packet),
                "map boss widget must clear stale text on transition packet {packet}",
            );
        }

        assert!(!packet_clears_map_boss_widget(
            PacketDirection::Sent,
            "at 1 2 3"
        ));
        assert!(!packet_clears_map_boss_widget(
            PacketDirection::Received,
            "ark_boss 3 60"
        ));
        assert!(!packet_clears_map_boss_widget(
            PacketDirection::Received,
            "walk 1 2"
        ));
    }

    #[test]
    fn minimap_expands_into_selector_gap_when_selector_is_hidden() {
        let bridge = include_str!("../native/bridge.c");
        let production_source = production_lib_source();
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            !manifest.contains("[symbols.MinimapSelectorRefreshCallsite]"),
            "the private minimap selector refresh callsite must stay embedded in the DLL, not in the deployable manifest",
        );
        assert!(
            bridge.contains("ARCANE_MINIMAP_WIDGET_GLOBAL_RVA 0x0051DF14u"),
            "minimap layout must use the live TNTMiniMapWidget global written by FUN_00571d28",
        );
        assert!(
            bridge.contains("ARCANE_MINIMAP_IMAGE_STOCK_TOP 48")
                && bridge.contains("ARCANE_MINIMAP_IMAGE_COMPACT_TOP 30"),
            "minimap image must restore stock bounds with selector visible and move up when it is hidden",
        );
        assert!(
            bridge.contains("if (selector_count <= 1)"),
            "a single channel is informational, not a selector choice, so the minimap must still expand behind its channel label",
        );
        assert!(
            bridge.contains("ARCANE_MINIMAP_IMAGE_COMPACT_LEFT ARCANE_MINIMAP_IMAGE_STOCK_LEFT")
                && bridge.contains(
                    "ARCANE_MINIMAP_IMAGE_COMPACT_RIGHT ARCANE_MINIMAP_IMAGE_STOCK_RIGHT"
                ),
            "minimap image expansion must preserve stock width and change height only",
        );
        assert!(
            bridge.contains("ARCANE_MINIMAP_SELECTOR_REFRESH_CALLSITE_RVA 0x002F10F2u")
                && bridge.contains(
                    "target = (void*)(exe_base + ARCANE_MINIMAP_SELECTOR_REFRESH_CALLSITE_RVA);"
                ),
            "SDK must embed the native selector refresh callsite in the DLL instead of the deployable manifest",
        );
        assert!(
            production_source.contains("install_minimap_selector_layout")
                && !production_source
                    .contains("resolve_symbol(\"MinimapSelectorRefreshCallsite\")"),
            "SDK must install the embedded minimap selector refresh hook without resolving it from the manifest",
        );
        assert!(
            bridge.contains(
                "arcane_sync_minimap_selector_layout(arcane_live_minimap_widget(exe_base));"
            ),
            "minimap layout must be synced immediately after hook install because the initial at packet can be processed before the SDK hook is active",
        );
        assert!(
            production_source.contains("fn arcane_sync_minimap_selector_layout_now() -> i32;")
                && production_source.contains("arcane_sync_minimap_selector_layout_now();"),
            "the UI-thread commit plane must re-sync minimap layout after the player is in world because the install-time sync can run before the minimap widget exists",
        );
    }

    #[test]
    fn minimap_layout_can_be_prepared_before_the_widget_becomes_visible() {
        let bridge = include_str!("../native/bridge.c");
        let minimap_sync = bridge
            .split("static void arcane_sync_minimap_selector_layout(uintptr_t minimap)")
            .nth(1)
            .and_then(|chunk| {
                chunk
                    .split("__declspec(dllexport) int arcane_sync_minimap_selector_layout_now")
                    .next()
            })
            .expect("minimap layout sync helper should exist");

        assert!(
            !minimap_sync.contains("minimap + 0x18") && !minimap_sync.contains("map_image + 0x18"),
            "the at handler runs during map-entry setup, so hidden-but-constructed widgets must still receive their final bounds",
        );
    }

    #[test]
    fn at_packet_schedules_a_ui_thread_minimap_retry() {
        let production_source = production_lib_source();
        let recv_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_recv_packet")
            .nth(1)
            .and_then(|chunk| chunk.split("\n#[cfg(test)]").next())
            .expect("receive capture function should exist");

        assert!(
            recv_capture.contains("let is_minimap_layout_state =")
                && recv_capture.contains("header == b\"at\"")
                && recv_capture.contains("if is_minimap_layout_state")
                && recv_capture.contains("NATIVE_UI_COMMITS.request(UI_COMMIT_MINIMAP);"),
            "the at packet must schedule a post-handler UI-thread retry instead of relying only on the early native callsite",
        );
    }

    #[test]
    fn packet_capture_hot_path_only_requests_ui_thread_commits() {
        let production_source = production_lib_source();
        let sent_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_sent_packet")
            .nth(1)
            .and_then(|chunk| chunk.split("\n#[unsafe(no_mangle)]").next())
            .expect("sent packet capture function should exist");
        let recv_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_recv_packet")
            .nth(1)
            .and_then(|chunk| chunk.split("\n#[cfg(test)]").next())
            .expect("recv packet capture function should exist");

        for capture in [sent_capture, recv_capture] {
            assert!(!capture.contains("COMMUNITY_QUEST_NATIVE_RUNTIME.sync_button_visibility();"));
            assert!(!capture.contains("STATUS_TIMER_NATIVE_RUNTIME.sync_button_visibility();"));
            assert!(!capture.contains("MAP_BOSS_WIDGET_NATIVE_RUNTIME.commit_ui();"));
            assert!(!capture.contains("arcane_sync_minimap_selector_layout_now();"));
        }
        assert!(
            recv_capture.contains("NATIVE_UI_COMMITS.request("),
            "receive capture should publish pending UI work without mutating native widgets"
        );
        assert!(
            production_source.contains("fn apply_native_ui_commits(bits: u64)")
                && production_source.contains(
                    "apply_native_ui_commits(NATIVE_UI_COMMITS.take_for_thread(thread_id));"
                ),
            "native UI work must drain from the captured thread message filter"
        );
    }

    #[test]
    fn high_frequency_packets_do_not_require_owned_text() {
        for header in [b"mv".as_slice(), b"st", b"cond", b"stat", b"rc_blist"] {
            assert!(
                !recv_packet_requires_owned_text(header, false),
                "high-frequency packet {:?} should stay allocation-free",
                String::from_utf8_lossy(header),
            );
        }

        for header in [b"gest".as_slice(), b"geres", b"cqst", b"arc_tmr", b"NsTeST"] {
            assert!(recv_packet_requires_owned_text(header, false));
        }
        assert!(recv_packet_requires_owned_text(b"mv", true));
    }

    #[test]
    fn fps_sleep_timer_manifest_and_bootstrap_keep_the_global_unlock() {
        let manifest =
            ClientManifest::from_toml_str(include_str!("../../../manifests/client.toml"))
                .expect("client manifest should parse");
        let symbol = manifest
            .symbol(FPS_SLEEP_TIMER_SYMBOL)
            .expect("client manifest must expose FpsSleepTimer");
        assert_eq!(
            symbol.deref_depth, 1,
            "FpsSleepTimer must dereference its instruction operand once to reach the timer dword"
        );

        let production_source = production_lib_source();
        assert!(
            production_source.contains(".resolve_symbol(FPS_SLEEP_TIMER_SYMBOL)")
                && production_source
                    .contains("patch_fps_sleep_timer(bootstrap.verified_client.as_ref())"),
            "verified-client bootstrap must consume the manifest-backed FPS timer symbol"
        );
        assert!(
            production_source.contains("write_checked_dword_with_readback(")
                && production_source.contains("FPS_SLEEP_TIMER_STOCK_VALUES_MS")
                && production_source.contains("FPS_SLEEP_TIMER_UNLOCKED_MS"),
            "FPS unlock must use the checked VirtualProtect/write/readback path"
        );
    }

    #[test]
    fn fps_sleep_timer_unlock_runs_only_from_the_real_post_init_callback() {
        let production_source = production_lib_source();
        let show_callback = production_source
            .split("fn on_show_nostale_splash(&self)")
            .nth(1)
            .and_then(|tail| tail.split("fn on_free_nostale_splash(&self)").next())
            .expect("show splash callback should exist");
        let free_callback = production_source
            .split("fn on_free_nostale_splash(&self)")
            .nth(1)
            .and_then(|tail| tail.split("fn forward_packet(").next())
            .expect("free splash callback should exist");
        let show_phase = production_source
            .split("fn prepare_show_phase(&self)")
            .nth(1)
            .and_then(|tail| tail.split("fn apply_post_init_fps_unlock(&self)").next())
            .expect("show preparation should exist");

        assert!(!show_callback.contains("apply_post_init_fps_unlock"));
        assert!(!show_phase.contains("patch_fps_sleep_timer"));
        assert!(
            free_callback.contains("self.apply_post_init_fps_unlock();"),
            "the client initializes its configured frame interval after show, so the unlock belongs in the actual free/post-init callback"
        );
    }

    #[test]
    fn checked_dword_patch_accepts_stock_timer_set_and_rejects_unknown_values() {
        for stock_value in FPS_SLEEP_TIMER_STOCK_VALUES_MS {
            let mut value = stock_value;
            let address = (&mut value as *mut u32) as usize;

            assert_eq!(
                unsafe {
                    write_checked_dword_with_readback(
                        address,
                        &FPS_SLEEP_TIMER_STOCK_VALUES_MS,
                        FPS_SLEEP_TIMER_UNLOCKED_MS,
                    )
                }
                .expect("verified stock dword should patch"),
                CheckedDwordPatch::Updated {
                    previous: stock_value
                }
            );
            assert_eq!(value, FPS_SLEEP_TIMER_UNLOCKED_MS);
        }

        let mut value = FPS_SLEEP_TIMER_UNLOCKED_MS;
        let address = (&mut value as *mut u32) as usize;
        assert_eq!(
            unsafe {
                write_checked_dword_with_readback(
                    address,
                    &FPS_SLEEP_TIMER_STOCK_VALUES_MS,
                    FPS_SLEEP_TIMER_UNLOCKED_MS,
                )
            }
            .expect("unlocked dword should be idempotent"),
            CheckedDwordPatch::AlreadyApplied
        );

        value = 5;
        assert!(
            unsafe {
                write_checked_dword_with_readback(
                    address,
                    &FPS_SLEEP_TIMER_STOCK_VALUES_MS,
                    FPS_SLEEP_TIMER_UNLOCKED_MS,
                )
            }
            .is_err(),
            "an unexpected runtime value must not be overwritten"
        );
        assert_eq!(value, 5);
    }

    #[test]
    fn gold_eater_action_modes_match_the_native_bridge_contract() {
        assert_eq!(GoldEaterActionMode::Ready as i32, 0);
        assert_eq!(GoldEaterActionMode::Loading as i32, 1);
        assert_eq!(GoldEaterActionMode::Success as i32, 2);
        assert_eq!(GoldEaterActionMode::Error as i32, 3);
    }

    #[test]
    fn gold_eater_render_gate_tracks_packet_phases_and_clears_on_lifecycle_reset() {
        let runtime = GoldEaterNativeRuntimeState::default();
        assert!(!runtime.take_render_pending());

        runtime.handle_recv_packet("gest 250");
        assert!(runtime.take_render_pending());
        assert!(!runtime.take_render_pending(), "the dirty edge is one-shot");
        assert_eq!(
            runtime
                .snapshot
                .get()
                .expect("gest should publish a snapshot")
                .action_mode,
            GoldEaterActionMode::Ready
        );

        runtime.spinning.store(true, Ordering::Release);
        runtime.handle_recv_packet("geres 0 250 1 101 2 3");
        assert!(runtime.take_render_pending());
        assert_eq!(
            runtime
                .snapshot
                .get()
                .expect("geres should publish a snapshot")
                .action_mode,
            GoldEaterActionMode::Loading
        );

        runtime.handle_recv_packet("gefin");
        assert!(runtime.take_render_pending());
        assert_eq!(
            runtime
                .snapshot
                .get()
                .expect("gefin should preserve the result snapshot")
                .action_mode,
            GoldEaterActionMode::Success
        );

        runtime.mark_render_pending();
        runtime.clear();
        assert!(
            !runtime.take_render_pending(),
            "runtime lifecycle reset must discard stale render work"
        );
    }

    #[test]
    fn gold_eater_snapshot_render_is_edge_triggered_before_native_calls() {
        let production_source = production_lib_source();
        let runtime = production_source
            .split("impl GoldEaterNativeRuntimeState")
            .nth(1)
            .and_then(|tail| {
                tail.split("#[derive(Default)]\nstruct FtptGaugeTextNativeRuntimeState")
                    .next()
            })
            .expect("Fortuna runtime implementation should exist");
        let commit = runtime
            .split("fn commit_ui(&self)")
            .nth(1)
            .and_then(|tail| tail.split("fn commit_close(&self)").next())
            .expect("Fortuna UI commit method should exist");
        let take_position = commit
            .find("self.take_render_pending()")
            .expect("Fortuna commit must consume its dirty edge");
        let render_position = commit
            .find("self.render_snapshot(snapshot)")
            .expect("Fortuna commit must render a published snapshot");

        assert!(
            take_position < render_position,
            "dirty state must be cleared before native rendering can re-enter the message hook"
        );
        assert_eq!(
            runtime.matches("self.render_snapshot(").count(),
            1,
            "all full Fortuna snapshot renders must drain through the guarded UI commit"
        );
        assert!(
            commit.contains("self.poll_spin_animation();"),
            "UI messages must keep polling the timer-driven selector animation without a dirty snapshot"
        );
        assert!(
            runtime
                .matches("self.render_pending.store(false, Ordering::Release);")
                .count()
                >= 5,
            "replace, clear, close, inactive commit, and transition cleanup must discard stale dirty work"
        );
    }

    #[test]
    fn gold_eater_bridge_does_not_use_stock_modal_ui_state() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            !bridge.contains("ARCANE_CLIENT_MODAL_UI_STATE_RVA"),
            "Fortuna wheel modal handling must not call the stock UI-state toggler; Ghidra shows it hides/restores the full HUD"
        );
    }

    #[test]
    fn gold_eater_cache_and_runtime_are_transition_safe() {
        let bridge = include_str!("../native/bridge.c");
        let production_source = production_lib_source();
        let gold_eater_runtime = production_source
            .split("impl GoldEaterNativeRuntimeState")
            .nth(1)
            .and_then(|tail| {
                tail.split("#[derive(Default)]\nstruct FtptGaugeTextNativeRuntimeState")
                    .next()
            })
            .expect("Fortuna runtime implementation should exist");
        let runtime_shutdown = production_source
            .split("let result = runner.run();")
            .nth(1)
            .and_then(|tail| {
                tail.split("bootstrap_log!(&bootstrap_log_path, \"runtime shut down\")")
                    .next()
            })
            .expect("runtime shutdown section should exist");

        for marker in [
            "g_gold_eater_window_lease",
            "arcane_gold_eater_cached_window_is_live",
            "arcane_gold_eater_cached_button_is_owned",
            "(uintptr_t)arcane_gold_eater_window_close_handler",
            "(uintptr_t)arcane_gold_eater_spin_button_click_handler",
            "arcane_close_gold_eater_window_for_transition",
        ] {
            assert!(
                bridge.contains(marker),
                "Fortuna cache safety is missing marker {marker}"
            );
        }
        for marker in [
            "blocked_for_screen_transition",
            "GOLD_EATER_NATIVE_RUNTIME.allow_after_world_entry();",
            "SetTimer(",
            "KillTimer(",
            "close_for_runtime_shutdown",
        ] {
            assert!(
                production_source.contains(marker),
                "Fortuna lifecycle safety is missing marker {marker}"
            );
        }
        assert!(
            gold_eater_runtime.contains("self.ensure_spin_timer();")
                && gold_eater_runtime.contains("self.stop_spin_timer();"),
            "Fortuna animation must own a UI-thread timer for deterministic progress and cleanup"
        );
        let close_position = runtime_shutdown
            .find("GOLD_EATER_NATIVE_RUNTIME.close_for_runtime_shutdown()")
            .expect("runtime shutdown must request Fortuna cleanup");
        let hook_drop_position = runtime_shutdown
            .find("state.native_hooks = None;")
            .expect("runtime shutdown must drop native hooks");
        assert!(
            close_position < hook_drop_position,
            "Fortuna cleanup must be acknowledged before removing the UI commit hook"
        );
    }

    #[test]
    fn gold_eater_bridge_uses_native_form_button_modal_input_and_draggable_game_header() {
        let bridge = include_str!("../native/bridge.c");
        let production_source = production_lib_source();
        let create_window = bridge
            .split("static uintptr_t arcane_create_gold_eater_window(uintptr_t root_widget)")
            .nth(1)
            .and_then(|tail| {
                tail.split("static void arcane_status_timer_configure_close_button")
                    .next()
            })
            .expect("Fortuna window constructor should exist");
        let action_style = bridge
            .split("static void arcane_gold_eater_style_action_button")
            .nth(1)
            .and_then(|tail| {
                tail.split("static void arcane_gold_eater_configure_spin_button")
                    .next()
            })
            .expect("Fortuna action-button style function should exist");
        let visibility = bridge
            .split("__declspec(dllexport) int arcane_set_gold_eater_window_visible(int visible)")
            .nth(1)
            .and_then(|tail| {
                tail.split("__declspec(dllexport) int arcane_hide_existing_gold_eater_window")
                    .next()
            })
            .expect("Fortuna visibility function should exist");

        for expected in [
            "ARCANE_TEW_CUSTOM_FORM_CLASS_RVA 0x0009EAA4u",
            "ARCANE_TEW_CUSTOM_FORM_CTOR_RVA 0x000A657Cu",
            "ARCANE_TEW_TEXT_BUTTON_CLASS_RVA 0x0009E704u",
            "ARCANE_TEW_TEXT_BUTTON_CTOR_RVA 0x000A5560u",
            "ARCANE_TEW_FORM_ENABLE_MOVE_RVA 0x000A65F4u",
            "ARCANE_TEW_FORM_SHOW_MODAL_COVER_RVA 0x000A6D1Cu",
            "ARCANE_TEW_FORM_SET_VISIBLE_RVA 0x000A6DE8u",
            "ARCANE_GOLD_EATER_CAPTION_ACTIVE_COLOR 0xFF181818u",
            "ARCANE_GOLD_EATER_CAPTION_TEXT_COLOR 0xFFFFFFFFu",
            "arcane_native_set_widget_interactive",
            "arcane_gold_eater_style_native_caption_bar",
            "arcane_gold_eater_configure_native_form_header",
            "arcane_native_set_widget_interactive(g_gold_eater_window_title, 0);",
            "arcane_gold_eater_show_native_modal_cover",
            "arcane_gold_eater_configure_spin_button",
            "gold_eater_window_was_visible",
            "if (!gold_eater_window_was_visible)",
        ] {
            assert!(
                bridge.contains(expected),
                "Fortuna wheel bridge is missing expected native UI marker: {expected}"
            );
        }
        assert!(
            create_window.contains("ARCANE_TEW_TEXT_BUTTON_CLASS_RVA")
                && create_window.contains("ARCANE_TEW_TEXT_BUTTON_CTOR_RVA")
                && !create_window.contains("ARCANE_TEW_CUSTOM_BUTTON_CLASS_RVA")
                && !create_window.contains("ARCANE_TEW_CUSTOM_BUTTON_CTOR_RVA"),
            "Fortuna must construct a visible native text CTA instead of the old invisible custom-button hotspot"
        );
        for expected in ["\"SPIN\"", "\"SPINNING...\"", "\"CLEAR\"", "\"TRY AGAIN\""] {
            assert!(
                action_style.contains(expected),
                "Fortuna action state is missing button copy {expected}"
            );
        }
        for expected in [
            "ARCANE_GOLD_EATER_ACTION_MODE_READY 0",
            "ARCANE_GOLD_EATER_ACTION_MODE_SPINNING 1",
            "ARCANE_GOLD_EATER_ACTION_MODE_CLEAR 2",
            "ARCANE_GOLD_EATER_ACTION_MODE_ERROR 3",
        ] {
            assert!(
                bridge.contains(expected),
                "Fortuna action ABI is missing marker {expected}"
            );
        }
        let edge_position = visibility
            .find("if (!gold_eater_window_was_visible)")
            .expect("Fortuna visibility must detect the hidden-to-visible edge");
        let show_position = visibility
            .find("arcane_gold_eater_show_native_modal_cover(g_gold_eater_window);")
            .expect("Fortuna must show its native modal cover on first display");
        assert!(
            edge_position < show_position
                && visibility
                    .matches("arcane_gold_eater_show_native_modal_cover(g_gold_eater_window);")
                    .count()
                    == 1,
            "modal cover display must happen exactly once inside the hidden-to-visible edge"
        );

        assert!(
            !production_source.contains("arcane_handle_gold_eater_window_mouse_message"),
            "Fortuna wheel mouse input must be handled by native widgets instead of the Rust thread message filter",
        );
        assert!(
            !bridge.contains("arcane_handle_gold_eater_window_mouse_message")
                && !bridge.contains("arcane_gold_eater_point_in_rect")
                && !bridge.contains("arcane_gold_eater_circle_contains_point")
                && !bridge.contains("g_gold_eater_window_dragging"),
            "Fortuna wheel must not own hardcoded mouse hit testing or drag state",
        );
    }

    #[test]
    fn gold_eater_spin_selector_lands_on_selected_reward_index() {
        for selected_index in 0..GOLD_EATER_REWARD_COUNT {
            let total_steps = gold_eater_spin_total_steps(selected_index);
            let final_selector_index = gold_eater_spin_selector_index_for_step(total_steps);

            assert_eq!(
                final_selector_index, selected_index,
                "spin selector must finish on the server-selected reward index {selected_index}",
            );
        }
    }

    #[test]
    fn gold_eater_spin_animation_uses_ui_commit_polling_and_selector_only() {
        let bridge = include_str!("../native/bridge.c");
        let production_source = production_lib_source();
        let recv_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_recv_packet")
            .nth(1)
            .and_then(|chunk| chunk.split("\n#[cfg(test)]").next())
            .expect("recv packet capture function should exist");
        let sent_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_sent_packet")
            .nth(1)
            .and_then(|chunk| chunk.split("\n// --- Crash breadcrumb").next())
            .expect("sent packet capture function should exist");
        let gold_eater_runtime = production_source
            .split("impl GoldEaterNativeRuntimeState")
            .nth(1)
            .and_then(|chunk| {
                chunk
                    .split("\n#[derive(Default)]\nstruct FtptGaugeTextNativeRuntimeState")
                    .next()
            })
            .expect("gold eater runtime section should exist");

        assert!(
            !sent_capture.contains("GOLD_EATER_NATIVE_RUNTIME.poll_spin_animation();")
                && !recv_capture.contains("GOLD_EATER_NATIVE_RUNTIME.poll_spin_animation();")
                && production_source.contains("GOLD_EATER_NATIVE_RUNTIME.commit_ui();"),
            "spin animation must drain from the UI commit plane, never packet capture hooks",
        );
        assert!(
            gold_eater_runtime.contains("spin_animation_active.load(Ordering::Acquire)"),
            "gold eater spin polling must short-circuit on an atomic load when inactive",
        );
        assert!(
            !gold_eater_runtime.contains("thread::spawn"),
            "gold eater spin animation must not call VCL/native widgets from a background thread",
        );
        assert!(
            gold_eater_runtime
                .contains("arcane_set_gold_eater_visual_highlight_index(selector_index as u32)"),
            "spin animation must move only the muted-gold reel selector",
        );
        assert!(
            !gold_eater_runtime.contains("arcane_set_gold_eater_wheel_visual_offset"),
            "spin animation must not move reward item slots while spinning",
        );
        assert!(
            bridge.contains("arcane_set_gold_eater_visual_highlight_index"),
            "native bridge must expose a cheap selector highlight operation",
        );
    }

    #[test]
    fn gold_eater_window_uses_compact_reel_hierarchy() {
        let bridge = include_str!("../native/bridge.c");
        let create_window = bridge
            .split("static uintptr_t arcane_create_gold_eater_window(uintptr_t root_widget)")
            .nth(1)
            .and_then(|tail| {
                tail.split("static void arcane_status_timer_configure_close_button")
                    .next()
            })
            .expect("Fortuna window constructor should exist");
        let cost_label = create_window
            .split("g_gold_eater_cost_label = arcane_community_quest_create_label(")
            .nth(1)
            .and_then(|tail| {
                tail.split("arcane_gold_eater_style_info_label(g_gold_eater_cost_label);")
                    .next()
            })
            .expect("cost label creation should exist");
        let status_label = create_window
            .split("g_gold_eater_status_label = arcane_community_quest_create_label(")
            .nth(1)
            .and_then(|tail| {
                tail.split("arcane_gold_eater_style_info_label(g_gold_eater_status_label);")
                    .next()
            })
            .expect("status label creation should exist");

        assert!(
            bridge.contains("ARCANE_GOLD_EATER_WINDOW_WIDTH 560")
                && bridge.contains("ARCANE_GOLD_EATER_WINDOW_HEIGHT 220"),
            "Fortuna must remain a compact 560x220 native component"
        );
        assert!(
            cost_label.contains("16,\n        11,\n        220,\n        32,")
                && cost_label.contains("ARCANE_GOLD_EATER_COST_TEXT_COLOR"),
            "cost belongs in the warm-gold left side of the information row"
        );
        assert!(
            status_label.contains("226,\n        11,\n        528,\n        32,")
                && status_label.contains("ARCANE_GOLD_EATER_STATUS_TEXT_COLOR"),
            "status belongs in the wider muted right side of the information row"
        );
        assert_eq!(
            create_window
                .matches("arcane_gold_eater_style_info_label(")
                .count(),
            2,
            "cost and status labels must share the restrained native text treatment"
        );
        for left in (30..=480).step_by(50) {
            assert!(
                bridge.contains(&format!("{{{left}, 55}}")),
                "horizontal reel is missing the fixed reward coordinate at x={left}"
            );
        }
    }

    #[test]
    fn gold_eater_reel_uses_one_selector_no_bitmap_assets_and_full_lease_cleanup() {
        let bridge = include_str!("../native/bridge.c");
        let selector = bridge
            .split("static void arcane_gold_eater_set_wheel_highlight(uint32_t selected_index)")
            .nth(1)
            .and_then(|tail| {
                tail.split("static void arcane_gold_eater_set_reward_highlight")
                    .next()
            })
            .expect("Fortuna selector helper should exist");
        let visual_offset = bridge
            .split("static void arcane_gold_eater_set_visual_offset(uint32_t offset)")
            .nth(1)
            .and_then(|tail| {
                tail.split("static uintptr_t arcane_create_gold_eater_window")
                    .next()
            })
            .expect("Fortuna compatibility offset helper should exist");
        let cache_clear = bridge
            .split("static void arcane_gold_eater_clear_cached_window(void)")
            .nth(2)
            .and_then(|tail| {
                tail.split("static int __cdecl arcane_gold_eater_native_window_is_visible")
                    .next()
            })
            .expect("Fortuna cache cleanup should exist");

        assert!(
            selector.contains("g_gold_eater_selector_panel")
                && selector.contains("arcane_community_quest_set_bounds("),
            "the animation must move one selector panel across the fixed reel"
        );
        assert!(
            !visual_offset.contains("arcane_community_quest_set_bounds(")
                && !visual_offset.contains("arcane_gold_eater_position_reward_slot"),
            "reward item widgets must stay stationary while the selector moves"
        );
        for removed in [
            "ARCANE_GOLD_EATER_WHEEL_SHEET",
            "ARCANE_GOLD_EATER_WHEEL_CLEAR_SHEET",
            "ARCANE_GOLD_EATER_WHEEL_HIGHLIGHT_SHEET_BASE",
            "arcane_gold_eater_apply_image_panel",
            "arcane_gold_eater_create_image_panel",
        ] {
            assert!(
                !bridge.contains(removed),
                "Fortuna must not depend on obsolete circular-wheel bitmap path {removed}"
            );
        }
        assert!(
            cache_clear.contains("arcane_native_lease_array_clear(")
                && cache_clear.contains("g_gold_eater_reel_cell_panel_leases.objects")
                && cache_clear.contains("g_gold_eater_reel_cell_panel_leases.leases")
                && cache_clear.contains("ARCANE_GOLD_EATER_REWARD_COUNT")
                && !cache_clear.contains("memset(g_gold_eater_reel_cell_panels")
                && !cache_clear.contains("memset(g_gold_eater_wheel_highlight_panels"),
            "all ten reel-cell leases must be cleared explicitly, never with pointer-sized memset"
        );
    }

    #[test]
    fn gold_eater_window_blocks_native_npc_interaction_without_key_filtering() {
        let bridge = include_str!("../native/bridge.c");
        let production_source = production_lib_source();
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            manifest.contains("[symbols.GoldEaterNpcInteractionGate]"),
            "manifest must expose the native NPC interaction dispatcher used by Space/NPC requests",
        );
        assert!(
            production_source.contains("arcane_install_gold_eater_npc_interaction_gate_hook")
                && production_source.contains("install_gold_eater_npc_interaction_gate")
                && production_source.contains("resolve_symbol(\"GoldEaterNpcInteractionGate\")"),
            "Fortuna wheel must install a manifest-backed native NPC interaction gate",
        );
        assert!(
            bridge.contains("arcane_gold_eater_npc_interaction_gate_hook")
                && bridge.contains("g_gold_eater_npc_interaction_continue")
                && bridge.contains("arcane_gold_eater_native_window_is_visible"),
            "native bridge must return early from the client NPC interaction path while Fortuna is visible",
        );
        assert!(
            !production_source.contains("virtual_key == 0x20u")
                && !bridge.contains("virtual_key == 0x20u"),
            "Fortuna wheel must not hardcode Space filtering in the Rust message loop or native bridge",
        );
    }

    #[test]
    fn gold_eater_escape_uses_native_close_callback_without_space_filtering() {
        let bridge = include_str!("../native/bridge.c");
        let production_source = production_lib_source();

        assert!(
            production_source.contains("arcane_handle_gold_eater_window_key_message"),
            "Fortuna needs a close-only key handler so Escape closes the native form",
        );
        assert!(
            bridge.contains("arcane_handle_gold_eater_window_key_message")
                && bridge.contains("virtual_key != 0x1Bu")
                && bridge.contains("arcane_set_gold_eater_window_visible(0)")
                && bridge.contains("arcane_dispatch_gold_eater_window_closed()"),
            "Escape must hide the native Fortuna form through the same close callback as the X button",
        );
        assert!(
            !bridge.contains("virtual_key == 0x20u") && !bridge.contains("virtual_key != 0x20u"),
            "Fortuna key handling must not consume Space; NPC blocking belongs to the native NPC gate",
        );
    }

    #[test]
    fn family_reward_fxp_status_hook_suppresses_generic_footer() {
        let bridge = include_str!("../native/bridge.c");
        let production_source = production_lib_source();
        let manifest = include_str!("../../../manifests/client.toml");
        let hook = bridge
            .split("__declspec(naked) void arcane_family_reward_fxp_active_state_hook(void)")
            .nth(1)
            .and_then(|tail| tail.split("__declspec(naked)").next())
            .expect("FXP family reward native hook should exist");

        assert!(
            manifest.contains("[symbols.FamilyRewardFxpActiveStateNormalize]"),
            "manifest must expose the FXP family reward footer-state normalization hook",
        );
        assert!(
            production_source.contains("arcane_install_family_reward_fxp_active_state_hook")
                && production_source.contains("install_family_reward_fxp_active_state")
                && production_source
                    .contains("resolve_symbol(\"FamilyRewardFxpActiveStateNormalize\")"),
            "SDK must install a manifest-backed FXP family reward footer-state hook",
        );
        assert!(
            hook.contains("cmp dword ptr [edi], 0x261D")
                && hook.contains("mov ax, 3")
                && hook.contains("sub ax, 1")
                && hook.contains("g_family_reward_fxp_status_continue"),
            "native hook must preserve the FXP timer field and route only its footer state through the no-footer branch",
        );
        assert!(
            !hook.contains("xor eax, eax"),
            "FXP rows should not render the generic active-state footer text",
        );
    }

    #[test]
    fn gold_eater_reward_slots_use_stock_item_lookup_and_icon_initializer() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            bridge.contains("ARCANE_GOLD_EATER_ITEM_DATA_LIST_RVA 0x0038CA64u"),
            "Fortuna rewards must resolve item data from the stock item data list global",
        );
        assert!(
            bridge.contains("ARCANE_GOLD_EATER_ITEM_LOOKUP_RVA 0x000D2838u"),
            "Fortuna rewards must use the stock item lookup entrypoint",
        );
        assert!(
            bridge.contains("ARCANE_COMMUNITY_QUEST_CARD_SLOT_INIT_RVA 0x000CEA00u"),
            "Fortuna rewards must populate TNTIconWidget slot data with the stock icon-data initializer",
        );
        assert!(
            !bridge.contains("ARCANE_GOLD_EATER_ITEM_DATA_LIST_RVA 0x0038BA54u")
                && !bridge.contains("ARCANE_GOLD_EATER_ITEM_LOOKUP_RVA 0x000D277Cu"),
            "old Fortuna item lookup constants point at an unreferenced global or inside the item loader",
        );
    }

    #[test]
    fn motion_dispatch_hooks_do_not_replace_partner_or_pet_skill_button_callbacks() {
        let production_source = production_lib_source();
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            manifest.contains("[symbols.MotionDispatchCallsite7]")
                && manifest.contains("resolved_va = 0x00627A5B"),
            "the manifest documents the partner skill callback address"
        );
        assert!(
            !production_source.contains("SYMBOL_MOTION_DISPATCH_CALLSITE7,"),
            "MotionDispatchCallsite7 is FUN_00627a48+0x13, the partner skill icon callback; hooking it prevents FUN_0072f2b8 and the u_ps path"
        );
        assert!(
            manifest.contains("[symbols.MotionDispatchCallsite8]")
                && manifest.contains("resolved_va = 0x006295FF"),
            "the manifest documents the old MotionDispatchCallsite8 address"
        );
        assert!(
            !production_source.contains("SYMBOL_MOTION_DISPATCH_CALLSITE8,"),
            "MotionDispatchCallsite8 is FUN_006295ec+0x13, the pet skill icon callback; hooking it prevents FUN_0072f310 and the u_pet path"
        );
    }

    #[test]
    fn companion_skill_bar_merge_uses_live_layout_without_replacing_skill_callbacks() {
        let production_source = production_lib_source();
        let bindings_source = include_str!("../../arcane-sdk-bindings/src/ui.rs");
        let manifest = include_str!("../../../manifests/client.toml");

        for expected in [
            "[symbols.MainSkillBarWidget]",
            "resolved_va = 0x0078EBB4",
            "deref_depth = 2",
            "[symbols.PartnerSkillBarWidget]",
            "resolved_va = 0x0078EF7C",
            "[symbols.PetSkillBarWidget]",
            "resolved_va = 0x0078F694",
            "[symbols.PartnerSkillBarPositionCallsiteCreate]",
            "resolved_va = 0x005756EA",
            "[symbols.PartnerSkillBarPositionCallsiteMainLayout]",
            "resolved_va = 0x0062523F",
            "[symbols.PartnerSkillBarPositionCallsiteResize]",
            "resolved_va = 0x00673CF3",
            "[symbols.PartnerSkillBarPositionCallsiteFallback]",
            "resolved_va = 0x00672242",
            "[symbols.PetSkillBarPositionCallsiteCreate]",
            "resolved_va = 0x005756DE",
            "[symbols.PetSkillBarPositionCallsiteMainLayout]",
            "resolved_va = 0x0062524D",
            "[symbols.PetSkillBarPositionCallsiteResize]",
            "resolved_va = 0x00673D01",
            "[symbols.PetSkillBarPositionCallsiteFallback]",
            "resolved_va = 0x00672250",
        ] {
            assert!(
                manifest.contains(expected),
                "companion skill bar layout needs the Ghidra-confirmed widget/callsite symbol: {expected}"
            );
        }

        assert!(
            bindings_source.contains("pub struct CompanionSkillBarBindings")
                && bindings_source.contains("sync_merged_layout")
                && bindings_source.contains("MainSkillBarWidget")
                && bindings_source.contains("PartnerSkillBarWidget")
                && bindings_source.contains("PetSkillBarWidget"),
            "the merge must be a live widget layout sync, not a skill-event rewrite",
        );
        assert!(
            production_source.contains("arcane_sync_companion_skill_bar_layout_now"),
            "native layout hooks should re-sync companion bar positions after the stock client reflows the quickbar"
        );
        assert!(
            production_source.contains("install_companion_skill_bar_layout_hooks")
                && production_source.contains("arcane_sync_companion_skill_bar_layout_now"),
            "stock partner/pet position callsites must be hooked so the merged layout is restored after native reflow"
        );
        assert!(
            !production_source.contains("SYMBOL_MOTION_DISPATCH_CALLSITE7,")
                && !production_source.contains("SYMBOL_MOTION_DISPATCH_CALLSITE8,"),
            "partner/pet callbacks must keep using the stock FUN_0072f2b8/u_ps and FUN_0072f310/u_pet paths"
        );
        assert!(
            SdkConfig::default()
                .features
                .ui
                .companion_skill_bar_merge_enabled,
            "the merged companion skill bar layout should be enabled by default"
        );
    }

    #[test]
    fn partner_auto_cast_state_is_left_to_stock_client_config() {
        let production_source = production_lib_source();
        let hook_source = include_str!("../../arcane-sdk-bindings/src/hook.rs");
        let manifest = include_str!("../../../manifests/client.toml");
        let native_bridge = include_str!("../native/bridge.c");
        let state_packet = ["arc", "pac"].join("_");
        let set_packet = format!("{state_packet}set");

        assert!(
            !production_source.contains(&state_packet)
                && !production_source.contains(&set_packet)
                && !production_source.contains("PartnerAutoCastRuntime"),
            "official partner auto-cast green-dot state is persisted by the stock EW_Partner_Config AutoSkill slots; the SDK must not override it with custom server packets"
        );
        assert!(
            !hook_source.contains("PartnerAutoCastAccessor")
                && !hook_source.contains("arcane_resolve_companion_skill"),
            "the SDK must not keep a direct partner skill-data auto-cast writer"
        );
        assert!(
            !native_bridge.contains("arcane_resolve_companion_skill")
                && !manifest.contains("PartnerSkillResolver"),
            "dead resolver/export metadata would make the non-stock persistence path easy to reintroduce"
        );
        assert!(
            manifest.contains("[symbols.PartnerAutoSkillConfig]")
                && manifest.contains("resolved_va = 0x0078D314")
                && production_source.contains("write_partner_auto_skill_snapshot_to_config_dat"),
            "restart persistence must mirror the stock EW_Partner_Config AutoSkill bytes into Config.dat, not a server-side custom packet"
        );
    }

    #[test]
    fn partner_auto_skill_config_flush_writes_official_config_dat_slot() {
        let path = std::env::temp_dir().join(format!(
            "arcane-partner-auto-skill-config-{}.dat",
            std::process::id()
        ));
        let mut file_bytes = vec![0xA5; 1024];
        file_bytes[0x27..0x27 + 36].fill(0);
        std::fs::write(&path, &file_bytes).unwrap();

        let mut snapshot = [0u8; 36];
        snapshot[0] = 1;
        snapshot[17] = 1;
        snapshot[35] = 1;
        write_partner_auto_skill_snapshot_to_config_dat(&path, snapshot).unwrap();

        let updated = std::fs::read(&path).unwrap();
        assert_eq!(&updated[0x27..0x27 + 36], &snapshot);
        assert_eq!(updated[0x26], 0xA5);
        assert_eq!(updated[0x27 + 36], 0xA5);
        let _ = std::fs::remove_file(path);
    }

    #[test]
    fn ancelloan_skill_bar_hide_uses_live_widget_without_native_callsite_hooks() {
        let production_source = production_lib_source();
        let bindings_source = include_str!("../../arcane-sdk-bindings/src/ui.rs");
        let native_bridge = include_str!("../native/bridge.c");
        let manifest = include_str!("../../../manifests/client.toml");

        for expected in [
            "[symbols.AncelloanSkillBarWidget]",
            "resolved_va = 0x0078D11C",
            "deref_depth = 2",
            "ghidra_func = \"FUN_00628618\"",
        ] {
            assert!(
                manifest.contains(expected),
                "Ancelloan bar hiding needs the Ghidra-confirmed live widget symbol: {expected}"
            );
        }

        assert!(
            bindings_source.contains("pub fn hide_ancelloan_skill_bar")
                && bindings_source.contains("AncelloanSkillBarWidget")
                && bindings_source.contains("ANCELLOAN_SKILL_BAR_HIDDEN_BORDER")
                && bindings_source.contains("self.set_handling_click_if_changed(widget, false)?;"),
            "the fix must keep the live Ancelloan widget tree off-screen and non-clickable",
        );
        assert!(
            production_source.contains("ANCELLOAN_SKILL_BAR_HIDE_RUNTIME")
                && production_source.contains("ANCELLOAN_SKILL_BAR_HIDE_RUNTIME.poll_sync()")
                && production_source
                    .contains("ANCELLOAN_SKILL_BAR_HIDE_RUNTIME.request_settle_sync()")
                && production_source.contains("settle_until_ms: AtomicU64"),
            "the hide must be a main-thread, rebuild-triggered live-widget sync rather than a permanent UI-thread tree walk",
        );
        assert!(
            !production_source.contains("arcane-ancelloan-skillbar-hide"),
            "the Ancelloan re-hide must run on the client main thread, never on a background worker; off-thread VCL widget mutation races the client UI rebuild and corrupts memory",
        );
        assert!(
            !native_bridge.contains("ancelloan")
                && !production_source.contains("install_ancelloan_skill_bar"),
            "do not install a native callsite hook for the Ancelloan bar; the previous hook path could break wider SDK startup",
        );
    }

    #[test]
    fn ancelloan_hide_only_polls_during_rebuild_settle_window() {
        let runtime = AncelloanSkillBarHideRuntimeState::default();
        runtime.active.store(true, Ordering::Release);

        assert!(!runtime.should_sync_at(250));
        runtime.settle_until_ms.store(1_000, Ordering::Release);
        assert!(runtime.should_sync_at(250));
        assert!(!runtime.should_sync_at(499));
        assert!(runtime.should_sync_at(500));
        assert!(!runtime.should_sync_at(1_001));
        assert_eq!(runtime.settle_until_ms.load(Ordering::Acquire), 0);
    }

    #[test]
    fn companion_skill_bar_sync_requires_in_world_player_state() {
        let production_source = production_lib_source();

        assert!(
            production_source.contains("player_state: RuntimeSnapshotCell<PlayerCharacterState>"),
            "companion skillbar sync needs the player-character state as its lifecycle gate",
        );
        assert!(
            production_source.contains("fn player_is_in_world(&self) -> bool"),
            "companion skillbar sync must be able to test whether channel/map entry has completed",
        );
        assert!(
            production_source
                .contains("if !self.player_is_in_world() {\n            return false;\n        }"),
            "companion skillbar sync must bail before mutating live widget child lists outside the active world",
        );
        assert!(
            production_source.contains(
                "COMPANION_SKILL_BAR_LAYOUT_RUNTIME.replace(\n                bootstrap.verified_client.as_ref().clone(),\n                player_character_state.clone(),\n            );"
            ),
            "bootstrap must pass PlayerCharacterState into the companion skillbar runtime",
        );
    }

    #[test]
    fn companion_skill_bar_sync_stays_off_packet_capture_hot_path() {
        let production_source = production_lib_source();
        let sent_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_sent_packet")
            .nth(1)
            .and_then(|tail| tail.split("#[unsafe(no_mangle)]").next())
            .expect("sent packet capture function should exist");
        let recv_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_recv_packet")
            .nth(1)
            .and_then(|tail| tail.split("fn packet_header_bytes").next())
            .expect("recv packet capture function should exist");

        assert!(
            !sent_capture.contains("COMPANION_SKILL_BAR_LAYOUT_RUNTIME.sync()"),
            "packet send capture is a hot path and must not reparent skillbar widgets",
        );
        assert!(
            !recv_capture.contains("COMPANION_SKILL_BAR_LAYOUT_RUNTIME.sync()"),
            "packet recv capture is a hot path and must not reparent skillbar widgets",
        );
        assert!(
            production_source.contains("sync_in_progress: AtomicBool"),
            "native layout hook sync needs a reentry guard so concurrent callbacks cannot corrupt child lists",
        );
        assert!(
            !production_source.contains("arcane-companion-skillbar-state-sync")
                && !production_source.contains("arcane-companion-skillbar-map-sync"),
            "companion skillbar merges must run on the client main thread, never on a spawned worker thread: off-thread VCL widget reparenting races the client's own UI rebuild (on partner join / raid teardown) and corrupts memory",
        );
    }

    #[test]
    fn companion_skill_bar_sync_only_runs_for_companion_skill_state_packets() {
        for header in [
            b"pski".as_slice(),
            b"dpski",
            b"petski",
            b"sc_p",
            b"sc_n",
            b"sc_p_cts",
            b"sc_p_stc",
        ] {
            assert!(
                is_companion_skill_bar_state_packet(header),
                "companion packet header {:?} should refresh the merged skillbar",
                String::from_utf8_lossy(header),
            );
        }

        for header in [b"mv".as_slice(), b"st", b"cond", b"stat", b"qslot", b"ski"] {
            assert!(
                !is_companion_skill_bar_state_packet(header),
                "unrelated or high-frequency packet header {:?} must not refresh the merged skillbar",
                String::from_utf8_lossy(header),
            );
        }
    }

    #[test]
    fn companion_skill_bar_sync_runs_after_map_entry_without_companion_packets() {
        for header in [b"at".as_slice(), b"c_map", b"mapclear"] {
            assert!(
                is_companion_skill_bar_layout_refresh_packet(header),
                "map-entry packet header {:?} must restore the merged empty companion columns even when no pet/partner packet follows",
                String::from_utf8_lossy(header),
            );
        }

        for header in [b"mv".as_slice(), b"st", b"cond", b"stat", b"ski"] {
            assert!(
                !is_companion_skill_bar_layout_refresh_packet(header),
                "high-frequency packet header {:?} must not re-sync the merged skillbar",
                String::from_utf8_lossy(header),
            );
        }
    }

    #[test]
    fn companion_skill_bar_state_packets_use_short_settle_sync_after_stock_handler() {
        let production_source = production_lib_source();
        let recv_capture = production_source
            .split("pub extern \"C\" fn arcane_capture_recv_packet")
            .nth(1)
            .and_then(|tail| tail.split("fn packet_header_bytes").next())
            .expect("recv packet capture function should exist");

        assert!(
            production_source.contains("COMPANION_SKILL_BAR_STATE_SETTLE_WINDOW_MS"),
            "pet/partner state changes need a short coalesced settle window because the stock handler can hide/rebuild the bars after packet capture",
        );
        assert!(
            recv_capture.contains("request_state_settle_sync()"),
            "companion state packets must schedule the settle sync, not rely on a single delayed pass",
        );
        assert!(
            recv_capture.contains("NATIVE_UI_COMMITS.request(UI_COMMIT_COMPANION)"),
            "the receive hook must request a UI-thread settle commit",
        );
        assert!(
            !recv_capture.contains("poll_settle_sync()"),
            "the receive hook must not mutate companion widgets directly",
        );
    }

    #[test]
    fn companion_skill_bar_settle_window_drains_from_main_thread_message_filter() {
        let production_source = production_lib_source();
        let commit_plane = production_source
            .split("fn apply_native_ui_commits(bits: u64)")
            .nth(1)
            .and_then(|tail| {
                tail.split("unsafe extern \"system\" fn arcane_thread_message_filter")
                    .next()
            })
            .expect("UI commit plane should exist");

        assert!(
            commit_plane.contains("COMPANION_SKILL_BAR_LAYOUT_RUNTIME.poll_settle_sync();"),
            "partner/pet skillbar settle windows must also drain from the UI thread message filter, so a quiet packet stream cannot leave the bars unmerged",
        );
    }

    #[test]
    fn native_ui_housekeeping_is_rate_limited_off_the_message_hot_path() {
        let last_run_ms = AtomicU64::new(0);

        assert!(claim_native_ui_housekeeping_at(&last_run_ms, 1_000));
        assert!(!claim_native_ui_housekeeping_at(
            &last_run_ms,
            1_000 + NATIVE_UI_HOUSEKEEPING_INTERVAL_MS - 1,
        ));
        assert!(claim_native_ui_housekeeping_at(
            &last_run_ms,
            1_000 + NATIVE_UI_HOUSEKEEPING_INTERVAL_MS,
        ));

        let production_source = production_lib_source();
        let message_filter = production_source
            .split("unsafe extern \"system\" fn arcane_thread_message_filter")
            .nth(1)
            .and_then(|tail| tail.split("fn install_window_message_filter").next())
            .expect("main-thread message filter should exist");
        assert!(
            message_filter.contains("claim_native_ui_housekeeping_at(")
                && message_filter.contains("NATIVE_UI_LAST_HOUSEKEEPING_MS")
                && message_filter.contains("arcane_sync_upgrade_booster_ui_now()")
                && message_filter.contains(
                    "apply_native_ui_commits(NATIVE_UI_COMMITS.take_for_thread(thread_id));"
                ),
            "event-driven commits must stay immediate while recurring native widget scans are rate-limited",
        );
    }

    #[test]
    fn companion_skill_bar_slot_state_comes_from_skill_packets() {
        assert_eq!(
            parse_companion_skill_bar_slot_update("petski -2"),
            Some(CompanionSkillBarSlotUpdate::Pet([false, false, false])),
            "petski -2 is the stock no-pet packet and must clear every pet slot"
        );
        assert_eq!(
            parse_companion_skill_bar_slot_update("petski 1714 -1 -1"),
            Some(CompanionSkillBarSlotUpdate::Pet([true, false, false])),
            "missing pet trainer skills are encoded as -1 and must stay empty"
        );
        assert_eq!(
            parse_companion_skill_bar_slot_update("dpski 0"),
            Some(CompanionSkillBarSlotUpdate::Partner([false, false, false,])),
            "dpski 0 is the stock no-partner-SP packet and must keep blank partner cells"
        );
        assert_eq!(
            parse_companion_skill_bar_slot_update("pski 2000 2001"),
            Some(CompanionSkillBarSlotUpdate::Partner([true, true, false])),
            "pski lists the active partner SP skills in visible slot order"
        );
        assert_eq!(
            parse_companion_skill_bar_slot_update("mv 1 2 3"),
            None,
            "unrelated packets must not mutate companion slot state"
        );
    }

    #[test]
    fn quickslot_mount_inventory_drop_intercept_preserves_stock_items_and_adds_mount_inventory() {
        for allowed_inventory_type in [1, 2, 9] {
            assert!(
                quickslot_inventory_type_uses_qset_path(allowed_inventory_type),
                "inventory type {allowed_inventory_type} should use the qset path"
            );
        }

        for blocked_inventory_type in [0, 3, 4, 5, 6, 7, 8, 10] {
            assert!(
                !quickslot_inventory_type_uses_qset_path(blocked_inventory_type),
                "inventory type {blocked_inventory_type} should keep the stock drop path"
            );
        }
    }

    #[test]
    fn quickslot_mount_inventory_bridge_hook_reads_inline_drag_payload() {
        let bridge = include_str!("../native/bridge.c");
        assert!(
            bridge.contains("word ptr [eax + 0x0B6]"),
            "the drag payload inventory type lives inline at source + 0xB6; it must not be read through source + 0xB0 as a pointer"
        );
        assert!(
            bridge.contains("cmp ax, 0x9"),
            "the stock inventory qset gate must explicitly allow mount inventory type 9"
        );
    }

    #[test]
    fn quickslot_mount_inventory_qset_sender_guard_allows_mount_payload() {
        let bridge = include_str!("../native/bridge.c");
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            bridge.contains("arcane_quickslot_mount_inventory_qset_guard_hook"),
            "mount quicklist drags also pass through the qset sender guard"
        );
        assert!(
            bridge.contains("word ptr [esi + 0x06]"),
            "the qset sender guard must read the inline source inventory type from the outgoing qset payload"
        );
        assert!(
            bridge.contains("cmp word ptr [esi + 0x06], 0x9"),
            "mount inventory type 9 must bypass the qset sender item guard"
        );
        assert!(
            manifest.contains("[symbols.QuickSlotMountInventoryQsetItemGuard]"),
            "the manifest must resolve the qset sender item guard separately from the drop gate"
        );
    }

    #[test]
    fn quickslot_mount_inventory_early_gate_bypasses_source_kind_rejection() {
        let bridge = include_str!("../native/bridge.c");
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            bridge.contains("arcane_quickslot_mount_inventory_early_gate_hook"),
            "mount quicklist drags must be routed before the stock source-kind switch can reject the mount inventory window"
        );
        assert!(
            bridge.contains("cmp byte ptr [eax + 0x0B4], 0x4"),
            "the early gate must only take over drops onto the quicklist widget kind"
        );
        assert!(
            bridge.contains("cmp word ptr [eax + 0x0B6], 0x9"),
            "the early gate must only take over mount inventory drags"
        );
        assert!(
            bridge.contains("g_quickslot_mount_inventory_early_qset_return"),
            "mount inventory drags should jump into the stock qset call path"
        );
        assert!(
            manifest.contains("[symbols.QuickSlotMountInventoryEarlyDropGate]"),
            "the manifest must resolve the common drop gate before the source-kind switch"
        );
    }

    #[test]
    fn sp_perfection_limited_cards_have_manifest_backed_hooks() {
        let production_source = production_lib_source();
        let manifest = include_str!("../../../manifests/client.toml");

        assert!(
            manifest.contains("[symbols.SpPerfectionLimitedCardAcceptGate]")
                && manifest.contains("resolved_va = 0x006BE8F4"),
            "manifest must resolve the inline SP perfection card whitelist gate"
        );
        assert!(
            manifest.contains("[symbols.SpPerfectionStoneResolver]")
                && manifest.contains("resolved_va = 0x006BE780"),
            "manifest must resolve the SP perfection stone resolver entry"
        );
        assert!(
            production_source.contains("install_sp_perfection_limited_card_accept")
                && production_source.contains("install_sp_perfection_limited_stone_resolver"),
            "SDK must install both SP perfection hooks"
        );
    }

    #[test]
    fn sp_perfection_limited_card_accept_hook_allows_starter_limited_vnums() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            bridge.contains("arcane_sp_perfection_limited_card_accept_hook"),
            "bridge must hook the stock SP perfection card whitelist"
        );
        assert!(
            bridge.contains("cmp edx, 0x7537") && bridge.contains("cmp edx, 0x753E"),
            "limited starter SP vnums 30007..30014 must be accepted by the whitelist hook"
        );
        assert!(
            bridge.contains("g_sp_perfection_limited_card_accept_accept")
                && bridge.contains("target + 0x80"),
            "accepted limited cards must jump to the stock valid-card path"
        );
    }

    #[test]
    fn sp_perfection_limited_stone_resolver_maps_limited_cards_to_official_stones() {
        let bridge = include_str!("../native/bridge.c");

        assert!(
            bridge.contains("arcane_sp_perfection_limited_stone_resolver_hook"),
            "bridge must hook the stock SP perfection stone resolver"
        );
        for token in [
            "0x7537", "0x7538", "0x7539", "0x753A", "0x753B", "0x753C", "0x753D", "0x753E",
            "0x9D2", "0x9D3", "0x9D4", "0x9D5",
        ] {
            assert!(
                bridge.contains(token),
                "limited SP stone resolver bridge is missing {token}"
            );
        }
    }

    #[test]
    fn holy_style_ftpt_packet_decodes_current_and_dynamic_max() {
        assert_eq!(
            decode_holy_style_ftpt_packet("ftpt 2 150 3000"),
            Some((150, 3000))
        );
    }

    #[test]
    fn holy_style_ftpt_packet_defaults_missing_max_to_stock_100() {
        assert_eq!(decode_holy_style_ftpt_packet("ftpt 2 45"), Some((45, 100)));
    }

    #[test]
    fn holy_style_ftpt_packet_ignores_other_packets() {
        assert_eq!(decode_holy_style_ftpt_packet("ftpt 3 150 3000"), None);
        assert_eq!(decode_holy_style_ftpt_packet("c_map 1 2 3"), None);
    }

    #[test]
    fn holy_style_ftpt_static_suffix_patch_uses_packet_max() {
        let patch = build_ftpt_static_max_suffix_patch(3000).expect("3000 fits static suffix slot");

        assert_eq!(&patch[..4], &(-1i32).to_le_bytes());
        assert_eq!(&patch[4..8], &(5i32).to_le_bytes());
        assert_eq!(&patch[8..14], b"/3000\0");
        assert!(patch[14..].iter().all(|byte| *byte == 0));
    }

    #[test]
    fn holy_style_ftpt_static_suffix_patch_rejects_values_without_nul_space() {
        assert!(build_ftpt_static_max_suffix_patch(10_000_000).is_none());
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_capture_nscli_list(list: *mut c_void) {
    HOST.capture_nscli_list(list);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_handle_key_bind(key_code: u16, modifier: u8) -> i32 {
    if HOST.handle_key_bind(key_code, modifier) {
        1
    } else {
        0
    }
}

#[cfg(test)]
fn quickslot_inventory_type_uses_qset_path(inventory_type: u16) -> bool {
    matches!(inventory_type, 1 | 2 | 9)
}

fn store_delphi_ansi_text(storage: &mut Vec<u8>, text: &str) -> *const c_char {
    store_delphi_string_bytes(storage, text.as_bytes())
}

fn store_delphi_string_bytes(storage: &mut Vec<u8>, bytes: &[u8]) -> *const c_char {
    let byte_length = bytes.len() as u32;
    storage.clear();
    storage.reserve(size_of::<u32>() + bytes.len() + 1);
    storage.extend_from_slice(&byte_length.to_le_bytes());
    storage.extend_from_slice(bytes);
    storage.push(0);
    unsafe { storage.as_ptr().add(size_of::<u32>()) as *const c_char }
}

fn role_lookup_candidates(raw_role: u16) -> [u16; 4] {
    [
        raw_role,
        raw_role & !0x0004,
        raw_role & !0x0001,
        raw_role & !0x0005,
    ]
}

fn resolve_role_color(raw_role: u16) -> Option<(u16, u32)> {
    let snapshot = ROLE_DISPLAY_RUNTIME.snapshot()?;
    for candidate in role_lookup_candidates(raw_role) {
        if let Some(color) = snapshot.color_overrides.get(&candidate) {
            return Some((candidate, *color));
        }
    }
    None
}

fn resolve_role_prefix(raw_role: u16) -> Option<(u16, &'static [u16])> {
    let snapshot = ROLE_DISPLAY_RUNTIME.snapshot()?;
    for candidate in role_lookup_candidates(raw_role) {
        if let Some(prefix) = snapshot.prefix_overrides.get(&candidate) {
            return Some((candidate, prefix.as_ref()));
        }
    }
    None
}

fn read_player_name_wide_into<'a>(player_object: u32, wide: &'a mut [u16]) -> Option<&'a [u16]> {
    let mut name_ptr: *const i8 = std::ptr::null();
    let mut byte_length = 0i32;
    let ok =
        unsafe { arcane_try_read_player_name_ansi(player_object, &mut name_ptr, &mut byte_length) };
    if ok == 0 || name_ptr.is_null() || byte_length <= 0 {
        return None;
    }

    let required = unsafe {
        MultiByteToWideChar(
            CP_ACP,
            0,
            name_ptr as *const u8,
            byte_length,
            std::ptr::null_mut(),
            0,
        )
    };
    if required <= 0 {
        return None;
    }
    let required = required as usize;
    if required > wide.len() {
        return None;
    }

    let written = unsafe {
        MultiByteToWideChar(
            CP_ACP,
            0,
            name_ptr as *const u8,
            byte_length,
            wide.as_mut_ptr(),
            required as i32,
        )
    };
    if written != required as i32 {
        return None;
    }

    Some(&wide[..required])
}

fn read_nameplate_layout(layout_pointer: u32) -> Option<NameplateLayout> {
    let mut layout = NameplateLayout::default();
    let ok = unsafe {
        arcane_try_read_nameplate_layout(
            layout_pointer,
            &mut layout.width,
            &mut layout.height,
            &mut layout.top,
        )
    };
    if ok == 0 || layout.width == 0 || layout.height == 0 {
        return None;
    }
    Some(layout)
}

fn try_get_visible_reputation_icon_renderer(
    exe_base: usize,
    renderer_slot_offset: u32,
) -> Option<LoadedIconRenderer> {
    let mut icon_object: *mut c_void = std::ptr::null_mut();
    let mut image_id_slot: *mut u16 = std::ptr::null_mut();
    let ok = unsafe {
        arcane_try_get_visible_reputation_icon_renderer(
            exe_base as u32,
            renderer_slot_offset,
            &mut icon_object,
            &mut image_id_slot,
        )
    };
    if ok == 0 || icon_object.is_null() || image_id_slot.is_null() {
        return None;
    }

    Some(LoadedIconRenderer {
        icon_object: icon_object as usize,
        image_id_slot: image_id_slot as usize,
    })
}

fn try_get_visible_role_icon_renderer(exe_base: usize) -> Option<LoadedIconRenderer> {
    let mut icon_object: *mut c_void = std::ptr::null_mut();
    let mut image_id_slot: *mut u16 = std::ptr::null_mut();
    let ok = unsafe {
        arcane_try_get_visible_role_icon_renderer(
            exe_base as u32,
            &mut icon_object,
            &mut image_id_slot,
        )
    };
    if ok == 0 || icon_object.is_null() || image_id_slot.is_null() {
        return None;
    }

    Some(LoadedIconRenderer {
        icon_object: icon_object as usize,
        image_id_slot: image_id_slot as usize,
    })
}

fn try_read_reputation_icon_tint(exe_base: usize) -> Option<u32> {
    let mut icon_tint = 0u32;
    let ok = unsafe { arcane_try_read_reputation_icon_tint(exe_base as u32, &mut icon_tint) };
    if ok == 0 || icon_tint == 0 {
        return None;
    }
    Some(icon_tint)
}

fn read_motion_entry_id_from_dispatch_record(
    client: &VerifiedClient,
    record_address: usize,
) -> Option<i32> {
    if record_address == 0 {
        return None;
    }

    let wrapper = client
        .try_read_value::<usize>(record_address + MOTION_DISPATCH_RECORD_WRAPPER_PTR_OFFSET)
        .unwrap_or_default();
    if wrapper == 0 {
        return None;
    }

    let wrapper_kind = client
        .try_read_value::<u8>(wrapper + MOTION_DISPATCH_WRAPPER_KIND_OFFSET)
        .unwrap_or_default();
    if !(1..=5).contains(&wrapper_kind) {
        return None;
    }

    let skill_data = client
        .try_read_value::<usize>(wrapper + MOTION_DISPATCH_WRAPPER_SKILL_DATA_OFFSET)
        .unwrap_or_default();
    if skill_data == 0 {
        return None;
    }

    client
        .try_read_value::<i32>(skill_data)
        .filter(|entry_id| *entry_id > 0)
}

fn read_motion_entry_id_from_record(client: &VerifiedClient, record_address: usize) -> Option<i32> {
    if record_address == 0 {
        return None;
    }

    let raw_item_entry_id = client
        .try_read_value::<i16>(record_address + MOTION_ITEM_ENTRY_ID_OFFSET)
        .map(i32::from)
        .filter(|entry_id| *entry_id > 0);

    let runtime_state = client
        .try_read_value::<usize>(record_address)
        .unwrap_or_default();
    let raw_state_entry_id = if runtime_state != 0 {
        client
            .try_read_value::<i16>(runtime_state + MOTION_STATE_ENTRY_ID_OFFSET)
            .map(i32::from)
            .filter(|entry_id| *entry_id > 0)
    } else {
        None
    };

    let skill_entry_id = if runtime_state != 0 {
        let skill_data = client
            .try_read_value::<usize>(runtime_state + MOTION_RUNTIME_STATE_SKILL_DATA_OFFSET)
            .unwrap_or_default();
        if skill_data != 0 {
            client
                .try_read_value::<i32>(skill_data)
                .filter(|entry_id| *entry_id > 0)
        } else {
            None
        }
    } else {
        None
    };

    raw_item_entry_id.or(raw_state_entry_id).or(skill_entry_id)
}

fn read_motion_entry_id(item_wrapper: *mut c_void) -> Option<i32> {
    let snapshot = MOTION_RUNTIME.snapshot()?;
    let client = snapshot.verified_client.as_ref();
    let item_wrapper = item_wrapper as usize;
    read_motion_entry_id_from_dispatch_record(client, item_wrapper)
        .or_else(|| read_motion_entry_id_from_record(client, item_wrapper))
        .or_else(|| read_motion_entry_id_from_record(client, item_wrapper + 0xB0))
}

fn read_motion_skill_event_entry_id(skill_struct: *mut c_void) -> Option<i32> {
    if skill_struct.is_null() {
        return None;
    }

    Some(unsafe { std::ptr::read_unaligned(skill_struct as *const i32) })
}

fn native_battle_pass_mission_select_id(row: &NativeBattlePassMissionRow) -> i16 {
    unsafe { std::ptr::addr_of!(row.mission_select_id).read_unaligned() }
}

fn native_battle_pass_current_value(row: &NativeBattlePassMissionRow) -> i32 {
    unsafe { std::ptr::addr_of!(row.current_value).read_unaligned() }
}

fn battle_pass_display_current_value(mission: &BattlePassStateMissionRow) -> i32 {
    if mission.current_value < 0 {
        mission.target_value.max(0)
    } else {
        mission.current_value
    }
}

fn find_battle_pass_state_mission<'a>(
    missions: &'a [BattlePassStateMissionRow],
    native_mission_select_id: i16,
    _native_current_value: i32,
) -> Option<&'a BattlePassStateMissionRow> {
    missions
        .iter()
        .find(|mission| mission.mission_select_id == native_mission_select_id)
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_apply_battle_pass_row(
    widget_address: usize,
    row: *mut c_void,
    row_index: usize,
) {
    if widget_address == 0 || row.is_null() || row_index >= BATTLE_PASS_VISIBLE_ROW_COUNT {
        return;
    }

    let community_mode = false;
    let assign_addr = BATTLE_PASS_RUNTIME.assign_addr.load(Ordering::Relaxed);
    if assign_addr == 0 {
        return;
    }

    let native_row = unsafe { &*(row as *const NativeBattlePassMissionRow) };
    let mission_select_id = native_battle_pass_mission_select_id(native_row);
    let current_value = native_battle_pass_current_value(native_row);

    let description_widget_slot =
        widget_address + BATTLE_PASS_DESCRIPTION_LABEL_OFFSET + row_index * size_of::<usize>();
    let description_widget =
        unsafe { std::ptr::read_unaligned(description_widget_slot as *const usize) };
    if description_widget == 0 {
        return;
    }
    let progress_widget_slot =
        widget_address + BATTLE_PASS_PROGRESS_LABEL_OFFSET + row_index * size_of::<usize>();
    let progress_widget = unsafe { std::ptr::read_unaligned(progress_widget_slot as *const usize) };

    let Some(catalog) = BATTLE_PASS_RUNTIME.catalog() else {
        return;
    };
    let Some(state) = BATTLE_PASS_RUNTIME.state() else {
        return;
    };
    let snapshot = state.snapshot();
    let Some(mission) =
        find_battle_pass_state_mission(&snapshot.missions, mission_select_id, current_value)
    else {
        return;
    };
    let fields = BattlePassRenderFields::from_state_mission(mission);
    let remaining_minutes = if fields.raw_status_value > 0 {
        Some(fields.raw_status_value)
    } else {
        snapshot
            .mission_panel
            .header_u0_minutes
            .filter(|minutes| *minutes > 0)
    };

    let cache = BATTLE_PASS_RUNTIME.row_caches.row_mut(row_index);
    if !cache.valid || !cache.key.matches(&fields, community_mode) {
        cache.key.update(&fields, community_mode);
        if !catalog.render_description_fields_with_select_into(
            fields.mission_select_id,
            fields.mission_type,
            fields.mission_group,
            fields.current_value,
            fields.target_value,
            fields.param_value,
            fields.raw_status_value,
            fields.param_text,
            &mut cache.description,
        ) {
            cache.valid = false;
            return;
        }

        if cache.description.is_empty() {
            cache.valid = false;
            return;
        }
        cache.progress =
            battle_pass_progress_text(fields.current_value, fields.target_value, remaining_minutes);
        let _ = store_delphi_ansi_text(&mut cache.delphi_text, &cache.description);
        let _ = store_delphi_ansi_text(&mut cache.progress_delphi_text, &cache.progress);
        cache.valid = true;
    }

    let delphi_text = unsafe { cache.delphi_text.as_ptr().add(size_of::<u32>()) as *const c_char };
    let destination = description_widget + BATTLE_PASS_DESCRIPTION_TEXT_FIELD_OFFSET;
    unsafe {
        let _ =
            arcane_native_assign_ansi_string(assign_addr as *mut c_void, destination, delphi_text);
    }
    if progress_widget != 0 && !cache.progress_delphi_text.is_empty() {
        let progress_delphi_text =
            unsafe { cache.progress_delphi_text.as_ptr().add(size_of::<u32>()) as *const c_char };
        let progress_destination = progress_widget + BATTLE_PASS_DESCRIPTION_TEXT_FIELD_OFFSET;
        unsafe {
            let _ = arcane_native_assign_ansi_string(
                assign_addr as *mut c_void,
                progress_destination,
                progress_delphi_text,
            );
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_apply_role_name_override(frame_base: u32, player_object: u32) {
    if frame_base == 0 || player_object == 0 {
        return;
    }

    // Only player entities have a role at +0x20C. The hooked nameplate draw runs for every
    // visual entity (players, NPCs, monsters); for a monster the +0x20C bytes are unrelated and
    // occasionally match a configured role, which previously made us rebuild its name from
    // garbage, overwrite the draw BSTR and free the real one -> the mob's name flickered to
    // random words. Bail out for any non-player entity (type byte at +0x04 != 1).
    let entity_type =
        unsafe { *((player_object as usize + ROLE_VISUAL_ENTITY_TYPE_OFFSET) as *const u8) };
    if entity_type != ROLE_VISUAL_ENTITY_PLAYER_TYPE {
        return;
    }

    let raw_role =
        unsafe { *((player_object as usize + ROLE_PLAYER_VISUAL_ROLE_OFFSET) as *const u16) };

    if let Some((_, color)) = resolve_role_color(raw_role) {
        unsafe {
            *((frame_base as isize + ROLE_DRAW_COLOR_LOCAL_OFFSET) as *mut u32) = color;
        }
    }

    let Some((_, prefix)) = resolve_role_prefix(raw_role) else {
        return;
    };
    let mut player_name_buffer = [0u16; 128];
    let Some(player_name) = read_player_name_wide_into(player_object, &mut player_name_buffer)
    else {
        return;
    };
    let display_len = prefix.len() + player_name.len();
    let mut display_text = [0u16; 160];
    if display_len > display_text.len() {
        return;
    }
    display_text[..prefix.len()].copy_from_slice(prefix);
    display_text[prefix.len()..display_len].copy_from_slice(player_name);

    let replacement = unsafe { SysAllocStringLen(display_text.as_ptr(), display_len as u32) };
    if replacement.is_null() {
        return;
    }

    unsafe {
        let text_slot = (frame_base as isize + ROLE_DRAW_TEXT_LOCAL_OFFSET) as *mut BSTR;
        let previous = *text_slot;
        *text_slot = replacement;
        if !previous.is_null() {
            SysFreeString(previous);
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_draw_extra_left_reputation_icon(
    layout_pointer: u32,
    player_object: u32,
    renderer_slot_offset: u32,
) {
    let exe_base = ROLE_DISPLAY_RUNTIME.exe_base();
    if exe_base == 0 {
        return;
    }

    let Some(renderer) = try_get_visible_reputation_icon_renderer(exe_base, renderer_slot_offset)
    else {
        return;
    };

    draw_extra_left_rank_icon(layout_pointer, player_object, exe_base, renderer);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_draw_extra_left_role_icon(layout_pointer: u32, player_object: u32) {
    if player_has_stock_reputation_icon_flags(player_object) {
        return;
    }

    let exe_base = ROLE_DISPLAY_RUNTIME.exe_base();
    if exe_base == 0 {
        return;
    }

    let Some(renderer) = try_get_visible_role_icon_renderer(exe_base) else {
        return;
    };

    draw_extra_left_rank_icon(layout_pointer, player_object, exe_base, renderer);
}

fn draw_extra_left_rank_icon(
    layout_pointer: u32,
    player_object: u32,
    exe_base: usize,
    renderer: LoadedIconRenderer,
) {
    let Some(image_id) = resolve_rank_icon_image_for_player(player_object) else {
        return;
    };

    let Some(layout) = read_nameplate_layout(layout_pointer) else {
        return;
    };

    let Some(icon_tint) = try_read_reputation_icon_tint(exe_base) else {
        return;
    };
    unsafe {
        let _ = arcane_draw_extra_left_nameplate_icon(
            exe_base as u32,
            renderer.icon_object as *mut c_void,
            renderer.image_id_slot as *mut u16,
            icon_tint,
            layout.width,
            layout.height,
            image_id,
            1,
        );
    }
}

fn resolve_rank_icon_image_for_player(player_object: u32) -> Option<u16> {
    if player_object == 0 {
        return None;
    }

    let entity_type =
        unsafe { *((player_object as usize + ROLE_VISUAL_ENTITY_TYPE_OFFSET) as *const u8) };
    if entity_type != ROLE_VISUAL_ENTITY_PLAYER_TYPE {
        return None;
    }

    let character_id =
        unsafe { *((player_object as usize + ROLE_PLAYER_VISUAL_ID_OFFSET) as *const i32) };
    ROLE_DISPLAY_RUNTIME.rank_icon(character_id).or_else(|| {
        let fallback = ROLE_DISPLAY_RUNTIME.ark_image_id();
        (fallback > 0 && fallback <= i32::from(u16::MAX)).then_some(fallback as u16)
    })
}

fn player_has_stock_reputation_icon_flags(player_object: u32) -> bool {
    if player_object == 0 {
        return false;
    }

    (0..ROLE_PLAYER_VISUAL_REPUTATION_FLAGS_LEN).any(|offset| unsafe {
        *((player_object as usize + ROLE_PLAYER_VISUAL_REPUTATION_FLAGS_OFFSET + offset)
            as *const u8)
            != 0
    })
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_set_role_ark_image_id(image_id: u16) {
    ROLE_DISPLAY_RUNTIME
        .ark_image_id
        .store(i32::from(image_id), Ordering::Relaxed);
    log::info!("Ark icon image id set to {image_id}");
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_clear_role_ark_image_id() {
    ROLE_DISPLAY_RUNTIME
        .ark_image_id
        .store(-1, Ordering::Relaxed);
    log::info!("Ark icon image id cleared");
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_resolve_wing_pre_override(
    wing: *mut c_void,
    _owner: *mut c_void,
    style_id: i32,
    level: i32,
) -> i32 {
    if wing.is_null() {
        return i32::MIN;
    }

    let Some(catalog) = WING_DISPLAY_RUNTIME.catalog() else {
        return i32::MIN;
    };
    catalog.resolve_pre(style_id, level).unwrap_or(i32::MIN)
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_resolve_wing_override(wing: *mut c_void, owner: *mut c_void) -> i32 {
    if wing.is_null() || !wing_override_owner_is_player(owner) {
        return i32::MIN;
    }

    let Some(catalog) = WING_DISPLAY_RUNTIME.catalog() else {
        return i32::MIN;
    };
    let raw_wing_id = unsafe { *((wing as usize + 0x10) as *const i32) };
    catalog.resolve(raw_wing_id).unwrap_or(i32::MIN)
}

fn wing_override_owner_is_player(owner: *mut c_void) -> bool {
    if owner.is_null() {
        return false;
    }

    let entity_type = unsafe { *((owner as usize + ROLE_VISUAL_ENTITY_TYPE_OFFSET) as *const u8) };
    entity_type == ROLE_VISUAL_ENTITY_PLAYER_TYPE
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_handle_motion_dispatch_from_ptr(item_wrapper: *mut c_void) -> i32 {
    let Some(entry_id) = read_motion_entry_id(item_wrapper) else {
        return 0;
    };

    let Some(snapshot) = MOTION_RUNTIME.snapshot() else {
        return 0;
    };
    let motion_client = &snapshot.motion_client;
    if !motion_client.has_entry(entry_id) {
        return 0;
    }

    if motion_client.send_entry(entry_id).is_ok() {
        1
    } else {
        0
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_handle_motion_skill_event_from_ptr(skill_struct: *mut c_void) -> i32 {
    let Some(entry_id) = read_motion_skill_event_entry_id(skill_struct) else {
        return 0;
    };

    let Some(snapshot) = MOTION_RUNTIME.snapshot() else {
        return 0;
    };
    let motion_client = &snapshot.motion_client;
    if !motion_client.has_entry(entry_id) {
        return 0;
    }

    if motion_client.send_entry(entry_id).is_ok() {
        1
    } else {
        0
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_post_create_standard_info_widget(widget: *mut c_void) {
    let widget = widget as usize;
    if widget != 0 {
        PENDING_STANDARD_INFO_WIDGET.store(widget, Ordering::Release);
        log::debug!(
            "Standard info widget created at 0x{widget:X}; queued deferred resize mutation"
        );
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_run_main_thread(module_handle: *mut c_void) -> u32 {
    let module_handle = module_handle as usize;

    if let Ok(module_dir) = module_directory(module_handle) {
        bootstrap_log!(
            &module_dir.join("arcane-sdk.bootstrap.log"),
            "arcane_run_main_thread: entered export",
        );
    } else {
        eprintln!("arcane_run_main_thread: entered export (module directory unavailable)");
    }

    match panic::catch_unwind(AssertUnwindSafe(|| HOST.run_main_thread(module_handle))) {
        Ok(code) => code,
        Err(payload) => {
            let panic_message = if let Some(message) = payload.downcast_ref::<&str>() {
                (*message).to_owned()
            } else if let Some(message) = payload.downcast_ref::<String>() {
                message.clone()
            } else {
                "non-string panic payload".to_owned()
            };

            if let Ok(module_dir) = module_directory(module_handle) {
                bootstrap_log!(
                    &module_dir.join("arcane-sdk.bootstrap.log"),
                    &format!("arcane_run_main_thread panic: {panic_message}"),
                );
            }
            eprintln!("arcane_run_main_thread panic: {panic_message}");
            0xE000_0001
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_debug_ping() -> u32 {
    eprintln!("arcane_debug_ping: entered");
    0xA11C_A6E5
}
