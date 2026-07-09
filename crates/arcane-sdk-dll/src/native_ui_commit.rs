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
            body.contains("if screen_transition || world_transition"),
            "map transitions rebuild native UI trees and must invalidate screen-scoped widget leases"
        );
        assert!(
            body.contains("advance_native_generation(&NATIVE_WORLD_GENERATION)"),
            "map transitions must invalidate world-scoped entity leases"
        );
    }
}
