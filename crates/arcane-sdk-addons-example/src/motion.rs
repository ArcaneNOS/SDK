use crate::packets::{MotionEmoteDefinition, default_motion_emotes};
use anyhow::Context;
use arcane_sdk_bindings::ClientPacketGateway;
use arcane_sdk_features::PlayerCharacterState;
use arcane_sdk_runtime::KeyBindEvent;
use std::collections::BTreeMap;
use std::ffi::CStr;

pub use crate::hotkeys::{
    DEFAULT_MOTION_ENTRY_ID, DEFAULT_MOTION_HOTKEY, MotionHotkeyBinding, build_motion_detail_text,
    build_motion_display_name, format_key_bind, parse_hotkey_binding,
};
#[derive(Clone)]
pub struct MotionEmoteClient {
    gateway: ClientPacketGateway,
    player_state: PlayerCharacterState,
    definitions: BTreeMap<i32, MotionEmoteDefinition>,
}

impl MotionEmoteClient {
    pub fn new(
        gateway: ClientPacketGateway,
        player_state: PlayerCharacterState,
        definitions: impl IntoIterator<Item = MotionEmoteDefinition>,
    ) -> Self {
        let definitions = definitions
            .into_iter()
            .map(|definition| (definition.entry_id, definition))
            .collect();
        Self {
            gateway,
            player_state,
            definitions,
        }
    }

    pub fn definition_count(&self) -> usize {
        self.definitions.len()
    }

    pub fn has_entry(&self, entry_id: i32) -> bool {
        self.definitions.contains_key(&entry_id)
    }

    pub fn definitions(&self) -> Vec<MotionEmoteDefinition> {
        self.definitions.values().cloned().collect()
    }

    pub fn send_entry(&self, entry_id: i32) -> anyhow::Result<()> {
        let Some(definition) = self.definitions.get(&entry_id) else {
            anyhow::bail!("unknown motion entry id");
        };
        self.send_motion_id(entry_id, definition.packet_motion_id)
    }

    pub fn send_motion_id(&self, _entry_id: i32, motion_id: i32) -> anyhow::Result<()> {
        self.player_state.refresh();
        let character_id = self
            .player_state
            .snapshot()
            .character_id
            .context("player character id is unavailable for motion")?;
        let mut packet = [0u8; 64];
        let packet = Self::format_packet_into(&mut packet, character_id, motion_id)
            .context("motion packet buffer was too small")?;
        self.gateway.send_cstr(packet)?;
        Ok(())
    }

    fn format_packet_into(
        buffer: &mut [u8; 64],
        character_id: i32,
        motion_id: i32,
    ) -> Option<&CStr> {
        let mut cursor = 0;
        push_bytes(buffer, &mut cursor, b"guri 10 0 ")?;
        push_i32(buffer, &mut cursor, character_id)?;
        push_bytes(buffer, &mut cursor, b" ")?;
        push_i32(buffer, &mut cursor, motion_id)?;
        push_byte(buffer, &mut cursor, 0)?;
        CStr::from_bytes_until_nul(&buffer[..cursor]).ok()
    }

    #[cfg(test)]
    fn format_packet(character_id: i32, motion_id: i32) -> String {
        let mut packet = [0u8; 64];
        Self::format_packet_into(&mut packet, character_id, motion_id)
            .expect("test packet should fit")
            .to_string_lossy()
            .into_owned()
    }
}

fn push_bytes(buffer: &mut [u8], cursor: &mut usize, bytes: &[u8]) -> Option<()> {
    if buffer.len().saturating_sub(*cursor) < bytes.len() {
        return None;
    }
    buffer[*cursor..*cursor + bytes.len()].copy_from_slice(bytes);
    *cursor += bytes.len();
    Some(())
}

fn push_byte(buffer: &mut [u8], cursor: &mut usize, byte: u8) -> Option<()> {
    if *cursor >= buffer.len() {
        return None;
    }
    buffer[*cursor] = byte;
    *cursor += 1;
    Some(())
}

fn push_i32(buffer: &mut [u8], cursor: &mut usize, value: i32) -> Option<()> {
    if value == 0 {
        return push_byte(buffer, cursor, b'0');
    }

    let mut value = value as i64;
    if value < 0 {
        push_byte(buffer, cursor, b'-')?;
        value = -value;
    }

    let mut digits = [0u8; 20];
    let mut digit_count = 0;
    while value != 0 {
        digits[digit_count] = b'0' + (value % 10) as u8;
        digit_count += 1;
        value /= 10;
    }
    for digit in digits[..digit_count].iter().rev() {
        push_byte(buffer, cursor, *digit)?;
    }
    Some(())
}

#[derive(Clone)]
pub struct MotionEmoteDispatcher {
    client: MotionEmoteClient,
    hotkeys: Vec<MotionHotkeyBinding>,
}

impl MotionEmoteDispatcher {
    pub fn new(client: MotionEmoteClient, hotkeys: Vec<MotionHotkeyBinding>) -> Self {
        Self { client, hotkeys }
    }

    pub fn client(&self) -> &MotionEmoteClient {
        &self.client
    }

    pub fn hotkeys(&self) -> &[MotionHotkeyBinding] {
        &self.hotkeys
    }

    pub fn matches_key_bind(&self, event: KeyBindEvent) -> bool {
        self.hotkeys.iter().any(|binding| binding.matches(event))
    }

    pub fn try_handle_key_bind(&self, event: KeyBindEvent) -> bool {
        for binding in &self.hotkeys {
            if !binding.matches(event) {
                continue;
            }

            if let Err(error) = self.client.send_entry(binding.entry_id) {
                log::warn!(
                    "Motion hotkey {} matched but the packet send failed: {error:#}",
                    binding.display()
                );
            }

            return binding.consume;
        }

        false
    }
}

pub fn default_motion_definitions() -> Vec<MotionEmoteDefinition> {
    default_motion_emotes()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn formats_motion_packets_consistently() {
        assert_eq!(
            MotionEmoteClient::format_packet(4321, 9988),
            "guri 10 0 4321 9988"
        );
    }

    #[test]
    fn default_hotkey_formats_like_legacy_cpp() {
        assert_eq!(DEFAULT_MOTION_HOTKEY.display(), "Alt + 1");
    }

    #[test]
    fn hotkey_matching_uses_raw_keybind_values() {
        assert!(DEFAULT_MOTION_HOTKEY.matches(KeyBindEvent {
            key_code: 0x31,
            modifier: 2,
        }));
        assert!(!DEFAULT_MOTION_HOTKEY.matches(KeyBindEvent {
            key_code: 0x31,
            modifier: 1,
        }));
    }

    #[test]
    fn parses_text_hotkeys() {
        let binding = parse_hotkey_binding("Alt+&", 9000).expect("hotkey should parse");
        assert_eq!(binding.key_code, 0x31);
        assert_eq!(binding.modifier, 2);
        assert_eq!(binding.display(), "Alt + 1");
    }

    #[test]
    fn parses_digit_alias_for_top_row_one() {
        let binding = parse_hotkey_binding("Alt+1", 9000).expect("hotkey should parse");
        assert_eq!(binding.key_code, 0x31);
        assert_eq!(binding.modifier, 2);
        assert_eq!(binding.display(), "Alt + 1");
    }
}
