use arcane_sdk_bindings::{
    ItemBuffSlotLimitBindings, StandardInfoBindings, StandardInfoPatchResult,
    UpgradeGuriBarTimingBindings, VerifiedClient,
};
pub use arcane_sdk_data::appearance::{RoleDisplayCatalog, WingDisplayCatalog};
use arcane_sdk_runtime::{
    GameContext, UiFeatureConfig,
    feature::{Feature, FeatureInitContext, HookRegistrationContext, LifecycleEvent, SdkEvent},
    scheduler::ScheduledWork,
};
use parking_lot::RwLock;
use std::collections::BTreeMap;
use std::sync::Arc;
use std::time::Duration;

const CONNECTION_REFRESH_KEY: &str = "connection.refresh";
const CHARACTER_REFRESH_KEY: &str = "character.refresh";
const MAP_REFRESH_KEY: &str = "map.refresh";
const STANDARD_INFO_PATCH_KEY: &str = "ui.standard_info.patch";
const UPGRADE_GURI_BAR_TIMING_PATCH_KEY: &str = "ui.upgrade_guri_bar_timing.patch";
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

fn standard_info_patch_retry_interval() -> Duration {
    Duration::from_millis(100)
}

fn standard_info_patch_monitor_interval() -> Duration {
    Duration::from_millis(2_000)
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
struct StandardInfoFeatureState {
    bindings: Option<StandardInfoBindings>,
    constructor_patch_applied: bool,
    last_widget_address: Option<usize>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum StandardInfoPatchState {
    Pending,
    Ready,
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
    standard_info: StandardInfoFeatureState,
    upgrade_guri_bar_timing: UpgradeGuriBarTimingFeatureState,
    item_buff_slot_limit: ItemBuffSlotLimitFeatureState,
}

impl UiFeature {
    pub fn new(config: UiFeatureConfig) -> Self {
        Self {
            config,
            state: UiState::default(),
            standard_info: StandardInfoFeatureState::default(),
            upgrade_guri_bar_timing: UpgradeGuriBarTimingFeatureState::default(),
            item_buff_slot_limit: ItemBuffSlotLimitFeatureState::default(),
        }
    }

    fn apply_standard_info_patch(&mut self) -> StandardInfoPatchState {
        if !self.config.standard_info_resize_enabled {
            return StandardInfoPatchState::Ready;
        }

        let Some(bindings) = &self.standard_info.bindings else {
            return StandardInfoPatchState::Pending;
        };

        if !self.standard_info.constructor_patch_applied
            && bindings.patch_character_standard_info_constructor_layout()
        {
            self.standard_info.constructor_patch_applied = true;
            log::info!("Standard info constructor layout patch prepared");
        }

        if let Some(result) = bindings.patch_character_standard_info_layout() {
            self.record_standard_info_success(result);
            return StandardInfoPatchState::Ready;
        }

        if bindings.character_standard_info_layout_is_ready() {
            return StandardInfoPatchState::Ready;
        }

        StandardInfoPatchState::Pending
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
        if work.key == STANDARD_INFO_PATCH_KEY && self.config.standard_info_resize_enabled {
            let delay = match self.apply_standard_info_patch() {
                StandardInfoPatchState::Pending => standard_info_patch_retry_interval(),
                StandardInfoPatchState::Ready => standard_info_patch_monitor_interval(),
            };
            ctx.scheduler().schedule_in(work.clone(), delay)?;
        }
        if work.key == UPGRADE_GURI_BAR_TIMING_PATCH_KEY && self.config.upgrade_bar_timing_enabled {
            self.apply_upgrade_guri_bar_timing_patch();
        }
        Ok(())
    }
}

fn decode_serv_chan(raw: u32) -> (u8, u8) {
    ((raw & 0xFF) as u8, ((raw >> 0x10) & 0xFF) as u8)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn decode_serv_chan_extracts_server_and_channel() {
        let (server, channel) = decode_serv_chan(0x0012_0034);
        assert_eq!(server, 0x34);
        assert_eq!(channel, 0x12);
    }

    #[test]
    fn standard_info_patch_poll_uses_startup_retry_then_slow_monitor() {
        assert!(standard_info_patch_retry_interval() >= Duration::from_millis(50));
        assert!(standard_info_patch_monitor_interval() >= Duration::from_millis(1_000));
        assert!(
            standard_info_patch_monitor_interval() >= standard_info_patch_retry_interval() * 10
        );
    }
}
