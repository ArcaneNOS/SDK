//! Which icon the qnaml prompt strip should show.
//!
//! Pillar of Hope reuses the Instant Combat prompt type so its invitation lands in the same
//! slot - the client only dispatches the qnaml types it shipped with, and the two events never
//! share an hour. The artwork is the one thing the packet cannot carry, so the guri id in the
//! invitation decides it here and the DLL retargets the slot's tiles.

use arcane_sdk_runtime::{
    Feature, FeatureInitContext, GameContext, LifecycleEvent, PacketDirection, SdkEvent,
    packet::PacketEnvelope,
};
use parking_lot::RwLock;
use std::sync::Arc;

/// The qnaml type Pillar of Hope borrows. Only this slot's artwork is ever touched.
const INSTANT_COMBAT_QNAML_TYPE: i32 = 1;

/// The guri the Pillar of Hope invitation asks the client to echo back on accept.
const PILLAR_OF_HOPE_GURI: i32 = 507;

/// The icon a qnaml prompt should be drawn with.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum PromptIcon {
    /// The stock crossed swords.
    InstantCombat,
    /// The Pillar of Hope totem.
    PillarOfHope,
}

impl PromptIcon {
    /// True when the DLL should point the slot at the totem tiles.
    pub fn is_pillar_of_hope(self) -> bool {
        matches!(self, Self::PillarOfHope)
    }
}

/// The icon requested by the most recent invitation, until the DLL applies it.
#[derive(Clone, Default)]
pub struct PillarOfHopePromptState {
    pending: Arc<RwLock<Option<PromptIcon>>>,
}

impl PillarOfHopePromptState {
    /// Takes the pending request, if any. The DLL calls this once per tick.
    pub fn take_pending(&self) -> Option<PromptIcon> {
        self.pending.write().take()
    }

    fn request(&self, icon: PromptIcon) {
        *self.pending.write() = Some(icon);
    }
}

#[derive(Default)]
pub struct PillarOfHopePromptFeature {
    state: PillarOfHopePromptState,
}

impl Feature for PillarOfHopePromptFeature {
    fn name(&self) -> &'static str {
        "PillarOfHopePromptFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        ctx.subscribe_packet(PacketDirection::Received, "qnamli");
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                log::info!("Pillar of Hope prompt feature subscribed to qnamli packets");
            }
            SdkEvent::Packet(packet) if packet.header == "qnamli" => {
                if let Some(icon) = prompt_icon_for(packet) {
                    self.state.request(icon);
                }
            }
            _ => {}
        }
        Ok(())
    }
}

/// The icon an invitation asks for, or `None` when it is not for the borrowed slot.
///
/// `qnamli <type> #<callback> <text id> <arg> <d0> <d1>`, where the callback has its spaces
/// escaped to `^` - so a Pillar invitation reads `qnamli 1 #guri^507 2851 0 0 0`.
fn prompt_icon_for(packet: &PacketEnvelope) -> Option<PromptIcon> {
    let tokens: Vec<_> = packet.raw.split_whitespace().collect();
    if tokens.len() < 3 {
        return None;
    }
    if tokens[1].parse::<i32>().ok()? != INSTANT_COMBAT_QNAML_TYPE {
        return None;
    }

    let guri = tokens[2]
        .strip_prefix("#guri^")
        .and_then(|id| id.parse::<i32>().ok());

    Some(match guri {
        Some(PILLAR_OF_HOPE_GURI) => PromptIcon::PillarOfHope,
        _ => PromptIcon::InstantCombat,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use arcane_sdk_runtime::PacketDirection;

    fn envelope(raw: &str) -> PacketEnvelope {
        PacketEnvelope {
            header: raw.split_whitespace().next().unwrap_or_default().to_string(),
            raw: raw.to_string(),
            direction: PacketDirection::Received,
        }
    }

    #[test]
    fn pillar_invitation_asks_for_the_totem() {
        assert_eq!(
            prompt_icon_for(&envelope("qnamli 1 #guri^507 2851 0 0 0")),
            Some(PromptIcon::PillarOfHope)
        );
    }

    #[test]
    fn instant_combat_invitation_restores_the_crossed_swords() {
        assert_eq!(
            prompt_icon_for(&envelope("qnamli 1 #guri^506 379 0 0 0")),
            Some(PromptIcon::InstantCombat)
        );
    }

    #[test]
    fn other_prompt_types_are_left_alone() {
        // Icebreaker and the raid prompts own different slots; retargeting slot 4 for them
        // would repaint the Instant Combat icon while their own prompt is on screen.
        assert_eq!(prompt_icon_for(&envelope("qnamli 2 #guri^0 365 0 0 0")), None);
        assert_eq!(prompt_icon_for(&envelope("qnamli 8 #guri^0 2390 0 0 0")), None);
    }

    #[test]
    fn malformed_packets_are_ignored() {
        assert_eq!(prompt_icon_for(&envelope("qnamli")), None);
        assert_eq!(prompt_icon_for(&envelope("qnamli x #guri^507 2851")), None);
    }

    #[test]
    fn an_unrecognised_callback_falls_back_to_the_stock_icon() {
        // Better to show the stock swords than to leave the totem up for another event.
        assert_eq!(
            prompt_icon_for(&envelope("qnamli 1 #something^else 379 0 0 0")),
            Some(PromptIcon::InstantCombat)
        );
    }

    #[test]
    fn state_hands_each_request_over_exactly_once() {
        let state = PillarOfHopePromptState::default();
        assert_eq!(state.take_pending(), None);

        state.request(PromptIcon::PillarOfHope);
        assert_eq!(state.take_pending(), Some(PromptIcon::PillarOfHope));
        assert_eq!(state.take_pending(), None);
    }
}
