use super::model::*;
use crate::packet::{PacketDecoder, PacketEnvelope};
use anyhow::Context;

const TEXT_PARAMETER_PREFIX: &str = "txt_";
const BATTLE_PASS_MISSION_ROW_TOKEN_COUNT: usize = 12;
const BATTLE_PASS_REWARD_ROW_TOKEN_COUNT: usize = 8;

#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct BattlePassOpenStateUpdate {
    pub(super) payload: BattlePassOpenStatePayload,
}

impl PacketDecoder for BattlePassOpenStateUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpo", "expected bpo packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 2, "bpo packet is too short");
        let control = parse_i16(tokens[1])?;
        let payload = match control {
            -2 => BattlePassOpenStatePayload::Clear,
            -3 => BattlePassOpenStatePayload::SetMode(BattlePassAuxiliaryMode::Mode1),
            -4 => BattlePassOpenStatePayload::SetMode(BattlePassAuxiliaryMode::Mode2),
            _ => BattlePassOpenStatePayload::Values(
                tokens[1..]
                    .iter()
                    .map(|token| parse_i16(token))
                    .collect::<anyhow::Result<Vec<_>>>()?,
            ),
        };
        Ok(Self { payload })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct BattlePassMissionListUpdate {
    pub(super) panel_enabled: bool,
    pub(super) bp_bar_max: i32,
    pub(super) header_u3: i32,
    pub(super) header_u4: i32,
    pub(super) missions: Vec<BattlePassMissionRow>,
}

impl PacketDecoder for BattlePassMissionListUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpm", "expected bpm packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 6, "bpm packet is too short");

        let mission_count = parse_usize(tokens[1])?;
        let missions = parse_mission_rows(&tokens[6..], mission_count)?;
        Ok(Self {
            panel_enabled: parse_i32(tokens[2])? != 0,
            bp_bar_max: parse_i32(tokens[3])?,
            header_u3: parse_i32(tokens[4])?,
            header_u4: parse_i32(tokens[5])?,
            missions,
        })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct BattlePassMissionAppendUpdate {
    pub(super) missions: Vec<BattlePassMissionRow>,
}

impl PacketDecoder for BattlePassMissionAppendUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpm2", "expected bpm2 packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        let (_, fields) = tokens
            .split_first()
            .context("missing mission update header")?;
        let row_count = fields.len() / BATTLE_PASS_MISSION_ROW_TOKEN_COUNT;
        Ok(Self {
            missions: parse_mission_rows(fields, row_count)?,
        })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct BattlePassRewardTrackUpdate {
    pub(super) bp_points: i32,
    pub(super) premium_track_access: bool,
    pub(super) rows: Option<Vec<BattlePassRewardRow>>,
}

impl PacketDecoder for BattlePassRewardTrackUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpp", "expected bpp packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 4, "bpp packet is too short");

        let row_count_or_sentinel = parse_i32(tokens[1])?;
        let bp_points = parse_i32(tokens[2])?;
        let premium_track_access = parse_i32(tokens[3])? != 0;
        if row_count_or_sentinel == 999 {
            return Ok(Self {
                bp_points,
                premium_track_access,
                rows: None,
            });
        }

        let row_count = usize::try_from(row_count_or_sentinel.max(0))?;
        let row_tokens = &tokens[4..];
        anyhow::ensure!(
            row_count <= row_tokens.len() / BATTLE_PASS_REWARD_ROW_TOKEN_COUNT,
            "bpp packet does not contain {row_count} reward rows"
        );

        let mut rows = Vec::with_capacity(row_count);
        for chunk in row_tokens
            .chunks(BATTLE_PASS_REWARD_ROW_TOKEN_COUNT)
            .take(row_count)
        {
            let free_item_signed = parse_i16(chunk[1])?;
            let premium_item_signed = parse_i16(chunk[3])?;
            rows.push(BattlePassRewardRow {
                page_no: parse_i16(chunk[0])?,
                free_item_vnum: free_item_signed
                    .checked_abs()
                    .context("free item ID is out of range")?,
                free_item_count: parse_i16(chunk[2])?,
                free_state: BattlePassRewardState::from_code(parse_i16(chunk[5])?),
                free_style_flag: free_item_signed < 1,
                premium_item_vnum: premium_item_signed
                    .checked_abs()
                    .context("premium item ID is out of range")?,
                premium_item_count: parse_i16(chunk[4])?,
                premium_state: BattlePassRewardState::from_code(parse_i16(chunk[6])?),
                premium_style_flag: premium_item_signed < 1,
                row_style_flag: parse_i16(chunk[7])?,
            });
        }

        Ok(Self {
            bp_points,
            premium_track_access,
            rows: Some(rows),
        })
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) struct BattlePassTimerUpdate {
    pub(super) header_u0: i32,
    pub(super) row_raw_statuses: Vec<i32>,
}

