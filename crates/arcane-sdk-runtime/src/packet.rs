use parking_lot::RwLock;
use serde::{Deserialize, Serialize};
use std::path::Path;
use std::sync::Arc;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum PacketDirection {
    Sent,
    Received,
}

#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct PacketEnvelope {
    pub direction: PacketDirection,
    pub header: String,
    pub raw: String,
}

impl PacketEnvelope {
    pub fn from_raw(direction: PacketDirection, raw: impl Into<String>) -> Self {
        let raw = raw.into();
        let header = packet_header(&raw);
        Self {
            direction,
            header,
            raw,
        }
    }
}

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
        self.inner
            .read()
            .iter()
            .filter(|subscription| {
                subscription.direction == packet.direction && subscription.header == packet.header
            })
            .map(|subscription| subscription.feature_index)
            .collect()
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

pub trait PacketDecoder: Sized {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self>;
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct PacketReplayFixture {
    pub events: Vec<PacketEnvelope>,
}

impl PacketReplayFixture {
    pub fn load(path: impl AsRef<Path>) -> anyhow::Result<Self> {
        let input = std::fs::read_to_string(path)?;
        Ok(toml::from_str(&input)?)
    }
}

pub fn packet_header(packet: &str) -> String {
    let end = packet.find(' ').unwrap_or(packet.len());
    let mut header = packet[..end].to_owned();
    if header.starts_with('#') {
        let hash_end = header.find('^').unwrap_or(header.len());
        header.truncate(hash_end);
    }
    header
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn packet_header_handles_hash_packets() {
        assert_eq!(packet_header("#foo^bar baz"), "#foo");
        assert_eq!(packet_header("guri 10 1 2"), "guri");
    }

    #[test]
    fn replay_fixture_loads_from_toml() {
        let fixture: PacketReplayFixture = toml::from_str(
            r#"
            [[events]]
            direction = "sent"
            header = "guri"
            raw = "guri 10 1 2"
        "#,
        )
        .expect("fixture should parse");
        assert_eq!(fixture.events.len(), 1);
        assert_eq!(fixture.events[0].header, "guri");
    }
}
