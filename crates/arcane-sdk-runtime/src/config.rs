use once_cell::sync::Lazy;
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct SdkConfig {
    #[serde(default)]
    pub client: ClientConfig,
    #[serde(default)]
    pub runtime: RuntimeConfig,
    #[serde(default)]
    pub logging: LoggingConfig,
    #[serde(default)]
    pub features: FeaturesConfig,
    #[serde(default)]
    pub addons: AddonsConfig,
    #[serde(default)]
    pub security: SecurityConfig,
}

impl Default for SdkConfig {
    fn default() -> Self {
        Self {
            client: ClientConfig::default(),
            runtime: RuntimeConfig::default(),
            logging: LoggingConfig::default(),
            features: FeaturesConfig::default(),
            addons: AddonsConfig::default(),
            security: SecurityConfig::default(),
        }
    }
}

impl SdkConfig {
    pub fn from_toml_str(input: &str) -> anyhow::Result<Self> {
        Ok(toml::from_str(input)?)
    }

    pub fn load(path: impl AsRef<Path>) -> anyhow::Result<Self> {
        let input = std::fs::read_to_string(path)?;
        Self::from_toml_str(&input)
    }

    pub fn load_or_default(path: impl AsRef<Path>) -> anyhow::Result<Self> {
        let path = path.as_ref();
        if path.exists() {
            Self::load(path)
        } else {
            Ok(Self::default())
        }
    }
}

#[derive(Debug, Clone)]
pub struct SdkConfigBuilder {
    inner: SdkConfig,
}

impl SdkConfigBuilder {
    pub fn new() -> Self {
        Self {
            inner: SdkConfig::default(),
        }
    }

    pub fn with_manifest_path(mut self, manifest_path: impl Into<PathBuf>) -> Self {
        self.inner.client.manifest_path = Some(manifest_path.into());
        self
    }

    pub fn with_runtime_queue_capacity(mut self, queue_capacity: usize) -> Self {
        self.inner.runtime.queue_capacity = queue_capacity.max(1);
        self
    }

    pub fn enable_security(mut self, enabled: bool) -> Self {
        self.inner.security.enabled = enabled;
        self
    }

    pub fn build(self) -> SdkConfig {
        self.inner
    }
}

