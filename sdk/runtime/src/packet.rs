pub use arcane_sdk_data::packet::{
    PacketDecoder, PacketDirection, PacketEnvelope, PacketReplayFixture, packet_header,
};
use parking_lot::RwLock;
use std::sync::Arc;

#[derive(Debug, Clone, Default)]
pub struct PacketBus {
    inner: Arc<RwLock<Vec<PacketSubscription>>>,
}

impl PacketBus {
    pub fn subscribe(
        &self,
        feature_index: usize,
        direction: PacketDirection,
        header: impl Into<String>,
    ) {
        self.inner.write().push(PacketSubscription {
            feature_index,
            direction,
            header: header.into(),
        });
    }

    pub fn matching_feature_indices(&self, packet: &PacketEnvelope) -> Vec<usize> {
        let mut matches = Vec::new();
        self.matching_feature_indices_into(packet, &mut matches);
        matches
    }

    pub fn matching_feature_indices_into(&self, packet: &PacketEnvelope, output: &mut Vec<usize>) {
        output.clear();
        output.extend(self.inner.read().iter().filter_map(|subscription| {
            if subscription.direction == packet.direction && subscription.header == packet.header {
                Some(subscription.feature_index)
            } else {
                None
            }
        }));
    }

    pub fn subscriptions(&self) -> Vec<(PacketDirection, String)> {
        self.inner
            .read()
            .iter()
            .map(|subscription| (subscription.direction, subscription.header.clone()))
            .collect()
    }

    pub fn decode<T>(&self, packet: &PacketEnvelope) -> anyhow::Result<T>
    where
        T: PacketDecoder,
    {
        T::decode(packet)
    }
}

#[derive(Debug, Clone)]
struct PacketSubscription {
    feature_index: usize,
    direction: PacketDirection,
    header: String,
}
