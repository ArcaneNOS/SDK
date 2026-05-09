use arcane_sdk_bindings::{
    ItemBuffSlotLimitBindings, LoginLayoutBindings, LoginLayoutPatchResult, StandardInfoBindings,
    StandardInfoPatchResult, UpgradeGuriBarTimingBindings, VerifiedClient,
};
use arcane_sdk_runtime::{
    DiscordFeatureConfig, GameContext, UiFeatureConfig,
    feature::{Feature, FeatureInitContext, HookRegistrationContext, LifecycleEvent, SdkEvent},
    scheduler::ScheduledWork,
};
use parking_lot::RwLock;
use std::collections::BTreeMap;
use std::sync::Arc;
use std::time::Duration;
use zeroize::Zeroize;

const CONNECTION_REFRESH_KEY: &str = "connection.refresh";
const CHARACTER_REFRESH_KEY: &str = "character.refresh";
const MAP_REFRESH_KEY: &str = "map.refresh";
const LOGIN_LAYOUT_PATCH_KEY: &str = "ui.login_layout.patch";
const STANDARD_INFO_PATCH_KEY: &str = "ui.standard_info.patch";
const UPGRADE_GURI_BAR_TIMING_PATCH_KEY: &str = "ui.upgrade_guri_bar_timing.patch";
const EMBEDDED_ROLE_COLOR_CONFIG: &[u8] =
    include_bytes!(concat!(env!("OUT_DIR"), "/embedded_role_color_config.bin"));
const EMBEDDED_WING_CONFIG: &[u8] =
    include_bytes!(concat!(env!("OUT_DIR"), "/embedded_wing_config.bin"));
const SINGLETON_TPLAYER_OBJ_MANAGER: &[u8] = &[
    0xC2, 0xB9, 0xA0, 0x4E, 0x7B, 0x00, 0x0A, 0x14, 0xDC, 0xFB, 0xB9, 0xB6, 0x44, 0x6C, 0x07, 0x26,
    0xD4,
];
const SYMBOL_SERV_CHAN: &[u8] = &[0xC5, 0x8C, 0xBE, 0x59, 0x41, 0x0D, 0x19, 0x35];
const SYMBOL_COLOR_FOG: &[u8] = &[0xD5, 0x86, 0xA0, 0x40, 0x70, 0x23, 0x17, 0x3C];
const SYMBOL_COLOR_OBJECT: &[u8] = &[
    0xD5, 0x86, 0xA0, 0x40, 0x70, 0x2A, 0x1A, 0x31, 0xDB, 0xF2, 0x80,
];

fn character_refresh_interval() -> Duration {
    Duration::from_millis(500)
}

fn connection_refresh_interval() -> Duration {
    Duration::from_millis(500)
}

fn map_refresh_interval() -> Duration {
    Duration::from_millis(1_000)
}

fn login_layout_patch_interval() -> Duration {
    Duration::from_millis(10)
}