impl Default for SdkConfigBuilder {
    fn default() -> Self {
        Self::new()
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ClientConfig {
    #[serde(default)]
    pub manifest_path: Option<PathBuf>,
    #[serde(default = "default_executable_name")]
    pub expected_executable_name: String,
}

impl Default for ClientConfig {
    fn default() -> Self {
        Self {
            manifest_path: None,
            expected_executable_name: default_executable_name(),
        }
    }
}

fn default_executable_name() -> String {
    "NostaleClientX.exe".to_owned()
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct RuntimeConfig {
    #[serde(default = "default_queue_capacity")]
    pub queue_capacity: usize,
    #[serde(default = "default_drop_on_backpressure")]
    pub drop_on_backpressure: bool,
}

impl Default for RuntimeConfig {
    fn default() -> Self {
        Self {
            queue_capacity: default_queue_capacity(),
            drop_on_backpressure: default_drop_on_backpressure(),
        }
    }
}

fn default_queue_capacity() -> usize {
    1024
}

fn default_drop_on_backpressure() -> bool {
    true
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct LoggingConfig {
    #[serde(default = "default_log_path")]
    pub path: PathBuf,
    #[serde(default = "default_log_level")]
    pub level: String,
    #[serde(default)]
    pub console_enabled: bool,
}

impl Default for LoggingConfig {
    fn default() -> Self {
        Self {
            path: default_log_path(),
            level: default_log_level(),
            console_enabled: false,
        }
    }
}

fn default_log_path() -> PathBuf {
    PathBuf::from("dist/arcane-sdk.log")
}

fn default_log_level() -> String {
    "info".to_owned()
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct FeaturesConfig {
    #[serde(default)]
    pub character: CharacterFeatureConfig,
    #[serde(default)]
    pub connection: ToggleConfig,
    #[serde(default)]
    pub discord: DiscordFeatureConfig,
    #[serde(default)]
    pub map: ToggleConfig,
    #[serde(default)]
    pub game_file: ToggleConfig,
    #[serde(default)]
    pub battle_pass: BattlePassFeatureConfig,
    #[serde(default)]
    pub community_quests: ToggleConfig,
    #[serde(default)]
    pub packet: ToggleConfig,
    #[serde(default)]
    pub raid_list: ToggleConfig,
    #[serde(default)]
    pub raid_box_drop: ToggleConfig,
    #[serde(default)]
    pub ui: UiFeatureConfig,
}

impl Default for FeaturesConfig {
    fn default() -> Self {
        Self {
            character: CharacterFeatureConfig::default(),
            connection: ToggleConfig::enabled(),
            discord: DiscordFeatureConfig::default(),
            map: ToggleConfig::enabled(),
            game_file: ToggleConfig::enabled(),
            battle_pass: BattlePassFeatureConfig::default(),
            community_quests: ToggleConfig::enabled(),
            packet: ToggleConfig::enabled(),
            raid_list: ToggleConfig::enabled(),
            raid_box_drop: ToggleConfig::enabled(),
            ui: UiFeatureConfig::default(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct CharacterFeatureConfig {
    #[serde(default = "default_enabled")]
    pub enabled: bool,
    #[serde(default = "default_enabled")]
    pub role_name_override_enabled: bool,
    #[serde(default = "default_enabled")]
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

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct AddonsConfig {
    #[serde(default)]
    pub ranked_widget: ToggleConfig,
    #[serde(default)]
    pub motion_emote: ToggleConfig,
}

impl Default for AddonsConfig {
    fn default() -> Self {
        Self {
            ranked_widget: ToggleConfig::enabled(),
            motion_emote: ToggleConfig::enabled(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct ToggleConfig {
    #[serde(default = "default_enabled")]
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

fn default_enabled() -> bool {
    true
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct UiFeatureConfig {
    #[serde(default = "default_enabled")]
    pub enabled: bool,
    #[serde(default = "default_enabled")]
    pub standard_info_resize_enabled: bool,
    #[serde(default = "default_enabled")]
    pub upgrade_bar_timing_enabled: bool,
    #[serde(default = "default_enabled")]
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
pub struct DiscordFeatureConfig {
    #[serde(default = "default_enabled")]
    pub enabled: bool,
    #[serde(default)]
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
pub struct BattlePassFeatureConfig {
    #[serde(default = "default_enabled")]
    pub enabled: bool,
    #[serde(default)]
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

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct SecurityConfig {
    #[serde(default)]
    pub enabled: bool,
    #[serde(default)]
    pub verify_on_start: bool,
    #[serde(default = "default_enabled")]
    pub block_debugger: bool,
    #[serde(default = "default_enabled")]
    pub block_suspicious_modules: bool,
    #[serde(default = "default_enabled")]
    pub block_new_modules: bool,
    #[serde(default)]
    pub block_virtual_machine: bool,
    #[serde(default = "default_security_scan_interval_ms")]
    pub scan_interval_ms: u64,
    #[serde(default = "default_module_baseline_warmup_ms")]
    pub module_baseline_warmup_ms: u64,
    #[serde(default = "default_suspicious_module_names")]
    pub suspicious_module_names: Vec<String>,
    #[serde(default)]
    pub allowed_runtime_module_names: Vec<String>,
    #[serde(default)]
    pub allowed_hypervisor_vendors: Vec<String>,
}

impl Default for SecurityConfig {
    fn default() -> Self {
        Self {
            enabled: false,
            verify_on_start: false,
            block_debugger: true,
            block_suspicious_modules: true,
            block_new_modules: true,
            block_virtual_machine: false,
            scan_interval_ms: default_security_scan_interval_ms(),
            module_baseline_warmup_ms: default_module_baseline_warmup_ms(),
            suspicious_module_names: default_suspicious_module_names(),
            allowed_runtime_module_names: Vec::new(),
            allowed_hypervisor_vendors: Vec::new(),
        }
    }
}

fn default_security_scan_interval_ms() -> u64 {
    500
}

fn default_module_baseline_warmup_ms() -> u64 {
    15_000
}

static DEFAULT_SUSPICIOUS_MODULE_NAMES: Lazy<Vec<String>> = Lazy::new(|| {
    DEFAULT_SUSPICIOUS_MODULE_NAMES_ENCODED
        .iter()
        .map(|encoded| decode_obfuscated_security_string(encoded))
        .collect()
});

const DEFAULT_SUSPICIOUS_MODULE_NAMES_ENCODED: &[&[u8]] = &[
    &[
        0xF5, 0x81, 0xA9, 0x4E, 0x76, 0x00, 0x16, 0x3C, 0xD7, 0xFF, 0x91, 0xF9, 0x4E, 0x61, 0x0C,
    ],
    &[
        0xF5, 0x81, 0xA9, 0x4E, 0x76, 0x00, 0x16, 0x3C, 0xD7, 0xFF, 0x91, 0xFA, 0x43, 0x3E, 0x58,
        0x75, 0x88, 0xDD, 0xF0, 0x93,
    ],
    &[
        0xF5, 0x81, 0xA9, 0x4E, 0x76, 0x00, 0x16, 0x3C, 0xD7, 0xFF, 0x91, 0xFA, 0x52, 0x35, 0x56,
        0x1C, 0x90, 0x8D, 0xB2, 0x9B, 0xBE, 0x59,
    ],
    &[
        0xF0, 0x9B, 0xA5, 0x4B, 0x63, 0x48, 0x19, 0x3C, 0xDB, 0xFF, 0x80, 0xF9, 0x4E, 0x61, 0x0C,
    ],
    &[
        0xF0, 0x9B, 0xA5, 0x4B, 0x63, 0x48, 0x1F, 0x3A, 0xDA, 0xF6, 0x91, 0xA3, 0x04, 0x69, 0x0C,
        0x2F,
    ],
    &[0xE5, 0x8A, 0xB5, 0x43, 0x6E, 0x04, 0x56, 0x3F, 0xD2, 0xFD],
    &[
        0xE5, 0x8A, 0xB5, 0x43, 0x6E, 0x04, 0x27, 0x33, 0xD7, 0xF5, 0x91, 0xF9, 0x4E, 0x61, 0x0C,
    ],
    &[
        0xC2, 0x80, 0xB8, 0x4E, 0x6C, 0x20, 0x16, 0x3C, 0xD7, 0xFF, 0x91, 0xF9, 0x4E, 0x61, 0x0C,
    ],
    &[0xEE, 0xDA, 0xFE, 0x4B, 0x60, 0x02, 0x56, 0x3F, 0xD2, 0xFD],
    &[0xEE, 0xDF, 0xF8, 0x4B, 0x60, 0x02, 0x56, 0x3F, 0xD2, 0xFD],
];

fn default_suspicious_module_names() -> Vec<String> {
    DEFAULT_SUSPICIOUS_MODULE_NAMES.clone()
}

fn decode_obfuscated_security_string(encoded: &[u8]) -> String {
    let mut decoded = encoded.to_vec();
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= security_string_mask(index);
    }
    String::from_utf8(decoded).expect("encoded security string must be utf-8")
}

fn security_string_mask(index: usize) -> u8 {
    0xA7 ^ (((index.wrapping_mul(29)).wrapping_add(0x31)) & 0xFF) as u8
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn config_builder_overrides_queue_capacity() {
        let config = SdkConfigBuilder::new()
            .with_runtime_queue_capacity(64)
            .enable_security(true)
            .build();
        assert_eq!(config.runtime.queue_capacity, 64);
        assert!(config.security.enabled);
    }

    #[test]
    fn checked_in_payload_config_keeps_console_disabled() {
        let config_path =
            PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../config/arcane-sdk.toml");
        let config = SdkConfig::load(config_path).expect("checked-in SDK config should parse");

        assert!(config.client.manifest_path.is_none());
        assert!(!config.logging.console_enabled);
    }

    #[test]
    fn checked_in_payload_config_keeps_complete_ui_features_enabled() {
        let config_path =
            PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../config/arcane-sdk.toml");
        let config = SdkConfig::load(config_path).expect("checked-in SDK config should parse");

        assert!(config.features.map.enabled);
        assert!(config.features.ui.enabled);
        assert!(config.features.ui.companion_skill_bar_merge_enabled);
        assert!(config.addons.ranked_widget.enabled);
    }

    #[test]
    fn checked_in_payload_config_uses_runtime_hardening() {
        let config_path =
            PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../config/arcane-sdk.toml");
        let config = SdkConfig::load(config_path).expect("checked-in SDK config should parse");

        assert!(config.security.enabled);
        assert!(config.security.block_debugger);
        assert!(config.security.block_suspicious_modules);
        assert!(config.security.block_virtual_machine);
    }

    #[test]
    fn security_defaults_include_hardening_blocklist() {
        let config = SdkConfig::default();
        assert!(config.security.block_debugger);
        assert!(config.security.block_suspicious_modules);
        assert!(config.security.block_new_modules);
        assert_eq!(config.security.scan_interval_ms, 500);
        assert_eq!(config.security.module_baseline_warmup_ms, 15_000);
        assert!(
            config
                .security
                .suspicious_module_names
                .iter()
                .any(|name| name == "frida-gadget.dll")
        );
    }
}
