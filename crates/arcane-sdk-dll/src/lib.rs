use anyhow::Context;
use arcane_sdk_addons_example::{
    MotionEmoteCatalog, MotionEmoteClient, MotionEmoteDispatcher, install_example_addons,
};
use arcane_sdk_bindings::client::VerifiedClient;
use arcane_sdk_bindings::{
    BattlePassMissionRow, ClientBindings, ClientManifest, ClientPacketGateway, InstalledTrampoline,
    LayoutValidator, LoginLayoutBindings, StandardInfoBindings,
};
use arcane_sdk_features::{
    BattlePassTemplateCatalog, NscliCatalog, PlayerCharacterState, RoleDisplayCatalog,
    WingDisplayCatalog, install_core_features,
};
use arcane_sdk_runtime::{
    KeyBindEvent, LifecycleEvent, PacketDirection, SdkAppBuilder, SdkConfig, SdkEvent,
    SdkRuntimeHandle, SdkRuntimeRunner, logging,
};
use arcane_sdk_security::{InstalledTransportHooks, install_security, install_transport_crypto};
use once_cell::sync::Lazy;
use parking_lot::{Mutex as ParkingMutex, RwLock};
use std::collections::{BTreeMap, BTreeSet, VecDeque};
use std::ffi::{CStr, c_char, c_void};
use std::fs::OpenOptions;
use std::io::Write;
use std::mem::size_of;
use std::panic::{self, AssertUnwindSafe};
use std::path::{Path, PathBuf};
use std::ptr::NonNull;
use std::sync::atomic::{AtomicBool, AtomicI32, AtomicU32, AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::thread;
use std::time::{Duration, Instant};
use windows_sys::Win32::Foundation::{HMODULE, SysAllocStringLen, SysFreeString};
use windows_sys::Win32::Globalization::{CP_ACP, MultiByteToWideChar};
use windows_sys::Win32::System::Diagnostics::Debug::OutputDebugStringA;
use windows_sys::Win32::System::LibraryLoader::GetModuleFileNameW;
use windows_sys::Win32::System::Threading::GetCurrentThreadId;
use windows_sys::Win32::UI::WindowsAndMessaging::{
    CallNextHookEx, MSG, SetWindowsHookExW, UnhookWindowsHookEx, WH_GETMESSAGE, WM_NULL,
    WM_SYSCHAR, WM_SYSDEADCHAR, WM_SYSKEYDOWN, WM_SYSKEYUP,
};
use windows_sys::core::BSTR;

mod stock_splash;

const EMBEDDED_MANIFEST: &str = include_str!("../../../manifests/client.toml");
const BATTLE_PASS_VISIBLE_ROW_COUNT: usize = 9;
const BATTLE_PASS_DESCRIPTION_LABEL_OFFSET: usize = 0x168;
const BATTLE_PASS_DESCRIPTION_TEXT_FIELD_OFFSET: usize = 0x88;
const BATTLE_PASS_ROW_RENDER_HOOK_LEN: u32 = 7;
const PLAYER_NAME_DRAW_HOOK_LEN: u32 = 9;
const ROLE_PLAYER_VISUAL_ROLE_OFFSET: usize = 0x20C;
const ROLE_DRAW_COLOR_LOCAL_OFFSET: isize = -0x10;
const ROLE_DRAW_TEXT_LOCAL_OFFSET: isize = -0x0C;
const ROLE_NO_IMAGE_OVERRIDE: u16 = 0xFFFF;
const MOTION_DISPATCH_RECORD_WRAPPER_PTR_OFFSET: usize = 0x00;
const MOTION_DISPATCH_WRAPPER_SKILL_DATA_OFFSET: usize = 0x08;
const MOTION_DISPATCH_WRAPPER_KIND_OFFSET: usize = 0x10;
const MOTION_RUNTIME_STATE_SKILL_DATA_OFFSET: usize = 0x08;
const MOTION_ITEM_ENTRY_ID_OFFSET: usize = 0x08;
const MOTION_STATE_ENTRY_ID_OFFSET: usize = 0x1E;

static HOST: Lazy<ArcaneHost> = Lazy::new(ArcaneHost::default);
static ROLE_DISPLAY_RUNTIME: Lazy<RoleDisplayRuntimeState> =
    Lazy::new(RoleDisplayRuntimeState::default);
static BATTLE_PASS_RUNTIME: Lazy<BattlePassRuntimeState> =
    Lazy::new(BattlePassRuntimeState::default);
static WINDOW_MESSAGE_FILTER: Lazy<WindowMessageFilterState> =
    Lazy::new(WindowMessageFilterState::default);
static BOOTSTRAP_LOG_TIMERS: Lazy<ParkingMutex<BTreeMap<PathBuf, Instant>>> =
    Lazy::new(|| ParkingMutex::new(BTreeMap::new()));
static CHARACTER_CREATE_TEXT_STORAGE: Lazy<ParkingMutex<Vec<u8>>> =
    Lazy::new(|| ParkingMutex::new(Vec::new()));
static WING_PRE_OVERRIDE_LOG_BUDGET: AtomicU32 = AtomicU32::new(0);
static WING_TAIL_OVERRIDE_LOG_BUDGET: AtomicU32 = AtomicU32::new(0);

#[repr(C)]
struct ArcaneJumpHookHandle {
    _private: [u8; 0],
}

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

#[derive(Default)]
struct RoleDisplayRuntimeState {
    color_overrides: RwLock<BTreeMap<u16, u32>>,
    prefix_overrides: RwLock<BTreeMap<u16, String>>,
    logged_applied_color_roles: ParkingMutex<BTreeSet<u16>>,
    logged_applied_prefix_roles: ParkingMutex<BTreeSet<u16>>,
    logged_extra_reputation_icon_draw: AtomicBool,
    ark_image_id: AtomicI32,
    exe_base: AtomicUsize,
}

impl RoleDisplayRuntimeState {
    fn replace_from_catalog(&self, exe_base: usize, catalog: &RoleDisplayCatalog) {
        *self.color_overrides.write() = catalog.color_overrides.clone();
        *self.prefix_overrides.write() = catalog.prefix_overrides.clone();
        self.logged_applied_color_roles.lock().clear();
        self.logged_applied_prefix_roles.lock().clear();
        self.logged_extra_reputation_icon_draw
            .store(false, Ordering::Relaxed);
        self.ark_image_id.store(-1, Ordering::Relaxed);
        self.exe_base.store(exe_base, Ordering::Relaxed);
    }

    fn clear(&self) {
        self.color_overrides.write().clear();
        self.prefix_overrides.write().clear();
        self.logged_applied_color_roles.lock().clear();
        self.logged_applied_prefix_roles.lock().clear();
        self.logged_extra_reputation_icon_draw
            .store(false, Ordering::Relaxed);
        self.ark_image_id.store(-1, Ordering::Relaxed);
        self.exe_base.store(0, Ordering::Relaxed);
    }

    fn exe_base(&self) -> usize {
        self.exe_base.load(Ordering::Relaxed)
    }

    fn ark_image_id(&self) -> i32 {
        self.ark_image_id.load(Ordering::Relaxed)
    }
}

#[derive(Default)]
struct BattlePassRuntimeState {
    catalog: RwLock<Option<BattlePassTemplateCatalog>>,
    assign_addr: AtomicUsize,
    text_storage: ParkingMutex<Vec<Vec<u8>>>,
    logged_override: AtomicBool,
}

impl BattlePassRuntimeState {
    fn replace_from_catalog(&self, assign_addr: usize, catalog: &BattlePassTemplateCatalog) {
        *self.catalog.write() = Some(catalog.clone());
        self.assign_addr.store(assign_addr, Ordering::Relaxed);
        let mut storage = self.text_storage.lock();
        if storage.len() != BATTLE_PASS_VISIBLE_ROW_COUNT {
            *storage = vec![Vec::new(); BATTLE_PASS_VISIBLE_ROW_COUNT];
        } else {
            for row in storage.iter_mut() {
                row.clear();
            }
        }
        self.logged_override.store(false, Ordering::Relaxed);
    }

    fn clear(&self) {
        *self.catalog.write() = None;
        self.assign_addr.store(0, Ordering::Relaxed);
        self.text_storage.lock().clear();
        self.logged_override.store(false, Ordering::Relaxed);
    }
}

unsafe extern "C" {
    fn arcane_packet_send_hook();
    fn arcane_packet_recv_hook();
    fn arcane_battle_pass_row_render_hook();
    fn arcane_player_name_draw_hook();
    fn arcane_install_nscli_capture_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_key_bind_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_motion_dispatch_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_standard_info_ctor_hook(target: *mut c_void) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_character_create_ctor_hook(
        target: *mut c_void,
    ) -> *mut ArcaneJumpHookHandle;
    fn arcane_install_character_create_update_hook(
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
        out_icon_object: *mut *mut c_void,
        out_image_id_slot: *mut *mut u16,
    ) -> i32;
    fn arcane_try_read_reputation_icon_sheet(exe_base: u32, out_icon_sheet: *mut u32) -> i32;
    fn arcane_draw_extra_left_nameplate_icon(
        exe_base: u32,
        icon_object: *mut c_void,
        image_id_slot: *mut u16,
        icon_sheet: u32,
        layout_width: u16,
        layout_height: u16,
        override_image_id: u16,
        allow_unscaled_fallback: i32,
    ) -> i32;
    fn arcane_remove_jump_hook(handle: *mut ArcaneJumpHookHandle) -> i32;
}

struct InstalledJumpHook {
    handle: NonNull<ArcaneJumpHookHandle>,
}

impl InstalledJumpHook {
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

    unsafe fn install_character_create_ctor(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_character_create_ctor_hook(target) };
        let handle = NonNull::new(handle)
            .with_context(|| format!("failed installing character-create ctor hook at {target:p}"))?;
        Ok(Self { handle })
    }

    unsafe fn install_character_create_update(target: *mut c_void) -> anyhow::Result<Self> {
        let handle = unsafe { arcane_install_character_create_update_hook(target) };
        let handle = NonNull::new(handle).with_context(|| {
            format!("failed installing character-create update hook at {target:p}")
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

struct NativeHooks {
    _transport: Option<InstalledTransportHooks>,
    _packet_send: Option<InstalledTrampoline>,
    _packet_recv: Option<InstalledTrampoline>,
    _battle_pass_render: Option<InstalledTrampoline>,
    _role_name_draw: Option<InstalledTrampoline>,
    _role_reputation_icon_draw: Option<InstalledTrampoline>,
    _nscli_capture: Option<InstalledJumpHook>,
    _key_bind: Option<InstalledJumpHook>,
    _key_bind_release: Option<InstalledJumpHook>,
    _motion_dispatch: Vec<InstalledJumpHook>,
    _standard_info_ctor: Option<InstalledJumpHook>,
    _character_create_ctor: Option<InstalledJumpHook>,
    _character_create_update: Option<InstalledJumpHook>,
    _motion_skill_event: Option<InstalledJumpHook>,
    _custom_emote_dispatch: Option<InstalledJumpHook>,
    _wing_pre_resolve: Option<InstalledJumpHook>,
    _wing_display: Option<InstalledJumpHook>,
    _window_message_filter: Option<WindowMessageFilter>,
}

unsafe impl Send for NativeHooks {}
unsafe impl Sync for NativeHooks {}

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
}

#[derive(Clone)]
struct BootstrapState {
    bootstrap_log_path: PathBuf,
    config: SdkConfig,
    verified_client: Arc<VerifiedClient>,
    standard_info_constructor_patch_applied: bool,
    login_layout_bindings: Option<LoginLayoutBindings>,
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
    free_phase_complete: bool,
    bootstrap: Option<BootstrapState>,
    nscli_catalog: Option<NscliCatalog>,
    native_hooks: Option<NativeHooks>,
    motion_client: Option<MotionEmoteClient>,
    motion_dispatcher: Option<MotionEmoteDispatcher>,
    last_custom_keybind: Option<(u16, u8, Instant)>,
    battle_pass_templates: Option<BattlePassTemplateCatalog>,
    battle_pass_assign_ansi: Option<usize>,
    battle_pass_text_storage: Vec<Vec<u8>>,
    role_display_catalog: Option<RoleDisplayCatalog>,
    wing_display_catalog: Option<WingDisplayCatalog>,
}

#[derive(Default)]
struct WindowMessageFilterState {
    alt_hotkeys: ParkingMutex<BTreeSet<u16>>,
    active_syskey: AtomicU32,
    hook_handle: AtomicUsize,
    hook_thread_id: AtomicU32,
}

struct WindowMessageFilter {
    hook_handle: usize,
}

impl Drop for WindowMessageFilter {
    fn drop(&mut self) {
        WINDOW_MESSAGE_FILTER.alt_hotkeys.lock().clear();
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

unsafe extern "system" fn arcane_thread_message_filter(
    code: i32,
    w_param: usize,
    l_param: isize,
) -> isize {
    if code >= 0 && l_param != 0 {
        let message = unsafe { &mut *(l_param as *mut MSG) };
        match message.message {
            WM_SYSKEYDOWN => {
                let key_code = message.wParam as u16;
                if WINDOW_MESSAGE_FILTER.alt_hotkeys.lock().contains(&key_code) {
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
) -> anyhow::Result<Option<WindowMessageFilter>> {
    let alt_hotkeys = motion_dispatcher
        .map(|dispatcher| {
            dispatcher
                .hotkeys()
                .iter()
                .filter(|binding| (binding.modifier & 0x02) != 0)
                .map(|binding| binding.key_code)
                .collect::<BTreeSet<_>>()
        })
        .unwrap_or_default();

    WINDOW_MESSAGE_FILTER
        .alt_hotkeys
        .lock()
        .clone_from(&alt_hotkeys);
    if alt_hotkeys.is_empty() {
        return Ok(None);
    }

    let thread_id = unsafe { GetCurrentThreadId() };
    anyhow::ensure!(
        thread_id != 0,
        "failed resolving current UI thread for alt-hotkey filter"
    );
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
    }

    fn on_free_nostale_splash(&self) {
        if !self.runtime_enabled() {
            return;
        }
        if let Err(error) = self.complete_free_phase() {
            self.log_phase_error("free phase failed", &error);
            return;
        }
        self.enqueue_or_buffer(QueuedEvent::Lifecycle(LifecycleEvent::FreeNostaleSplash));
    }

    fn forward_packet(&self, direction: PacketDirection, raw: String) {
        self.enqueue_or_buffer(QueuedEvent::Packet(direction, raw));
    }

    fn forward_hook(&self, name: String) {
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

    fn prepare_show_phase(&self) -> anyhow::Result<()> {
        let module_handle = {
            let state = self.state.lock().expect("host mutex poisoned");
            if state.bootstrap.is_some() {
                return Ok(());
            }
            state.module_handle
        };

        anyhow::ensure!(
            module_handle != 0,
            "module handle is null during show phase"
        );

        let module_dir = module_directory(module_handle)?;
        let bootstrap_log_path = module_dir.join("arcane-sdk.bootstrap.log");
        append_bootstrap_log(&bootstrap_log_path, "show phase begin");

        let config_path = module_dir.join("config").join("arcane-sdk.toml");
        append_bootstrap_log(
            &bootstrap_log_path,
            &format!("loading config from {}", config_path.display()),
        );
        let mut config = SdkConfig::load_or_default(&config_path)?;
        config.logging.path = resolve_module_relative_path(&module_dir, &config.logging.path);
        logging::init(&config.logging.path, &config.logging.level)?;
        append_bootstrap_log(
            &bootstrap_log_path,
            &format!("logger initialized at {}", config.logging.path.display()),
        );

        let loaded_manifest = load_manifest(&module_dir, config.client.manifest_path.clone())?;
        config.client.manifest_path = loaded_manifest.path.clone();
        append_bootstrap_log(
            &bootstrap_log_path,
            &format!("manifest source={}", loaded_manifest.source),
        );
        append_bootstrap_log(
            &bootstrap_log_path,
            &format!("target module={}", config.client.expected_executable_name),
        );

        let verified_client = Arc::new(
            ClientBindings::new(loaded_manifest.manifest)
                .verify_loaded_module(Some(&config.client.expected_executable_name))
                .context("client executable does not match the configured manifest")?,
        );
        append_bootstrap_log(
            &bootstrap_log_path,
            &format!(
                "client manifest verified path={} base=0x{:08X}",
                verified_client.executable().path.display(),
                verified_client.executable().base_address,
            ),
        );

        LayoutValidator::new(verified_client.manifest())
            .validate_ported_core_layouts()
            .context("ported layout validation failed")?;

        let login_layout_bindings = (config.features.ui.enabled
            && config.features.ui.login_layout_enabled)
            .then(|| LoginLayoutBindings::new(verified_client.clone()));
        if let Some(bindings) = login_layout_bindings.as_ref() {
            if bindings.patch_character_creation_level_formatter() {
                let message = "show phase character creation level formatter forced to Lv.56";
                append_bootstrap_log(&bootstrap_log_path, message);
                log::info!("{message}");
            } else {
                append_bootstrap_log(
                    &bootstrap_log_path,
                    "show phase character creation level formatter pending manifest symbols",
                );
            }
        }
        if patch_character_creation_default_level_text(verified_client.as_ref()) {
            let message = "show phase character creation default badge text forced to Lv.56";
            append_bootstrap_log(&bootstrap_log_path, message);
            log::info!("{message}");
        } else {
            append_bootstrap_log(
                &bootstrap_log_path,
                "show phase character creation default badge text patch pending manifest symbols",
            );
        }

        let mut standard_info_constructor_patch_applied = false;
        if config.features.ui.enabled && config.features.ui.standard_info_resize_enabled {
            let standard_info = StandardInfoBindings::new(verified_client.clone());
            if standard_info.patch_character_standard_info_constructor_layout() {
                let message = "show phase standard info constructor layout patch prepared";
                append_bootstrap_log(&bootstrap_log_path, message);
                log::info!("{message}");
                standard_info_constructor_patch_applied = true;
            } else {
                append_bootstrap_log(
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

        let bootstrap = BootstrapState {
            bootstrap_log_path: bootstrap_log_path.clone(),
            config,
            verified_client,
            standard_info_constructor_patch_applied,
            login_layout_bindings,
        };

        let mut state = self.state.lock().expect("host mutex poisoned");
        if state.bootstrap.is_none() {
            state.bootstrap = Some(bootstrap);
            state.runtime_handle = Some(handle);
            state.runtime_runner = Some(runner);
        }

        append_bootstrap_log(&bootstrap_log_path, "show phase prepared");
        Ok(())
    }

    fn complete_free_phase(&self) -> anyhow::Result<()> {
        self.prepare_show_phase()?;

        let (
            bootstrap,
            install_packet_hooks,
            nscli_catalog,
            motion_client,
            motion_dispatcher,
            battle_pass_templates,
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
            append_bootstrap_log(&bootstrap.bootstrap_log_path, "free phase begin");

            let widget_handler = bootstrap
                .verified_client
                .resolve_singleton("TLBSWidgetHandler")
                .context("TLBSWidgetHandler singleton is not available during free phase")?;
            let scene_manager = bootstrap
                .verified_client
                .resolve_singleton("TSceneManager")
                .context("TSceneManager singleton is not available during free phase")?;
            let item_data_list = bootstrap
                .verified_client
                .resolve_singleton("TNTCItemDataList")
                .context("TNTCItemDataList singleton is not available during free phase")?;
            append_bootstrap_log(
                &bootstrap.bootstrap_log_path,
                &format!(
                    "free phase verified singletons TLBSWidgetHandler=0x{widget_handler:08X} TSceneManager=0x{scene_manager:08X} TNTCItemDataList=0x{item_data_list:08X}"
                ),
            );

            let runner = state
                .runtime_runner
                .as_ref()
                .context("runtime runner is not prepared")?;
            let install_packet_hooks = should_install_packet_hooks(&bootstrap.config);

            let packet_gateway = if install_packet_hooks {
                let gateway = ClientPacketGateway::from_client(bootstrap.verified_client.as_ref())
                    .context("failed preparing packet gateway")?;
                runner.context().services().insert(gateway.clone());
                Some(gateway)
            } else {
                append_bootstrap_log(
                    &bootstrap.bootstrap_log_path,
                    "packet hooks disabled by configuration",
                );
                None
            };

            let motion_dispatcher = if bootstrap.config.addons.motion_emote.enabled {
                match (
                    packet_gateway.clone(),
                    runner.context().services().get::<PlayerCharacterState>(),
                    runner.context().services().get::<MotionEmoteCatalog>(),
                ) {
                    (Some(packet_gateway), Some(player_state), Some(motion_catalog)) => {
                        let client = MotionEmoteClient::new(
                            packet_gateway,
                            player_state.as_ref().clone(),
                            motion_catalog.definitions(),
                        );
                        let dispatcher =
                            MotionEmoteDispatcher::new(client.clone(), motion_catalog.hotkeys());
                        runner.context().services().insert(client);
                        runner.context().services().insert(dispatcher.clone());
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

            let nscli_catalog = runner
                .context()
                .services()
                .get::<NscliCatalog>()
                .map(|service| service.as_ref().clone());
            let motion_client = runner
                .context()
                .services()
                .get::<MotionEmoteClient>()
                .map(|service| service.as_ref().clone());
            let battle_pass_templates = runner
                .context()
                .services()
                .get::<BattlePassTemplateCatalog>()
                .map(|service| service.as_ref().clone());
            let role_display_catalog = runner
                .context()
                .services()
                .get::<RoleDisplayCatalog>()
                .map(|service| service.as_ref().clone());
            let wing_display_catalog = runner
                .context()
                .services()
                .get::<WingDisplayCatalog>()
                .map(|service| service.as_ref().clone());

            (
                bootstrap,
                install_packet_hooks,
                nscli_catalog,
                motion_client,
                motion_dispatcher,
                battle_pass_templates,
                role_display_catalog,
                wing_display_catalog,
            )
        };

        let mut native_hooks = install_native_hooks(
            bootstrap.verified_client.as_ref(),
            install_packet_hooks,
            nscli_catalog.is_some(),
            motion_dispatcher.is_some(),
            battle_pass_templates
                .as_ref()
                .is_some_and(|catalog| !catalog.templates.is_empty()),
            role_display_catalog.is_some()
                && bootstrap
                    .config
                    .features
                    .character
                    .role_name_override_enabled,
            bootstrap.config.features.ui.enabled
                && bootstrap.config.features.ui.standard_info_resize_enabled,
            bootstrap.config.features.ui.enabled
                && bootstrap.config.features.ui.login_layout_enabled,
            bootstrap.config.features.ui.enabled
                && bootstrap.config.features.ui.login_layout_enabled,
            motion_client.is_some(),
            motion_client.is_some(),
            false,
            wing_display_catalog.is_some()
                && bootstrap.config.features.character.wing_override_enabled,
        )?;
        native_hooks._window_message_filter =
            match install_window_message_filter(motion_dispatcher.as_ref()) {
                Ok(filter) => filter,
                Err(error) => {
                    log::warn!("Main window alt-hotkey filter unavailable: {error:#}");
                    None
                }
            };
        append_bootstrap_log(&bootstrap.bootstrap_log_path, "native hooks installed");

        if let Some(catalog) = role_display_catalog.as_ref() {
            ROLE_DISPLAY_RUNTIME
                .replace_from_catalog(bootstrap.verified_client.executable().base_address, catalog);
        } else {
            ROLE_DISPLAY_RUNTIME.clear();
        }
        if let Some(catalog) = nscli_catalog.as_ref() {
            capture_live_nscli_list_if_present(bootstrap.verified_client.as_ref(), catalog);
        }
        if let Some(catalog) = battle_pass_templates
            .as_ref()
            .filter(|catalog| !catalog.templates.is_empty())
        {
            let assign_addr = bootstrap
                .verified_client
                .resolve_symbol("BattlePassAnsiAssign")
                .unwrap_or_default();
            if assign_addr != 0 {
                BATTLE_PASS_RUNTIME.replace_from_catalog(assign_addr, catalog);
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
        state.battle_pass_assign_ansi = bootstrap
            .verified_client
            .resolve_symbol("BattlePassAnsiAssign");
        if state.battle_pass_text_storage.len() != BATTLE_PASS_VISIBLE_ROW_COUNT {
            state.battle_pass_text_storage = vec![Vec::new(); BATTLE_PASS_VISIBLE_ROW_COUNT];
        }
        state.role_display_catalog = role_display_catalog;
        state.wing_display_catalog = wing_display_catalog;
        state.free_phase_complete = true;
        append_bootstrap_log(&bootstrap.bootstrap_log_path, "free phase prepared");
        Ok(())
    }

    fn apply_free_phase_ui_patches(&self, bootstrap: &BootstrapState) {
        if !bootstrap.config.features.ui.enabled {
            return;
        }

        if bootstrap.config.features.ui.login_layout_enabled {
            if let Some(bindings) = bootstrap.login_layout_bindings.as_ref() {
                match bindings.patch_login_server_select_layout() {
                    Some(result) => {
                        let message = format!(
                            "free phase login layout patched widget=0x{:08X} removed={} centered={} dx={} target_center_x={}",
                            result.widget_address,
                            result.removed_count,
                            result.centered_count,
                            result.delta_x,
                            result.target_center_x
                        );
                        append_bootstrap_log(&bootstrap.bootstrap_log_path, &message);
                        log::info!("{message}");
                    }
                    None => {
                        append_bootstrap_log(
                            &bootstrap.bootstrap_log_path,
                            "free phase login layout patch pending target widget",
                        );
                    }
                }

                if let Some(result) = bindings.patch_character_creation_level_text() {
                    if result.patched_count != 0 {
                        let message = format!(
                            "free phase character creation text patched widget=0x{:08X} updated={}",
                            result.widget_address, result.patched_count
                        );
                        append_bootstrap_log(&bootstrap.bootstrap_log_path, &message);
                        log::info!("{message}");
                    }
                }
            }
        }

        if bootstrap.config.features.ui.standard_info_resize_enabled
            && !bootstrap.standard_info_constructor_patch_applied
        {
            let bindings = StandardInfoBindings::new(bootstrap.verified_client.clone());
            if bindings.patch_character_standard_info_constructor_layout() {
                let message = "free phase standard info constructor layout patch prepared";
                append_bootstrap_log(&bootstrap.bootstrap_log_path, message);
                log::info!("{message}");
            } else {
                append_bootstrap_log(
                    &bootstrap.bootstrap_log_path,
                    "free phase standard info constructor layout patch pending manifest symbols",
                );
            }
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
            append_bootstrap_log(&path, &format!("{prefix}: {error:#}"));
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

        let mut pre_runtime_login_layout_logged = false;
        let mut pre_runtime_character_create_logged = false;
        let mut wait_for_free_phase = || -> Option<(PathBuf, SdkRuntimeHandle, SdkRuntimeRunner, VecDeque<QueuedEvent>)> {
            for _ in 0..500 {
                let bootstrap = {
                    let mut state = self.state.lock().expect("host mutex poisoned");
                    if let (Some(bootstrap), true, Some(handle), Some(runner)) = (
                        state.bootstrap.clone(),
                        state.free_phase_complete,
                        state.runtime_handle.clone(),
                        state.runtime_runner.take(),
                    ) {
                        let pending_events = std::mem::take(&mut state.pending_events);
                        state.runtime_started = true;
                        return Some((
                            bootstrap.bootstrap_log_path.clone(),
                            handle,
                            runner,
                            pending_events,
                        ));
                    }
                    state.bootstrap.clone()
                };

                if let Some(bootstrap) = bootstrap.as_ref() {
                    self.apply_pre_runtime_ui_patches(
                        bootstrap,
                        &mut pre_runtime_login_layout_logged,
                        &mut pre_runtime_character_create_logged,
                    );
                }
                thread::sleep(Duration::from_millis(10));
            }
            None
        };

        let (bootstrap_log_path, handle, runner, pending_events) = {
            wait_for_free_phase()
                .context("free phase was not completed before main thread start")?
        };

        append_bootstrap_log(
            &bootstrap_log_path,
            "main thread waiting 50 ms before entering runtime loop",
        );
        thread::sleep(Duration::from_millis(50));

        for event in pending_events {
            let _ = dispatch_event(&handle, event);
        }
        let _ = handle.enqueue_lifecycle(LifecycleEvent::RuntimeStarted);
        let _ = handle.enqueue_lifecycle(LifecycleEvent::RuntimeReady);
        append_bootstrap_log(&bootstrap_log_path, "runtime loop starting");

        let result = runner.run();
        let mut state = self.state.lock().expect("host mutex poisoned");
        state.runtime_started = false;
        state.free_phase_complete = false;
        state.bootstrap = None;
        state.runtime_handle = None;
        state.runtime_runner = None;
        state.nscli_catalog = None;
        state.motion_client = None;
        state.native_hooks = None;
        state.motion_dispatcher = None;
        state.battle_pass_templates = None;
        state.battle_pass_assign_ansi = None;
        state.battle_pass_text_storage.clear();
        state.role_display_catalog = None;
        state.wing_display_catalog = None;
        ROLE_DISPLAY_RUNTIME.clear();
        BATTLE_PASS_RUNTIME.clear();
        append_bootstrap_log(&bootstrap_log_path, "runtime shut down");
        result
    }

    fn apply_pre_runtime_ui_patches(
        &self,
        bootstrap: &BootstrapState,
        login_layout_logged: &mut bool,
        character_create_logged: &mut bool,
    ) {
        if !bootstrap.config.features.ui.enabled
            || !bootstrap.config.features.ui.login_layout_enabled
        {
            return;
        }

        let Some(bindings) = bootstrap.login_layout_bindings.as_ref() else {
            return;
        };

        if let Some(result) = bindings.patch_login_server_select_layout() {
            if !*login_layout_logged {
                append_bootstrap_log(
                    &bootstrap.bootstrap_log_path,
                    &format!(
                        "pre-runtime login layout patched widget=0x{:08X} removed={} centered={} dx={} target_center_x={}",
                        result.widget_address,
                        result.removed_count,
                        result.centered_count,
                        result.delta_x,
                        result.target_center_x
                    ),
                );
                *login_layout_logged = true;
            }
        }

        if let Some(result) = bindings.patch_character_creation_level_text() {
            if result.patched_count != 0 && !*character_create_logged {
                append_bootstrap_log(
                    &bootstrap.bootstrap_log_path,
                    &format!(
                        "pre-runtime character creation text patched widget=0x{:08X} updated={}",
                        result.widget_address, result.patched_count
                    ),
                );
                *character_create_logged = true;
            }
        }
    }

    fn runtime_enabled(&self) -> bool {
        let state = self.state.lock().expect("host mutex poisoned");
        state.runtime_enabled.unwrap_or(true)
    }
}

fn module_directory(module_handle: usize) -> anyhow::Result<PathBuf> {
    let module = module_handle as HMODULE;
    anyhow::ensure!(module != std::ptr::null_mut(), "module handle is null");

    let mut buffer = vec![0u16; 260];
    let len = unsafe { GetModuleFileNameW(module, buffer.as_mut_ptr(), buffer.len() as u32) };
    anyhow::ensure!(len != 0, "GetModuleFileNameW failed for module handle");
    buffer.truncate(len as usize);

    let module_path = PathBuf::from(String::from_utf16_lossy(&buffer));
    let module_dir = module_path
        .parent()
        .map(Path::to_path_buf)
        .context("module path has no parent directory")?;
    Ok(module_dir)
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

fn should_enable_runtime_for_current_process() -> bool {
    let command_line = current_command_line();
    if command_line.is_empty() {
        return true;
    }

    let lower = command_line.to_ascii_lowercase();
    !lower.contains("--type=") && !lower.contains("--utility-sub-type=")
}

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

struct LoadedManifest {
    manifest: ClientManifest,
    path: Option<PathBuf>,
    source: String,
}

fn load_manifest(
    module_dir: &Path,
    configured_path: Option<PathBuf>,
) -> anyhow::Result<LoadedManifest> {
    let configured_path =
        configured_path.map(|path| resolve_module_relative_path(module_dir, &path));
    if let Some(path) = configured_path {
        anyhow::ensure!(
            path.exists(),
            "configured manifest path does not exist: {}",
            path.display()
        );
        return Ok(LoadedManifest {
            manifest: ClientManifest::load(&path)?,
            source: path.display().to_string(),
            path: Some(path),
        });
    }

    let default_path = module_dir.join("manifests").join("client.toml");
    if default_path.exists() {
        return Ok(LoadedManifest {
            manifest: ClientManifest::load(&default_path)?,
            source: default_path.display().to_string(),
            path: Some(default_path),
        });
    }

    Ok(LoadedManifest {
        manifest: ClientManifest::from_toml_str(EMBEDDED_MANIFEST)?,
        source: "<embedded>".to_owned(),
        path: None,
    })
}

fn dispatch_event(handle: &SdkRuntimeHandle, event: QueuedEvent) -> bool {
    match event {
        QueuedEvent::Lifecycle(event) => handle.enqueue_lifecycle(event),
        QueuedEvent::Packet(direction, raw) => handle.enqueue_packet(direction, raw),
        QueuedEvent::Hook(name) => handle.enqueue_event(SdkEvent::HookTriggered { name }),
    }
}

fn install_native_hooks(
    client: &VerifiedClient,
    install_packet_hooks: bool,
    install_nscli_capture: bool,
    install_key_bind: bool,
    install_battle_pass_render: bool,
    install_role_name_draw: bool,
    install_standard_info_ctor: bool,
    install_character_create_ctor: bool,
    install_character_create_update: bool,
    install_motion_dispatch: bool,
    install_motion_skill_event: bool,
    install_custom_emote_dispatch: bool,
    install_wing_display: bool,
) -> anyhow::Result<NativeHooks> {
    let transport = if std::env::var_os("ARCANE_SKIP_TRANSPORT").is_some() {
        None
    } else {
        let send_wrapper = client
            .resolve_symbol("WinsockSend")
            .context("manifest is missing WinsockSend")?;
        let recv_wrapper = client
            .resolve_symbol("WinsockRecv")
            .context("manifest is missing WinsockRecv")?;
        Some(
            install_transport_crypto(send_wrapper, recv_wrapper)
                .context("failed installing Rust transport crypto hooks")?,
        )
    };

    let (packet_send, packet_recv) = if install_packet_hooks {
        let packet_send_target = client
            .resolve_symbol("PacketSend")
            .context("manifest is missing PacketSend")?;
        let packet_recv_target = client
            .resolve_symbol("PacketRecv")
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

    let nscli_capture = if install_nscli_capture {
        let target = client
            .resolve_symbol("NScliDataNOS")
            .context("manifest is missing NScliDataNOS")?;
        Some(
            unsafe { InstalledJumpHook::install_nscli(target as *mut c_void) }
                .context("failed installing NScli capture hook")?,
        )
    } else {
        None
    };

    let (key_bind, key_bind_release) = if install_key_bind {
        let target = client
            .resolve_symbol("KeyBind")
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

    let battle_pass_render = if install_battle_pass_render {
        let target = client
            .resolve_symbol("BattlePassRowRender")
            .context("manifest is missing BattlePassRowRender")?;
        Some(
            unsafe {
                InstalledTrampoline::install(
                    target as *mut c_void,
                    arcane_battle_pass_row_render_hook as *const c_void,
                    BATTLE_PASS_ROW_RENDER_HOOK_LEN,
                    true,
                )
            }
            .context("failed installing battle-pass row render hook")?,
        )
    } else {
        None
    };

    let (role_name_draw, role_reputation_icon_draw) = if install_role_name_draw {
        let target = client
            .resolve_symbol("PlayerNameColorDrawSetup")
            .context("manifest is missing PlayerNameColorDrawSetup")?;
        let role_name_draw = Some(
            unsafe {
                InstalledTrampoline::install(
                    target as *mut c_void,
                    arcane_player_name_draw_hook as *const c_void,
                    PLAYER_NAME_DRAW_HOOK_LEN,
                    true,
                )
            }
            .context("failed installing role name draw hook")?,
        );
        let role_reputation_icon_draw = None;
        log::warn!(
            "Extra reputation icon hook disabled pending live-client revalidation of the renderer/object chain"
        );
        (role_name_draw, role_reputation_icon_draw)
    } else {
        (None, None)
    };

    let motion_dispatch = if install_motion_dispatch {
        const MOTION_DISPATCH_SYMBOLS: &[&str] = &[
            "MotionDispatchCallsite",
            "MotionDispatchCallsite2",
            "MotionDispatchCallsite3",
            "MotionDispatchCallsite4",
            "MotionDispatchCallsite5",
            "MotionDispatchCallsite6",
            "MotionDispatchCallsite7",
            "MotionDispatchCallsite8",
            "MotionDispatchCallsite9",
            "MotionDispatchCallsite10",
        ];

        let mut seen_targets = BTreeSet::new();
        let mut hooks = Vec::new();
        for symbol in MOTION_DISPATCH_SYMBOLS {
            let Some(target) = client.resolve_symbol(symbol) else {
                continue;
            };
            if !seen_targets.insert(target) {
                continue;
            }

            hooks.push(
                unsafe { InstalledJumpHook::install_motion_dispatch(target as *mut c_void) }
                    .with_context(|| {
                        format!(
                            "failed installing motion dispatch hook for {symbol} at 0x{target:08X}"
                        )
                    })?,
            );
        }

        anyhow::ensure!(
            !hooks.is_empty(),
            "manifest is missing MotionDispatchCallsite"
        );
        log::info!("Installed {} motion dispatch hook callsite(s)", hooks.len());
        hooks
    } else {
        Vec::new()
    };

    let standard_info_ctor = if install_standard_info_ctor {
        let target = client
            .resolve_symbol("CharInfoCreateCallsite")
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

    let character_create_ctor = if install_character_create_ctor {
        let target = client
            .resolve_symbol("CharCreateCtorCallsite")
            .context("manifest is missing CharCreateCtorCallsite")?;
        match unsafe { InstalledJumpHook::install_character_create_ctor(target as *mut c_void) } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!(
                    "Character-create ctor hook unavailable at 0x{target:08X}: {error:#}"
                );
                None
            }
        }
    } else {
        None
    };

    let character_create_update = if install_character_create_update {
        let target = client
            .resolve_symbol("CharCreateCardUpdateCallsite")
            .context("manifest is missing CharCreateCardUpdateCallsite")?;
        match unsafe { InstalledJumpHook::install_character_create_update(target as *mut c_void) } {
            Ok(hook) => Some(hook),
            Err(error) => {
                log::warn!("Character-create update hook unavailable at 0x{target:08X}: {error:#}");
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

    let custom_emote_dispatch = if install_custom_emote_dispatch {
        let target = client
            .resolve_symbol("EmoteDispatchSwitch")
            .context("manifest is missing EmoteDispatchSwitch")?;
        Some(
            unsafe { InstalledJumpHook::install_emote_dispatch(target as *mut c_void) }
                .context("failed installing custom emote dispatch hook")?,
        )
    } else {
        None
    };

    let (wing_pre_resolve, wing_display) = if install_wing_display {
        let wing_display_target = client
            .resolve_symbol("WingDisplay")
            .context("manifest is missing WingDisplay")?;
        let wing_display = Some(
            unsafe { InstalledJumpHook::install_wing_display(wing_display_target as *mut c_void) }
                .context("failed installing wing display hook")?,
        );
        let wing_pre_resolve =
            if let Some(wing_pre_resolve_target) = client.resolve_symbol("WingPreResolve") {
                Some(
                    unsafe {
                        InstalledJumpHook::install_wing_pre_resolve(
                            wing_pre_resolve_target as *mut c_void,
                            wing_display_target as *mut c_void,
                        )
                    }
                    .context("failed installing wing pre-resolve hook")?,
                )
            } else {
                None
            };

        (wing_pre_resolve, wing_display)
    } else {
        (None, None)
    };

    Ok(NativeHooks {
        _transport: transport,
        _packet_send: packet_send,
        _packet_recv: packet_recv,
        _battle_pass_render: battle_pass_render,
        _role_name_draw: role_name_draw,
        _role_reputation_icon_draw: role_reputation_icon_draw,
        _nscli_capture: nscli_capture,
        _key_bind: key_bind,
        _key_bind_release: key_bind_release,
        _motion_dispatch: motion_dispatch,
        _standard_info_ctor: standard_info_ctor,
        _character_create_ctor: character_create_ctor,
        _character_create_update: character_create_update,
        _motion_skill_event: motion_skill_event,
        _custom_emote_dispatch: custom_emote_dispatch,
        _wing_pre_resolve: wing_pre_resolve,
        _wing_display: wing_display,
        _window_message_filter: None,
    })
}

fn should_install_packet_hooks(config: &SdkConfig) -> bool {
    config.features.packet.enabled
        || config.features.battle_pass.enabled
        || config.features.raid_list.enabled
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

fn capture_live_nscli_list_if_present(client: &VerifiedClient, catalog: &NscliCatalog) {
    let Some(vtable) = client.resolve_class_vtable("TNTConstStringList") else {
        return;
    };

    for indirection in 1..=3 {
        let Some(location) = client.find_global_for_vtable(vtable, indirection) else {
            continue;
        };
        let Some(instance) = client.follow_indirection_checked(location, indirection) else {
            continue;
        };
        let Some(length) = client.try_read_value::<u32>(instance + size_of::<usize>() + 0x04)
        else {
            continue;
        };
        if !(4..=65_536).contains(&length) {
            continue;
        }

        unsafe { populate_nscli_catalog(catalog, instance as *const RawNscliList) };
        log::info!(
            "Patched live NScli conststring list instance=0x{instance:08X} via indirection depth {}",
            indirection
        );
        return;
    }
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
        let value = unsafe { (*entry).value as *mut c_char };
        if !value.is_null() {
            let _ = unsafe { patch_character_creation_nscli_value(vnum, value) };
        }
        let text = if value.is_null() {
            String::new()
        } else {
            unsafe { CStr::from_ptr(value) }
                .to_string_lossy()
                .into_owned()
        };
        catalog.insert(vnum, text);
    }
}

unsafe fn patch_character_creation_nscli_value(vnum: i32, value: *mut c_char) -> bool {
    const CHARACTER_CREATE_DESCRIPTION_VNUMS: [i32; 4] = [4994, 4996, 4998, 5000];

    if !CHARACTER_CREATE_DESCRIPTION_VNUMS.contains(&vnum) {
        return false;
    }

    let Ok(text) = unsafe { CStr::from_ptr(value) }.to_str() else {
        return false;
    };
    let Some(index) = text.find("%d") else {
        return false;
    };

    unsafe {
        *value.add(index) = b'5' as c_char;
        *value.add(index + 1) = b'6' as c_char;
    }
    true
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
pub extern "C" fn arcane_capture_sent_packet(packet: *const c_char) {
    if let Some(packet) = c_string(packet) {
        HOST.forward_packet(PacketDirection::Sent, packet);
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_capture_recv_packet(packet: *const c_char) {
    if let Some(packet) = c_string(packet) {
        HOST.forward_packet(PacketDirection::Received, packet);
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

fn store_delphi_ansi_text(storage: &mut Vec<u8>, text: &str) -> *const c_char {
    let bytes = text.as_bytes();
    let byte_length = bytes.len() as u32;
    storage.clear();
    storage.reserve(size_of::<u32>() + bytes.len() + 1);
    storage.extend_from_slice(&byte_length.to_le_bytes());
    storage.extend_from_slice(bytes);
    storage.push(0);
    unsafe { storage.as_ptr().add(size_of::<u32>()) as *const c_char }
}

fn patch_character_creation_default_level_text(client: &VerifiedClient) -> bool {
    let Some(assign_addr) = client.resolve_symbol("BattlePassAnsiAssign") else {
        return false;
    };
    let Some(global_slot_location) =
        client.resolve_symbol_location("CharCreateLevelDefaultTextGlobal")
    else {
        return false;
    };
    let Some(destination) = client.try_read_value::<usize>(global_slot_location) else {
        return false;
    };
    if destination == 0 {
        return false;
    }

    let mut storage = CHARACTER_CREATE_TEXT_STORAGE.lock();
    let delphi_text = store_delphi_ansi_text(&mut storage, "Lv.56");
    unsafe {
        arcane_native_assign_ansi_string(assign_addr as *mut c_void, destination, delphi_text) != 0
    }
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
    let overrides = ROLE_DISPLAY_RUNTIME.color_overrides.read();
    for candidate in role_lookup_candidates(raw_role) {
        if let Some(color) = overrides.get(&candidate) {
            return Some((candidate, *color));
        }
    }
    None
}

fn resolve_role_prefix(raw_role: u16) -> Option<(u16, String)> {
    let overrides = ROLE_DISPLAY_RUNTIME.prefix_overrides.read();
    for candidate in role_lookup_candidates(raw_role) {
        if let Some(prefix) = overrides.get(&candidate) {
            return Some((candidate, prefix.clone()));
        }
    }
    None
}

fn read_player_name_wide(player_object: u32) -> Option<Vec<u16>> {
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

    let mut wide = vec![0u16; required as usize];
    let written = unsafe {
        MultiByteToWideChar(
            CP_ACP,
            0,
            name_ptr as *const u8,
            byte_length,
            wide.as_mut_ptr(),
            required,
        )
    };
    if written != required {
        return None;
    }

    Some(wide)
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

fn try_get_visible_reputation_icon_renderer(exe_base: usize) -> Option<LoadedIconRenderer> {
    let mut icon_object: *mut c_void = std::ptr::null_mut();
    let mut image_id_slot: *mut u16 = std::ptr::null_mut();
    let ok = unsafe {
        arcane_try_get_visible_reputation_icon_renderer(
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

fn try_read_reputation_icon_sheet(exe_base: usize) -> Option<u32> {
    let mut icon_sheet = 0u32;
    let ok = unsafe { arcane_try_read_reputation_icon_sheet(exe_base as u32, &mut icon_sheet) };
    if ok == 0 || icon_sheet == 0 {
        return None;
    }
    Some(icon_sheet)
}

fn draw_extra_left_nameplate_icon(
    exe_base: usize,
    renderer: LoadedIconRenderer,
    layout: NameplateLayout,
    override_image_id: Option<u16>,
    allow_unscaled_fallback: bool,
) -> bool {
    let override_image_id = override_image_id.unwrap_or(ROLE_NO_IMAGE_OVERRIDE);
    let ok = unsafe {
        arcane_draw_extra_left_nameplate_icon(
            exe_base as u32,
            renderer.icon_object as *mut c_void,
            renderer.image_id_slot as *mut u16,
            try_read_reputation_icon_sheet(exe_base).unwrap_or_default(),
            layout.width,
            layout.height,
            override_image_id,
            i32::from(allow_unscaled_fallback),
        )
    };
    ok != 0
}

fn log_role_color_override_once(raw_role: u16, matched_role: u16, color: u32) {
    let mut logged = ROLE_DISPLAY_RUNTIME.logged_applied_color_roles.lock();
    if logged.insert(raw_role) {
        log::info!(
            "Role color override rawRole={raw_role} matchedRole={matched_role} new=0x{color:08X}"
        );
    }
}

fn log_role_prefix_override_once(raw_role: u16, matched_role: u16, prefix: &str) {
    let mut logged = ROLE_DISPLAY_RUNTIME.logged_applied_prefix_roles.lock();
    if logged.insert(raw_role) {
        log::info!(
            "Role prefix override rawRole={raw_role} matchedRole={matched_role} prefix={prefix}"
        );
    }
}

fn log_extra_reputation_icon_draw_once(renderer: LoadedIconRenderer, layout: NameplateLayout) {
    if ROLE_DISPLAY_RUNTIME
        .logged_extra_reputation_icon_draw
        .swap(true, Ordering::Relaxed)
    {
        return;
    }

    log::info!(
        "Extra reputation icon draw renderer=0x{:08X} rep-layer width={} height={} top={}",
        renderer.icon_object,
        layout.width,
        layout.height,
        layout.top
    );
}

fn motion_verified_client() -> Option<Arc<VerifiedClient>> {
    let state = HOST.state.lock().expect("host mutex poisoned");
    state
        .bootstrap
        .as_ref()
        .map(|bootstrap| bootstrap.verified_client.clone())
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
    let client = motion_verified_client()?;
    let item_wrapper = item_wrapper as usize;
    read_motion_entry_id_from_dispatch_record(client.as_ref(), item_wrapper)
        .or_else(|| read_motion_entry_id_from_record(client.as_ref(), item_wrapper))
        .or_else(|| read_motion_entry_id_from_record(client.as_ref(), item_wrapper + 0xB0))
}

fn read_motion_skill_event_entry_id(skill_struct: *mut c_void) -> Option<i32> {
    if skill_struct.is_null() {
        return None;
    }

    Some(unsafe { std::ptr::read_unaligned(skill_struct as *const i32) })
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

    let catalog_guard = BATTLE_PASS_RUNTIME.catalog.read();
    let Some(catalog) = catalog_guard.as_ref() else {
        return;
    };
    let assign_addr = BATTLE_PASS_RUNTIME.assign_addr.load(Ordering::Relaxed);
    if assign_addr == 0 {
        return;
    }

    let Some(description) =
        catalog.render_native_description(unsafe { &*(row as *const BattlePassMissionRow) })
    else {
        return;
    };
    if description.is_empty() {
        return;
    }

    let description_widget_slot =
        widget_address + BATTLE_PASS_DESCRIPTION_LABEL_OFFSET + row_index * size_of::<usize>();
    let description_widget =
        unsafe { std::ptr::read_unaligned(description_widget_slot as *const usize) };
    if description_widget == 0 {
        return;
    }

    let mut text_storage = BATTLE_PASS_RUNTIME.text_storage.lock();
    if text_storage.len() != BATTLE_PASS_VISIBLE_ROW_COUNT {
        *text_storage = vec![Vec::new(); BATTLE_PASS_VISIBLE_ROW_COUNT];
    }
    let delphi_text = store_delphi_ansi_text(&mut text_storage[row_index], &description);
    let destination = description_widget + BATTLE_PASS_DESCRIPTION_TEXT_FIELD_OFFSET;
    unsafe {
        let _ =
            arcane_native_assign_ansi_string(assign_addr as *mut c_void, destination, delphi_text);
    }
    if !BATTLE_PASS_RUNTIME
        .logged_override
        .swap(true, Ordering::Relaxed)
    {
        let mission_type = unsafe { (*(row as *const BattlePassMissionRow)).mission_type };
        log::info!(
            "Applied Battle Pass text override for mission type {} on visible row {}",
            mission_type,
            row_index
        );
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_apply_role_name_override(frame_base: u32, player_object: u32) {
    if frame_base == 0 || player_object == 0 {
        return;
    }

    let raw_role =
        unsafe { *((player_object as usize + ROLE_PLAYER_VISUAL_ROLE_OFFSET) as *const u16) };

    if let Some((matched_role, color)) = resolve_role_color(raw_role) {
        unsafe {
            *((frame_base as isize + ROLE_DRAW_COLOR_LOCAL_OFFSET) as *mut u32) = color;
        }
        log_role_color_override_once(raw_role, matched_role, color);
    }

    let Some((matched_role, prefix)) = resolve_role_prefix(raw_role) else {
        return;
    };
    let Some(player_name) = read_player_name_wide(player_object) else {
        return;
    };

    let mut display_text = prefix.encode_utf16().collect::<Vec<_>>();
    display_text.extend_from_slice(&player_name);
    let replacement =
        unsafe { SysAllocStringLen(display_text.as_ptr(), display_text.len() as u32) };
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
    log_role_prefix_override_once(raw_role, matched_role, &prefix);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_draw_extra_left_reputation_icon(layout_pointer: u32, player_object: u32) {
    if layout_pointer == 0 || player_object == 0 {
        return;
    }

    let Some(layout) = read_nameplate_layout(layout_pointer) else {
        return;
    };
    let exe_base = ROLE_DISPLAY_RUNTIME.exe_base();
    if exe_base == 0 {
        return;
    }

    let Some(renderer) = try_get_visible_reputation_icon_renderer(exe_base) else {
        return;
    };

    let ark_image_id = ROLE_DISPLAY_RUNTIME.ark_image_id();
    if ark_image_id > 0 {
        let Some(icon_sheet) = try_read_reputation_icon_sheet(exe_base) else {
            return;
        };
        unsafe {
            let _ = arcane_draw_extra_left_nameplate_icon(
                exe_base as u32,
                renderer.icon_object as *mut c_void,
                renderer.image_id_slot as *mut u16,
                icon_sheet,
                layout.width,
                layout.height,
                ark_image_id as u16,
                0,
            );
        }
        return;
    }

    log_extra_reputation_icon_draw_once(renderer, layout);
    let _ = draw_extra_left_nameplate_icon(exe_base, renderer, layout, None, true);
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
pub extern "C" fn arcane_resolve_wing_pre_override(style_id: i32, level: i32) -> i32 {
    let state = HOST.state.lock().expect("host mutex poisoned");
    let Some(catalog) = state.wing_display_catalog.as_ref() else {
        return i32::MIN;
    };
    let resolved = catalog.resolve_pre(style_id, level).unwrap_or(i32::MIN);
    if resolved != i32::MIN && WING_PRE_OVERRIDE_LOG_BUDGET.fetch_add(1, Ordering::Relaxed) < 12 {
        log::info!("Wing pre-resolve override hit: style={style_id} level={level} -> {resolved}");
    }
    resolved
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_resolve_wing_override(wing: *mut c_void) -> i32 {
    if wing.is_null() {
        return i32::MIN;
    }

    let state = HOST.state.lock().expect("host mutex poisoned");
    let Some(catalog) = state.wing_display_catalog.as_ref() else {
        return i32::MIN;
    };
    let raw_wing_id = unsafe { *((wing as usize + 0x10) as *const i32) };
    let resolved = catalog.resolve(raw_wing_id).unwrap_or(i32::MIN);
    if resolved != i32::MIN && WING_TAIL_OVERRIDE_LOG_BUDGET.fetch_add(1, Ordering::Relaxed) < 12 {
        log::info!("Wing tail override hit: raw={raw_wing_id} -> {resolved}");
    }
    resolved
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_handle_motion_dispatch_from_ptr(item_wrapper: *mut c_void) -> i32 {
    let Some(entry_id) = read_motion_entry_id(item_wrapper) else {
        return 0;
    };

    let motion_client = {
        let state = HOST.state.lock().expect("host mutex poisoned");
        state.motion_client.clone()
    };
    let Some(motion_client) = motion_client else {
        return 0;
    };
    if !motion_client.has_entry(entry_id) {
        return 0;
    }

    match motion_client.send_entry(entry_id) {
        Ok(()) => 1,
        Err(error) => {
            log::warn!("Custom motion dispatch for entry {entry_id} failed: {error:#}");
            0
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_handle_motion_skill_event_from_ptr(skill_struct: *mut c_void) -> i32 {
    let Some(entry_id) = read_motion_skill_event_entry_id(skill_struct) else {
        return 0;
    };

    let motion_client = {
        let state = HOST.state.lock().expect("host mutex poisoned");
        state.motion_client.clone()
    };
    let Some(motion_client) = motion_client else {
        return 0;
    };
    if !motion_client.has_entry(entry_id) {
        return 0;
    }

    match motion_client.send_entry(entry_id) {
        Ok(()) => 1,
        Err(error) => {
            log::warn!("Custom motion skill event for entry {entry_id} failed: {error:#}");
            0
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_post_create_standard_info_widget(widget: *mut c_void) {
    let verified_client = {
        let state = HOST.state.lock().expect("host mutex poisoned");
        state
            .bootstrap
            .as_ref()
            .map(|bootstrap| bootstrap.verified_client.clone())
    };
    let Some(verified_client) = verified_client else {
        return;
    };

    let bindings = StandardInfoBindings::new(verified_client);
    let widget = widget as usize;
    if widget != 0 {
        if let Some(result) = bindings.patch_character_standard_info_widget(widget) {
            log::info!(
                "Standard info widget ctor patched widget=0x{:X} width={}=>{} shifted={} grown={}",
                result.widget_address,
                result.width_before,
                result.width_after,
                result.shifted_widget_count,
                result.grown_widget_count,
            );
            return;
        }
    }

    if let Some(fallback_widget) = bindings.find_widget() {
        if let Some(result) = bindings.patch_character_standard_info_widget(fallback_widget) {
            log::info!(
                "Standard info widget ctor patched via fallback widget=0x{:X} width={}=>{} shifted={} grown={}",
                result.widget_address,
                result.width_before,
                result.width_after,
                result.shifted_widget_count,
                result.grown_widget_count,
            );
        }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_post_update_character_create_widget(widget: *mut c_void) {
    let verified_client = {
        let state = HOST.state.lock().expect("host mutex poisoned");
        state
            .bootstrap
            .as_ref()
            .map(|bootstrap| bootstrap.verified_client.clone())
    };
    let Some(verified_client) = verified_client else {
        return;
    };

    let widget = widget as usize;
    if widget == 0 {
        return;
    }

    let bindings = LoginLayoutBindings::new(verified_client);
    let _ = bindings.patch_character_creation_widget(widget);
}

#[unsafe(no_mangle)]
pub extern "C" fn arcane_run_main_thread(module_handle: *mut c_void) -> u32 {
    let module_handle = module_handle as usize;

    if let Ok(module_dir) = module_directory(module_handle) {
        append_bootstrap_log(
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
                append_bootstrap_log(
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
