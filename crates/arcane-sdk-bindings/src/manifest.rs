use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::path::Path;

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct ClientManifest {
    pub metadata: ManifestMetadata,
    pub fingerprint: ExecutableFingerprint,
    #[serde(default)]
    pub symbols: BTreeMap<String, ManifestSymbol>,
    #[serde(default)]
    pub singletons: BTreeMap<String, SingletonEntry>,
    #[serde(default)]
    pub layouts: BTreeMap<String, LayoutEntry>,
}

impl ClientManifest {
    pub fn from_toml_str(input: &str) -> Result<Self, toml::de::Error> {
        toml::from_str(input)
    }

    pub fn load(path: impl AsRef<Path>) -> Result<Self, ManifestLoadError> {
        let path = path.as_ref();
        let input = std::fs::read_to_string(path).map_err(|source| ManifestLoadError::Io {
            path: path.to_path_buf(),
            source,
        })?;
        Self::from_toml_str(&input).map_err(|source| ManifestLoadError::Parse {
            path: path.to_path_buf(),
            source,
        })
    }

    pub fn symbol(&self, name: &str) -> Option<&ManifestSymbol> {
        self.symbols.get(name)
    }

    pub fn singleton(&self, name: &str) -> Option<&SingletonEntry> {
        self.singletons.get(name)
    }

    pub fn layout(&self, name: &str) -> Option<&LayoutEntry> {
        self.layouts.get(name)
    }
}

#[derive(Debug, thiserror::Error)]
pub enum ManifestLoadError {
    #[error("failed reading manifest {path}: {source}")]
    Io {
        path: std::path::PathBuf,
        #[source]
        source: std::io::Error,
    },
    #[error("failed parsing manifest {path}: {source}")]
    Parse {
        path: std::path::PathBuf,
        #[source]
        source: toml::de::Error,
    },
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct ManifestMetadata {
    pub sdk_name: String,
    pub generator: String,
    pub generated_at_utc: String,
    pub target_triple: String,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct ExecutableFingerprint {
    pub executable_name: String,
    pub file_version: String,
    pub sha256: String,
    pub disk_size: u64,
    pub preferred_base_address: u32,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct ManifestSymbol {
    pub resolved_va: u32,
    #[serde(default)]
    pub deref_depth: u8,
    #[serde(default)]
    pub ghidra_func: Option<String>,
    #[serde(default)]
    pub offset_in_func: Option<u32>,
    #[serde(default)]
    pub expected_bytes: Option<String>,
    #[serde(default)]
    pub overwrite_len: Option<u32>,
    #[serde(default)]
    pub abi: Option<String>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HookContract {
    pub expected_bytes: Vec<u8>,
    pub overwrite_len: u32,
    pub abi: String,
}

#[derive(Debug, thiserror::Error)]
pub enum HookContractError {
    #[error("expected_bytes must contain an even number of hex digits")]
    OddHexLength,
    #[error("expected_bytes contains invalid hex")]
    InvalidHex,
    #[error("expected byte count {actual} does not match overwrite_len {expected}")]
    LengthMismatch { actual: usize, expected: u32 },
    #[error("hook ABI must not be empty")]
    EmptyAbi,
}

impl ManifestSymbol {
    pub fn hook_contract(&self) -> Result<Option<HookContract>, HookContractError> {
        let Some(encoded) = self.expected_bytes.as_deref() else {
            return Ok(None);
        };
        if encoded.len() % 2 != 0 {
            return Err(HookContractError::OddHexLength);
        }
        let expected_bytes = hex::decode(encoded).map_err(|_| HookContractError::InvalidHex)?;
        let overwrite_len = self.overwrite_len.unwrap_or(expected_bytes.len() as u32);
        if expected_bytes.len() != overwrite_len as usize {
            return Err(HookContractError::LengthMismatch {
                actual: expected_bytes.len(),
                expected: overwrite_len,
            });
        }
        let abi = self.abi.clone().unwrap_or_default();
        if abi.trim().is_empty() {
            return Err(HookContractError::EmptyAbi);
        }
        Ok(Some(HookContract {
            expected_bytes,
            overwrite_len,
            abi,
        }))
    }
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct SingletonEntry {
    pub class_name: String,
    pub indirection: u8,
}

#[derive(Debug, Clone, Default, Serialize, Deserialize)]
pub struct LayoutEntry {
    #[serde(default)]
    pub size: Option<u32>,
    pub source_file: String,
    #[serde(default)]
    pub offsets: BTreeMap<String, u32>,
}
