mod model;
mod updates;

use crate::packet::{PacketDecoder, PacketEnvelope};
pub use model::*;
use parking_lot::RwLock;
use std::sync::Arc;
use updates::*;

#[derive(Clone, Default)]
pub struct BattlePassState {
    inner: Arc<RwLock<BattlePassStateSnapshot>>,
}

impl BattlePassState {
    pub fn snapshot(&self) -> BattlePassStateSnapshot {
        self.inner.read().clone()
    }

    pub fn apply_open_state(&self, update: BattlePassOpenStatePayload) {
        let mut snapshot = self.inner.write();
        match update {
            BattlePassOpenStatePayload::Clear => {
                snapshot.auxiliary.mode = BattlePassAuxiliaryMode::Default;
                snapshot.auxiliary.values.clear();
            }
            BattlePassOpenStatePayload::SetMode(mode) => {
                snapshot.auxiliary.mode = mode;
            }
            BattlePassOpenStatePayload::Values(values) => {
                snapshot.auxiliary.values = values;
            }
        }
    }

    fn replace_missions(&self, update: BattlePassMissionListUpdate) {
        let mut snapshot = self.inner.write();
        snapshot.mission_panel = BattlePassMissionPanelSnapshot {
            panel_enabled: update.panel_enabled,
            bp_bar_max: update.bp_bar_max,
            header_u3: update.header_u3,
            header_u4: update.header_u4,
            header_u0_minutes: snapshot.mission_panel.header_u0_minutes,
        };
        snapshot.missions = update.missions;
    }

    fn append_missions(&self, update: BattlePassMissionAppendUpdate) {
        self.inner.write().missions.extend(update.missions);
    }

    fn apply_reward_track(&self, update: BattlePassRewardTrackUpdate) {
        let mut snapshot = self.inner.write();
        snapshot.rewards.bp_points = update.bp_points;
        snapshot.rewards.premium_track_access = update.premium_track_access;
        if let Some(rows) = update.rows {
            snapshot.rewards.rows = rows;
        }
    }

    fn apply_timer_update(&self, update: BattlePassTimerUpdate) {
        let mut snapshot = self.inner.write();
        snapshot.mission_panel.header_u0_minutes = Some(update.header_u0);
        for (row, raw_status_value) in snapshot.missions.iter_mut().zip(update.row_raw_statuses) {
            row.raw_status_value = raw_status_value;
            row.refresh_state();
        }
    }
}

pub fn apply_packet(state: &BattlePassState, packet: &PacketEnvelope) -> anyhow::Result<bool> {
    match packet.header.as_str() {
        "bpo" => state.apply_open_state(BattlePassOpenStateUpdate::decode(packet)?.payload),
        "bpm" => state.replace_missions(BattlePassMissionListUpdate::decode(packet)?),
        "bpm2" => state.append_missions(BattlePassMissionAppendUpdate::decode(packet)?),
        "bpp" => state.apply_reward_track(BattlePassRewardTrackUpdate::decode(packet)?),
        "bpt" => state.apply_timer_update(BattlePassTimerUpdate::decode(packet)?),
        _ => return Ok(false),
    }
    Ok(true)
}

#[cfg(test)]
mod tests;
