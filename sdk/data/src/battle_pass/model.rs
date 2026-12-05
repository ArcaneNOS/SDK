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
    pub(super) fn new(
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

    pub(super) fn refresh_state(&mut self) {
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
    pub(super) fn from_code(value: i16) -> Self {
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
