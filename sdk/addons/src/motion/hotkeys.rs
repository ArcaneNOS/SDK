use arcane_sdk_runtime::KeyBindEvent;

pub const DEFAULT_MOTION_ENTRY_ID: i32 = 9000;
pub const DEFAULT_MOTION_HOTKEY: MotionHotkeyBinding = MotionHotkeyBinding {
    key_code: 0x31,
    modifier: 2,
    entry_id: DEFAULT_MOTION_ENTRY_ID,
    consume: true,
};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct MotionHotkeyBinding {
    pub key_code: u16,
    pub modifier: u8,
    pub entry_id: i32,
    pub consume: bool,
}

impl MotionHotkeyBinding {
    pub fn matches(&self, event: KeyBindEvent) -> bool {
        normalize_key_code(self.key_code) == normalize_key_code(event.key_code)
            && self.modifier == event.modifier
    }

    pub fn display(self) -> String {
        format_key_bind(self.key_code, self.modifier)
    }
}

pub fn build_motion_display_name(name: &str, hotkey: Option<MotionHotkeyBinding>) -> String {
    match hotkey {
        Some(hotkey) => format!("{name} ({})", hotkey.display()),
        None => name.to_owned(),
    }
}

pub fn build_motion_detail_text(name: &str, hotkey: Option<MotionHotkeyBinding>) -> String {
    match hotkey {
        Some(hotkey) => format!("Double-click or press {} to cast {name}.", hotkey.display()),
        None => format!("Double-click to cast {name}."),
    }
}

fn normalize_key_code(key_code: u16) -> u16 {
    if key_code >= b'a' as u16 && key_code <= b'z' as u16 {
        key_code - 32
    } else {
        key_code
    }
}

pub fn format_key_bind(key_code: u16, modifier: u8) -> String {
    let mut out = String::new();
    if let Some(prefix) = format_key_modifier(modifier) {
        out.push_str(prefix);
    }
    out.push_str(format_key_code(key_code));
    out
}

pub fn format_key_modifier(modifier: u8) -> Option<&'static str> {
    match modifier {
        1 => Some("Shift + "),
        2 => Some("Alt + "),
        3 => Some("Alt + Shift + "),
        4 => Some("Ctrl + "),
        5 => Some("Ctrl + Shift + "),
        6 => Some("Ctrl + Alt + "),
        7 => Some("Ctrl + Alt + Shift + "),
        _ => None,
    }
}

pub fn format_key_code(key_code: u16) -> &'static str {
    match key_code {
        0x0D => "Enter",
        0x09 => "Tab",
        0x20 => "Space",
        0x1B => "Esc",
        0xBC => ",",
        0xBD => "-",
        0x30 => "0",
        0x31 => "1",
        0x32 => "2",
        0x33 => "3",
        0x34 => "4",
        0x35 => "5",
        0x36 => "6",
        0x37 => "7",
        0x38 => "8",
        0x39 => "9",
        0x41 => "A",
        0x42 => "B",
        0x43 => "C",
        0x44 => "D",
        0x45 => "E",
        0x46 => "F",
        0x47 => "G",
        0x48 => "H",
        0x49 => "I",
        0x4A => "J",
        0x4B => "K",
        0x4C => "L",
        0x4D => "M",
        0x4E => "N",
        0x4F => "O",
        0x50 => "P",
        0x51 => "Q",
        0x52 => "R",
        0x53 => "S",
        0x54 => "T",
        0x55 => "U",
        0x56 => "V",
        0x57 => "W",
        0x58 => "X",
        0x59 => "Y",
        0x5A => "Z",
        0x70 => "F1",
        0x71 => "F2",
        0x72 => "F3",
        0x73 => "F4",
        0x74 => "F5",
        0x75 => "F6",
        0x76 => "F7",
        0x77 => "F8",
        0x78 => "F9",
        0x79 => "F10",
        0x7A => "F11",
        0x7B => "F12",
        _ => "?",
    }
}

pub fn parse_hotkey_binding(text: &str, entry_id: i32) -> Option<MotionHotkeyBinding> {
    let normalized = text
        .split('+')
        .map(str::trim)
        .filter(|token| !token.is_empty())
        .collect::<Vec<_>>();
    if normalized.is_empty() {
        return None;
    }

    let mut modifier = 0u8;
    for token in &normalized[..normalized.len().saturating_sub(1)] {
        match token.to_ascii_lowercase().as_str() {
            "shift" => modifier |= 0x01,
            "alt" => modifier |= 0x02,
            "ctrl" | "control" => modifier |= 0x04,
            _ => return None,
        }
    }

    let key_code = match normalized.last()?.to_ascii_uppercase().as_str() {
        "ENTER" => 0x0D,
        "TAB" => 0x09,
        "SPACE" => 0x20,
        "ESC" => 0x1B,
        "," => 0xBC,
        "-" => 0xBD,
        "&" => 0x31,
        value if value.len() == 1 => value.as_bytes()[0] as u16,
        value if value.starts_with('F') => {
            let suffix = value.strip_prefix('F')?;
            let index = suffix.parse::<u16>().ok()?;
            (0x70u16).checked_add(index.checked_sub(1)?)?
        }
        _ => return None,
    };

    Some(MotionHotkeyBinding {
        key_code,
        modifier,
        entry_id,
        consume: true,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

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
