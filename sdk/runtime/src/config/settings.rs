use serde::{Deserialize, Serialize};
use std::path::PathBuf;

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct ClientConfig {
    pub manifest_path: Option<PathBuf>,
    pub expected_executable_name: String,
}

impl Default for ClientConfig {
    fn default() -> Self {
        Self {
            manifest_path: None,
            expected_executable_name: "NostaleClientX.exe".to_owned(),
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct RuntimeConfig {
    pub queue_capacity: usize,
    pub drop_on_backpressure: bool,
}

impl Default for RuntimeConfig {
    fn default() -> Self {
        Self {
            queue_capacity: 1024,
            drop_on_backpressure: true,
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(default)]
pub struct LoggingConfig {
    pub path: PathBuf,
    pub level: String,
    pub console_enabled: bool,
}

impl Default for LoggingConfig {
    fn default() -> Self {
        Self {
            path: PathBuf::from("dist/arcane-sdk.log"),
            level: "info".to_owned(),
            console_enabled: false,
        }
    }
}
