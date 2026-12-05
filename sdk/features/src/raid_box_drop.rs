pub use arcane_sdk_data::raid_box::*;
use arcane_sdk_runtime::{
    Feature, FeatureInitContext, GameContext, LifecycleEvent, PacketDirection, SdkEvent,
    packet::PacketDecoder,
};
use parking_lot::RwLock;
use std::sync::Arc;

#[derive(Clone, Default)]
pub struct RaidBoxDropState {
    inner: Arc<RwLock<Option<RaidBoxDropSnapshot>>>,
}

impl RaidBoxDropState {
    pub fn snapshot(&self) -> Option<RaidBoxDropSnapshot> {
        self.inner.read().clone()
    }

    fn replace(&self, snapshot: RaidBoxDropSnapshot) {
        *self.inner.write() = Some(snapshot);
    }
}

#[derive(Default)]
pub struct RaidBoxDropFeature {
    state: RaidBoxDropState,
}

impl Feature for RaidBoxDropFeature {
    fn name(&self) -> &'static str {
        "RaidBoxDropFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        ctx.subscribe_packet(PacketDirection::Received, "rbxdrop");
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                log::info!("Raid box drop feature subscribed to rbxdrop packets");
            }
            SdkEvent::Packet(packet) if packet.header == "rbxdrop" => {
                match RaidBoxDropSnapshot::decode(packet) {
                    Ok(snapshot) => self.state.replace(snapshot),
                    Err(error) => {
                        log::warn!(
                            "Raid box drop feature ignored malformed rbxdrop packet: {error:#}"
                        )
                    }
                }
            }
            _ => {}
        }
        Ok(())
    }
}
