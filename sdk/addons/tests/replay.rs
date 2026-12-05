use arcane_sdk_addons_example::ExampleAddonState;
use arcane_sdk_addons_example::apply_example_packet;
use arcane_sdk_runtime::{AddonsConfig, PacketReplayFixture};
use std::path::PathBuf;

fn fixture_path() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/example_packets.toml")
}

#[test]
fn replay_fixture_updates_example_addon_state() {
    let fixture = PacketReplayFixture::load(fixture_path()).expect("fixture should load");
    let state = ExampleAddonState::default();
    let enabled = AddonsConfig::default();

    for packet in &fixture.events {
        apply_example_packet(&state, &enabled, packet).expect("packet should apply");
    }

    let ranked = state.ranked_widget_snapshot();
    let motion = state.motion_emote_snapshot();

    assert!(!ranked.visible);
    assert_eq!(
        ranked.last_update.as_ref().map(|value| value.entries.len()),
        Some(2)
    );
    assert_eq!(
        motion.last_command.as_ref().map(|value| value.motion_id),
        Some(9988)
    );
}
