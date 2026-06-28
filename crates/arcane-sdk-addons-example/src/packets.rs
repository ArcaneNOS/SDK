use arcane_sdk_runtime::packet::{PacketDecoder, PacketEnvelope};

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MotionEmoteDefinition {
    pub entry_id: i32,
    pub packet_motion_id: i32,
    pub slot_icon_id: i16,
    pub name: String,
    pub detail: String,
}

pub fn default_motion_emotes() -> Vec<MotionEmoteDefinition> {
    vec![
        MotionEmoteDefinition {
            entry_id: 9000,
            packet_motion_id: 9000,
            slot_icon_id: 9000,
            name: "Skull".to_owned(),
            detail: "Skull".to_owned(),
        },
        MotionEmoteDefinition {
            entry_id: 9001,
            packet_motion_id: 1000,
            slot_icon_id: 4136,
            name: "Rainbow Smiley".to_owned(),
            detail: "Rainbow Smiley".to_owned(),
        },
    ]
}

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
        anyhow::ensure!(packet.header == "ark_rkd", "expected ark_rkd packet");

        let view = packet.raw.as_str();
        let mut cursor = 0usize;
        let _header =
            read_field(view, &mut cursor).ok_or_else(|| anyhow::anyhow!("missing header"))?;
        let payload = trim_ascii(&view[cursor..]);
        if payload.is_empty() {
            return Ok(Self {
                remaining_seconds: None,
                entries: Vec::new(),
            });
        }

        if let Some(timer_token) = read_field(view, &mut cursor) {
            if let Ok(remaining_seconds) = parse_i32(Some(timer_token)) {
                let timed_payload = trim_ascii(&view[cursor..]);
                if timed_payload.is_empty() {
                    return Ok(Self {
                        remaining_seconds: Some(remaining_seconds.max(0) as u32),
                        entries: Vec::new(),
                    });
                }

                if let Ok(entries) = parse_ranked_rows(timed_payload) {
                    return Ok(Self {
                        remaining_seconds: Some(remaining_seconds.max(0) as u32),
                        entries,
                    });
                }
            }
        }

        Ok(Self {
            remaining_seconds: None,
            entries: parse_ranked_rows(payload)?,
        })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MotionEmoteCommand {
    pub character_id: i32,
    pub motion_id: i32,
}

impl PacketDecoder for MotionEmoteCommand {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "guri", "expected guri packet");
        let parts: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(parts.len() >= 5, "guri packet is too short");
        anyhow::ensure!(
            parts[1] == "10",
            "guri packet is not a motion-emote command"
        );
        Ok(Self {
            character_id: parts[3].parse()?,
            motion_id: parts[4].parse()?,
        })
    }
}

fn parse_ranked_rows(payload: &str) -> anyhow::Result<Vec<RankedEntry>> {
    let mut entries = Vec::new();
    for row in payload.split('|') {
        let row = trim_ascii(row);
        if row.is_empty() {
            continue;
        }
        entries.push(parse_ranked_row(row)?);
    }
    Ok(entries)
}

fn parse_ranked_row(row: &str) -> anyhow::Result<RankedEntry> {
    let delimiter = ['^', ';', '.']
        .into_iter()
        .find(|candidate| row.contains(*candidate));

    let mut fields = if let Some(delimiter) = delimiter {
        split_by_char(row, delimiter)
    } else {
        split_whitespace(row)
    };

    if delimiter.is_none() && fields.len() > 7 {
        let mut collapsed = Vec::with_capacity(7);
        collapsed.push(fields[0].clone());
        let mut player_name = String::new();
        for field in &fields[1..fields.len() - 5] {
            if !player_name.is_empty() {
                player_name.push(' ');
            }
            player_name.push_str(field);
        }
        collapsed.push(player_name);
        collapsed.extend_from_slice(&fields[fields.len() - 5..]);
        fields = collapsed;
    }

    if fields.len() == 6 {
        let record_parts =
            split_by_char(fields.last().map(String::as_str).unwrap_or_default(), ',');
        if record_parts.len() == 2 {
            let mut expanded = fields[..5].to_vec();
            expanded.push(record_parts[0].clone());
            expanded.push(record_parts[1].clone());
            fields = expanded;
        }
    }

    anyhow::ensure!(fields.len() == 7, "ranked row has unexpected field count");

    let icon_id = fields[0].parse::<i32>()?.max(0);
    let player_class_id = parse_class_id(&fields[3])?;
    anyhow::ensure!(!fields[1].trim().is_empty(), "player name is empty");

    Ok(RankedEntry {
        icon_id,
        player_name: fields[1].clone(),
        level: fields[2].clone(),
        player_class_id,
        rating: fields[4].clone(),
        wins: fields[5].clone(),
        losses: fields[6].clone(),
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

fn split_by_char(text: &str, delimiter: char) -> Vec<String> {
    text.split(delimiter).map(trim_ascii_owned).collect()
}

fn split_whitespace(text: &str) -> Vec<String> {
    text.split_whitespace().map(ToOwned::to_owned).collect()
}

fn parse_i32(token: Option<&str>) -> anyhow::Result<i32> {
    let token = token.ok_or_else(|| anyhow::anyhow!("missing token"))?;
    Ok(token.trim().parse::<i32>()?)
}

fn read_field<'a>(packet: &'a str, cursor: &mut usize) -> Option<&'a str> {
    while *cursor < packet.len() && packet.as_bytes()[*cursor] == b' ' {
        *cursor += 1;
    }
    if *cursor >= packet.len() {
        return None;
    }

    let end = packet[*cursor..]
        .find(' ')
        .map(|offset| *cursor + offset)
        .unwrap_or(packet.len());
    let field = &packet[*cursor..end];
    *cursor = if end < packet.len() { end + 1 } else { end };
    Some(field)
}

fn trim_ascii(value: &str) -> &str {
    value.trim_matches(|ch: char| ch.is_ascii_whitespace())
}

fn trim_ascii_owned(value: &str) -> String {
    trim_ascii(value).to_owned()
}

#[cfg(test)]
mod tests {
    use super::*;
    use arcane_sdk_runtime::packet::PacketDirection;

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

    #[test]
    fn motion_emote_command_decodes_sent_guri() {
        let packet = PacketEnvelope::from_raw(PacketDirection::Sent, "guri 10 0 4321 9988");
        let command = MotionEmoteCommand::decode(&packet).expect("guri packet should decode");
        assert_eq!(command.character_id, 4321);
        assert_eq!(command.motion_id, 9988);
    }
}
