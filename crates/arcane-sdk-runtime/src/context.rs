use crate::packet::PacketBus;
use crate::scheduler::SchedulerHandle;
use arcane_sdk_bindings::VerifiedClient;
use parking_lot::{Mutex, RwLock};
use std::any::{Any, TypeId};
use std::collections::HashMap;
use std::sync::Arc;

#[derive(Debug, Clone)]
pub struct HookDescriptor {
    pub name: String,
    pub target_symbol: String,
    pub overwrite_len: u32,
    pub execute_original_bytes: bool,
}

#[derive(Debug, Clone, Default)]
pub struct HookRegistry {
    inner: Arc<Mutex<Vec<HookDescriptor>>>,
}

impl HookRegistry {
    pub fn register(&self, descriptor: HookDescriptor) {
        self.inner.lock().push(descriptor);
    }

    pub fn descriptors(&self) -> Vec<HookDescriptor> {
        self.inner.lock().clone()
    }
}

#[derive(Clone, Default)]
pub struct ServiceRegistry {
    inner: Arc<RwLock<HashMap<TypeId, Arc<dyn Any + Send + Sync>>>>,
}

impl ServiceRegistry {
    pub fn insert<T>(&self, value: T)
    where
        T: Any + Send + Sync,
    {
        self.inner.write().insert(
            TypeId::of::<T>(),
            Arc::new(value) as Arc<dyn Any + Send + Sync>,
        );
    }

    pub fn get<T>(&self) -> Option<Arc<T>>
    where
        T: Any + Send + Sync,
    {
        let value = self.inner.read().get(&TypeId::of::<T>())?.clone();
        Arc::downcast::<T>(value).ok()
    }
}

#[derive(Debug, Clone)]
pub struct UiFactory {
    client: Arc<VerifiedClient>,
}

impl UiFactory {
    pub fn new(client: Arc<VerifiedClient>) -> Self {
        Self { client }
    }

    pub fn is_layout_available(&self, layout_name: &str) -> bool {
        self.client.manifest().layouts.contains_key(layout_name)
    }
}

#[derive(Clone)]
pub struct GameContext {
    client: Arc<VerifiedClient>,
    services: ServiceRegistry,
    hooks: HookRegistry,
    scheduler: SchedulerHandle,
    packet_bus: PacketBus,
    ui_factory: UiFactory,
}

impl GameContext {
    pub fn new(
        client: Arc<VerifiedClient>,
        services: ServiceRegistry,
        hooks: HookRegistry,
        scheduler: SchedulerHandle,
        packet_bus: PacketBus,
    ) -> Self {
        let ui_factory = UiFactory::new(client.clone());
        Self {
            client,
            services,
            hooks,
            scheduler,
            packet_bus,
            ui_factory,
        }
    }

    pub fn client(&self) -> &Arc<VerifiedClient> {
        &self.client
    }

    pub fn services(&self) -> &ServiceRegistry {
        &self.services
    }

    pub fn hooks(&self) -> &HookRegistry {
        &self.hooks
    }

    pub fn scheduler(&self) -> &SchedulerHandle {
        &self.scheduler
    }

    pub fn packet_bus(&self) -> &PacketBus {
        &self.packet_bus
    }

    pub fn ui_factory(&self) -> &UiFactory {
        &self.ui_factory
    }
}
