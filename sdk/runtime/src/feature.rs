use crate::context::{GameContext, HookDescriptor, HookRegistry, ServiceRegistry};
use crate::packet::{PacketBus, PacketDirection, PacketEnvelope};
use crate::scheduler::{ScheduledWork, SchedulerHandle};
use arcane_sdk_bindings::VerifiedClient;
use std::sync::Arc;
use std::time::Duration;

#[derive(Debug, Clone)]
pub enum LifecycleEvent {
    ProcessAttached { module_handle: usize },
    ShowNostaleSplash,
    FreeNostaleSplash,
    RuntimeStarted,
    RuntimeReady,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct KeyBindEvent {
    pub key_code: u16,
    pub modifier: u8,
}

#[derive(Debug, Clone)]
pub enum SdkEvent {
    Lifecycle(LifecycleEvent),
    Packet(PacketEnvelope),
    KeyBind(KeyBindEvent),
    Scheduled(ScheduledWork),
    HookTriggered { name: String },
    ShutdownRequested,
}

pub trait Feature: Send {
    fn name(&self) -> &'static str;

    fn init(&mut self, _ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        Ok(())
    }

    fn register_hooks(&mut self, _ctx: &mut HookRegistrationContext<'_>) -> anyhow::Result<()> {
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, _event: &SdkEvent) -> anyhow::Result<()> {
        Ok(())
    }

    fn scheduled_work(&mut self, _ctx: &GameContext, _work: &ScheduledWork) -> anyhow::Result<()> {
        Ok(())
    }
}

pub struct FeatureInitContext<'a> {
    feature_index: usize,
    client: &'a Arc<VerifiedClient>,
    packet_bus: &'a PacketBus,
    services: &'a ServiceRegistry,
    scheduler: &'a SchedulerHandle,
}

impl<'a> FeatureInitContext<'a> {
    pub(crate) fn new(
        feature_index: usize,
        client: &'a Arc<VerifiedClient>,
        packet_bus: &'a PacketBus,
        services: &'a ServiceRegistry,
        scheduler: &'a SchedulerHandle,
    ) -> Self {
        Self {
            feature_index,
            client,
            packet_bus,
            services,
            scheduler,
        }
    }

    pub fn client(&self) -> &'a Arc<VerifiedClient> {
        self.client
    }

    pub fn subscribe_packet(&self, direction: PacketDirection, header: impl Into<String>) {
        self.packet_bus
            .subscribe(self.feature_index, direction, header.into());
    }

    pub fn register_service<T>(&self, value: T)
    where
        T: Send + Sync + 'static,
    {
        self.services.insert(value);
    }

    pub fn schedule_in(&self, key: impl Into<String>, delay: Duration) -> anyhow::Result<()> {
        self.scheduler.schedule_in(
            ScheduledWork {
                feature_index: self.feature_index,
                key: key.into(),
            },
            delay,
        )
    }
}

pub struct HookRegistrationContext<'a> {
    hooks: &'a HookRegistry,
}

impl<'a> HookRegistrationContext<'a> {
    pub(crate) fn new(hooks: &'a HookRegistry) -> Self {
        Self { hooks }
    }

    pub fn register_trampoline(
        &self,
        name: impl Into<String>,
        target_symbol: impl Into<String>,
        overwrite_len: u32,
        execute_original_bytes: bool,
    ) {
        self.hooks.register(HookDescriptor {
            name: name.into(),
            target_symbol: target_symbol.into(),
            overwrite_len,
            execute_original_bytes,
        });
    }
}
