mod templates;

use arcane_sdk_data::battle_pass::apply_packet;
pub use arcane_sdk_data::battle_pass::{
    BattlePassAuxiliaryMode, BattlePassAuxiliarySnapshot, BattlePassMissionPanelSnapshot,
    BattlePassMissionParameter, BattlePassMissionRow, BattlePassMissionRowState,
    BattlePassOpenStatePayload, BattlePassRewardRow, BattlePassRewardState,
    BattlePassRewardTrackSnapshot, BattlePassState, BattlePassStateSnapshot,
};
use arcane_sdk_data::packet::PacketEnvelope;
use arcane_sdk_runtime::{
    BattlePassFeatureConfig, Feature, FeatureInitContext, GameContext, LifecycleEvent,
    PacketDirection, SdkEvent,
};
pub use templates::BattlePassTemplateCatalog;

pub fn apply_battle_pass_packet(
    state: &BattlePassState,
    _catalog: &BattlePassTemplateCatalog,
    packet: &PacketEnvelope,
) -> anyhow::Result<bool> {
    apply_packet(state, packet)
}

pub struct BattlePassFeature {
    templates: BattlePassTemplateCatalog,
    state: BattlePassState,
}

impl BattlePassFeature {
    pub fn new(config: BattlePassFeatureConfig) -> Self {
        let mut templates = BattlePassTemplateCatalog::load_default();
        templates.templates.extend(config.mission_text_overrides);
        Self {
            templates,
            state: BattlePassState::default(),
        }
    }
}

impl Feature for BattlePassFeature {
    fn name(&self) -> &'static str {
        "BattlePassFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        ctx.register_service(self.templates.clone());
        for header in ["bpo", "bpm", "bpm2", "bpp", "bpt"] {
            ctx.subscribe_packet(PacketDirection::Received, header);
        }
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                log::info!(
                    "Battle pass feature loaded {} mission templates{}",
                    self.templates.templates.len(),
                    self.templates
                        .source
                        .as_ref()
                        .map(|source| format!(" from {source}"))
                        .unwrap_or_default()
                );
            }
            SdkEvent::Packet(packet) => {
                if let Err(error) = apply_packet(&self.state, packet) {
                    log::warn!(
                        "Battle pass feature ignored malformed {} packet: {error:#}",
                        packet.header
                    );
                }
            }
            _ => {}
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests;
