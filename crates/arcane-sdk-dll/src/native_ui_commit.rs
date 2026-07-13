use std::sync::atomic::{AtomicU32, AtomicU64, Ordering};

pub const UI_COMMIT_COMMUNITY: u64 = 1 << 0;
pub const UI_COMMIT_STATUS_TIMER: u64 = 1 << 1;
pub const UI_COMMIT_MAP_BOSS: u64 = 1 << 2;
pub const UI_COMMIT_MINIMAP: u64 = 1 << 3;
pub const UI_COMMIT_SPECIALIST: u64 = 1 << 4;
pub const UI_COMMIT_TITLE_FAVORITE: u64 = 1 << 5;
pub const UI_COMMIT_COMPANION: u64 = 1 << 6;
pub const UI_COMMIT_GOLD_EATER: u64 = 1 << 7;
pub const UI_COMMIT_RAID_BOX: u64 = 1 << 8;
pub const UI_COMMIT_CLOSE_TRANSITIONS: u64 = 1 << 9;

#[derive(Default)]
pub struct NativeUiCommitQueue {
    ui_thread_id: AtomicU32,
    pending: AtomicU64,
}

impl NativeUiCommitQueue {
    pub fn capture_ui_thread(&self, thread_id: u32) {
        self.ui_thread_id.store(thread_id, Ordering::Release);
    }

    pub fn request(&self, bits: u64) {
        self.pending.fetch_or(bits, Ordering::AcqRel);
    }

    pub fn take_for_thread(&self, thread_id: u32) -> u64 {
        if thread_id == 0 || thread_id != self.ui_thread_id.load(Ordering::Acquire) {
            return 0;
        }
        self.pending.swap(0, Ordering::AcqRel)
    }

    #[cfg(test)]
    pub fn pending(&self) -> u64 {
        self.pending.load(Ordering::Acquire)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn extract_function_body<'a>(source: &'a str, marker: &str) -> Option<&'a str> {
        let marker_start = source.find(marker)?;
        let body_start = marker_start + source[marker_start..].find('{')?;
        let mut depth = 0usize;

        for (offset, byte) in source.as_bytes()[body_start..].iter().copied().enumerate() {
            match byte {
                b'{' => depth += 1,
                b'}' => {
                    depth = depth.checked_sub(1)?;
                    if depth == 0 {
                        return Some(&source[body_start + 1..body_start + offset]);
                    }
                }
                _ => {}
            }
        }

