pub use arcane_sdk_data::community_quests::*;
use arcane_sdk_runtime::{
    Feature, FeatureInitContext, GameContext, LifecycleEvent, PacketDirection, SdkEvent,
    packet::PacketDecoder,
};
use parking_lot::RwLock;
use std::sync::Arc;

#[derive(Clone, Default)]
pub struct CommunityQuestState {
    inner: Arc<RwLock<CommunityQuestSnapshot>>,
}

impl CommunityQuestState {
    pub fn snapshot(&self) -> CommunityQuestSnapshot {
        self.inner.read().clone()
    }

    fn replace(&self, snapshot: CommunityQuestSnapshot) {
        *self.inner.write() = snapshot;
    }
}

#[derive(Default)]
pub struct CommunityQuestFeature {
    state: CommunityQuestState,
}

impl Feature for CommunityQuestFeature {
    fn name(&self) -> &'static str {
        "CommunityQuestFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        ctx.subscribe_packet(PacketDirection::Received, "cqst");
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                log::info!("Community quest feature subscribed to cqst packets");
            }
            SdkEvent::Packet(packet) if packet.header == "cqst" => {
                match CommunityQuestSnapshot::decode(packet) {
                    Ok(snapshot) => self.state.replace(snapshot),
                    Err(error) => log::warn!(
                        "Community quest feature ignored malformed cqst packet: {error:#}"
                    ),
                }
            }
            _ => {}
        }
        Ok(())
    }
}
