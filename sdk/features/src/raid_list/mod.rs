mod model;

use arcane_sdk_bindings::ClientPacketGateway;
use arcane_sdk_runtime::{
    Feature, FeatureInitContext, GameContext, LifecycleEvent, PacketDirection, SdkEvent,
};
pub use model::{
    RaidListEntry, RaidListHeader, RaidListPage, RaidListPageKey, RaidListState,
    RaidListStateSnapshot, RaidPublishEntry, RaidPublishPage, apply_raid_list_packet,
};

#[derive(Clone)]
pub struct RaidListClient {
    state: RaidListState,
    packets: ClientPacketGateway,
}

impl RaidListClient {
    pub fn new(state: RaidListState, packets: ClientPacketGateway) -> Self {
        Self { state, packets }
    }

    pub fn snapshot(&self) -> RaidListStateSnapshot {
        self.state.snapshot()
    }

    pub fn set_custom_page(&self, page: RaidListPage) {
        self.state.apply_page(page.normalize());
    }

    pub fn set_custom_publish_page(&self, page: RaidPublishPage) {
        self.state.apply_publish_page(page.normalize());
    }

    pub fn inject_page(&self, page: RaidListPage) -> anyhow::Result<()> {
        let page = page.normalize();
        self.state.apply_page(page.clone());
        self.packets.receive(&page.serialize())?;
        Ok(())
    }

    pub fn inject_publish_page(&self, page: RaidPublishPage) -> anyhow::Result<()> {
        let page = page.normalize();
        self.state.apply_publish_page(page.clone());
        self.packets.receive(&page.serialize())?;
        Ok(())
    }

    pub fn show_custom_page(&self, header: RaidListHeader, raid_type: i32) -> anyhow::Result<()> {
        let page = self
            .state
            .snapshot()
            .pages
            .get(&RaidListPageKey { header, raid_type })
            .cloned()
            .ok_or_else(|| anyhow::anyhow!("missing custom raid page {header:?}/{raid_type}"))?;
        self.inject_page(page)
    }

    pub fn show_custom_publish_page(&self, page_type: i32) -> anyhow::Result<()> {
        let page = self
            .state
            .snapshot()
            .publish_pages
            .get(&page_type)
            .cloned()
            .ok_or_else(|| anyhow::anyhow!("missing custom raid publish page {page_type}"))?;
        self.inject_publish_page(page)
    }
}

#[derive(Default)]
pub struct RaidListFeature {
    state: RaidListState,
}

impl Feature for RaidListFeature {
    fn name(&self) -> &'static str {
        "RaidListFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        for header in [
            RaidListHeader::Standard,
            RaidListHeader::StandardHd,
            RaidListHeader::Family,
            RaidListHeader::FamilyHd,
            RaidListHeader::Sky,
            RaidListHeader::Variant,
            RaidListHeader::SkyVariant,
        ] {
            ctx.subscribe_packet(PacketDirection::Received, header.packet_header());
        }
        ctx.subscribe_packet(PacketDirection::Received, "rl");
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                if let Some(packet_gateway) = _ctx.services().get::<ClientPacketGateway>() {
                    _ctx.services().insert(RaidListClient::new(
                        self.state.clone(),
                        packet_gateway.as_ref().clone(),
                    ));
                    log::info!(
                        "Raid list feature subscribed to stock packets and registered a packet-backed raid controller"
                    );
                } else {
                    log::warn!(
                        "Raid list feature subscribed to stock packets but packet injection is unavailable"
                    );
                }
            }
            SdkEvent::Packet(packet) => {
                if let Err(error) = apply_raid_list_packet(&self.state, packet) {
                    log::warn!(
                        "Raid list feature ignored malformed {} packet: {error:#}",
                        packet.header
                    );
                }
            }
            _ => {}
        }
        Ok(())
    }
}
