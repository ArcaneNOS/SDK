use crate::motion::{DEFAULT_MOTION_HOTKEY, MotionHotkeyBinding, parse_hotkey_binding};
use crate::packets::{MotionEmoteDefinition, default_motion_emotes};
use arcane_sdk_runtime::IniDocument;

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
        let input = include_str!(concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/../../config/MotionEmoteConfig.ini"
        ));
        let mut catalog = Self::parse_ini(input);
        if !catalog.entries.is_empty() {
            catalog.source = Some("<embedded>".to_owned());
            return catalog;
        }
        Self::default_with_builtin()
    }

    pub fn parse_ini(input: &str) -> Self {
        let document = IniDocument::parse(input);
        let entries = document
            .section("emotes")
            .into_iter()
            .flatten()
            .filter_map(|(id, value)| parse_emote_entry(id.parse().ok()?, value))
            .collect();
        Self {
            source: None,
            entries,
        }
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

fn parse_emote_entry(entry_id: i32, value: &str) -> Option<MotionEmoteConfigEntry> {
    let mut fields = value.split(',').map(str::trim);
    let packet_motion_id = fields.next()?.parse().ok()?;
    let slot_icon_id = fields.next()?.parse().ok()?;
    let name = fields.next()?.to_owned();
    let detail = fields.next()?.to_owned();
    let hotkey = fields
        .next()
        .and_then(|value| parse_hotkey_binding(value, entry_id));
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
}
