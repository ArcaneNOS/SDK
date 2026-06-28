use crate::motion::{DEFAULT_MOTION_HOTKEY, MotionHotkeyBinding, parse_hotkey_binding};
use crate::packets::{MotionEmoteDefinition, default_motion_emotes};
use arcane_sdk_runtime::IniDocument;
use zeroize::Zeroize;

const EMBEDDED_MOTION_EMOTE_CONFIG: &[u8] = include_bytes!(concat!(
    env!("OUT_DIR"),
    "/embedded_motion_emote_config.bin"
));

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MotionEmoteConfigEntry {
    pub definition: MotionEmoteDefinition,
    pub hotkey: Option<MotionHotkeyBinding>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct MotionEmoteCatalog {
    pub source: Option<String>,
    pub entries: Vec<MotionEmoteConfigEntry>,
}

impl MotionEmoteCatalog {
    pub fn load_default() -> Self {
        let source = Some("<embedded>".to_owned());
        let mut embedded = decode_embedded_config_text(EMBEDDED_MOTION_EMOTE_CONFIG);
        let document = IniDocument::parse(&embedded);
        embedded.zeroize();

        let mut entries = Vec::new();
        if let Some(section) = document.section("emotes") {
            for (entry_id, definition) in section {
                let Ok(entry_id) = entry_id.parse::<i32>() else {
                    continue;
                };
                if let Some(parsed) = parse_emote_entry(entry_id, definition) {
                    entries.push(parsed);
                }
            }
        }

        if entries.is_empty() {
            return Self::default_with_builtin();
        }

        Self { source, entries }
    }

    pub fn default_with_builtin() -> Self {
        Self {
            source: None,
            entries: default_motion_emotes()
                .into_iter()
                .map(|definition| MotionEmoteConfigEntry {
                    hotkey: if definition.entry_id == DEFAULT_MOTION_HOTKEY.entry_id {
                        Some(DEFAULT_MOTION_HOTKEY)
                    } else {
                        None
                    },
                    definition,
                })
                .collect(),
        }
    }

    pub fn definitions(&self) -> Vec<MotionEmoteDefinition> {
        self.entries
            .iter()
            .map(|entry| entry.definition.clone())
            .collect()
    }

    pub fn hotkeys(&self) -> Vec<MotionHotkeyBinding> {
        self.entries
            .iter()
            .filter_map(|entry| entry.hotkey)
            .collect()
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

fn parse_emote_entry(entry_id: i32, value: &str) -> Option<MotionEmoteConfigEntry> {
    let parts = value.split(',').map(str::trim).collect::<Vec<_>>();
    if parts.len() < 4 {
        return None;
    }

    let packet_motion_id = parts[0].parse::<i32>().ok()?;
    let slot_icon_id = parts[1].parse::<i16>().ok()?;
    let name = parts[2].to_owned();
    let detail = parts[3].to_owned();
    let hotkey = parts
        .get(4)
        .and_then(|hotkey| parse_hotkey_binding(hotkey, entry_id));

    Some(MotionEmoteConfigEntry {
        definition: MotionEmoteDefinition {
            entry_id,
            packet_motion_id,
            slot_icon_id,
            name,
            detail,
        },
        hotkey,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_motion_emote_line() {
        let parsed =
            parse_emote_entry(9000, "9000, 9000, Skull, Skull, Alt+1").expect("entry should parse");
        assert_eq!(parsed.definition.entry_id, 9000);
        assert_eq!(parsed.definition.packet_motion_id, 9000);
        assert_eq!(parsed.definition.slot_icon_id, 9000);
        assert_eq!(parsed.definition.name, "Skull");
        assert_eq!(parsed.hotkey, Some(DEFAULT_MOTION_HOTKEY));
    }

    #[test]
    fn parses_rainbow_smiley_without_hotkey() {
        let parsed = parse_emote_entry(9001, "1000, 4136, Rainbow Smiley, Rainbow Smiley")
            .expect("entry should parse");
        assert_eq!(parsed.definition.entry_id, 9001);
        assert_eq!(parsed.definition.packet_motion_id, 1000);
        assert_eq!(parsed.definition.slot_icon_id, 4136);
        assert_eq!(parsed.definition.name, "Rainbow Smiley");
        assert_eq!(parsed.hotkey, None);
    }
}