fn standard_info_patch_interval() -> Duration {
    Duration::from_millis(16)
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct RoleDisplayCatalog {
    pub source: Option<String>,
    pub color_overrides: BTreeMap<u16, u32>,
    pub prefix_overrides: BTreeMap<u16, String>,
}

impl RoleDisplayCatalog {
    pub fn load_default() -> Self {
        let mut embedded = decode_embedded_config_text(EMBEDDED_ROLE_COLOR_CONFIG);
        let mut catalog = Self::parse_ini(&embedded);
        embedded.zeroize();
        catalog.source = Some("<embedded>".to_owned());
        catalog
    }

    pub fn parse_ini(input: &str) -> Self {
        let mut catalog = Self::default();
        let mut role_aliases = BTreeMap::new();
        let mut pending_colors = Vec::new();
        let mut pending_prefixes = Vec::new();
        let mut section = String::new();

        for line in input.lines() {
            let mut trimmed = line.trim().to_owned();
            if trimmed.is_empty() || trimmed.starts_with(';') || trimmed.starts_with('#') {
                continue;
            }

            if trimmed.starts_with('[') && trimmed.ends_with(']') {
                trimmed.pop();
                section = trimmed[1..].trim().to_ascii_lowercase();
                continue;
            }

            let Some((key, value)) = trimmed.split_once('=') else {
                continue;
            };
            let key = key.trim().to_ascii_lowercase();
            let value = value
                .split_once(';')
                .map(|(before, _)| before)
                .unwrap_or(value)
                .trim()
                .to_owned();
            if key.is_empty() || value.is_empty() {
                continue;
            }

            match section.as_str() {
                "roleids" => {
                    if let Some(role_id) = parse_role_value(&value) {
                        role_aliases.insert(key, role_id);
                    }
                }
                "rolecolors" => pending_colors.push((key, value)),
                "roleprefixes" => pending_prefixes.push((key, value)),
                _ => {}
            }
        }

        for (role_token, color_token) in pending_colors {
            let Some(role_id) = resolve_role_token(&role_token, &role_aliases) else {
                continue;
            };
            let Some(color) = parse_color_token(&color_token) else {
                continue;
            };
            catalog.color_overrides.insert(role_id, color);
        }

        for (role_token, prefix) in pending_prefixes {
            let Some(role_id) = resolve_role_token(&role_token, &role_aliases) else {
                continue;
            };
            catalog.prefix_overrides.insert(role_id, prefix);
        }

        if catalog.color_overrides.is_empty() {
            apply_default_role_colors(&mut catalog.color_overrides);
        }

        catalog
    }

    pub fn resolve_color(&self, raw_role: u16) -> Option<(u16, u32)> {
        resolve_role_override(&self.color_overrides, raw_role)
    }

    pub fn resolve_prefix(&self, raw_role: u16) -> Option<(u16, String)> {
        resolve_role_override(&self.prefix_overrides, raw_role)
    }
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct WingDisplayCatalog {
    pub source: Option<String>,
    pub raw_overrides_by_raw_id: BTreeMap<i32, i32>,
    pub style_level_overrides: BTreeMap<i32, BTreeMap<i32, i32>>,
}

impl WingDisplayCatalog {
    pub fn load_default() -> Self {
        let source = "<embedded>".to_owned();
        let mut embedded = decode_embedded_config_text(EMBEDDED_WING_CONFIG);
        let document = arcane_sdk_runtime::IniDocument::parse(&embedded);
        embedded.zeroize();

        let mut catalog = Self {
            source: Some(source),
            ..Self::default()
        };
        let mut style_aliases = default_wing_style_aliases();

        if let Some(section) = document.section("wingoverrides") {
            for (raw_id, desired_id) in section {
                let Ok(raw_id) = raw_id.parse::<i32>() else {
                    continue;
                };
                let Ok(desired_id) = desired_id.parse::<i32>() else {
                    continue;
                };
                catalog.raw_overrides_by_raw_id.insert(raw_id, desired_id);
            }
        }

        if let Some(section) = document.section("styleids") {
            for (alias, style_id) in section {
                let Ok(style_id) = style_id.parse::<i32>() else {
                    continue;
                };
                style_aliases.insert(alias.trim().to_ascii_lowercase(), style_id);
            }
        }

        if let Some(section) = document.section("additionalwings") {
            for (style_and_level, desired_id) in section {
                let Some((style_token, level_token)) = split_style_level_key(style_and_level)
                else {
                    continue;
                };
                let Some(style_id) = resolve_wing_style_token(style_token, &style_aliases) else {
                    continue;
                };
                let Ok(level) = level_token.parse::<i32>() else {
                    continue;
                };
                let Ok(desired_id) = desired_id.parse::<i32>() else {
                    continue;
                };
                catalog
                    .style_level_overrides
                    .entry(style_id)
                    .or_default()
                    .insert(level, desired_id);
            }
        }

        catalog
    }

    pub fn resolve(&self, raw_wing_id: i32) -> Option<i32> {
        self.raw_overrides_by_raw_id.get(&raw_wing_id).copied()
    }

    pub fn resolve_pre(&self, style_id: i32, level: i32) -> Option<i32> {
        self.style_level_overrides
            .get(&style_id)
            .and_then(|levels| levels.get(&level))
            .copied()
    }

    pub fn style_override_count(&self) -> usize {
        self.style_level_overrides.values().map(BTreeMap::len).sum()
    }
}

fn decode_embedded_config_text(blob: &[u8]) -> String {
    let mut decoded = blob.to_vec();
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= embedded_blob_mask(index);
    }
    let text = String::from_utf8(decoded.clone()).expect("embedded config blob must be utf-8");
    decoded.zeroize();
    text
}

fn embedded_blob_mask(index: usize) -> u8 {
    0xC3 ^ (((index.wrapping_mul(73)).wrapping_add(0x5A)) & 0xFF) as u8
}

#[derive(Debug, Clone, Default)]
pub struct CharacterCustomizationCatalog {
    pub role_display: RoleDisplayCatalog,
    pub wing_display: WingDisplayCatalog,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct PlayerCharacterSnapshot {
    pub singleton_address: Option<usize>,
    pub instance_address: Option<usize>,
    pub character_id: Option<i32>,
}

#[derive(Clone)]
pub struct PlayerCharacterState {
    client: Arc<VerifiedClient>,
    singleton_indirection: u8,
    snapshot: Arc<RwLock<PlayerCharacterSnapshot>>,
}

impl PlayerCharacterState {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        let singleton_indirection = client
            .singleton_indirection_encoded(SINGLETON_TPLAYER_OBJ_MANAGER)
            .unwrap_or_default();
        Self {
            client,
            singleton_indirection,
            snapshot: Arc::new(RwLock::new(PlayerCharacterSnapshot::default())),
        }
    }

    pub fn refresh(&self) {
        let mut snapshot = self.snapshot.write();
        snapshot.instance_address = None;
        snapshot.character_id = None;

        for _ in 0..2 {
            if snapshot.singleton_address.is_none() {
                snapshot.singleton_address = self
                    .client
                    .resolve_singleton_location_encoded(SINGLETON_TPLAYER_OBJ_MANAGER);
            }

            let Some(singleton_address) = snapshot.singleton_address else {
                return;
            };
            let Some(instance_address) = self
                .client
                .follow_indirection_checked(singleton_address, self.singleton_indirection)
            else {
                snapshot.singleton_address = None;
                continue;
            };

            snapshot.instance_address = Some(instance_address);
            let Some(character_id) = self.client.try_read_value::<i32>(instance_address + 0x24)
            else {
                snapshot.singleton_address = None;
                snapshot.instance_address = None;
                continue;
            };

            if character_id > 0 {
                snapshot.character_id = Some(character_id);
                return;
            }

            snapshot.singleton_address = None;
            snapshot.instance_address = None;
        }
    }

    pub fn snapshot(&self) -> PlayerCharacterSnapshot {
        self.snapshot.read().clone()
    }
}

pub struct CharacterFeature {
    catalog: CharacterCustomizationCatalog,
    player_state: Option<PlayerCharacterState>,
}

impl Default for CharacterFeature {
    fn default() -> Self {
        Self {
            catalog: CharacterCustomizationCatalog {
                role_display: RoleDisplayCatalog::load_default(),
                wing_display: WingDisplayCatalog::load_default(),
            },
            player_state: None,
        }
    }
}

impl Feature for CharacterFeature {
    fn name(&self) -> &'static str {
        "CharacterFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.catalog.clone());
        ctx.register_service(self.catalog.role_display.clone());
        ctx.register_service(self.catalog.wing_display.clone());
        let player_state = PlayerCharacterState::new(ctx.client().clone());
        ctx.register_service(player_state.clone());
        ctx.schedule_in(CHARACTER_REFRESH_KEY, Duration::ZERO)?;
        self.player_state = Some(player_state);
        Ok(())
    }

    fn register_hooks(&mut self, ctx: &mut HookRegistrationContext<'_>) -> anyhow::Result<()> {
        for (name, symbol, overwrite_len) in [
            ("weapon_glow_display", "WeaponUpgradeRarityDisplay", 8),
            ("aura_display", "AuraDisplay", 9),
            ("wing_display", "WingDisplay", 13),
            ("rarity_text_style", "RarityTextStyle", 6),
            ("rarity_reset_text_style", "RarityResetTextStyle", 6),
            ("rarity_text_hover", "RarityTextDisplayHover", 6),
            ("rarity_text_sheet_armor", "RarityTextSheetArmor", 6),
            (
                "rarity_text_sheet_main_weapon",
                "RarityTextSheetMainWeapon",
                6,
            ),
            (
                "rarity_text_sheet_secondary_weapon",
                "RarityTextSheetSecondaryWeapon",
                6,
            ),
        ] {
            ctx.register_trampoline(name, symbol, overwrite_len, false);
        }
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)) {
            log::info!(
                "Character feature loaded {} role color override(s), {} prefix override(s), {} wing override(s)",
                self.catalog.role_display.color_overrides.len(),
                self.catalog.role_display.prefix_overrides.len(),
                self.catalog.wing_display.raw_overrides_by_raw_id.len()
                    + self.catalog.wing_display.style_override_count()
            );
        }
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == CHARACTER_REFRESH_KEY {
            if let Some(player_state) = &self.player_state {
                player_state.refresh();
            }
            ctx.scheduler()
                .schedule_in(work.clone(), character_refresh_interval())?;
        }
        Ok(())
    }
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct ServChanSnapshot {
    pub address: Option<usize>,
    pub server: Option<u8>,
    pub channel: Option<u8>,
}

