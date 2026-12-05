use crate::feature::SdkEvent;
use crate::scheduler::{ScheduleSink, ScheduledWork};
use anyhow::Context;
use parking_lot::{Condvar, Mutex};
use std::cmp::Reverse;
use std::collections::{BinaryHeap, VecDeque};
use std::time::{Duration, Instant};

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
    closed: bool,
    next_sequence: u64,
}

pub(super) struct RuntimeControl {
    state: Mutex<RuntimeState>,
    signal: Condvar,
    capacity: usize,
    drop_on_backpressure: bool,
}

impl RuntimeControl {
    pub(super) fn new(capacity: usize, drop_on_backpressure: bool) -> Self {
        Self {
            state: Mutex::new(RuntimeState::default()),
            signal: Condvar::new(),
            capacity: capacity.max(1),
            drop_on_backpressure,
        }
    }

    pub(super) fn enqueue(&self, event: SdkEvent) -> bool {
        if matches!(event, SdkEvent::ShutdownRequested) {
            self.close();
            return true;
        }
        let mut state = self.state.lock();
        if state.closed {
            return false;
        }
        if state.queue.len() >= self.capacity {
            if self.drop_on_backpressure {
                return false;
            }
            state.queue.pop_front();
        }
        state.queue.push_back(event);
        self.signal.notify_one();
        true
    }

    pub(super) fn close(&self) {
        let mut state = self.state.lock();
        state.closed = true;
        state.scheduled.clear();
        self.signal.notify_all();
    }

    pub(super) fn next_event(&self) -> Option<SdkEvent> {
        let mut state = self.state.lock();
        loop {
            if let Some(event) = state.queue.pop_front() {
                return Some(event);
            }
            if state.closed {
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
        // Outstanding callbacks may request another timer while the accepted events drain.
        if state.closed {
            return Ok(());
        }
        let due = Instant::now()
            .checked_add(delay)
            .context("scheduled delay is out of range")?;
        let sequence = state.next_sequence;
        state.next_sequence = sequence.wrapping_add(1);
        state.scheduled.push(Reverse(ScheduledEntry {
            due,
            sequence,
            work,
        }));
        self.signal.notify_one();
        Ok(())
    }
}
