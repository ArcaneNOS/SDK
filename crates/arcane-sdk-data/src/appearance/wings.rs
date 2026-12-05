use crate::ini::IniDocument;
use std::collections::BTreeMap;

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct WingDisplayCatalog {
    pub source: Option<String>,
    pub raw_overrides_by_raw_id: BTreeMap<i32, i32>,
    pub style_level_overrides: BTreeMap<i32, BTreeMap<i32, i32>>,
}

impl WingDisplayCatalog {
    pub fn load_default() -> Self {
        let mut catalog = Self::parse_ini(include_str!(concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/../../config/WingConfig.ini"
        )));
        catalog.source = Some("<embedded>".to_owned());
        catalog
    }

    pub fn parse_ini(input: &str) -> Self {
        let document = IniDocument::parse(input);
        let mut catalog = Self::default();
        let mut style_aliases = default_wing_style_aliases();

        if let Some(section) = document.section("wingoverrides") {
            for (raw_id, desired_id) in section {
                let Ok(raw_id) = raw_id.parse::<i32>() else {
                    continue;
                };
                let Ok(desired_id) = desired_id.parse::<i32>() else {
                    continue;
                };
                catalog.raw_overrides_by_raw_id.insert(raw_id, desired_id);
            }
        }

        if let Some(section) = document.section("styleids") {
            for (alias, style_id) in section {
                let Ok(style_id) = style_id.parse::<i32>() else {
                    continue;
                };
                style_aliases.insert(alias.trim().to_ascii_lowercase(), style_id);
            }
        }

        if let Some(section) = document.section("additionalwings") {
            for (style_and_level, desired_id) in section {
                let Some((style_token, level_token)) = split_style_level_key(style_and_level)
                else {
                    continue;
                };
                let Some(style_id) = resolve_wing_style_token(style_token, &style_aliases) else {
                    continue;
                };
                let Ok(level) = level_token.parse::<i32>() else {
                    continue;
                };
                let Ok(desired_id) = desired_id.parse::<i32>() else {
                    continue;
                };
                catalog
                    .style_level_overrides
                    .entry(style_id)
                    .or_default()
                    .insert(level, desired_id);
            }
        }

        catalog
    }

    pub fn resolve(&self, raw_wing_id: i32) -> Option<i32> {
        self.raw_overrides_by_raw_id.get(&raw_wing_id).copied()
    }

    pub fn resolve_pre(&self, style_id: i32, level: i32) -> Option<i32> {
        self.style_level_overrides
            .get(&style_id)
            .and_then(|levels| levels.get(&level))
            .copied()
    }

    pub fn style_override_count(&self) -> usize {
        self.style_level_overrides.values().map(BTreeMap::len).sum()
    }
}

fn default_wing_style_aliases() -> BTreeMap<String, i32> {
    BTreeMap::from([
        ("no_skin".to_string(), 0),
        ("angel_wing".to_string(), 1),
        ("demon_wing".to_string(), 2),
        ("fire_wing".to_string(), 3),
        ("ice_wing".to_string(), 4),
        ("no_skin_2".to_string(), 5),
        ("titan_wing".to_string(), 6),
        ("archangel_wing".to_string(), 7),
        ("archdemon_wing".to_string(), 8),
        ("blazing_fire_wing".to_string(), 9),
        ("frosty_ice_wing".to_string(), 10),
        ("golden_wing".to_string(), 11),
        ("onyx_wing".to_string(), 12),
        ("fairy_wing".to_string(), 13),
        ("mega_titan_wing".to_string(), 14),
        ("zephyr_wing".to_string(), 15),
        ("lightning_wing".to_string(), 16),
        ("blade_wing".to_string(), 17),
        ("crystal_wing".to_string(), 18),
        ("petal_wing".to_string(), 19),
        ("moon_wing".to_string(), 20),
        ("retro_green_wing".to_string(), 21),
        ("retro_pink_wing".to_string(), 22),
        ("retro_yellow_wing".to_string(), 23),
        ("retro_purple_wing".to_string(), 24),
        ("retro_red_wing".to_string(), 25),
        ("retro_magenta_wing".to_string(), 26),
        ("retro_cyan_wing".to_string(), 27),
        ("blue_iced_onyx_wing".to_string(), 101),
        ("blue_iced_onyx".to_string(), 101),
        ("onyx".to_string(), 12),
        ("iced_onyx".to_string(), 101),
    ])
}

fn split_style_level_key(key: &str) -> Option<(&str, &str)> {
    key.split_once('.')
        .or_else(|| key.split_once(':'))
        .map(|(style, level)| (style.trim(), level.trim()))
        .filter(|(style, level)| !style.is_empty() && !level.is_empty())
}

fn resolve_wing_style_token(token: &str, aliases: &BTreeMap<String, i32>) -> Option<i32> {
    let token = token.trim();
    if token.is_empty() {
        return None;
    }

    token
        .parse::<i32>()
        .ok()
        .or_else(|| aliases.get(&token.to_ascii_lowercase()).copied())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn wing_style_aliases_resolve_custom_style_ids() {
        let aliases = default_wing_style_aliases();
        assert_eq!(
            resolve_wing_style_token("BLUE_ICED_ONYX_WING", &aliases),
            Some(101)
        );
        assert_eq!(resolve_wing_style_token("onyx", &aliases), Some(12));
        assert_eq!(
            split_style_level_key("BLUE_ICED_ONYX_WING.15"),
            Some(("BLUE_ICED_ONYX_WING", "15"))
        );
    }
}
