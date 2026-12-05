use super::default_enabled;
use once_cell::sync::Lazy;
use serde::{Deserialize, Serialize};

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
