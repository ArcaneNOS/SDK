use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct FeaturesConfig {
    pub character: CharacterFeatureConfig,
    pub connection: ToggleConfig,
    pub discord: DiscordFeatureConfig,
    pub map: ToggleConfig,
    pub game_file: ToggleConfig,
    pub battle_pass: BattlePassFeatureConfig,
    pub community_quests: ToggleConfig,
    pub packet: ToggleConfig,
    pub raid_list: ToggleConfig,
    pub raid_box_drop: ToggleConfig,
    pub ui: UiFeatureConfig,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct CharacterFeatureConfig {
    pub enabled: bool,
    pub role_name_override_enabled: bool,
    pub wing_override_enabled: bool,
}

impl Default for CharacterFeatureConfig {
    fn default() -> Self {
        Self {
            enabled: true,
            role_name_override_enabled: true,
            wing_override_enabled: true,
        }
    }
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct AddonsConfig {
    pub ranked_widget: ToggleConfig,
    pub motion_emote: ToggleConfig,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct ToggleConfig {
    pub enabled: bool,
}

impl ToggleConfig {
    pub fn enabled() -> Self {
        Self { enabled: true }
    }
}

impl Default for ToggleConfig {
    fn default() -> Self {
        Self::enabled()
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct UiFeatureConfig {
    pub enabled: bool,
    pub standard_info_resize_enabled: bool,
    pub upgrade_bar_timing_enabled: bool,
    pub companion_skill_bar_merge_enabled: bool,
}

impl Default for UiFeatureConfig {
    fn default() -> Self {
        Self {
            enabled: true,
            standard_info_resize_enabled: true,
            upgrade_bar_timing_enabled: true,
            companion_skill_bar_merge_enabled: true,
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct DiscordFeatureConfig {
    pub enabled: bool,
    pub application_id: u64,
}

impl Default for DiscordFeatureConfig {
    fn default() -> Self {
        Self {
            enabled: true,
            application_id: 0,
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct BattlePassFeatureConfig {
    pub enabled: bool,
    pub mission_text_overrides: BTreeMap<i32, MissionTextOverride>,
}

impl Default for BattlePassFeatureConfig {
    fn default() -> Self {
        Self {
            enabled: true,
            mission_text_overrides: BTreeMap::new(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct MissionTextOverride {
    pub description_template: String,
}