#[derive(Clone)]
pub struct ServChanState {
    client: Arc<VerifiedClient>,
    address: Option<usize>,
    snapshot: Arc<RwLock<ServChanSnapshot>>,
}

impl ServChanState {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        let address = client.resolve_symbol_encoded(SYMBOL_SERV_CHAN);
        Self {
            client,
            address,
            snapshot: Arc::new(RwLock::new(ServChanSnapshot {
                address,
                server: None,
                channel: None,
            })),
        }
    }

    pub fn snapshot(&self) -> ServChanSnapshot {
        self.snapshot.read().clone()
    }

    pub fn refresh(&self) {
        let mut snapshot = self.snapshot.write();
        snapshot.address = self.address;
        if let Some(address) = self.address {
            let packed = unsafe { self.client.read_value::<u32>(address) };
            let (server, channel) = decode_serv_chan(packed);
            snapshot.server = Some(server);
            snapshot.channel = Some(channel);
        }
    }
}

#[derive(Default)]
pub struct ConnectionFeature {
    state: Option<ServChanState>,
}

impl Feature for ConnectionFeature {
    fn name(&self) -> &'static str {
        "ConnectionFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        let state = ServChanState::new(ctx.client().clone());
        ctx.register_service(state.clone());
        ctx.schedule_in(CONNECTION_REFRESH_KEY, Duration::ZERO)?;
        self.state = Some(state);
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == CONNECTION_REFRESH_KEY {
            if let Some(state) = &self.state {
                state.refresh();
            }
            ctx.scheduler()
                .schedule_in(work.clone(), connection_refresh_interval())?;
        }
        Ok(())
    }
}

