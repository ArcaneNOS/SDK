use arcane_sdk_runtime::{
    Feature, FeatureInitContext, GameContext, LifecycleEvent, PacketDirection, SdkEvent,
    packet::{PacketDecoder, PacketEnvelope},
};
use parking_lot::RwLock;
use std::sync::Arc;

/// A single rewardable item in a raid box's drop table.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct RaidBoxDropRow {
    pub item_vnum: i32,
    pub amount: i32,
    pub upgrade: i32,
    /// Per-draw chance in basis points (0-10000 == 0%-100%).
    pub chance_basis_points: i32,
}

impl RaidBoxDropRow {
    /// Per-draw chance as a 0.0-1.0 fraction.
    pub fn chance_fraction(&self) -> f64 {
        self.chance_basis_points as f64 / 10_000.0
    }

    /// Per-draw chance as a 0.0-100.0 percentage.
    pub fn chance_percent(&self) -> f64 {
        self.chance_basis_points as f64 / 100.0
    }
}

/// The drop table the server sent for the last raid box the player inspected.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct RaidBoxDropSnapshot {
    pub box_vnum: i32,
    pub min_rolls: i32,
    pub max_rolls: i32,
    pub rows: Vec<RaidBoxDropRow>,
}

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

impl PacketDecoder for RaidBoxDropSnapshot {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "rbxdrop", "expected rbxdrop packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 5, "rbxdrop packet is too short");

        let box_vnum = parse_i32(tokens[1])?;
        let min_rolls = parse_i32(tokens[2])?;
        let max_rolls = parse_i32(tokens[3])?;
        let row_count = parse_usize(tokens[4])?;

        let row_tokens = &tokens[5..];
        anyhow::ensure!(
            row_tokens.len() >= row_count,
            "rbxdrop packet does not contain {row_count} rows"
        );

        let mut rows = Vec::with_capacity(row_count);
        for token in row_tokens.iter().take(row_count) {
            let mut fields = token.split('.');
            let item_vnum = parse_i32(next_field(&mut fields, "item_vnum")?)?;
            let amount = parse_i32(next_field(&mut fields, "amount")?)?;
            let upgrade = parse_i32(next_field(&mut fields, "upgrade")?)?;
            let chance_basis_points = parse_i32(next_field(&mut fields, "chance")?)?;
            rows.push(RaidBoxDropRow {
                item_vnum,
                amount,
                upgrade,
                chance_basis_points,
            });
        }

        Ok(Self {
            box_vnum,
            min_rolls,
            max_rolls,
            rows,
        })
    }
}

fn next_field<'a>(
    fields: &mut impl Iterator<Item = &'a str>,
    name: &str,
) -> anyhow::Result<&'a str> {
    fields
        .next()
        .ok_or_else(|| anyhow::anyhow!("rbxdrop row missing {name} field"))
}

fn parse_i32(token: &str) -> anyhow::Result<i32> {
    Ok(token.parse::<i32>()?)
}

fn parse_usize(token: &str) -> anyhow::Result<usize> {
    Ok(token.parse::<usize>()?)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn envelope(raw: &str) -> PacketEnvelope {
        PacketEnvelope {
            header: "rbxdrop".to_owned(),
            raw: raw.to_owned(),
            direction: PacketDirection::Received,
        }
    }

    #[test]
    fn decodes_rows_and_chance() {
        let snapshot =
            RaidBoxDropSnapshot::decode(&envelope("rbxdrop 9877 1 3 2 4779.1.0.2500 1024.5.7.625"))
                .expect("decode");
        assert_eq!(snapshot.box_vnum, 9877);
        assert_eq!(snapshot.min_rolls, 1);
        assert_eq!(snapshot.max_rolls, 3);
        assert_eq!(snapshot.rows.len(), 2);
        assert_eq!(snapshot.rows[0].item_vnum, 4779);
        assert_eq!(snapshot.rows[0].chance_basis_points, 2500);
        assert!((snapshot.rows[0].chance_percent() - 25.0).abs() < f64::EPSILON);
        assert_eq!(snapshot.rows[1].upgrade, 7);
    }

    #[test]
    fn rejects_short_packet() {
        assert!(RaidBoxDropSnapshot::decode(&envelope("rbxdrop 9877 1")).is_err());
    }
}