impl PacketDecoder for BattlePassTimerUpdate {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "bpt", "expected bpt packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 2, "bpt packet is too short");
        Ok(Self {
            header_u0: parse_i32(tokens[1])?,
            row_raw_statuses: tokens[2..]
                .iter()
                .map(|token| parse_i32(token))
                .collect::<anyhow::Result<Vec<_>>>()?,
        })
    }
}

fn parse_mission_rows(
    tokens: &[&str],
    row_count: usize,
) -> anyhow::Result<Vec<BattlePassMissionRow>> {
    anyhow::ensure!(
        row_count <= tokens.len() / BATTLE_PASS_MISSION_ROW_TOKEN_COUNT,
        "mission packet does not contain {row_count} complete rows"
    );

    let mut missions = Vec::with_capacity(row_count);
    for chunk in tokens
        .chunks(BATTLE_PASS_MISSION_ROW_TOKEN_COUNT)
        .take(row_count)
    {
        let parameter = parse_mission_parameter(chunk[5]);

        missions.push(BattlePassMissionRow::new(
            parse_i16(chunk[0])?,
            parse_i16(chunk[1])?,
            parse_i16(chunk[2])?,
            parse_i32(chunk[3])?,
            parse_i32(chunk[4])?,
            parameter,
            parse_i32(chunk[6])?,
            parse_i32(chunk[7])?,
            parse_i32(chunk[8])?,
        ));
    }
    Ok(missions)
}

fn parse_mission_parameter(token: &str) -> BattlePassMissionParameter {
    if let Some(text) = decode_text_parameter(token) {
        return BattlePassMissionParameter::Text(text);
    }

    match parse_i32(token) {
        Ok(value) => BattlePassMissionParameter::Number(value),
        Err(_) => BattlePassMissionParameter::Text(token.to_owned()),
    }
}

fn decode_text_parameter(token: &str) -> Option<String> {
    let encoded = token.strip_prefix(TEXT_PARAMETER_PREFIX)?;
    let bytes = encoded.as_bytes();
    let mut decoded = Vec::with_capacity(bytes.len());
    let mut index = 0;

    while index < bytes.len() {
        if bytes[index] == b'%' && index + 2 < bytes.len() {
            if let (Some(high), Some(low)) =
                (hex_nibble(bytes[index + 1]), hex_nibble(bytes[index + 2]))
            {
                decoded.push((high << 4) | low);
                index += 3;
                continue;
            }
        }

        decoded.push(bytes[index]);
        index += 1;
    }

    Some(String::from_utf8_lossy(&decoded).into_owned())
}

fn hex_nibble(value: u8) -> Option<u8> {
    match value {
        b'0'..=b'9' => Some(value - b'0'),
        b'a'..=b'f' => Some(value - b'a' + 10),
        b'A'..=b'F' => Some(value - b'A' + 10),
        _ => None,
    }
}

fn parse_i16(token: &str) -> anyhow::Result<i16> {
    Ok(token.parse::<i16>()?)
}

fn parse_i32(token: &str) -> anyhow::Result<i32> {
    Ok(token.parse::<i32>()?)
}

fn parse_usize(token: &str) -> anyhow::Result<usize> {
    Ok(token.parse::<usize>()?)
}