#[derive(Debug, Clone, Default, PartialEq)]
pub struct MapColorSnapshot {
    pub fog_address: Option<usize>,
    pub object_address: Option<usize>,
    pub fog_rgb: Option<[u8; 3]>,
    pub fog_intensity: Option<[f32; 2]>,
    pub object_rgb: Option<[f32; 3]>,
    pub object_rgb_delta: Option<[f32; 3]>,
}

#[derive(Clone)]
pub struct MapColorState {
    client: Arc<VerifiedClient>,
    fog_address: Option<usize>,
    object_address: Option<usize>,
    snapshot: Arc<RwLock<MapColorSnapshot>>,
}

impl MapColorState {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        let fog_address = client.resolve_symbol_encoded(SYMBOL_COLOR_FOG);
        let object_address = client.resolve_symbol_encoded(SYMBOL_COLOR_OBJECT);
        Self {
            client,
            fog_address,
            object_address,
            snapshot: Arc::new(RwLock::new(MapColorSnapshot {
                fog_address,
                object_address,
                ..MapColorSnapshot::default()
            })),
        }
    }

    pub fn snapshot(&self) -> MapColorSnapshot {
        self.snapshot.read().clone()
    }

    pub fn refresh(&self) {
        let mut snapshot = self.snapshot.write();
        snapshot.fog_address = self.fog_address;
        snapshot.object_address = self.object_address;

        if let Some(fog_address) = self.fog_address {
            let blue = unsafe { self.client.read_value::<u8>(fog_address) };
            let green = unsafe { self.client.read_value::<u8>(fog_address + 0x01) };
            let red = unsafe { self.client.read_value::<u8>(fog_address + 0x02) };
            let first = unsafe { self.client.read_value::<f32>(fog_address + 0x08) };
            let second = unsafe { self.client.read_value::<f32>(fog_address + 0x0C) };
            snapshot.fog_rgb = Some([red, green, blue]);
            snapshot.fog_intensity = Some([first, second]);
        }

        if let Some(object_address) = self.object_address {
            let red = unsafe { self.client.read_value::<f32>(object_address + 0x04) };
            let green = unsafe { self.client.read_value::<f32>(object_address + 0x08) };
            let blue = unsafe { self.client.read_value::<f32>(object_address + 0x0C) };
            let red_delta = unsafe { self.client.read_value::<f32>(object_address + 0x24) };
            let green_delta = unsafe { self.client.read_value::<f32>(object_address + 0x28) };
            let blue_delta = unsafe { self.client.read_value::<f32>(object_address + 0x2C) };
            snapshot.object_rgb = Some([red, green, blue]);
            snapshot.object_rgb_delta = Some([red_delta, green_delta, blue_delta]);
        }
    }

    pub fn set_fog_rgb(&self, red: u8, green: u8, blue: u8) {
        if let Some(fog_address) = self.fog_address {
            unsafe {
                self.client.write_value::<u8>(fog_address, blue);
                self.client.write_value::<u8>(fog_address + 0x01, green);
                self.client.write_value::<u8>(fog_address + 0x02, red);
            }
            self.refresh();
        }
    }
}

#[derive(Default)]
pub struct MapFeature {
    state: Option<MapColorState>,
}

impl Feature for MapFeature {
    fn name(&self) -> &'static str {
        "MapFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        let state = MapColorState::new(ctx.client().clone());
        ctx.register_service(state.clone());
        ctx.schedule_in(MAP_REFRESH_KEY, Duration::ZERO)?;
        self.state = Some(state);
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == MAP_REFRESH_KEY {
            if let Some(state) = &self.state {
                state.refresh();
            }
            ctx.scheduler()
                .schedule_in(work.clone(), map_refresh_interval())?;
        }
        Ok(())
    }
}

#[derive(Clone, Default)]
pub struct NscliCatalog {
    values: Arc<RwLock<BTreeMap<i32, String>>>,
}

impl NscliCatalog {
    pub fn insert(&self, vnum: i32, value: impl Into<String>) {
        self.values.write().insert(vnum, value.into());
    }

    pub fn get(&self, vnum: i32) -> Option<String> {
        self.values.read().get(&vnum).cloned()
    }

    pub fn values(&self) -> BTreeMap<i32, String> {
        self.values.read().clone()
    }
}

#[derive(Default)]
pub struct GameFileFeature {
    catalog: NscliCatalog,
}

