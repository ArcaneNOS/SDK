use arcane_sdk_runtime::{
    DiscordFeatureConfig, Feature, FeatureInitContext, GameContext, LifecycleEvent, SdkEvent,
};
use parking_lot::RwLock;
use std::sync::Arc;

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct DiscordPresenceSnapshot {
    pub application_id: u64,
    pub started: bool,
    pub details: String,
    pub state: String,
    pub small_image_name: String,
    pub small_image_hover: String,
    pub large_image_name: String,
    pub large_image_hover: String,
}

#[derive(Clone, Default)]
pub struct DiscordPresenceState {
    snapshot: Arc<RwLock<DiscordPresenceSnapshot>>,
}

impl DiscordPresenceState {
    pub fn new(application_id: u64) -> Self {
        Self {
            snapshot: Arc::new(RwLock::new(DiscordPresenceSnapshot {
                application_id,
                ..DiscordPresenceSnapshot::default()
            })),
        }
    }

    pub fn snapshot(&self) -> DiscordPresenceSnapshot {
        self.snapshot.read().clone()
    }

    pub fn set_started(&self, started: bool) {
        self.snapshot.write().started = started;
    }

    pub fn update_text(&self, details: impl Into<String>, state: impl Into<String>) {
        let mut snapshot = self.snapshot.write();
        snapshot.details = details.into();
        snapshot.state = state.into();
    }
}

pub struct DiscordFeature {
    config: DiscordFeatureConfig,
    state: DiscordPresenceState,
}

impl DiscordFeature {
    pub fn new(config: DiscordFeatureConfig) -> Self {
        let state = DiscordPresenceState::new(config.application_id);
        Self { config, state }
    }
}

impl Feature for DiscordFeature {
    fn name(&self) -> &'static str {
        "DiscordFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)) {
            self.state.set_started(true);
            log::info!(
                "Discord feature armed with application id {}",
                self.config.application_id
            );
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn discord_presence_state_updates_text() {
        let state = DiscordPresenceState::new(42);
        state.set_started(true);
        state.update_text("NosTale", "Lobby");

        let snapshot = state.snapshot();
        assert_eq!(snapshot.application_id, 42);
        assert!(snapshot.started);
        assert_eq!(snapshot.details, "NosTale");
        assert_eq!(snapshot.state, "Lobby");
    }
}
