use arcane_sdk_runtime::{
    BattlePassFeatureConfig, Feature, FeatureInitContext, GameContext, LifecycleEvent,
    MissionTextOverride, PacketDirection, SdkEvent,
    packet::{PacketDecoder, PacketEnvelope},
};
use parking_lot::RwLock;
use std::borrow::Cow;
use std::collections::BTreeMap;
use std::fmt::Write as _;
use std::sync::Arc;
use zeroize::Zeroize;

const TEXT_PARAMETER_PREFIX: &str = "txt_";
const BATTLE_PASS_MISSION_ROW_TOKEN_COUNT: usize = 12;
const BATTLE_PASS_REWARD_ROW_TOKEN_COUNT: usize = 8;
const EMBEDDED_BATTLE_PASS_CONFIG: &[u8] =
    include_bytes!(concat!(env!("OUT_DIR"), "/embedded_battle_pass_config.bin"));

#[derive(Debug, Clone, Default)]
pub struct BattlePassTemplateCatalog {
    pub source: Option<String>,
    pub templates: BTreeMap<i32, MissionTextOverride>,
}

impl BattlePassTemplateCatalog {
    pub fn load_default() -> Self {
        let source = "<embedded>".to_owned();
        let mut embedded = decode_embedded_config_text(EMBEDDED_BATTLE_PASS_CONFIG);
        let document = arcane_sdk_runtime::IniDocument::parse(&embedded);
        embedded.zeroize();

        let mut catalog = Self {
            source: Some(source),
            ..Self::default()
        };

        if let Some(section) = document.section("missiontextoverrides") {
            for (mission_type, description_template) in section {
                let Ok(mission_type) = mission_type.parse::<i32>() else {
                    continue;
                };
                catalog.templates.insert(
                    mission_type,
                    MissionTextOverride {
                        description_template: description_template.clone(),
                    },
                );
            }
        }

        catalog
    }

    pub fn render_description(&self, row: &BattlePassMissionRow) -> Option<String> {
        self.render_description_fields_with_select(
            row.mission_select_id,
            row.mission_type,
            row.mission_group,
            row.current_value,
            row.target_value,
            row.parameter.numeric_value().unwrap_or_default(),
            row.raw_status_value,
            row.parameter.text_value().unwrap_or_default(),
        )
    }

    pub fn render_description_fields(
        &self,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
    ) -> Option<String> {
        self.render_description_fields_with_select(
            0,
            mission_type,
            mission_group,
            current_value,
            target_value,
            param_value,
            raw_status_value,
            param_text,
        )
    }

    #[allow(clippy::too_many_arguments)]
    pub fn render_description_fields_with_select(
        &self,
        mission_select_id: i16,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
    ) -> Option<String> {
        let mut description = String::new();
        if !self.render_description_fields_with_select_into(
            mission_select_id,
            mission_type,
            mission_group,
            current_value,
            target_value,
            param_value,
            raw_status_value,
            param_text,
            &mut description,
        ) {
            return None;
        }
        Some(description)
    }

    #[allow(clippy::too_many_arguments)]
    pub fn render_description_fields_into(
        &self,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
        output: &mut String,
    ) -> bool {
        self.render_description_fields_with_select_into(
            0,
            mission_type,
            mission_group,
            current_value,
            target_value,
            param_value,
            raw_status_value,
            param_text,
            output,
        )
    }

    #[allow(clippy::too_many_arguments)]
    pub fn render_description_fields_with_select_into(
        &self,
        mission_select_id: i16,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
        output: &mut String,
    ) -> bool {
        let Some(template) = self.templates.get(&(mission_type as i32)) else {
            return false;
        };

        output.clear();
        let template = template.description_template.as_str();
        let effective_param_value =
            battle_pass_param_value_fallback(mission_select_id, mission_type, param_value);
        let effective_param_text = battle_pass_param_text_fallback(
            mission_select_id,
            mission_type,
            param_value,
            param_text,
        );
        let mut cursor = 0;
        while let Some(relative_start) = template[cursor..].find('{') {
            let start = cursor + relative_start;
            output.push_str(&template[cursor..start]);
            let Some(relative_end) = template[start..].find('}') else {
                output.push_str(&template[start..]);
                return true;
            };

            let end = start + relative_end + 1;
            match &template[start..end] {
                "{type}" => {
                    let _ = write!(output, "{mission_type}");
                }
                "{group}" => output.push_str(mission_group_name(mission_group)),
                "{current}" => {
                    let _ = write!(output, "{current_value}");
                }
                "{target}" => {
                    let _ = write!(output, "{target_value}");
                }
                "{param}" => {
                    let _ = write!(output, "{effective_param_value}");
                }
                "{raw_status}" => {
                    let _ = write!(output, "{raw_status_value}");
                }
                "{param_text}" => output.push_str(effective_param_text.as_ref()),
                token => output.push_str(token),
            }
            cursor = end;
        }
        output.push_str(&template[cursor..]);
        true
    }