impl Feature for GameFileFeature {
    fn name(&self) -> &'static str {
        "GameFileFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.catalog.clone());
        Ok(())
    }

    fn register_hooks(&mut self, ctx: &mut HookRegistrationContext<'_>) -> anyhow::Result<()> {
        ctx.register_trampoline("nscli_data_capture", "NScliDataNOS", 5, false);
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)) {
            log::info!("Game file feature is ready for NScli catalog capture");
        }
        Ok(())
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SpyType {
    Approximation,
    Real,
}

impl Default for SpyType {
    fn default() -> Self {
        Self::Approximation
    }
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct UiSnapshot {
    pub spy_group_active: bool,
    pub spy_type: SpyType,
    pub idle_active: bool,
    pub login_layout_active: bool,
}

#[derive(Clone, Default)]
pub struct UiState {
    snapshot: Arc<RwLock<UiSnapshot>>,
}

impl UiState {
    pub fn snapshot(&self) -> UiSnapshot {
        self.snapshot.read().clone()
    }
}

#[derive(Default)]
struct LoginLayoutFeatureState {
    bindings: Option<LoginLayoutBindings>,
    last_widget_address: Option<usize>,
}

#[derive(Default)]
struct StandardInfoFeatureState {
    bindings: Option<StandardInfoBindings>,
    constructor_patch_applied: bool,
    last_widget_address: Option<usize>,
}

#[derive(Default)]
struct UpgradeGuriBarTimingFeatureState {
    bindings: Option<UpgradeGuriBarTimingBindings>,
    patch_applied: bool,
}

#[derive(Default)]
struct ItemBuffSlotLimitFeatureState {
    bindings: Option<ItemBuffSlotLimitBindings>,
    patch_applied: bool,
}

pub struct UiFeature {
    config: UiFeatureConfig,
    state: UiState,
    login_layout: LoginLayoutFeatureState,
    standard_info: StandardInfoFeatureState,
    upgrade_guri_bar_timing: UpgradeGuriBarTimingFeatureState,
    item_buff_slot_limit: ItemBuffSlotLimitFeatureState,
}

impl UiFeature {
    pub fn new(config: UiFeatureConfig) -> Self {
        Self {
            config,
            state: UiState::default(),
            login_layout: LoginLayoutFeatureState::default(),
            standard_info: StandardInfoFeatureState::default(),
            upgrade_guri_bar_timing: UpgradeGuriBarTimingFeatureState::default(),
            item_buff_slot_limit: ItemBuffSlotLimitFeatureState::default(),
        }
    }

    fn apply_login_layout_patch(&mut self) {
        if !self.config.login_layout_enabled {
            return;
        }

        let Some(bindings) = self.login_layout.bindings.clone() else {
            return;
        };

        match bindings.patch_login_server_select_layout() {
            Some(result) => self.record_login_layout_success(result),
            None => self.record_login_layout_idle(),
        }
    }

    fn record_login_layout_success(&mut self, result: LoginLayoutPatchResult) {
        if self.login_layout.last_widget_address != Some(result.widget_address) {
            log::info!(
                "Login layout patched widget=0x{:08X} removed={} centered={} dx={} target_center_x={}",
                result.widget_address,
                result.removed_count,
                result.centered_count,
                result.delta_x,
                result.target_center_x
            );
        }

        self.login_layout.last_widget_address = Some(result.widget_address);
        self.state.snapshot.write().login_layout_active = true;
    }

    fn record_login_layout_idle(&mut self) {
        if self.login_layout.last_widget_address.take().is_some() {
            log::debug!("Login layout target widget is no longer present");
        }
        self.state.snapshot.write().login_layout_active = false;
    }

    fn apply_standard_info_patch(&mut self) {
        if !self.config.standard_info_resize_enabled {
            return;
        }

        let Some(bindings) = &self.standard_info.bindings else {
            return;
        };

        if !self.standard_info.constructor_patch_applied
            && bindings.patch_character_standard_info_constructor_layout()
        {
            self.standard_info.constructor_patch_applied = true;
            log::info!("Standard info constructor layout patch prepared");
        }

        if let Some(result) = bindings.patch_character_standard_info_layout() {
            self.record_standard_info_success(result);
        }
    }

    fn record_standard_info_success(&mut self, result: StandardInfoPatchResult) {
        if self.standard_info.last_widget_address != Some(result.widget_address)
            || result.shifted_widget_count != 0
            || result.grown_widget_count != 0
            || result.width_before != result.width_after
        {
            log::info!(
                "Standard info widget patched widget=0x{:08X} width={}=>{} shifted={} grown={}",
                result.widget_address,
                result.width_before,
                result.width_after,
                result.shifted_widget_count,
                result.grown_widget_count
            );
        }
        self.standard_info.last_widget_address = Some(result.widget_address);
    }

