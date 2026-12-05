use super::BattlePassMissionRow;
use arcane_sdk_data::ini::IniDocument;
use arcane_sdk_runtime::MissionTextOverride;
use std::{borrow::Cow, collections::BTreeMap, fmt::Write as _};

#[derive(Debug, Clone, Default)]
pub struct BattlePassTemplateCatalog {
    pub source: Option<String>,
    pub templates: BTreeMap<i32, MissionTextOverride>,
}

impl BattlePassTemplateCatalog {
    pub fn load_default() -> Self {
        let mut catalog = Self::parse_ini(include_str!(concat!(
            env!("CARGO_MANIFEST_DIR"),
            "/../../config/BattlePassConfig.ini"
        )));
        catalog.source = Some("<embedded>".to_owned());
        catalog
    }

    pub fn parse_ini(input: &str) -> Self {
        let document = IniDocument::parse(input);
        let mut catalog = Self::default();
        if let Some(section) = document.section("missiontextoverrides") {
            for (mission_type, description_template) in section {
                let Ok(mission_type) = mission_type.parse::<i32>() else {
                    continue;
                };
                catalog.templates.insert(
                    mission_type,
                    MissionTextOverride {
                        description_template: description_template.clone(),
                    },
                );
            }
        }

        catalog
    }

    pub fn render_description(&self, row: &BattlePassMissionRow) -> Option<String> {
        self.render_description_fields_with_select(
            row.mission_select_id,
            row.mission_type,
            row.mission_group,
            row.current_value,
            row.target_value,
            row.parameter.numeric_value().unwrap_or_default(),
            row.raw_status_value,
            row.parameter.text_value().unwrap_or_default(),
        )
    }

    pub fn render_description_fields(
        &self,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
    ) -> Option<String> {
        self.render_description_fields_with_select(
            0,
            mission_type,
            mission_group,
            current_value,
            target_value,
            param_value,
            raw_status_value,
            param_text,
        )
    }

    #[allow(clippy::too_many_arguments)]
    pub fn render_description_fields_with_select(
        &self,
        mission_select_id: i16,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
    ) -> Option<String> {
        let mut description = String::new();
        if !self.render_description_fields_with_select_into(
            mission_select_id,
            mission_type,
            mission_group,
            current_value,
            target_value,
            param_value,
            raw_status_value,
            param_text,
            &mut description,
        ) {
            return None;
        }
        Some(description)
    }

    #[allow(clippy::too_many_arguments)]
    pub fn render_description_fields_into(
        &self,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
        output: &mut String,
    ) -> bool {
        self.render_description_fields_with_select_into(
            0,
            mission_type,
            mission_group,
            current_value,
            target_value,
            param_value,
            raw_status_value,
            param_text,
            output,
        )
    }

    #[allow(clippy::too_many_arguments)]
    pub fn render_description_fields_with_select_into(
        &self,
        mission_select_id: i16,
        mission_type: i16,
        mission_group: i16,
        current_value: i32,
        target_value: i32,
        param_value: i32,
        raw_status_value: i32,
        param_text: &str,
        output: &mut String,
    ) -> bool {
        let Some(template) = self.templates.get(&(mission_type as i32)) else {
            return false;
        };

        output.clear();
        let template = template.description_template.as_str();
        let effective_param_value =
            battle_pass_param_value_fallback(mission_select_id, mission_type, param_value);
        let effective_param_text = battle_pass_param_text_fallback(
            mission_select_id,
            mission_type,
            param_value,
            param_text,
        );
        let mut cursor = 0;
        while let Some(relative_start) = template[cursor..].find('{') {
            let start = cursor + relative_start;
            output.push_str(&template[cursor..start]);
            let Some(relative_end) = template[start..].find('}') else {
                output.push_str(&template[start..]);
                return true;
            };

            let end = start + relative_end + 1;
            match &template[start..end] {
                "{type}" => {
                    let _ = write!(output, "{mission_type}");
                }
                "{group}" => output.push_str(mission_group_name(mission_group)),
                "{current}" => {
                    let _ = write!(output, "{current_value}");
                }
                "{target}" => {
                    let _ = write!(output, "{target_value}");
                }
                "{param}" => {
                    let _ = write!(output, "{effective_param_value}");
                }
                "{raw_status}" => {
                    let _ = write!(output, "{raw_status_value}");
                }
                "{param_text}" => output.push_str(effective_param_text.as_ref()),
                token => output.push_str(token),
            }
            cursor = end;
        }
        output.push_str(&template[cursor..]);
        true
    }

    pub fn render_native_description(
        &self,
        _row: &arcane_sdk_bindings::BattlePassMissionRow,
    ) -> Option<String> {
        None
    }

    pub fn render_native_description_into(
        &self,
        _row: &arcane_sdk_bindings::BattlePassMissionRow,
        output: &mut String,
    ) -> bool {
        output.clear();
        false
    }
}

fn battle_pass_param_value_fallback(
    mission_select_id: i16,
    mission_type: i16,
    param_value: i32,
) -> i32 {
    match (mission_type, mission_select_id, param_value) {
        (101, 110, _) | (101, _, 2060) => 3,
        (101, 205, _) | (101, _, 2100) => 4,
        _ => param_value,
    }
}

fn battle_pass_param_text_fallback<'a>(
    mission_select_id: i16,
    mission_type: i16,
    param_value: i32,
    param_text: &'a str,
) -> Cow<'a, str> {
    if !param_text.trim().is_empty() {
        return Cow::Borrowed(param_text);
    }

    match (mission_type, mission_select_id, param_value) {
        (29, _, 23) => Cow::Borrowed("Zenas"),
        (29, _, 24) => Cow::Borrowed("Erenia"),
        (47, 107, _) | (47, _, 3331) => Cow::Borrowed("Eri Windspear and Rect Lat's Choice"),
        (47, 206, _) | (47, _, 5513) => Cow::Borrowed("The Burning Sword"),
        (47, 306, _) | (47, _, 6072) => Cow::Borrowed("Angels vs. Demons 27"),
        (101, 110, _) | (101, _, 3) | (101, _, 2060) => Cow::Borrowed("3"),
        (101, 205, _) | (101, _, 4) | (101, _, 2100) => Cow::Borrowed("4"),
        _ => Cow::Borrowed(param_text),
    }
}

fn mission_group_name(value: i16) -> &'static str {
    match value {
        0 => "Daily",
        1 => "Weekly",
        2 => "Seasonal",
        _ => "Unknown",
    }
}
