use crate::config::SdkConfig;
use crate::context::{GameContext, HookRegistry, ServiceRegistry};
use crate::feature::{
    Feature, FeatureInitContext, HookRegistrationContext, KeyBindEvent, LifecycleEvent, SdkEvent,
};
use crate::packet::{PacketBus, PacketDirection, PacketEnvelope};
use crate::scheduler::{ScheduleSink, ScheduledWork, SchedulerHandle};
use arcane_sdk_bindings::VerifiedClient;
use parking_lot::{Condvar, Mutex};
use std::cmp::Reverse;
use std::collections::{BinaryHeap, VecDeque};
use std::sync::{
    Arc,
    atomic::{AtomicU64, Ordering},
};
use std::time::{Duration, Instant};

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
        let runner = SdkRuntimeRunner {
            context,
            control,
            features: self.features,
            packet_bus,
            packet_match_buffer: Vec::new(),
        };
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
        let _ = self.enqueue_event(SdkEvent::ShutdownRequested);
    }
}

pub struct SdkRuntimeRunner {
    context: GameContext,
    control: Arc<RuntimeControl>,
    features: Vec<Box<dyn Feature>>,
    packet_bus: PacketBus,
    packet_match_buffer: Vec<usize>,
}

impl SdkRuntimeRunner {
    pub fn context(&self) -> &GameContext {
        &self.context
    }

    pub fn run(mut self) -> anyhow::Result<()> {
        while let Some(event) = self.control.next_event() {
            if matches!(event, SdkEvent::ShutdownRequested) {
                break;
            }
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

#[derive(Debug)]
struct ScheduledEntry {
    due: Instant,
    sequence: u64,
    work: ScheduledWork,
}

impl PartialEq for ScheduledEntry {
    fn eq(&self, other: &Self) -> bool {
        self.due == other.due && self.sequence == other.sequence
    }
}

impl Eq for ScheduledEntry {}

impl PartialOrd for ScheduledEntry {
    fn partial_cmp(&self, other: &Self) -> Option<std::cmp::Ordering> {
        Some(self.cmp(other))
    }
}

impl Ord for ScheduledEntry {
    fn cmp(&self, other: &Self) -> std::cmp::Ordering {
        self.due
            .cmp(&other.due)
            .then_with(|| self.sequence.cmp(&other.sequence))
    }
}

#[derive(Default)]
struct RuntimeState {
    queue: VecDeque<SdkEvent>,
    scheduled: BinaryHeap<Reverse<ScheduledEntry>>,
    shutdown: bool,
}

pub(crate) struct RuntimeControl {
    state: Mutex<RuntimeState>,
    signal: Condvar,
    capacity: usize,
    drop_on_backpressure: bool,
    sequence: AtomicU64,
}

impl RuntimeControl {
    fn new(capacity: usize, drop_on_backpressure: bool) -> Self {
        Self {
            state: Mutex::new(RuntimeState::default()),
            signal: Condvar::new(),
            capacity: capacity.max(1),
            drop_on_backpressure,
            sequence: AtomicU64::new(0),
        }
    }

    fn enqueue(&self, event: SdkEvent) -> bool {
        let mut state = self.state.lock();
        if state.queue.len() >= self.capacity && self.drop_on_backpressure {
            return false;
        }
        if state.queue.len() >= self.capacity {
            let _ = state.queue.pop_front();
        }
        state.queue.push_back(event);
        self.signal.notify_one();
        true
    }

    fn next_event(&self) -> Option<SdkEvent> {
        let mut state = self.state.lock();
        loop {
            if let Some(event) = state.queue.pop_front() {
                return Some(event);
            }
            if state.shutdown {
                return None;
            }

            if let Some(next_due) = state.scheduled.peek().map(|entry| entry.0.due) {
                let now = Instant::now();
                if next_due <= now {
                    let entry = state
                        .scheduled
                        .pop()
                        .expect("scheduled entry should exist")
                        .0;
                    return Some(SdkEvent::Scheduled(entry.work));
                }
                self.signal
                    .wait_for(&mut state, next_due.saturating_duration_since(now));
            } else {
                self.signal.wait(&mut state);
            }
        }
    }
}

impl ScheduleSink for RuntimeControl {
    fn schedule(&self, work: ScheduledWork, delay: Duration) -> anyhow::Result<()> {
        let mut state = self.state.lock();
        state.scheduled.push(Reverse(ScheduledEntry {
            due: Instant::now() + delay,
            sequence: self.sequence.fetch_add(1, Ordering::Relaxed),
            work,
        }));
        self.signal.notify_one();
        Ok(())
    }
}
