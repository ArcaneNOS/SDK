use arcane_sdk_bindings::ClientPacketGateway;
use arcane_sdk_runtime::{
    Feature, FeatureInitContext, GameContext, LifecycleEvent, PacketDirection, SdkEvent,
    packet::{PacketDecoder, PacketEnvelope},
};
use parking_lot::RwLock;
use std::collections::BTreeMap;
use std::sync::Arc;

#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum RaidListHeader {
    Standard,
    StandardHd,
    Family,
    FamilyHd,
    Sky,
    Variant,
    SkyVariant,
}

impl RaidListHeader {
    pub fn packet_header(self) -> &'static str {
        match self {
            Self::Standard => "rdlst",
            Self::StandardHd => "rdlsthd",
            Self::Family => "rdlstf",
            Self::FamilyHd => "rdlstfhd",
            Self::Sky => "rdlstsky",
            Self::Variant => "rdlstv",
            Self::SkyVariant => "rdlstskyv",
        }
    }

    fn from_packet_header(header: &str) -> Option<Self> {
        match header {
            "rdlst" => Some(Self::Standard),
            "rdlsthd" => Some(Self::StandardHd),
            "rdlstf" => Some(Self::Family),
            "rdlstfhd" => Some(Self::FamilyHd),
            "rdlstsky" => Some(Self::Sky),
            "rdlstv" => Some(Self::Variant),
            "rdlstskyv" => Some(Self::SkyVariant),
            _ => None,
        }
    }

    fn max_entries(self) -> usize {
        match self {
            Self::Standard | Self::StandardHd | Self::Sky => 15,
            Self::Family | Self::FamilyHd | Self::Variant | Self::SkyVariant => 40,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct RaidListPageKey {
    pub header: RaidListHeader,
    pub raid_type: i32,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RaidListEntry {
    pub min_level: i32,
    pub max_level: i32,
    pub visual_primary: i32,
    pub visual_secondary: i32,
    pub name: String,
    pub visual_tertiary: i32,
    pub raid_id: i32,
    pub member_count: i32,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RaidListPage {
    pub header: RaidListHeader,
    pub filter_start: i32,
    pub filter_end: i32,
    pub raid_type: i32,
    pub primary_label: Option<String>,
    pub secondary_label: Option<String>,
    pub row_name: Option<String>,
    pub entries: Vec<RaidListEntry>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RaidPublishEntry {
    pub raid_type: i32,
    pub min_level: i32,
    pub max_level: i32,
    pub leader_name: String,
    pub leader_level: i32,
    pub leader_morph: i32,
    pub leader_class: i32,
    pub leader_gender: i32,
    pub member_count: i32,
    pub leader_hero_level: i32,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RaidPublishPage {
    pub page_type: i32,
    pub entries: Vec<RaidPublishEntry>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct RaidListStateSnapshot {
    pub pages: BTreeMap<RaidListPageKey, RaidListPage>,
    pub publish_pages: BTreeMap<i32, RaidPublishPage>,
}

#[derive(Clone, Default)]
pub struct RaidListState {
    inner: Arc<RwLock<RaidListStateSnapshot>>,
}

impl RaidListState {
    pub fn snapshot(&self) -> RaidListStateSnapshot {
        self.inner.read().clone()
    }

    pub fn apply_page(&self, page: RaidListPage) {
        self.inner.write().pages.insert(
            RaidListPageKey {
                header: page.header,
                raid_type: page.raid_type,
            },
            page,
        );
    }

    pub fn apply_publish_page(&self, page: RaidPublishPage) {
        self.inner
            .write()
            .publish_pages
            .insert(page.page_type, page);
    }
}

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

pub fn apply_raid_list_packet(
    state: &RaidListState,
    packet: &PacketEnvelope,
) -> anyhow::Result<bool> {
    if let Some(header) = RaidListHeader::from_packet_header(packet.header.as_str()) {
        state.apply_page(RaidListPage::decode_for_header(header, packet)?);
        return Ok(true);
    }

    if packet.header == "rl" {
        state.apply_publish_page(RaidPublishPage::decode(packet)?);
        return Ok(true);
    }

    Ok(false)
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

impl RaidListPage {
    pub fn normalize(mut self) -> Self {
        if self.entries.len() > self.header.max_entries() {
            self.entries.truncate(self.header.max_entries());
        }

        for (index, entry) in self.entries.iter_mut().enumerate() {
            if entry.name.is_empty() {
                entry.name = format!("CustomRaid{}", index + 1);
            }
            if entry.raid_id == 0 {
                entry.raid_id = 9_000_000 + self.raid_type * 100 + index as i32;
            }
        }

        if let Some(row_name) = self.row_name.clone() {
            for entry in &mut self.entries {
                entry.name = row_name.clone();
            }
        }

        self
    }

    pub fn serialize(&self) -> String {
        let page = self.clone().normalize();
        let mut tokens = Vec::with_capacity(4 + page.entries.len());
        tokens.push(page.header.packet_header().to_owned());
        tokens.push(page.filter_start.to_string());
        tokens.push(page.filter_end.to_string());
        tokens.push(page.raid_type.to_string());
        for entry in page.entries {
            tokens.push(format!(
                "{}.{}.{}.{}.{}.{}.{}.{}.",
                entry.min_level,
                entry.max_level,
                entry.visual_primary,
                entry.visual_secondary,
                entry.name,
                entry.visual_tertiary,
                entry.raid_id,
                entry.member_count
            ));
        }
        tokens.join(" ")
    }

    fn decode_for_header(header: RaidListHeader, packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(
            packet.header == header.packet_header(),
            "expected {} packet",
            header.packet_header()
        );
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 4, "raid list packet is too short");

        let mut entries = Vec::new();
        for token in &tokens[4..] {
            let mut fields = token.split('.').collect::<Vec<_>>();
            if fields.last().copied() == Some("") {
                fields.pop();
            }
            if fields.len() < 8 {
                continue;
            }
            entries.push(RaidListEntry {
                min_level: parse_i32(fields[0])?,
                max_level: parse_i32(fields[1])?,
                visual_primary: parse_i32(fields[2])?,
                visual_secondary: parse_i32(fields[3])?,
                name: fields[4].to_owned(),
                visual_tertiary: parse_i32(fields[5])?,
                raid_id: parse_i32(fields[6])?,
                member_count: parse_i32(fields[7])?,
            });
        }

        Ok(Self {
            header,
            filter_start: parse_i32(tokens[1])?,
            filter_end: parse_i32(tokens[2])?,
            raid_type: parse_i32(tokens[3])?,
            primary_label: None,
            secondary_label: None,
            row_name: None,
            entries,
        }
        .normalize())
    }
}

impl PacketDecoder for RaidListPage {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        let header = RaidListHeader::from_packet_header(packet.header.as_str())
            .ok_or_else(|| anyhow::anyhow!("unknown raid list header {}", packet.header))?;
        Self::decode_for_header(header, packet)
    }
}

impl RaidPublishPage {
    pub fn normalize(mut self) -> Self {
        for (index, entry) in self.entries.iter_mut().enumerate() {
            if entry.leader_name.is_empty() {
                entry.leader_name = format!("RaidLeader{}", index + 1);
            }
        }
        self
    }

    pub fn serialize(&self) -> String {
        let page = self.clone().normalize();
        let mut tokens = Vec::with_capacity(2 + page.entries.len());
        tokens.push("rl".to_owned());
        tokens.push(page.page_type.to_string());
        for entry in page.entries {
            tokens.push(format!(
                "{}.{}.{}.{}.{}.{}.{}.{}.{}.{}",
                entry.raid_type,
                entry.min_level,
                entry.max_level,
                entry.leader_name,
                entry.leader_level,
                entry.leader_morph,
                entry.leader_class,
                entry.leader_gender,
                entry.member_count,
                entry.leader_hero_level
            ));
        }
        tokens.join(" ")
    }
}

impl PacketDecoder for RaidPublishPage {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "rl", "expected rl packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 2, "raid publish packet is too short");

        let mut entries = Vec::new();
        for token in &tokens[2..] {
            let mut fields = token.split('.').collect::<Vec<_>>();
            if fields.last().copied() == Some("") {
                fields.pop();
            }
            if fields.len() < 10 {
                continue;
            }
            entries.push(RaidPublishEntry {
                raid_type: parse_i32(fields[0])?,
                min_level: parse_i32(fields[1])?,
                max_level: parse_i32(fields[2])?,
                leader_name: fields[3].to_owned(),
                leader_level: parse_i32(fields[4])?,
                leader_morph: parse_i32(fields[5])?,
                leader_class: parse_i32(fields[6])?,
                leader_gender: parse_i32(fields[7])?,
                member_count: parse_i32(fields[8])?,
                leader_hero_level: parse_i32(fields[9])?,
            });
        }

        Ok(Self {
            page_type: parse_i32(tokens[1])?,
            entries,
        }
        .normalize())
    }
}

fn parse_i32(token: &str) -> anyhow::Result<i32> {
    Ok(token.parse::<i32>()?)
}

#[cfg(test)]
mod tests {
    use super::*;
    use arcane_sdk_runtime::{PacketDirection, packet::PacketEnvelope};

    #[test]
    fn raid_page_round_trips_with_normalization() {
        let packet = PacketEnvelope::from_raw(
            PacketDirection::Received,
            "rdlst 80 99 901 80.99.4.0.Fizo.0.0.15.",
        );

        let page = RaidListPage::decode(&packet).expect("raid page should decode");
        assert_eq!(page.entries.len(), 1);
        assert_eq!(page.entries[0].raid_id, 9_090_100);
        assert_eq!(
            page.serialize(),
            "rdlst 80 99 901 80.99.4.0.Fizo.0.9090100.15."
        );
    }

    #[test]
    fn raid_publish_page_round_trips() {
        let packet = PacketEnvelope::from_raw(
            PacketDirection::Received,
            "rl 0 901.80.99.Fizo.99.-1.1.0.15.0",
        );

        let page = RaidPublishPage::decode(&packet).expect("publish page should decode");
        assert_eq!(page.entries.len(), 1);
        assert_eq!(page.entries[0].leader_name, "Fizo");
        assert_eq!(page.serialize(), "rl 0 901.80.99.Fizo.99.-1.1.0.15.0");
    }

    #[test]
    fn state_captures_received_packets() {
        let state = RaidListState::default();
        let list_packet = PacketEnvelope::from_raw(
            PacketDirection::Received,
            "rdlstv 50 80 42 50.80.1.2..0.0.12.",
        );
        let publish_packet =
            PacketEnvelope::from_raw(PacketDirection::Received, "rl 3 42.50.80..90.-1.3.1.12.0");

        assert!(apply_raid_list_packet(&state, &list_packet).expect("list packet should apply"));
        assert!(
            apply_raid_list_packet(&state, &publish_packet).expect("publish packet should apply")
        );

        let snapshot = state.snapshot();
        let list_page = snapshot
            .pages
            .get(&RaidListPageKey {
                header: RaidListHeader::Variant,
                raid_type: 42,
            })
            .expect("variant page should exist");
        let publish_page = snapshot
            .publish_pages
            .get(&3)
            .expect("publish page should exist");

        assert_eq!(list_page.entries[0].name, "CustomRaid1");
        assert_eq!(publish_page.entries[0].leader_name, "RaidLeader1");
    }
}
