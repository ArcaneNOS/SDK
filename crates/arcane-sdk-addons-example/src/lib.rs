mod config;
mod feature;
mod hotkeys;
mod motion;
mod packets;
mod state;
mod ui;

pub use config::{MotionEmoteCatalog, MotionEmoteConfigEntry};
pub use feature::{ExampleAddonFeature, apply_example_packet, install_example_addons};
pub use motion::{
    DEFAULT_MOTION_ENTRY_ID, DEFAULT_MOTION_HOTKEY, MotionEmoteClient, MotionEmoteDispatcher,
    MotionHotkeyBinding, default_motion_definitions, format_key_bind, parse_hotkey_binding,
};
pub use packets::{
    MotionEmoteCommand, MotionEmoteDefinition, RankedEntry, RankedUpdate, default_motion_emotes,
};
pub use state::{ExampleAddonState, MotionEmoteSnapshot, RankedWidgetSnapshot};
