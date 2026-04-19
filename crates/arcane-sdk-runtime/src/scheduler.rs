use std::sync::Arc;
use std::time::Duration;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ScheduledWork {
    pub feature_index: usize,
    pub key: String,
}

pub(crate) trait ScheduleSink: Send + Sync {
    fn schedule(&self, work: ScheduledWork, delay: Duration) -> anyhow::Result<()>;
}

#[derive(Clone)]
pub struct SchedulerHandle {
    sink: Arc<dyn ScheduleSink>,
}

impl SchedulerHandle {
    pub(crate) fn new(sink: Arc<dyn ScheduleSink>) -> Self {
        Self { sink }
    }

    pub fn schedule_in(&self, work: ScheduledWork, delay: Duration) -> anyhow::Result<()> {
        self.sink.schedule(work, delay)
    }
}
