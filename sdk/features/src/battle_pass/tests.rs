use super::*;
use arcane_sdk_data::packet::{PacketDirection, PacketEnvelope};
use arcane_sdk_runtime::MissionTextOverride;
use std::collections::BTreeMap;

#[test]
fn bpm_packet_replaces_rows_and_templates_render() {
    let packet = PacketEnvelope::from_raw(
        PacketDirection::Received,
        concat!(
            "bpm 2 1 450 7 9 ",
            "100 44 2 3 10 SecretLab 20 -998 1 0 0 0 ",
            "101 30 0 -1 50 12 5 -999 0 0 0 0"
        ),
    );
    let catalog = BattlePassTemplateCatalog {
        source: None,
        templates: BTreeMap::from([(
            44,
            MissionTextOverride {
                description_template: "Type {type} {group} {param_text}".to_owned(),
            },
        )]),
    };
    let state = BattlePassState::default();

    assert!(apply_battle_pass_packet(&state, &catalog, &packet).expect("packet should apply"));

    let snapshot = state.snapshot();
    assert!(snapshot.mission_panel.panel_enabled);
    assert_eq!(snapshot.missions.len(), 2);
    assert_eq!(
        catalog.render_description(&snapshot.missions[0]).as_deref(),
        Some("Type 44 Seasonal SecretLab")
    );
    assert_eq!(
        snapshot.missions[0].row_state,
        BattlePassMissionRowState::Completed
    );
    assert_eq!(
        snapshot.missions[1].row_state,
        BattlePassMissionRowState::Locked
    );
}

#[test]
fn custom_battle_pass_params_fall_back_to_pdf_labels() {
    let catalog = BattlePassTemplateCatalog {
        source: None,
        templates: BTreeMap::from([
            (
                47,
                MissionTextOverride {
                    description_template: "Complete Quest {param_text}.".to_owned(),
                },
            ),
            (
                101,
                MissionTextOverride {
                    description_template: "Make SP {param} one time.".to_owned(),
                },
            ),
        ]),
    };

    let quest = catalog.render_description_fields_with_select(107, 47, 1, 0, 1, 0, 30, "");
    let specialist = catalog.render_description_fields_with_select(110, 101, 1, 0, 1, 2060, 30, "");
    assert_eq!(
        quest.as_deref(),
        Some("Complete Quest Eri Windspear and Rect Lat's Choice.")
    );
    assert_eq!(specialist.as_deref(), Some("Make SP 3 one time."));
}

#[test]
fn bpm_packet_decodes_encoded_yaml_display_text() {
    let packet = PacketEnvelope::from_raw(
        PacketDirection::Received,
        "bpm 1 1 450 7 9 306 47 1 0 1 txt_Angels%20vs.%20Demons%2027 30 60 0 0 0 0",
    );
    let catalog = BattlePassTemplateCatalog {
        source: None,
        templates: BTreeMap::from([(
            47,
            MissionTextOverride {
                description_template: "Complete Quest {param_text}.".to_owned(),
            },
        )]),
    };
    let state = BattlePassState::default();

    assert!(apply_battle_pass_packet(&state, &catalog, &packet).expect("packet should apply"));

    let snapshot = state.snapshot();
    assert_eq!(
        catalog.render_description(&snapshot.missions[0]).as_deref(),
        Some("Complete Quest Angels vs. Demons 27.")
    );
}

#[test]
fn bpp_progress_only_update_keeps_existing_rows() {
    let full_packet = PacketEnvelope::from_raw(
        PacketDirection::Received,
        "bpp 1 120 1 5 -200 2 300 4 1 2 0",
    );
    let progress_only_packet = PacketEnvelope::from_raw(PacketDirection::Received, "bpp 999 180 0");
    let state = BattlePassState::default();
    let catalog = BattlePassTemplateCatalog::default();

    apply_battle_pass_packet(&state, &catalog, &full_packet).expect("full packet should apply");
    apply_battle_pass_packet(&state, &catalog, &progress_only_packet)
        .expect("progress-only packet should apply");

    let snapshot = state.snapshot();
    assert_eq!(snapshot.rewards.bp_points, 180);
    assert!(!snapshot.rewards.premium_track_access);
    assert_eq!(snapshot.rewards.rows.len(), 1);
    let row = &snapshot.rewards.rows[0];
    assert_eq!(row.free_item_vnum, 200);
    assert_eq!(row.free_item_count, 2);
    assert_eq!(row.free_state, BattlePassRewardState::Claimable);
    assert!(row.free_style_flag);
    assert_eq!(row.premium_item_vnum, 300);
    assert_eq!(row.premium_item_count, 4);
    assert_eq!(row.premium_state, BattlePassRewardState::Claimed);
    assert!(!row.premium_style_flag);
}
