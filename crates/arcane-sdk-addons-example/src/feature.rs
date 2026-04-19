use crate::config::MotionEmoteCatalog;
use crate::motion::MotionEmoteDispatcher;
use crate::packets::{MotionEmoteCommand, RankedUpdate};
use crate::state::ExampleAddonState;
use crate::ui::MotionEmoteUiController;
use arcane_sdk_bindings::ClientPacketGateway;
use arcane_sdk_features::PlayerCharacterState;
use arcane_sdk_runtime::scheduler::ScheduledWork;
use arcane_sdk_runtime::{
    AddonsConfig, GameContext, LifecycleEvent, SdkAppBuilder, SdkConfig, SdkEvent,
    packet::{PacketDecoder, PacketEnvelope},
};
use arcane_sdk_runtime::{Feature, FeatureInitContext};
use std::time::Duration;

const MOTION_UI_INJECTION_KEY: &str = "addons.motion_emote.inject";
fn motion_ui_injection_interval() -> Duration {
    Duration::from_millis(250)
}

pub fn install_example_addons(builder: &mut SdkAppBuilder, config: &SdkConfig) {
    if config.addons.ranked_widget.enabled || config.addons.motion_emote.enabled {
        builder.register_feature(ExampleAddonFeature::new(config.addons.clone()));
    }
}

pub fn apply_example_packet(
    state: &ExampleAddonState,
    enabled: &AddonsConfig,
    packet: &PacketEnvelope,
) -> anyhow::Result<bool> {
    match packet.header.as_str() {
        "mapout" if enabled.ranked_widget.enabled => {
            state.handle_mapout();
            Ok(true)
        }
        "ark_rkd" if enabled.ranked_widget.enabled => {
            state.apply_ranked_update(RankedUpdate::decode(packet)?);
            Ok(true)
        }
        "guri"
            if enabled.motion_emote.enabled
                && packet.direction == arcane_sdk_runtime::PacketDirection::Sent =>
        {
            state.apply_motion_emote(MotionEmoteCommand::decode(packet)?);
            Ok(true)
        }
        _ => Ok(false),
    }
}

pub struct ExampleAddonFeature {
    enabled: AddonsConfig,
    state: ExampleAddonState,
    motion_catalog: MotionEmoteCatalog,
    motion_ui: Option<MotionEmoteUiController>,
}

impl ExampleAddonFeature {
    pub fn new(enabled: AddonsConfig) -> Self {
        Self {
            enabled,
            state: ExampleAddonState::default(),
            motion_catalog: MotionEmoteCatalog::load_default(),
            motion_ui: None,
        }
    }
}

impl Feature for ExampleAddonFeature {
    fn name(&self) -> &'static str {
        "ExampleAddonFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        ctx.register_service(self.state.clone());

        if self.enabled.ranked_widget.enabled {
            ctx.subscribe_packet(arcane_sdk_runtime::PacketDirection::Received, "ark_rkd");
            ctx.subscribe_packet(arcane_sdk_runtime::PacketDirection::Received, "mapout");
        }
        if self.enabled.motion_emote.enabled {
            ctx.subscribe_packet(arcane_sdk_runtime::PacketDirection::Sent, "guri");
            ctx.register_service(self.motion_catalog.clone());
            self.motion_ui = Some(MotionEmoteUiController::new(
                ctx.client().clone(),
                self.motion_catalog.entries.clone(),
            ));
            ctx.schedule_in(MOTION_UI_INJECTION_KEY, Duration::ZERO)?;
        }
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        match event {
            SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady) => {
                if self.enabled.motion_emote.enabled {
                    if let Some(dispatcher) = prepare_motion_services(_ctx) {
                        let hotkeys = dispatcher
                            .hotkeys()
                            .iter()
                            .map(|binding| binding.display())
                            .collect::<Vec<_>>();
                        log::info!(
                            "Motion emote client ready with {} entry definition(s) on {}{}",
                            dispatcher.client().definition_count(),
                            if hotkeys.is_empty() {
                                "<no hotkey>".to_owned()
                            } else {
                                hotkeys.join(", ")
                            },
                            self.motion_catalog
                                .source
                                .as_ref()
                                .map(|source| format!(" from {source}"))
                                .unwrap_or_default()
                        );
                    } else {
                        log::warn!(
                            "Motion emote client could not be initialized because runtime services are missing"
                        );
                    }
                }
                log::info!(
                    "Example addon ready: ranked={}, motion={}, motion_entries={}",
                    self.enabled.ranked_widget.enabled,
                    self.enabled.motion_emote.enabled,
                    self.motion_catalog.entries.len()
                );
            }
            SdkEvent::Packet(packet) => {
                if let Err(error) = apply_example_packet(&self.state, &self.enabled, packet) {
                    log::warn!(
                        "Example addon ignored malformed {} packet: {error:#}",
                        packet.header
                    );
                }
            }
            SdkEvent::KeyBind(event) => {
                if self.enabled.motion_emote.enabled
                    && _ctx
                        .services()
                        .get::<MotionEmoteDispatcher>()
                        .map(|dispatcher| dispatcher.matches_key_bind(*event))
                        .unwrap_or(false)
                {
                    self.state.apply_motion_hotkey(*event);
                }
            }
            _ => {}
        }
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == MOTION_UI_INJECTION_KEY && self.enabled.motion_emote.enabled {
            if let Some(controller) = &mut self.motion_ui {
                if let Err(error) = controller.tick() {
                    log::warn!("Motion emote UI injection skipped this cycle: {error:#}");
                }
            }
            ctx.scheduler()
                .schedule_in(work.clone(), motion_ui_injection_interval())?;
        }
        Ok(())
    }
}

fn prepare_motion_services(ctx: &GameContext) -> Option<MotionEmoteDispatcher> {
    if let Some(dispatcher) = ctx.services().get::<MotionEmoteDispatcher>() {
        return Some(dispatcher.as_ref().clone());
    }

    let gateway = ctx.services().get::<ClientPacketGateway>()?;
    let player_state = ctx.services().get::<PlayerCharacterState>()?;
    let motion_catalog = ctx.services().get::<MotionEmoteCatalog>()?;
    let client = crate::motion::MotionEmoteClient::new(
        gateway.as_ref().clone(),
        player_state.as_ref().clone(),
        motion_catalog.definitions(),
    );
    let dispatcher = MotionEmoteDispatcher::new(client.clone(), motion_catalog.hotkeys());
    ctx.services().insert(client);
    ctx.services().insert(dispatcher.clone());
    Some(dispatcher)
}