    fn apply_upgrade_guri_bar_timing_patch(&mut self) {
        if !self.config.upgrade_bar_timing_enabled || self.upgrade_guri_bar_timing.patch_applied {
            return;
        }

        let Some(bindings) = &self.upgrade_guri_bar_timing.bindings else {
            return;
        };

        let Some(result) = bindings.patch_upgrade_guri_bar_duration() else {
            log::warn!("Upgrade guri bar timing patch target not found");
            return;
        };

        if result.patched_count > 0 {
            log::info!(
                "Upgrade guri bar timing patched to {}ms at {} location(s)",
                result.desired_ms,
                result.patched_count
            );
        } else {
            log::info!(
                "Upgrade guri bar timing already patched to {}ms at {} location(s)",
                result.desired_ms,
                result.already_patched_count
            );
        }
        self.upgrade_guri_bar_timing.patch_applied = true;
    }

    fn apply_item_buff_slot_limit_patch(&mut self) {
        if self.item_buff_slot_limit.patch_applied {
            return;
        }

        let Some(bindings) = &self.item_buff_slot_limit.bindings else {
            return;
        };

        let result = bindings.patch_item_buff_slot_limit_to_six();
        if result.skipped_count != 0 {
            log::warn!(
                "Item buff slot limit patch incomplete patched={} already={} skipped={}",
                result.patched_count,
                result.already_patched_count,
                result.skipped_count
            );
            return;
        }

        if result.patched_count > 0 {
            log::info!(
                "Item buff slot limit patched to six at {} location(s)",
                result.patched_count
            );
        } else {
            log::info!(
                "Item buff slot limit already patched to six at {} location(s)",
                result.already_patched_count
            );
        }
        self.item_buff_slot_limit.patch_applied = true;
    }
}

impl Feature for UiFeature {
    fn name(&self) -> &'static str {
        "UiFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        {
            let mut snapshot = self.state.snapshot.write();
            snapshot.spy_group_active = false;
            snapshot.spy_type = SpyType::Approximation;
            snapshot.idle_active = true;
            snapshot.login_layout_active = self.config.login_layout_enabled;
        }
        if self.config.login_layout_enabled {
            let bindings = LoginLayoutBindings::new(ctx.client().clone());
            self.login_layout.bindings = Some(bindings);
            ctx.schedule_in(LOGIN_LAYOUT_PATCH_KEY, Duration::ZERO)?;
        }
        if self.config.standard_info_resize_enabled {
            let bindings = StandardInfoBindings::new(ctx.client().clone());
            if bindings.patch_character_standard_info_constructor_layout() {
                self.standard_info.constructor_patch_applied = true;
                log::info!("Standard info constructor layout patch prepared");
            }
            self.standard_info.bindings = Some(bindings);
            ctx.schedule_in(STANDARD_INFO_PATCH_KEY, Duration::ZERO)?;
        }
        if self.config.upgrade_bar_timing_enabled {
            self.upgrade_guri_bar_timing.bindings =
                Some(UpgradeGuriBarTimingBindings::new(ctx.client().clone()));
            ctx.schedule_in(UPGRADE_GURI_BAR_TIMING_PATCH_KEY, Duration::ZERO)?;
        }
        self.item_buff_slot_limit.bindings =
            Some(ItemBuffSlotLimitBindings::new(ctx.client().clone()));
        self.apply_item_buff_slot_limit_patch();
        ctx.register_service(self.state.clone());
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if self.config.login_layout_enabled {
            if matches!(
                event,
                SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)
                    | SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)
                    | SdkEvent::Lifecycle(LifecycleEvent::FreeNostaleSplash)
            ) {
                self.apply_login_layout_patch();
            }
            if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)) {
                log::info!("UI feature armed with login layout patching");
            }
        }
        if self.config.standard_info_resize_enabled
            && matches!(
                event,
                SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)
                    | SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)
            )
        {
            self.apply_standard_info_patch();
        }
        if self.config.upgrade_bar_timing_enabled
            && matches!(
                event,
                SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)
                    | SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)
            )
        {
            self.apply_upgrade_guri_bar_timing_patch();
        }
        if matches!(
            event,
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)
                | SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)
        ) {
            self.apply_item_buff_slot_limit_patch();
        }
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == LOGIN_LAYOUT_PATCH_KEY && self.config.login_layout_enabled {
            self.apply_login_layout_patch();
            ctx.scheduler()
                .schedule_in(work.clone(), login_layout_patch_interval())?;
        }
        if work.key == STANDARD_INFO_PATCH_KEY && self.config.standard_info_resize_enabled {
            self.apply_standard_info_patch();
            ctx.scheduler()
                .schedule_in(work.clone(), standard_info_patch_interval())?;
        }
        if work.key == UPGRADE_GURI_BAR_TIMING_PATCH_KEY && self.config.upgrade_bar_timing_enabled {
            self.apply_upgrade_guri_bar_timing_patch();
        }
        Ok(())
    }
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct DiscordPresenceSnapshot {
    pub application_id: u64,
    pub started: bool,
    pub details: String,
    pub state: String,
    pub small_image_name: String,
    pub small_image_hover: String,
    pub large_image_name: String,
    pub large_image_hover: String,
}

