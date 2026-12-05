mod mailbox;
mod runner;

use crate::config::SdkConfig;
use crate::context::{GameContext, HookRegistry, ServiceRegistry};
use crate::feature::{
    Feature, FeatureInitContext, HookRegistrationContext, KeyBindEvent, LifecycleEvent, SdkEvent,
};
use crate::packet::{PacketBus, PacketDirection, PacketEnvelope};
use crate::scheduler::SchedulerHandle;
use arcane_sdk_bindings::VerifiedClient;
use mailbox::RuntimeControl;
pub use runner::SdkRuntimeRunner;
use std::sync::Arc;

pub struct SdkAppBuilder {
    config: SdkConfig,
    client: Arc<VerifiedClient>,
    features: Vec<Box<dyn Feature>>,
    services: ServiceRegistry,
}

impl SdkAppBuilder {
    pub fn new(config: SdkConfig, client: Arc<VerifiedClient>) -> Self {
        Self {
            config,
            client,
            features: Vec::new(),
            services: ServiceRegistry::default(),
        }
    }

    pub fn config(&self) -> &SdkConfig {
        &self.config
    }

    pub fn register_feature<F>(&mut self, feature: F)
    where
        F: Feature + 'static,
    {
        self.features.push(Box::new(feature));
    }

    pub fn build(mut self) -> anyhow::Result<(SdkRuntimeHandle, SdkRuntimeRunner)> {
        let hooks = HookRegistry::default();
        let packet_bus = PacketBus::default();
        let control = Arc::new(RuntimeControl::new(
            self.config.runtime.queue_capacity,
            self.config.runtime.drop_on_backpressure,
        ));
        let scheduler = SchedulerHandle::new(control.clone());
        let context = GameContext::new(
            self.client.clone(),
            self.services.clone(),
            hooks.clone(),
            scheduler.clone(),
            packet_bus.clone(),
        );

        for (feature_index, feature) in self.features.iter_mut().enumerate() {
            let mut init_ctx = FeatureInitContext::new(
                feature_index,
                &self.client,
                &packet_bus,
                &self.services,
                &scheduler,
            );
            feature.init(&mut init_ctx)?;

            let mut hook_ctx = HookRegistrationContext::new(&hooks);
            feature.register_hooks(&mut hook_ctx)?;
        }

        let handle = SdkRuntimeHandle {
            control: control.clone(),
        };
        let runner = SdkRuntimeRunner::new(context, control, self.features, packet_bus);
        Ok((handle, runner))
    }
}

#[derive(Clone)]
pub struct SdkRuntimeHandle {
    control: Arc<RuntimeControl>,
}

impl SdkRuntimeHandle {
    pub fn enqueue_event(&self, event: SdkEvent) -> bool {
        self.control.enqueue(event)
    }

    pub fn enqueue_lifecycle(&self, event: LifecycleEvent) -> bool {
        self.enqueue_event(SdkEvent::Lifecycle(event))
    }

    pub fn enqueue_packet(&self, direction: PacketDirection, raw: impl Into<String>) -> bool {
        self.enqueue_event(SdkEvent::Packet(PacketEnvelope::from_raw(direction, raw)))
    }

    pub fn enqueue_key_bind(&self, key_code: u16, modifier: u8) -> bool {
        self.enqueue_event(SdkEvent::KeyBind(KeyBindEvent { key_code, modifier }))
    }

    pub fn enqueue_hook(&self, name: impl Into<String>) -> bool {
        self.enqueue_event(SdkEvent::HookTriggered { name: name.into() })
    }

    pub fn request_shutdown(&self) {
        self.control.close();
    }
}
