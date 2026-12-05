use super::mailbox::RuntimeControl;
use crate::{Feature, GameContext, PacketBus, SdkEvent};
use std::sync::Arc;

pub struct SdkRuntimeRunner {
    context: GameContext,
    control: Arc<RuntimeControl>,
    features: Vec<Box<dyn Feature>>,
    packet_bus: PacketBus,
    packet_match_buffer: Vec<usize>,
}

impl SdkRuntimeRunner {
    pub(super) fn new(
        context: GameContext,
        control: Arc<RuntimeControl>,
        features: Vec<Box<dyn Feature>>,
        packet_bus: PacketBus,
    ) -> Self {
        Self {
            context,
            control,
            features,
            packet_bus,
            packet_match_buffer: Vec::new(),
        }
    }

    pub fn context(&self) -> &GameContext {
        &self.context
    }

    pub fn run(mut self) -> anyhow::Result<()> {
        while let Some(event) = self.control.next_event() {
            self.dispatch(&event)?;
        }
        Ok(())
    }

    fn dispatch(&mut self, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Packet(packet) => {
                self.packet_bus
                    .matching_feature_indices_into(packet, &mut self.packet_match_buffer);
                for feature_index in self.packet_match_buffer.iter().copied() {
                    if let Some(feature) = self.features.get_mut(feature_index) {
                        feature.handle_event(&self.context, event)?;
                    }
                }
            }
            SdkEvent::Scheduled(work) => {
                if let Some(feature) = self.features.get_mut(work.feature_index) {
                    feature.scheduled_work(&self.context, work)?;
                }
            }
            _ => {
                for feature in &mut self.features {
                    feature.handle_event(&self.context, event)?;
                }
            }
        }
        Ok(())
    }
}

impl Drop for SdkRuntimeRunner {
    fn drop(&mut self) {
        self.control.close();
    }
}