#[derive(Clone, Default)]
pub struct DiscordPresenceState {
    snapshot: Arc<RwLock<DiscordPresenceSnapshot>>,
}

impl DiscordPresenceState {
    pub fn new(application_id: u64) -> Self {
        Self {
            snapshot: Arc::new(RwLock::new(DiscordPresenceSnapshot {
                application_id,
                ..DiscordPresenceSnapshot::default()
            })),
        }
    }

    pub fn snapshot(&self) -> DiscordPresenceSnapshot {
        self.snapshot.read().clone()
    }

    pub fn set_started(&self, started: bool) {
        self.snapshot.write().started = started;
    }

    pub fn update_text(&self, details: impl Into<String>, state: impl Into<String>) {
        let mut snapshot = self.snapshot.write();
        snapshot.details = details.into();
        snapshot.state = state.into();
    }
}

pub struct DiscordFeature {
    config: DiscordFeatureConfig,
    state: DiscordPresenceState,
}

impl DiscordFeature {
    pub fn new(config: DiscordFeatureConfig) -> Self {
        let state = DiscordPresenceState::new(config.application_id);
        Self { config, state }
    }
}

impl Feature for DiscordFeature {
    fn name(&self) -> &'static str {
        "DiscordFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)) {
            self.state.set_started(true);
            log::info!(
                "Discord feature armed with application id {}",
                self.config.application_id
            );
        }
        Ok(())
    }
}

fn decode_serv_chan(raw: u32) -> (u8, u8) {
    ((raw & 0xFF) as u8, ((raw >> 0x10) & 0xFF) as u8)
}

fn apply_default_role_colors(colors: &mut BTreeMap<u16, u32>) {
    colors.entry(2).or_insert(pack_argb(0xC0, 0x00, 0xFF, 0xFF));
    colors.entry(8).or_insert(pack_argb(0xFF, 0xA5, 0x00, 0xFF));
    colors
        .entry(10)
        .or_insert(pack_argb(0xFF, 0x40, 0x40, 0xFF));
}

fn resolve_role_token(token: &str, aliases: &BTreeMap<String, u16>) -> Option<u16> {
    parse_role_value(token).or_else(|| aliases.get(&token.trim().to_ascii_lowercase()).copied())
}

fn parse_role_value(token: &str) -> Option<u16> {
    let token = token.trim();
    if token.is_empty() {
        return None;
    }
    if let Some(hex) = token
        .strip_prefix("0x")
        .or_else(|| token.strip_prefix("0X"))
    {
        return u16::from_str_radix(hex, 16).ok();
    }
    token.parse::<u16>().ok()
}

