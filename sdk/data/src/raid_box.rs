use crate::packet::{PacketDecoder, PacketEnvelope};
use anyhow::Context;

#[cfg(test)]
use crate::packet::PacketDirection;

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

impl PacketDecoder for RaidBoxDropSnapshot {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        let mut fields = packet.fields("rbxdrop")?;
        let box_vnum = fields.next().context("missing box ID")?.parse()?;
        let min_rolls = fields.next().context("missing minimum rolls")?.parse()?;
        let max_rolls = fields.next().context("missing maximum rolls")?.parse()?;
        let count: usize = fields.next().context("missing drop count")?.parse()?;
        let rows = fields
            .take(count)
            .map(RaidBoxDropRow::parse)
            .collect::<anyhow::Result<Vec<_>>>()?;
        anyhow::ensure!(rows.len() == count, "incomplete raid box drop list");
        Ok(Self {
            box_vnum,
            min_rolls,
            max_rolls,
            rows,
        })
    }
}

impl RaidBoxDropRow {
    fn parse(token: &str) -> anyhow::Result<Self> {
        let mut fields = token.split('.');
        Ok(Self {
            item_vnum: fields.next().context("missing item ID")?.parse()?,
            amount: fields.next().context("missing item quantity")?.parse()?,
            upgrade: fields.next().context("missing item upgrade")?.parse()?,
            chance_basis_points: fields.next().context("missing item chance")?.parse()?,
        })
    }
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
