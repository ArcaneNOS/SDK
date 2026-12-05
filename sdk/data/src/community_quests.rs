use crate::packet::{PacketDecoder, PacketEnvelope};
use anyhow::Context;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CommunityQuestType {
    KillMonsters,
    CompleteQuests,
    CompleteRaids,
    Unknown(i32),
}

impl CommunityQuestType {
    fn from_code(value: i32) -> Self {
        match value {
            1 => Self::KillMonsters,
            2 => Self::CompleteQuests,
            3 => Self::CompleteRaids,
            _ => Self::Unknown(value),
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CommunityQuestRewardType {
    ExperienceBoost,
    DoubleDropChance,
    DoubleRaidBoxChance,
    Unknown(i32),
}

impl CommunityQuestRewardType {
    fn from_code(value: i32) -> Self {
        match value {
            1 => Self::ExperienceBoost,
            2 => Self::DoubleDropChance,
            3 => Self::DoubleRaidBoxChance,
            _ => Self::Unknown(value),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CommunityQuestRow {
    pub quest_type: CommunityQuestType,
    pub current_value: i32,
    pub target_value: i32,
    pub completed: bool,
    pub contributed_today: bool,
    pub active_buff: bool,
    pub personal_contribution_value: i32,
    pub personal_required_contribution: i32,
    pub personal_contribution_percent: i32,
    pub reward_type: CommunityQuestRewardType,
    pub reward_value: i32,
    pub reward_buff_card_id: i32,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct CommunityQuestSnapshot {
    pub remaining_minutes: i32,
    pub rows: Vec<CommunityQuestRow>,
}

impl PacketDecoder for CommunityQuestSnapshot {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        let mut fields = packet.fields("cqst")?;
        let remaining_minutes = fields.next().context("missing quest timer")?.parse()?;
        let count: usize = fields.next().context("missing quest count")?.parse()?;
        if count == 0 {
            return Ok(Self {
                remaining_minutes,
                rows: Vec::new(),
            });
        }

        // Client releases use five row layouts, from 8 to 12 columns.
        let fields: Vec<_> = fields.collect();
        let width = (fields.len() / count).min(12);
        anyhow::ensure!(width >= 8, "incomplete community quest rows");
        let rows = fields
            .chunks_exact(width)
            .take(count)
            .map(CommunityQuestRow::parse)
            .collect::<anyhow::Result<_>>()?;
        Ok(Self {
            remaining_minutes,
            rows,
        })
    }
}

impl CommunityQuestRow {
    fn parse(fields: &[&str]) -> anyhow::Result<Self> {
        let contributed_today = fields[4].parse::<i32>()? != 0;
        let reward_type = CommunityQuestRewardType::from_code(fields[6].parse()?);
        let default_card = default_reward_buff_card_id(reward_type);
        let reward_buff_card_id = match fields.len() {
            9 | 11 | 12 => {
                let id = fields[8].parse::<i32>()?;
                if id >= 100 { id } else { default_card }
            }
            _ => default_card,
        };
        let (
            personal_contribution_value,
            personal_required_contribution,
            personal_contribution_percent,
        ) = match fields.get(9..12) {
            Some([value, required, percent]) => {
                (value.parse()?, required.parse()?, percent.parse()?)
            }
            _ => (0, 0, if contributed_today { 100 } else { 0 }),
        };
        Ok(Self {
            quest_type: CommunityQuestType::from_code(fields[0].parse()?),
            current_value: fields[1].parse()?,
            target_value: fields[2].parse()?,
            completed: fields[3].parse::<i32>()? != 0,
            contributed_today,
            active_buff: fields[5].parse::<i32>()? != 0,
            reward_type,
            reward_value: fields[7].parse()?,
            reward_buff_card_id,
            personal_contribution_value,
            personal_required_contribution,
            personal_contribution_percent,
        })
    }
}

fn default_reward_buff_card_id(reward_type: CommunityQuestRewardType) -> i32 {
    match reward_type {
        CommunityQuestRewardType::ExperienceBoost => 5023,
        CommunityQuestRewardType::DoubleDropChance => 5024,
        CommunityQuestRewardType::DoubleRaidBoxChance => 5025,
        CommunityQuestRewardType::Unknown(_) => 0,
    }
}