        None
    }

    fn assert_packet_path_has_no_native_ui_calls(label: &str, body: &str) {
        for forbidden in [
            "arcane_set_",
            "arcane_hide_",
            "arcane_sync_",
            ".poll_spin_animation()",
            "unsafe { arcane_",
        ] {
            assert!(
                !body.contains(forbidden),
                "{label} must only publish Rust state; found native UI pattern {forbidden:?}"
            );
        }
    }

    #[test]
    fn native_ui_commit_queue_is_only_drained_by_the_captured_ui_thread() {
        let queue = NativeUiCommitQueue::default();
        queue.capture_ui_thread(100);
        queue.request(UI_COMMIT_COMMUNITY | UI_COMMIT_STATUS_TIMER);

        assert_eq!(queue.take_for_thread(200), 0);
        assert_eq!(
            queue.pending(),
            UI_COMMIT_COMMUNITY | UI_COMMIT_STATUS_TIMER
        );
        assert_eq!(
            queue.take_for_thread(100),
            UI_COMMIT_COMMUNITY | UI_COMMIT_STATUS_TIMER
        );
        assert_eq!(queue.pending(), 0);
    }

    #[test]
    fn packet_capture_and_receive_handlers_publish_state_without_native_ui_calls() {
        let source = include_str!("lib.rs");

        for (label, marker) in [
            (
                "arcane_capture_sent_packet",
                "pub extern \"C\" fn arcane_capture_sent_packet",
            ),
            (
                "arcane_capture_recv_packet",
                "pub extern \"C\" fn arcane_capture_recv_packet",
            ),
        ] {
            let body = extract_function_body(source, marker)
                .unwrap_or_else(|| panic!("source regression could not find {label}"));
            assert_packet_path_has_no_native_ui_calls(label, body);
        }

        let marker = "fn handle_recv_packet";
        let mut remaining = source;
        let mut handler_count = 0usize;
        while let Some(start) = remaining.find(marker) {
            let candidate = &remaining[start..];
            let body = extract_function_body(candidate, marker).unwrap_or_else(|| {
                panic!("source regression could not extract receive handler {handler_count}")
            });
            assert_packet_path_has_no_native_ui_calls(
                &format!("handle_recv_packet[{handler_count}]"),
                body,
            );
            handler_count += 1;
            remaining = &candidate[marker.len()..];
        }

        assert!(
            handler_count > 0,
            "source regression found zero receive handlers"
        );
    }

    #[test]
    fn map_transitions_invalidate_ui_widget_and_world_generations() {
        let source = include_str!("lib.rs");
        let body = extract_function_body(source, "fn invalidate_native_generations_for_packet")
            .expect("native generation invalidation function should exist");

        assert!(
            body.contains("NATIVE_PENDING_GENERATION_INVALIDATION.fetch_or("),
            "map transitions must stage screen/world generation invalidation until the UI thread has hidden live widgets"
        );
        assert!(
            !body.contains("apply_native_generation_invalidation("),
            "packet capture must not invalidate widget leases before queued transition UI commits"
        );
        assert!(
            extract_function_body(source, "fn apply_native_generation_invalidation").is_some_and(
                |body| { body.contains("advance_native_generation(&NATIVE_WORLD_GENERATION)") }
            ),
            "map transitions must invalidate world-scoped entity leases"
        );
    }

    #[test]
    fn screen_transition_invalidates_widget_leases_before_native_window_cleanup() {
        let source = include_str!("lib.rs");
        let invalidate =
            extract_function_body(source, "fn invalidate_native_generations_for_packet")
                .expect("native generation invalidation function should exist");
        let close =
            extract_function_body(source, "fn close_native_windows_for_confirmed_screen_exit")
                .expect("confirmed native screen-close transaction should exist");
        let dispatch = extract_function_body(source, "fn dispatch_native_close_commit")
            .expect("native close dispatcher should exist");
        let commit = extract_function_body(source, "fn apply_native_ui_commits")
            .expect("native UI commit function should exist");

        let screen_branch_position = invalidate
            .find("if screen_transition {")
            .expect("screen transitions must have a deferred invalidation branch");
        let return_position = invalidate[screen_branch_position..]
            .find("return;")
            .map(|offset| screen_branch_position + offset)
            .expect("the screen-transition branch must return without invalidating live leases");
        let staged_position = invalidate
            .find("NATIVE_PENDING_GENERATION_INVALIDATION.fetch_or")
            .expect("world-only transitions must stage generation invalidation");
        assert!(
            screen_branch_position < return_position && return_position < staged_position,
            "screen transitions must leave live leases intact until the UI close commit"
        );

        let generation_stage_position = close
            .find("NATIVE_PENDING_GENERATION_INVALIDATION.fetch_or")
            .expect("screen close must stage generation invalidation");
        for state_stage in [
            "COMMUNITY_QUEST_NATIVE_RUNTIME.close_for_screen_exit();",
            "STATUS_TIMER_NATIVE_RUNTIME.close_for_screen_exit();",
            "GOLD_EATER_NATIVE_RUNTIME.close_for_screen_exit();",
            "MAP_BOSS_WIDGET_NATIVE_RUNTIME.clear();",
            "RAID_BOX_DROP_NATIVE_RUNTIME.clear_active();",
        ] {
            let state_position = close
                .find(state_stage)
                .unwrap_or_else(|| panic!("screen close is missing state stage {state_stage}"));
            assert!(
                state_position < generation_stage_position,
                "{state_stage} must finish before a close commit can invalidate leases"
            );
        }

        let generation_commit_position = commit
            .find("commit_pending_native_generation_invalidation();")
            .expect("close commits must finish pending generation invalidation");
        for window_close in [
            "COMMUNITY_QUEST_NATIVE_RUNTIME.commit_close();",
            "STATUS_TIMER_NATIVE_RUNTIME.commit_close();",
            "TITLE_FAVORITE_NATIVE_RUNTIME.commit_close();",
            "GOLD_EATER_NATIVE_RUNTIME.commit_close();",
            "MAP_BOSS_WIDGET_NATIVE_RUNTIME.commit_ui();",
            "RAID_BOX_DROP_NATIVE_RUNTIME.commit_close();",
        ] {
            let close_position = commit
                .find(window_close)
                .unwrap_or_else(|| panic!("transition commit is missing {window_close}"));
            assert!(
                generation_commit_position < close_position,
                "native leases must be invalidated before {window_close} can touch a recycled stock widget"
            );
        }

        let normal_map_boss_commit = commit
            .rfind("MAP_BOSS_WIDGET_NATIVE_RUNTIME.commit_ui();")
            .expect("normal UI commits must apply map-boss visibility state");
        let normal_generation_commit = commit
            .rfind("commit_pending_native_generation_invalidation();")
            .expect("normal UI commits must finish pending world-transition invalidation");
        assert!(
            normal_map_boss_commit < normal_generation_commit,
            "map transitions must hide the map-boss widget before invalidating its native lease"
        );

        assert!(
            dispatch.contains("GetCurrentThreadId()")
                && dispatch.contains(
                    "apply_native_ui_commits(NATIVE_UI_COMMITS.take_for_thread(ui_thread_id))"
                )
                && dispatch.contains("PostThreadMessageW(ui_thread_id, WM_NULL, 0, 0)"),
            "screen exit must clear every top-level window and synchronously close on the UI thread"
        );
    }

    #[test]
    fn map_transition_stages_map_boss_hide_before_generation_invalidation() {
        let source = include_str!("lib.rs");
        let capture =
            extract_function_body(source, "pub extern \"C\" fn arcane_capture_recv_packet")
                .expect("receive capture function should exist");
        let clear_position = capture
            .find("MAP_BOSS_WIDGET_NATIVE_RUNTIME.clear();")
            .expect("map transitions must clear map-boss state");
        let invalidate_position = capture
            .find("invalidate_native_generations_for_packet(PacketDirection::Received, packet);")
            .expect("map transitions must stage generation invalidation");

        assert!(
            clear_position < invalidate_position,
            "map-boss state must be cleared before generation invalidation is staged"
        );
    }

    #[test]
    fn stock_logout_confirmation_closes_overlays_at_connection_shutdown_entry() {
        let source = include_str!("lib.rs");
        let bridge = include_str!("../native/bridge.c");
        let manifest = include_str!("../../../manifests/client.toml");
        let callback = extract_function_body(
            source,
            "pub extern \"C\" fn arcane_on_client_connection_closing",
        )
        .expect("connection-close callback should exist");
        let hook = extract_function_body(
            bridge,
            "__declspec(naked) void arcane_client_connection_close_hook(void)",
        )
        .expect("connection-close native hook should exist");
        let installer = extract_function_body(
            bridge,
            "ArcaneJumpHookHandle* arcane_install_client_connection_close_hook",
        )
        .expect("connection-close hook installer should exist");

        assert!(
            callback.contains("close_native_windows_for_confirmed_screen_exit();"),
            "stock logout confirmation must use the complete safe screen-exit transaction"
        );
        let callback_position = hook
            .find("call arcane_on_client_connection_closing")
            .expect("native hook must notify Rust before the connection closes");
        let stock_position = hook
            .find("mov byte ptr [ebx + 0x4334], 0")
            .expect("native hook must replay the overwritten connection-state write");
        assert!(
            callback_position < stock_position
                && hook.contains("jmp dword ptr [g_client_connection_close_continue]"),
            "overlays must close before the stock connection shutdown prologue resumes"
        );
        assert!(
            installer.contains("code[0] != 0x53")
                && installer.contains("code[9] != 0x00")
                && installer.contains(
                    "arcane_install_jump_hook(target, arcane_client_connection_close_hook, 10)"
                ),
            "the hook must reject an unknown client prologue and overwrite exactly 10 bytes"
        );
        assert!(
            manifest.contains("[symbols.WinsockClose]")
                && manifest.contains("resolved_va = 0x004DAD10")
                && manifest.contains("expected_bytes = \"538BD8C6833443000000\"")
                && source.contains("resolve_symbol(\"WinsockClose\")"),
            "the verified logout shutdown entry must be declared and installed"
        );
    }

    #[test]
    fn channel_change_click_precloses_windows_without_invalidating_live_leases() {
        let source = include_str!("lib.rs");
        let capture =
            extract_function_body(source, "pub extern \"C\" fn arcane_capture_sent_packet")
                .expect("sent-packet capture should exist");
        let close =
            extract_function_body(source, "fn close_native_windows_for_channel_change_request")
                .expect("channel-change pre-close should exist");
        let gold_close =
            extract_function_body(source, "fn close_for_channel_change_request(&self)")
                .expect("Fortuna channel-change pre-close should exist");

        assert!(
            capture.contains("header == b\"arc_ch\"")
                && capture.contains(
                    "close_native_windows_for_channel_change_request(PacketDirection::Sent, packet.as_str())"
                ),
            "the outbound arc_ch click packet must bypass capture filters and pre-close overlays"
        );
        for state_stage in [
            "COMMUNITY_QUEST_NATIVE_RUNTIME.close_for_screen_exit();",
            "STATUS_TIMER_NATIVE_RUNTIME.close_for_screen_exit();",
            "GOLD_EATER_NATIVE_RUNTIME.close_for_channel_change_request();",
            "MAP_BOSS_WIDGET_NATIVE_RUNTIME.clear();",
            "RAID_BOX_DROP_NATIVE_RUNTIME.clear_active();",
        ] {
            assert!(
                close.contains(state_stage),
                "channel-change pre-close is missing {state_stage}"
            );
        }
        assert!(
            close.contains("dispatch_native_close_commit();")
                && !close.contains("NATIVE_PENDING_GENERATION_INVALIDATION")
                && !gold_close.contains("blocked_for_screen_transition"),
            "the click-time close must hide immediately without invalidating or blocking live-world leases"
        );
    }
}
