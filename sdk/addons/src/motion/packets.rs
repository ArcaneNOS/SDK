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
    vec![MotionEmoteDefinition {
        entry_id: 9000,
        packet_motion_id: 9000,
        slot_icon_id: 9000,
        name: "Skull".to_owned(),
        detail: "Skull".to_owned(),
    }]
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

#[cfg(test)]
mod tests {
    use super::*;
    use arcane_sdk_runtime::packet::PacketDirection;

    #[test]
    fn motion_emote_command_decodes_sent_guri() {
        let packet = PacketEnvelope::from_raw(PacketDirection::Sent, "guri 10 0 4321 9988");
        let command = MotionEmoteCommand::decode(&packet).expect("guri packet should decode");
        assert_eq!(command.character_id, 4321);
        assert_eq!(command.motion_id, 9988);
    }
}
