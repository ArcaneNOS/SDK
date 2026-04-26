use arcane_sdk_runtime::{
    Feature, FeatureInitContext, GameContext, LifecycleEvent, PacketDirection, SdkEvent,
    packet::{PacketDecoder, PacketEnvelope},
};
use parking_lot::RwLock;
use std::sync::Arc;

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

#[derive(Clone, Default)]
pub struct CommunityQuestState {
    inner: Arc<RwLock<CommunityQuestSnapshot>>,
}

impl CommunityQuestState {
    pub fn snapshot(&self) -> CommunityQuestSnapshot {
        self.inner.read().clone()
    }

    fn replace(&self, snapshot: CommunityQuestSnapshot) {
        *self.inner.write() = snapshot;
    }
}

#[derive(Default)]
pub struct CommunityQuestFeature {
    state: CommunityQuestState,
}

impl Feature for CommunityQuestFeature {
    fn name(&self) -> &'static str {
        "CommunityQuestFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        ctx.subscribe_packet(PacketDirection::Received, "cqst");
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                log::info!("Community quest feature subscribed to cqst packets");
            }
            SdkEvent::Packet(packet) if packet.header == "cqst" => {
                match CommunityQuestSnapshot::decode(packet) {
                    Ok(snapshot) => self.state.replace(snapshot),
                    Err(error) => log::warn!(
                        "Community quest feature ignored malformed cqst packet: {error:#}"
                    ),
                }
            }
            _ => {}
        }
        Ok(())
    }
}

impl PacketDecoder for CommunityQuestSnapshot {
    fn decode(packet: &PacketEnvelope) -> anyhow::Result<Self> {
        anyhow::ensure!(packet.header == "cqst", "expected cqst packet");
        let tokens: Vec<_> = packet.raw.split_whitespace().collect();
        anyhow::ensure!(tokens.len() >= 3, "cqst packet is too short");

        let remaining_minutes = parse_i32(tokens[1])?;
        let row_count = parse_usize(tokens[2])?;
        if row_count == 0 {
            return Ok(Self {
                remaining_minutes,
                rows: Vec::new(),
            });
        }

        let row_tokens = &tokens[3..];
        let row_width = if row_tokens.len() >= row_count * 12 {
            12
        } else if row_tokens.len() >= row_count * 11 {
            11
        } else if row_tokens.len() >= row_count * 10 {
            10
        } else if row_tokens.len() >= row_count * 9 {
            9
        } else {
            8
        };
        anyhow::ensure!(
            row_tokens.len() >= row_count * row_width,
            "cqst packet does not contain {row_count} complete rows"
        );

        let mut rows = Vec::with_capacity(row_count);
        for chunk in row_tokens.chunks(row_width).take(row_count) {
            let reward_type = CommunityQuestRewardType::from_code(parse_i32(chunk[6])?);
            let reward_buff_card_id = if row_width == 9 || row_width >= 11 {
                let parsed = parse_i32(chunk[8])?;
                if parsed >= 100 {
                    parsed
                } else {
                    default_reward_buff_card_id(reward_type)
                }
            } else {
                default_reward_buff_card_id(reward_type)
            };
            let personal_contribution_value = if row_width >= 12 {
                parse_i32(chunk[9])?
            } else {
                0
            };
            let personal_required_contribution = if row_width >= 12 {
                parse_i32(chunk[10])?
            } else {
                0
            };
            let personal_contribution_percent = if row_width >= 12 {
                parse_i32(chunk[11])?
            } else if parse_i32(chunk[4])? != 0 {
                100
            } else {
                0
            };
            rows.push(CommunityQuestRow {
                quest_type: CommunityQuestType::from_code(parse_i32(chunk[0])?),
                current_value: parse_i32(chunk[1])?,
                target_value: parse_i32(chunk[2])?,
                completed: parse_i32(chunk[3])? != 0,
                contributed_today: parse_i32(chunk[4])? != 0,
                active_buff: parse_i32(chunk[5])? != 0,
                personal_contribution_value,
                personal_required_contribution,
                personal_contribution_percent,
                reward_type,
                reward_value: parse_i32(chunk[7])?,
                reward_buff_card_id,
            });
        }

        Ok(Self {
            remaining_minutes,
            rows,
        })
    }
}

fn parse_i32(token: &str) -> anyhow::Result<i32> {
    Ok(token.parse::<i32>()?)
}

fn parse_usize(token: &str) -> anyhow::Result<usize> {
    Ok(token.parse::<usize>()?)
}

fn default_reward_buff_card_id(reward_type: CommunityQuestRewardType) -> i32 {
    match reward_type {
        CommunityQuestRewardType::ExperienceBoost => 5023,
        CommunityQuestRewardType::DoubleDropChance => 5024,
        CommunityQuestRewardType::DoubleRaidBoxChance => 5025,
        CommunityQuestRewardType::Unknown(_) => 0,
    }
}
