use crate::packets::{MotionEmoteCommand, RankedUpdate};
use arcane_sdk_runtime::KeyBindEvent;
use parking_lot::RwLock;
use std::sync::Arc;

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct RankedWidgetSnapshot {
    pub visible: bool,
    pub last_update: Option<RankedUpdate>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct MotionEmoteSnapshot {
    pub last_command: Option<MotionEmoteCommand>,
    pub last_hotkey: Option<KeyBindEvent>,
    pub hotkey_trigger_count: u64,
}

#[derive(Clone, Default)]
pub struct ExampleAddonState {
    ranked_widget: Arc<RwLock<RankedWidgetSnapshot>>,
    motion_emote: Arc<RwLock<MotionEmoteSnapshot>>,
}

impl ExampleAddonState {
    pub fn ranked_widget_snapshot(&self) -> RankedWidgetSnapshot {
        self.ranked_widget.read().clone()
    }

    pub fn motion_emote_snapshot(&self) -> MotionEmoteSnapshot {
        self.motion_emote.read().clone()
    }

    pub fn apply_ranked_update(&self, update: RankedUpdate) {
        let mut snapshot = self.ranked_widget.write();
        snapshot.visible = true;
        snapshot.last_update = Some(update);
    }

    pub fn apply_motion_emote(&self, command: MotionEmoteCommand) {
        self.motion_emote.write().last_command = Some(command);
    }

    pub fn apply_motion_hotkey(&self, event: KeyBindEvent) {
        let mut snapshot = self.motion_emote.write();
        snapshot.last_hotkey = Some(event);
        snapshot.hotkey_trigger_count = snapshot.hotkey_trigger_count.saturating_add(1);
    }

    pub fn handle_mapout(&self) {
        self.ranked_widget.write().visible = false;
    }
}