    pub fn render_native_description(
        &self,
        _row: &arcane_sdk_bindings::BattlePassMissionRow,
    ) -> Option<String> {
        None
    }

    pub fn render_native_description_into(
        &self,
        _row: &arcane_sdk_bindings::BattlePassMissionRow,
        output: &mut String,
    ) -> bool {
        output.clear();
        false
    }
}

fn battle_pass_param_value_fallback(
    mission_select_id: i16,
    mission_type: i16,
    param_value: i32,
) -> i32 {
    match (mission_type, mission_select_id, param_value) {
        (101, 110, _) | (101, _, 2060) => 3,
        (101, 205, _) | (101, _, 2100) => 4,
        _ => param_value,
    }
}

fn battle_pass_param_text_fallback<'a>(
    mission_select_id: i16,
    mission_type: i16,
    param_value: i32,
    param_text: &'a str,
) -> Cow<'a, str> {
    if !param_text.trim().is_empty() {
        return Cow::Borrowed(param_text);
    }

    match (mission_type, mission_select_id, param_value) {
        (29, _, 23) => Cow::Borrowed("Zenas"),
        (29, _, 24) => Cow::Borrowed("Erenia"),
        (47, 107, _) | (47, _, 3331) => Cow::Borrowed("Eri Windspear and Rect Lat's Choice"),
        (47, 206, _) | (47, _, 5513) => Cow::Borrowed("The Burning Sword"),
        (47, 306, _) | (47, _, 6072) => Cow::Borrowed("Angels vs. Demons 27"),
        (101, 110, _) | (101, _, 3) | (101, _, 2060) => Cow::Borrowed("3"),
        (101, 205, _) | (101, _, 4) | (101, _, 2100) => Cow::Borrowed("4"),
        _ => Cow::Borrowed(param_text),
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

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BattlePassMissionRowState {
    Completed,
    InProgress,
    Unavailable,
    Expired,
    Locked,
    Reserved,
}

impl BattlePassMissionRowState {
    fn from_raw_values(raw_status_value: i32, current_value: i32, target_value: i32) -> Self {
        match raw_status_value {
            -999 => Self::Locked,
            -998 => Self::Completed,
            -997 => Self::Expired,
            _ if current_value < target_value && current_value == -1 => Self::Unavailable,
            _ if current_value < target_value => Self::InProgress,
            _ => Self::Completed,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum BattlePassMissionParameter {
    Number(i32),
    Text(String),
}

impl BattlePassMissionParameter {
    pub fn numeric_value(&self) -> Option<i32> {
        match self {
            Self::Number(value) => Some(*value),
            Self::Text(_) => None,
        }
    }

    pub fn text_value(&self) -> Option<&str> {
        match self {
            Self::Number(_) => None,
            Self::Text(value) => Some(value.as_str()),
        }
    }
}

impl Default for BattlePassMissionParameter {
    fn default() -> Self {
        Self::Number(0)
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BattlePassMissionRow {
    pub mission_select_id: i16,
    pub mission_type: i16,
    pub mission_group: i16,
    pub row_state: BattlePassMissionRowState,
    pub current_value: i32,
    pub target_value: i32,
    pub parameter: BattlePassMissionParameter,
    pub aux_icon_value: i32,
    pub aux_icon_variant: i32,
    pub raw_status_value: i32,
}

impl BattlePassMissionRow {
    fn new(
        mission_select_id: i16,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        parameter: BattlePassMissionParameter,
        aux_icon_value: i32,
        raw_status_value: i32,
        aux_icon_variant: i32,
    ) -> Self {
        Self {
            mission_select_id,
            mission_type,
            mission_group,
            row_state: BattlePassMissionRowState::from_raw_values(
                raw_status_value,
                current_value,
                target_value,
            ),
            current_value,
            target_value,
            parameter,
            aux_icon_value,
            aux_icon_variant,
            raw_status_value,
        }
    }

    fn refresh_state(&mut self) {
        self.row_state = BattlePassMissionRowState::from_raw_values(
            self.raw_status_value,
            self.current_value,
            self.target_value,
        );
    }
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct BattlePassMissionPanelSnapshot {
    pub panel_enabled: bool,
    pub bp_bar_max: i32,
    pub header_u3: i32,
    pub header_u4: i32,
    pub header_u0_minutes: Option<i32>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BattlePassRewardState {
    Locked,
    Claimable,
    Claimed,
    Unknown(i16),
}

impl BattlePassRewardState {
    fn from_code(value: i16) -> Self {
        match value {
            0 => Self::Locked,
            1 => Self::Claimable,
            2 => Self::Claimed,
            _ => Self::Unknown(value),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BattlePassRewardRow {
    pub page_no: i16,
    pub free_item_vnum: i16,
    pub free_item_count: i16,
    pub free_state: BattlePassRewardState,
    pub free_style_flag: bool,
    pub premium_item_vnum: i16,
    pub premium_item_count: i16,
    pub premium_state: BattlePassRewardState,
    pub premium_style_flag: bool,
    pub row_style_flag: i16,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct BattlePassRewardTrackSnapshot {
    pub bp_points: i32,
    pub premium_track_access: bool,
    pub rows: Vec<BattlePassRewardRow>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BattlePassAuxiliaryMode {
    Default,
    Mode1,
    Mode2,
}

impl Default for BattlePassAuxiliaryMode {
    fn default() -> Self {
        Self::Default
    }
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct BattlePassAuxiliarySnapshot {
    pub mode: BattlePassAuxiliaryMode,
    pub values: Vec<i16>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum BattlePassOpenStatePayload {
    Clear,
    SetMode(BattlePassAuxiliaryMode),
    Values(Vec<i16>),
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct BattlePassStateSnapshot {
    pub mission_panel: BattlePassMissionPanelSnapshot,
    pub missions: Vec<BattlePassMissionRow>,
    pub rewards: BattlePassRewardTrackSnapshot,
    pub auxiliary: BattlePassAuxiliarySnapshot,
}

#[derive(Clone, Default)]
pub struct BattlePassState {
    inner: Arc<RwLock<BattlePassStateSnapshot>>,
}

impl BattlePassState {
    pub fn snapshot(&self) -> BattlePassStateSnapshot {
        self.inner.read().clone()
    }

    pub fn apply_open_state(&self, update: BattlePassOpenStatePayload) {
        let mut snapshot = self.inner.write();
        match update {
            BattlePassOpenStatePayload::Clear => {
                snapshot.auxiliary.mode = BattlePassAuxiliaryMode::Default;
                snapshot.auxiliary.values.clear();
            }
            BattlePassOpenStatePayload::SetMode(mode) => {
                snapshot.auxiliary.mode = mode;
            }
            BattlePassOpenStatePayload::Values(values) => {
                snapshot.auxiliary.values = values;
            }
        }
    }

    fn replace_missions(&self, update: BattlePassMissionListUpdate) {
        let mut snapshot = self.inner.write();
        snapshot.mission_panel = BattlePassMissionPanelSnapshot {
            panel_enabled: update.panel_enabled,
            bp_bar_max: update.bp_bar_max,
            header_u3: update.header_u3,
            header_u4: update.header_u4,
            header_u0_minutes: snapshot.mission_panel.header_u0_minutes,
        };
        snapshot.missions = update.missions;
    }

    fn append_missions(&self, update: BattlePassMissionAppendUpdate) {
        self.inner.write().missions.extend(update.missions);
    }

    fn apply_reward_track(&self, update: BattlePassRewardTrackUpdate) {
        let mut snapshot = self.inner.write();
        snapshot.rewards.bp_points = update.bp_points;
        snapshot.rewards.premium_track_access = update.premium_track_access;
        if let Some(rows) = update.rows {
            snapshot.rewards.rows = rows;
        }
    }

    fn apply_timer_update(&self, update: BattlePassTimerUpdate) {
        let mut snapshot = self.inner.write();
        snapshot.mission_panel.header_u0_minutes = Some(update.header_u0);
        for (row, raw_status_value) in snapshot.missions.iter_mut().zip(update.row_raw_statuses) {
            row.raw_status_value = raw_status_value;
            row.refresh_state();
        }
    }
}

pub fn apply_battle_pass_packet(
    state: &BattlePassState,
    _catalog: &BattlePassTemplateCatalog,
    packet: &PacketEnvelope,
) -> anyhow::Result<bool> {
    match packet.header.as_str() {
        "bpo" => {
            state.apply_open_state(BattlePassOpenStateUpdate::decode(packet)?.payload);
            Ok(true)
        }
        "bpm" => {
            state.replace_missions(BattlePassMissionListUpdate::decode(packet)?);
            Ok(true)
        }
        "bpm2" => {
            state.append_missions(BattlePassMissionAppendUpdate::decode(packet)?);
            Ok(true)
        }
        "bpp" => {
            state.apply_reward_track(BattlePassRewardTrackUpdate::decode(packet)?);
            Ok(true)
        }
        "bpt" => {
            state.apply_timer_update(BattlePassTimerUpdate::decode(packet)?);
            Ok(true)
        }
        _ => Ok(false),
    }
}

pub struct BattlePassFeature {
    templates: BattlePassTemplateCatalog,
    state: BattlePassState,
}

impl BattlePassFeature {
    pub fn new(config: BattlePassFeatureConfig) -> Self {
        let mut templates = BattlePassTemplateCatalog::load_default();
        templates
            .templates
            .extend(config.mission_text_overrides.clone());
        Self {
            templates,
            state: BattlePassState::default(),
        }
    }
}

impl Feature for BattlePassFeature {
    fn name(&self) -> &'static str {
        "BattlePassFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        ctx.register_service(self.templates.clone());
        for header in ["bpo", "bpm", "bpm2", "bpp", "bpt"] {
            ctx.subscribe_packet(PacketDirection::Received, header);
        }
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                log::info!(
                    "Battle pass feature loaded {} mission templates{}",
                    self.templates.templates.len(),
                    self.templates
                        .source
                        .as_ref()
                        .map(|source| format!(" from {source}"))
                        .unwrap_or_default()
                );
            }
            SdkEvent::Packet(packet) => {
                if let Err(error) = apply_battle_pass_packet(&self.state, &self.templates, packet) {
                    log::warn!(
                        "Battle pass feature ignored malformed {} packet: {error:#}",
                        packet.header
                    );
                }
            }
            _ => {}
        }
        Ok(())
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct BattlePassOpenStateUpdate {
    payload: BattlePassOpenStatePayload,
}

impl PacketDecoder for BattlePassOpenStateUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpo", "expected bpo packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 2, "bpo packet is too short");
        let control = parse_i16(tokens[1])?;
        let payload = match control {
            -2 => BattlePassOpenStatePayload::Clear,
            -3 => BattlePassOpenStatePayload::SetMode(BattlePassAuxiliaryMode::Mode1),
            -4 => BattlePassOpenStatePayload::SetMode(BattlePassAuxiliaryMode::Mode2),
            _ => BattlePassOpenStatePayload::Values(
                tokens[1..]
                    .iter()
                    .map(|token| parse_i16(token))
                    .collect::<anyhow::Result<Vec<_>>>()?,
            ),
        };
        Ok(Self { payload })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct BattlePassMissionListUpdate {
    panel_enabled: bool,
    bp_bar_max: i32,
    header_u3: i32,
    header_u4: i32,
    missions: Vec<BattlePassMissionRow>,
}

impl PacketDecoder for BattlePassMissionListUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpm", "expected bpm packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 6, "bpm packet is too short");

        let mission_count = parse_usize(tokens[1])?;
        let missions = parse_mission_rows(&tokens[6..], mission_count)?;
        Ok(Self {
            panel_enabled: parse_i32(tokens[2])? != 0,
            bp_bar_max: parse_i32(tokens[3])?,
            header_u3: parse_i32(tokens[4])?,
            header_u4: parse_i32(tokens[5])?,
            missions,
        })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct BattlePassMissionAppendUpdate {
    missions: Vec<BattlePassMissionRow>,
}

impl PacketDecoder for BattlePassMissionAppendUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpm2", "expected bpm2 packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        let row_count = tokens.len().saturating_sub(1) / BATTLE_PASS_MISSION_ROW_TOKEN_COUNT;
        Ok(Self {
            missions: parse_mission_rows(&tokens[1..], row_count)?,
        })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct BattlePassRewardTrackUpdate {
    bp_points: i32,
    premium_track_access: bool,
    rows: Option<Vec<BattlePassRewardRow>>,
}

impl PacketDecoder for BattlePassRewardTrackUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpp", "expected bpp packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 4, "bpp packet is too short");

        let row_count_or_sentinel = parse_i32(tokens[1])?;
        let bp_points = parse_i32(tokens[2])?;
        let premium_track_access = parse_i32(tokens[3])? != 0;
        if row_count_or_sentinel == 999 {
            return Ok(Self {
                bp_points,
                premium_track_access,
                rows: None,
            });
        }

        let row_count = usize::try_from(row_count_or_sentinel.max(0))?;
        let row_tokens = &tokens[4..];
        anyhow::ensure!(
            row_tokens.len() >= row_count * BATTLE_PASS_REWARD_ROW_TOKEN_COUNT,
            "bpp packet does not contain {row_count} reward rows"
        );

        let mut rows = Vec::with_capacity(row_count);
        for chunk in row_tokens
            .chunks(BATTLE_PASS_REWARD_ROW_TOKEN_COUNT)
            .take(row_count)
        {
            let free_item_signed = parse_i16(chunk[1])?;
            let premium_item_signed = parse_i16(chunk[3])?;
            rows.push(BattlePassRewardRow {
                page_no: parse_i16(chunk[0])?,
                free_item_vnum: free_item_signed.abs(),
                free_item_count: parse_i16(chunk[2])?,
                free_state: BattlePassRewardState::from_code(parse_i16(chunk[5])?),
                free_style_flag: free_item_signed < 1,
                premium_item_vnum: premium_item_signed.abs(),
                premium_item_count: parse_i16(chunk[4])?,
                premium_state: BattlePassRewardState::from_code(parse_i16(chunk[6])?),
                premium_style_flag: premium_item_signed < 1,
                row_style_flag: parse_i16(chunk[7])?,
            });
        }

        Ok(Self {
            bp_points,
            premium_track_access,
            rows: Some(rows),
        })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
struct BattlePassTimerUpdate {
    header_u0: i32,
    row_raw_statuses: Vec<i32>,
}

impl PacketDecoder for BattlePassTimerUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpt", "expected bpt packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 2, "bpt packet is too short");
        Ok(Self {
            header_u0: parse_i32(tokens[1])?,
            row_raw_statuses: tokens[2..]
                .iter()
                .map(|token| parse_i32(token))
                .collect::<anyhow::Result<Vec<_>>>()?,
        })
    }
}

fn parse_mission_rows(
    tokens: &[&str],
    row_count: usize,
) -> anyhow::Result<Vec<BattlePassMissionRow>> {
    anyhow::ensure!(
        tokens.len() >= row_count * BATTLE_PASS_MISSION_ROW_TOKEN_COUNT,
        "mission packet does not contain {row_count} complete rows"
    );

    let mut missions = Vec::with_capacity(row_count);
    for chunk in tokens
        .chunks(BATTLE_PASS_MISSION_ROW_TOKEN_COUNT)
        .take(row_count)
    {
        let parameter = parse_mission_parameter(chunk[5]);

        missions.push(BattlePassMissionRow::new(
            parse_i16(chunk[0])?,
            parse_i16(chunk[1])?,
            parse_i16(chunk[2])?,
            parse_i32(chunk[3])?,
            parse_i32(chunk[4])?,
            parameter,
            parse_i32(chunk[6])?,
            parse_i32(chunk[7])?,
            parse_i32(chunk[8])?,
        ));
    }
    Ok(missions)
}

fn parse_mission_parameter(token: &str) -> BattlePassMissionParameter {
    if let Some(text) = decode_text_parameter(token) {
        return BattlePassMissionParameter::Text(text);
    }

    match parse_i32(token) {
        Ok(value) => BattlePassMissionParameter::Number(value),
        Err(_) => BattlePassMissionParameter::Text(token.to_owned()),
    }
}

fn decode_text_parameter(token: &str) -> Option<String> {
    let encoded = token.strip_prefix(TEXT_PARAMETER_PREFIX)?;
    let bytes = encoded.as_bytes();
    let mut decoded = Vec::with_capacity(bytes.len());
    let mut index = 0;

    while index < bytes.len() {
        if bytes[index] == b'%' && index + 2 < bytes.len() {
            if let (Some(high), Some(low)) =
                (hex_nibble(bytes[index + 1]), hex_nibble(bytes[index + 2]))
            {
                decoded.push((high << 4) | low);
                index += 3;
                continue;
            }
        }

        decoded.push(bytes[index]);
        index += 1;
    }

    Some(String::from_utf8_lossy(&decoded).into_owned())
}

fn hex_nibble(value: u8) -> Option<u8> {
    match value {
        b'0'..=b'9' => Some(value - b'0'),
        b'a'..=b'f' => Some(value - b'a' + 10),
        b'A'..=b'F' => Some(value - b'A' + 10),
        _ => None,
    }
}

fn mission_group_name(value: i16) -> &'static str {
    match value {
        0 => "Daily",
        1 => "Weekly",
        2 => "Seasonal",
        _ => "Unknown",
    }
}

fn parse_i16(token: &str) -> anyhow::Result<i16> {
    Ok(token.parse::<i16>()?)
}

fn parse_i32(token: &str) -> anyhow::Result<i32> {
    Ok(token.parse::<i32>()?)
}

fn parse_usize(token: &str) -> anyhow::Result<usize> {
    Ok(token.parse::<usize>()?)
}

#[cfg(test)]
mod tests {
    use super::*;
    use arcane_sdk_runtime::{PacketDirection, packet::PacketEnvelope};

    #[test]
    fn bpm_packet_replaces_rows_and_templates_render() {
        let packet = PacketEnvelope::from_raw(
            PacketDirection::Received,
            concat!(
                "bpm 2 1 450 7 9 ",
                "100 44 2 3 10 SecretLab 20 -998 1 0 0 0 ",
                "101 30 0 -1 50 12 5 -999 0 0 0 0"
            ),
        );
        let catalog = BattlePassTemplateCatalog {
            source: None,
            templates: BTreeMap::from([(
                44,
                MissionTextOverride {
                    description_template: "Type {type} {group} {param_text}".to_owned(),
                },
            )]),
        };
        let state = BattlePassState::default();

        assert!(apply_battle_pass_packet(&state, &catalog, &packet).expect("packet should apply"));

        let snapshot = state.snapshot();
        assert!(snapshot.mission_panel.panel_enabled);
        assert_eq!(snapshot.missions.len(), 2);
        assert_eq!(
            catalog.render_description(&snapshot.missions[0]).as_deref(),
            Some("Type 44 Seasonal SecretLab")
        );
        assert_eq!(
            snapshot.missions[0].row_state,
            BattlePassMissionRowState::Completed
        );
        assert_eq!(
            snapshot.missions[1].row_state,
            BattlePassMissionRowState::Locked
        );
    }

    #[test]
    fn custom_battle_pass_params_fall_back_to_pdf_labels() {
        let catalog = BattlePassTemplateCatalog {
            source: None,
            templates: BTreeMap::from([
                (
                    47,
                    MissionTextOverride {
                        description_template: "Complete Quest {param_text}.".to_owned(),
                    },
                ),
                (
                    101,
                    MissionTextOverride {
                        description_template: "Make SP {param} one time.".to_owned(),
                    },
                ),
            ]),
        };

        let quest_row = BattlePassMissionRow::new(
            107,
            47,
            1,
            0,
            1,
            BattlePassMissionParameter::Number(0),
            30,
            1,
            0,
        );
        let sp_row = BattlePassMissionRow::new(
            110,
            101,
            1,
            0,
            1,
            BattlePassMissionParameter::Number(2060),
            30,
            1,
            0,
        );

        assert_eq!(
            catalog.render_description(&quest_row).as_deref(),
            Some("Complete Quest Eri Windspear and Rect Lat's Choice.")
        );
        assert_eq!(
            catalog.render_description(&sp_row).as_deref(),
            Some("Make SP 3 one time.")
        );
    }

    #[test]
    fn bpm_packet_decodes_encoded_yaml_display_text() {
        let packet = PacketEnvelope::from_raw(
            PacketDirection::Received,
            "bpm 1 1 450 7 9 306 47 1 0 1 txt_Angels%20vs.%20Demons%2027 30 60 0 0 0 0",
        );
        let catalog = BattlePassTemplateCatalog {
            source: None,
            templates: BTreeMap::from([(
                47,
                MissionTextOverride {
                    description_template: "Complete Quest {param_text}.".to_owned(),
                },
            )]),
        };
        let state = BattlePassState::default();

        assert!(apply_battle_pass_packet(&state, &catalog, &packet).expect("packet should apply"));

        let snapshot = state.snapshot();
        assert_eq!(
            catalog.render_description(&snapshot.missions[0]).as_deref(),
            Some("Complete Quest Angels vs. Demons 27.")
        );
    }

    #[test]
    fn bpp_progress_only_update_keeps_existing_rows() {
        let full_packet = PacketEnvelope::from_raw(
            PacketDirection::Received,
            "bpp 1 120 1 5 -200 2 300 4 1 2 0",
        );
        let progress_only_packet =
            PacketEnvelope::from_raw(PacketDirection::Received, "bpp 999 180 0");
        let state = BattlePassState::default();
        let catalog = BattlePassTemplateCatalog::default();

        apply_battle_pass_packet(&state, &catalog, &full_packet).expect("full packet should apply");
        apply_battle_pass_packet(&state, &catalog, &progress_only_packet)
            .expect("progress-only packet should apply");

        let snapshot = state.snapshot();
        assert_eq!(snapshot.rewards.bp_points, 180);
        assert!(!snapshot.rewards.premium_track_access);
        assert_eq!(snapshot.rewards.rows.len(), 1);
        let row = &snapshot.rewards.rows[0];
        assert_eq!(row.free_item_vnum, 200);
        assert_eq!(row.free_item_count, 2);
        assert_eq!(row.free_state, BattlePassRewardState::Claimable);
        assert!(row.free_style_flag);
        assert_eq!(row.premium_item_vnum, 300);
        assert_eq!(row.premium_item_count, 4);
        assert_eq!(row.premium_state, BattlePassRewardState::Claimed);
        assert!(!row.premium_style_flag);
    }

    #[test]
    fn bpt_packet_updates_rows_positionally() {
        let state = BattlePassState::default();
        state.replace_missions(BattlePassMissionListUpdate {
            panel_enabled: true,
            bp_bar_max: 1,
            header_u3: 2,
            header_u4: 3,
            missions: vec![
                BattlePassMissionRow::new(
                    1,
                    30,
                    0,
                    2,
                    10,
                    BattlePassMissionParameter::Number(1),
                    0,
                    0,
                    0,
                ),
                BattlePassMissionRow::new(
                    2,
                    31,
                    0,
                    10,
                    10,
                    BattlePassMissionParameter::Number(1),
                    0,
                    0,
                    0,
                ),
            ],
        });

        let packet = PacketEnvelope::from_raw(PacketDirection::Received, "bpt 1440 -997 -998");
        apply_battle_pass_packet(&state, &BattlePassTemplateCatalog::default(), &packet)
            .expect("timer packet should apply");

        let snapshot = state.snapshot();
        assert_eq!(snapshot.mission_panel.header_u0_minutes, Some(1440));
        assert_eq!(
            snapshot.missions[0].row_state,
            BattlePassMissionRowState::Expired
        );
        assert_eq!(
            snapshot.missions[1].row_state,
            BattlePassMissionRowState::Completed
        );
    }
}
