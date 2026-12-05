use crate::packet::{PacketDecoder, PacketEnvelope};

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RankedEntry {
    pub icon_id: i32,
    pub player_name: String,
    pub level: String,
    pub player_class_id: i32,
    pub rating: String,
    pub wins: String,
    pub losses: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RankedUpdate {
    pub remaining_seconds: Option<u32>,
    pub entries: Vec<RankedEntry>,
}

impl PacketDecoder for RankedUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        let raw = packet.raw.trim();
        let (header, payload) = split_field(raw);
        anyhow::ensure!(
            packet.header == "ark_rkd" && header == "ark_rkd",
            "expected ranking data"
        );
        let (first, rest) = split_field(payload);
        if let Ok(seconds) = first.parse::<i32>() {
            if let Ok(entries) = parse_rows(rest) {
                return Ok(Self {
                    remaining_seconds: Some(seconds.max(0) as u32),
                    entries,
                });
            }
        }
        Ok(Self {
            remaining_seconds: None,
            entries: parse_rows(payload)?,
        })
    }
}

fn split_field(text: &str) -> (&str, &str) {
    text.split_once(char::is_whitespace)
        .map(|(first, rest)| (first, rest.trim_start()))
        .unwrap_or((text, ""))
}

fn parse_rows(payload: &str) -> anyhow::Result<Vec<RankedEntry>> {
    payload
        .split('|')
        .map(str::trim)
        .filter(|row| !row.is_empty())
        .map(parse_row)
        .collect()
}

fn parse_row(row: &str) -> anyhow::Result<RankedEntry> {
    let separator = ['^', ';', '.'].into_iter().find(|&c| row.contains(c));
    let mut fields: Vec<&str> = match separator {
        Some(c) => row.split(c).map(str::trim).collect(),
        None => row.split_whitespace().collect(),
    };
    // Older rows combine the win/loss record in their last field.
    if fields.len() == 6 {
        if let Some((wins, losses)) = fields[5].split_once(',') {
            anyhow::ensure!(!losses.contains(','), "invalid ranking record");
            fields[5] = wins.trim();
            fields.push(losses.trim());
        }
    }
    let [icon, name @ .., level, class, rating, wins, losses] = fields.as_slice() else {
        anyhow::bail!("ranked row has unexpected field count");
    };
    anyhow::ensure!(
        !name.is_empty() && (separator.is_none() || name.len() == 1),
        "ranked row has unexpected field count"
    );
    let player_name = name.join(" ");
    anyhow::ensure!(!player_name.is_empty(), "player name is empty");
    Ok(RankedEntry {
        icon_id: icon.parse::<i32>()?.max(0),
        player_name,
        level: (*level).to_owned(),
        player_class_id: parse_class_id(class)?,
        rating: (*rating).to_owned(),
        wins: (*wins).to_owned(),
        losses: (*losses).to_owned(),
    })
}

fn parse_class_id(token: &str) -> anyhow::Result<i32> {
    if let Ok(value) = token.trim().parse::<i32>() {
        return Ok(value);
    }

    let lowered = token.trim().to_ascii_lowercase();
    match lowered.as_str() {
        "adventurer" => Ok(0),
        "swordman" | "swordsman" => Ok(1),
        "archer" => Ok(2),
        "magician" | "mage" => Ok(3),
        "wrestler" | "martialartist" | "martial_artist" => Ok(4),
        "unknown" => Ok(5),
        _ => Err(anyhow::anyhow!("unknown class token {token}")),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::packet::PacketDirection;

    #[test]
    fn ranked_update_decodes_timer_and_named_classes() {
        let packet = PacketEnvelope::from_raw(
            PacketDirection::Received,
            "ark_rkd 120 101^Alice^99^Archer^2100^50^10|202^Bob^95^Mage^2000^45^12",
        );
        let update = RankedUpdate::decode(&packet).expect("ranked packet should decode");
        assert_eq!(update.remaining_seconds, Some(120));
        assert_eq!(update.entries.len(), 2);
        assert_eq!(update.entries[0].player_class_id, 2);
        assert_eq!(update.entries[1].player_name, "Bob");
    }
}