fn parse_color_token(token: &str) -> Option<u32> {
    let lowered = token.trim().to_ascii_lowercase();
    let named = match lowered.as_str() {
        "black" => Some(pack_argb(0x00, 0x00, 0x00, 0xFF)),
        "white" => Some(pack_argb(0xFF, 0xFF, 0xFF, 0xFF)),
        "red" => Some(pack_argb(0xFF, 0x00, 0x00, 0xFF)),
        "green" => Some(pack_argb(0x00, 0xFF, 0x00, 0xFF)),
        "blue" => Some(pack_argb(0x00, 0x00, 0xFF, 0xFF)),
        "yellow" => Some(pack_argb(0xFF, 0xFF, 0x00, 0xFF)),
        "orange" => Some(pack_argb(0xFF, 0xA5, 0x00, 0xFF)),
        "purple" => Some(pack_argb(0x80, 0x00, 0x80, 0xFF)),
        "pink" => Some(pack_argb(0xFF, 0xC0, 0xCB, 0xFF)),
        "cyan" => Some(pack_argb(0x00, 0xFF, 0xFF, 0xFF)),
        "gold" => Some(pack_argb(0xFF, 0xD7, 0x00, 0xFF)),
        "gray" | "grey" => Some(pack_argb(0x80, 0x80, 0x80, 0xFF)),
        "magenta" => Some(pack_argb(0xFF, 0x00, 0xFF, 0xFF)),
        _ => None,
    };
    if named.is_some() {
        return named;
    }

    let value = lowered
        .strip_prefix('#')
        .or_else(|| lowered.strip_prefix("0x"))
        .unwrap_or(&lowered);
    match value.len() {
        6 => u32::from_str_radix(value, 16).ok().map(|rgb| {
            let red = ((rgb >> 16) & 0xFF) as u8;
            let green = ((rgb >> 8) & 0xFF) as u8;
            let blue = (rgb & 0xFF) as u8;
            pack_argb(red, green, blue, 0xFF)
        }),
        8 => u32::from_str_radix(value, 16).ok().map(|argb| {
            let alpha = ((argb >> 24) & 0xFF) as u8;
            let red = ((argb >> 16) & 0xFF) as u8;
            let green = ((argb >> 8) & 0xFF) as u8;
            let blue = (argb & 0xFF) as u8;
            pack_argb(red, green, blue, alpha)
        }),
        _ => None,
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

fn resolve_role_override<T: Clone>(
    overrides: &BTreeMap<u16, T>,
    raw_role: u16,
) -> Option<(u16, T)> {
    for candidate in role_lookup_candidates(raw_role) {
        if let Some(value) = overrides.get(&candidate) {
            return Some((candidate, value.clone()));
        }
    }

    None
}

fn default_wing_style_aliases() -> BTreeMap<String, i32> {
    BTreeMap::from([
        ("no_skin".to_string(), 0),
        ("angel_wing".to_string(), 1),
        ("demon_wing".to_string(), 2),
        ("fire_wing".to_string(), 3),
        ("ice_wing".to_string(), 4),
        ("no_skin_2".to_string(), 5),
        ("titan_wing".to_string(), 6),
        ("archangel_wing".to_string(), 7),
        ("archdemon_wing".to_string(), 8),
        ("blazing_fire_wing".to_string(), 9),
        ("frosty_ice_wing".to_string(), 10),
        ("golden_wing".to_string(), 11),
        ("onyx_wing".to_string(), 12),
        ("fairy_wing".to_string(), 13),
        ("mega_titan_wing".to_string(), 14),
        ("zephyr_wing".to_string(), 15),
        ("lightning_wing".to_string(), 16),
        ("blade_wing".to_string(), 17),
        ("crystal_wing".to_string(), 18),
        ("petal_wing".to_string(), 19),
        ("moon_wing".to_string(), 20),
        ("retro_green_wing".to_string(), 21),
        ("retro_pink_wing".to_string(), 22),
        ("retro_yellow_wing".to_string(), 23),
        ("retro_purple_wing".to_string(), 24),
        ("retro_red_wing".to_string(), 25),
        ("retro_magenta_wing".to_string(), 26),
        ("retro_cyan_wing".to_string(), 27),
        ("blue_iced_onyx_wing".to_string(), 101),
        ("blue_iced_onyx".to_string(), 101),
        ("onyx".to_string(), 12),
        ("iced_onyx".to_string(), 101),
    ])
}

fn split_style_level_key(key: &str) -> Option<(&str, &str)> {
    key.split_once('.')
        .or_else(|| key.split_once(':'))
        .map(|(style, level)| (style.trim(), level.trim()))
        .filter(|(style, level)| !style.is_empty() && !level.is_empty())
}

fn resolve_wing_style_token(token: &str, aliases: &BTreeMap<String, i32>) -> Option<i32> {
    let token = token.trim();
    if token.is_empty() {
        return None;
    }

    token
        .parse::<i32>()
        .ok()
        .or_else(|| aliases.get(&token.to_ascii_lowercase()).copied())
}

fn pack_argb(red: u8, green: u8, blue: u8, alpha: u8) -> u32 {
    (u32::from(alpha) << 24) | (u32::from(red) << 16) | (u32::from(green) << 8) | u32::from(blue)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn role_display_catalog_parses_aliases_and_colors() {
        let catalog = RoleDisplayCatalog::parse_ini(
            r#"
            [RoleIds]
            hero = 0x10

            [RoleColors]
            hero = #112233
            8 = gold

            [RolePrefixes]
            hero = [Hero]
        "#,
        );

        assert_eq!(catalog.color_overrides.get(&0x10), Some(&0xFF112233));
        assert_eq!(catalog.color_overrides.get(&8), Some(&0xFFFFD700));
        assert_eq!(
            catalog.prefix_overrides.get(&0x10).map(String::as_str),
            Some("[Hero]")
        );
    }

    #[test]
    fn decode_serv_chan_extracts_server_and_channel() {
        let (server, channel) = decode_serv_chan(0x0012_0034);
        assert_eq!(server, 0x34);
        assert_eq!(channel, 0x12);
    }

    #[test]
    fn discord_presence_state_updates_text() {
        let state = DiscordPresenceState::new(42);
        state.set_started(true);
        state.update_text("NosTale", "Lobby");

        let snapshot = state.snapshot();
        assert_eq!(snapshot.application_id, 42);
        assert!(snapshot.started);
        assert_eq!(snapshot.details, "NosTale");
        assert_eq!(snapshot.state, "Lobby");
    }

    #[test]
    fn wing_style_aliases_resolve_custom_style_ids() {
        let aliases = default_wing_style_aliases();
        assert_eq!(
            resolve_wing_style_token("BLUE_ICED_ONYX_WING", &aliases),
            Some(101)
        );
        assert_eq!(resolve_wing_style_token("onyx", &aliases), Some(12));
        assert_eq!(
            split_style_level_key("BLUE_ICED_ONYX_WING.15"),
            Some(("BLUE_ICED_ONYX_WING", "15"))
        );
    }
}
