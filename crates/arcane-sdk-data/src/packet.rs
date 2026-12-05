use serde::{Deserialize, Serialize};
use std::path::Path;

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

    pub(crate) fn fields(&self, expected: &str) -> anyhow::Result<std::str::SplitWhitespace<'_>> {
        let mut fields = self.raw.split_whitespace();
        anyhow::ensure!(
            self.header == expected && fields.next() == Some(expected),
            "expected {expected} data"
        );
        Ok(fields)
    }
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
    let token = packet.split_ascii_whitespace().next().unwrap_or_default();
    if token.starts_with('#') {
        return token.split('^').next().unwrap_or(token).to_owned();
    }
    token.to_owned()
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
