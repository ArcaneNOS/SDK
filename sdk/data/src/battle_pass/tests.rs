use super::*;
use crate::packet::PacketDirection;

#[test]
fn bpt_packet_updates_rows_positionally() {
    let state = BattlePassState::default();
    state.replace_missions(BattlePassMissionListUpdate {
        panel_enabled: true,
        bp_bar_max: 1,
        header_u3: 2,
        header_u4: 3,
        missions: vec![
            BattlePassMissionRow::new(
                1,
                30,
                0,
                2,
                10,
                BattlePassMissionParameter::Number(1),
                0,
                0,
                0,
            ),
            BattlePassMissionRow::new(
                2,
                31,
                0,
                10,
                10,
                BattlePassMissionParameter::Number(1),
                0,
                0,
                0,
            ),
        ],
    });

    let packet = PacketEnvelope::from_raw(PacketDirection::Received, "bpt 1440 -997 -998");
    apply_packet(&state, &packet).expect("timer packet should apply");

    let snapshot = state.snapshot();
    assert_eq!(snapshot.mission_panel.header_u0_minutes, Some(1440));
    assert_eq!(
        snapshot.missions[0].row_state,
        BattlePassMissionRowState::Expired
    );
    assert_eq!(
        snapshot.missions[1].row_state,
        BattlePassMissionRowState::Completed
    );
}
