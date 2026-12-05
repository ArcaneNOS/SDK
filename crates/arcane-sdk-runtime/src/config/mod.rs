mod features;
mod security;
mod settings;

use anyhow::Context;
pub use features::*;
pub use security::SecurityConfig;
use serde::{Deserialize, Serialize};
pub use settings::{ClientConfig, LoggingConfig, RuntimeConfig};
use std::path::{Path, PathBuf};

fn default_enabled() -> bool {
    true
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct SdkConfig {
    pub client: ClientConfig,
    pub runtime: RuntimeConfig,
    pub logging: LoggingConfig,
    pub features: FeaturesConfig,
    pub addons: AddonsConfig,
    pub security: SecurityConfig,
}

impl SdkConfig {
    pub fn from_toml_str(input: &str) -> anyhow::Result<Self> {
        Ok(toml::from_str(input.trim_start_matches('\u{feff}'))?)
    }

    pub fn load(path: impl AsRef<Path>) -> anyhow::Result<Self> {
        let path = path.as_ref();
        let input =
            std::fs::read_to_string(path).with_context(|| format!("reading {}", path.display()))?;
        Self::from_toml_str(&input).with_context(|| format!("parsing {}", path.display()))
    }

    pub fn load_or_default(path: impl AsRef<Path>) -> anyhow::Result<Self> {
        match Self::load(path) {
            Err(error)
                if error
                    .downcast_ref::<std::io::Error>()
                    .is_some_and(|cause| cause.kind() == std::io::ErrorKind::NotFound) =>
            {
                Ok(Self::default())
            }
            result => result,
        }
    }
}

#[derive(Debug, Clone, Default)]
pub struct SdkConfigBuilder {
    inner: SdkConfig,
}

impl SdkConfigBuilder {
    pub fn new() -> Self {
        Self::default()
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
