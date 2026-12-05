use std::collections::BTreeMap;

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct RoleDisplayCatalog {
    pub source: Option<String>,
    pub color_overrides: BTreeMap<u16, u32>,
    pub prefix_overrides: BTreeMap<u16, String>,
}

impl RoleDisplayCatalog {
    pub fn load_default() -> Self {
        let mut catalog = Self::parse_ini(include_str!(concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/../../config/RoleColorConfig.ini"
        )));
        catalog.source = Some("<embedded>".to_owned());
        catalog
    }

    pub fn parse_ini(input: &str) -> Self {
        let mut catalog = Self::default();
        let mut role_aliases = BTreeMap::new();
        let mut pending_colors = Vec::new();
        let mut pending_prefixes = Vec::new();
        let mut section = String::new();
        for line in crate::ini::lines(input) {
            match line {
                crate::ini::IniLine::Section(name) => section = name.to_ascii_lowercase(),
                crate::ini::IniLine::Entry(key, value) => match section.as_str() {
                    "roleids" => {
                        if let Some(id) = parse_role_value(value) {
                            role_aliases.insert(key.to_ascii_lowercase(), id);
                        }
                    }
                    "rolecolors" => pending_colors.push((key, value)),
                    "roleprefixes" => pending_prefixes.push((key, value)),
                    _ => {}
                },
            }
        }

        for (role_token, color_token) in pending_colors {
            let Some(role_id) = resolve_role_token(role_token, &role_aliases) else {
                continue;
            };
            let Some(color) = parse_color_token(color_token) else {
                continue;
            };
            catalog.color_overrides.insert(role_id, color);
        }

        for (role_token, prefix) in pending_prefixes {
            let Some(role_id) = resolve_role_token(role_token, &role_aliases) else {
                continue;
            };
            catalog.prefix_overrides.insert(role_id, prefix.to_owned());
        }

        if catalog.color_overrides.is_empty() {
            apply_default_role_colors(&mut catalog.color_overrides);
        }

        catalog
    }

    pub fn resolve_color(&self, raw_role: u16) -> Option<(u16, u32)> {
        resolve_role_override(&self.color_overrides, raw_role)
    }

    pub fn resolve_prefix(&self, raw_role: u16) -> Option<(u16, String)> {
        resolve_role_override(&self.prefix_overrides, raw_role)
    }
}

fn apply_default_role_colors(colors: &mut BTreeMap<u16, u32>) {
    colors.entry(2).or_insert(pack_argb(0xC0, 0x00, 0xFF, 0xFF));
    colors.entry(8).or_insert(pack_argb(0xFF, 0xA5, 0x00, 0xFF));
    colors
        .entry(10)
        .or_insert(pack_argb(0xFF, 0x40, 0x40, 0xFF));
}

fn resolve_role_token(token: &str, aliases: &BTreeMap<String, u16>) -> Option<u16> {
    parse_role_value(token).or_else(|| aliases.get(&token.trim().to_ascii_lowercase()).copied())
}

fn parse_role_value(token: &str) -> Option<u16> {
    let token = token.trim();
    if token.is_empty() {
        return None;
    }
    if let Some(hex) = token
        .strip_prefix("0x")
        .or_else(|| token.strip_prefix("0X"))
    {
        return u16::from_str_radix(hex, 16).ok();
    }
    token.parse::<u16>().ok()
}

fn parse_color_token(token: &str) -> Option<u32> {
    let lowered = token.trim().to_ascii_lowercase();
    let named = match lowered.as_str() {
        "black" => Some(pack_argb(0x00, 0x00, 0x00, 0xFF)),
        "white" => Some(pack_argb(0xFF, 0xFF, 0xFF, 0xFF)),
        "red" => Some(pack_argb(0xFF, 0x00, 0x00, 0xFF)),
        "green" => Some(pack_argb(0x00, 0xFF, 0x00, 0xFF)),
        "blue" => Some(pack_argb(0x00, 0x00, 0xFF, 0xFF)),
        "yellow" => Some(pack_argb(0xFF, 0xFF, 0x00, 0xFF)),
        "orange" => Some(pack_argb(0xFF, 0xA5, 0x00, 0xFF)),
        "purple" => Some(pack_argb(0x80, 0x00, 0x80, 0xFF)),
        "pink" => Some(pack_argb(0xFF, 0xC0, 0xCB, 0xFF)),
        "cyan" => Some(pack_argb(0x00, 0xFF, 0xFF, 0xFF)),
        "gold" => Some(pack_argb(0xFF, 0xD7, 0x00, 0xFF)),
        "gray" | "grey" => Some(pack_argb(0x80, 0x80, 0x80, 0xFF)),
        "magenta" => Some(pack_argb(0xFF, 0x00, 0xFF, 0xFF)),
        _ => None,
    };
    if named.is_some() {
        return named;
    }

    let value = lowered
        .strip_prefix('#')
        .or_else(|| lowered.strip_prefix("0x"))
        .unwrap_or(&lowered);
    match value.len() {
        6 => u32::from_str_radix(value, 16).ok().map(|rgb| {
            let red = ((rgb >> 16) & 0xFF) as u8;
            let green = ((rgb >> 8) & 0xFF) as u8;
            let blue = (rgb & 0xFF) as u8;
            pack_argb(red, green, blue, 0xFF)
        }),
        8 => u32::from_str_radix(value, 16).ok().map(|argb| {
            let alpha = ((argb >> 24) & 0xFF) as u8;
            let red = ((argb >> 16) & 0xFF) as u8;
            let green = ((argb >> 8) & 0xFF) as u8;
            let blue = (argb & 0xFF) as u8;
            pack_argb(red, green, blue, alpha)
        }),
        _ => None,
    }
}

fn role_lookup_candidates(raw_role: u16) -> [u16; 4] {
    [
        raw_role,
        raw_role & !0x0004,
        raw_role & !0x0001,
        raw_role & !0x0005,
    ]
}

fn resolve_role_override<T: Clone>(
    overrides: &BTreeMap<u16, T>,
    raw_role: u16,
) -> Option<(u16, T)> {
    for candidate in role_lookup_candidates(raw_role) {
        if let Some(value) = overrides.get(&candidate) {
            return Some((candidate, value.clone()));
        }
    }

    None
}

fn pack_argb(red: u8, green: u8, blue: u8, alpha: u8) -> u32 {
    (u32::from(alpha) << 24) | (u32::from(red) << 16) | (u32::from(green) << 8) | u32::from(blue)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn role_display_catalog_parses_aliases_and_colors() {
        let catalog = RoleDisplayCatalog::parse_ini(
            r#"
            [RoleIds]
            hero = 0x10

            [RoleColors]
            hero = #112233
            8 = gold

            [RolePrefixes]
            hero = [Hero]
        "#,
        );

        assert_eq!(catalog.color_overrides.get(&0x10), Some(&0xFF112233));
        assert_eq!(catalog.color_overrides.get(&8), Some(&0xFFFFD700));
        assert_eq!(
            catalog.prefix_overrides.get(&0x10).map(String::as_str),
            Some("[Hero]")
        );
    }
}
