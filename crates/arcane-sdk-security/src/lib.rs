pub mod aead;
pub mod integrity;
pub mod transport;

pub use aead::{SessionAead, build_nonce};
pub use integrity::TextSectionIntegrity;
pub use transport::{InstalledTransportHooks, install_transport_crypto};

use arcane_sdk_runtime::{
    GameContext, SdkConfig,
    feature::{Feature, FeatureInitContext, LifecycleEvent, SdkEvent},
    runtime::SdkAppBuilder,
    scheduler::ScheduledWork,
};
use std::ffi::c_void;
use std::time::Duration;

const SECURITY_VERIFY_KEY: &str = "security.verify";

pub fn install_security(builder: &mut SdkAppBuilder, config: &SdkConfig) {
    if config.security.enabled {
        builder.register_feature(SecurityFeature::new(config.security.verify_on_start));
    }
}

pub struct SecurityFeature {
    verify_on_start: bool,
    integrity: Option<TextSectionIntegrity>,
}

impl SecurityFeature {
    pub fn new(verify_on_start: bool) -> Self {
        Self {
            verify_on_start,
            integrity: None,
        }
    }
}

impl Feature for SecurityFeature {
    fn name(&self) -> &'static str {
        "SecurityFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        self.integrity = Some(TextSectionIntegrity::capture_current_module(
            security_anchor as *const c_void,
        )?);
        ctx.schedule_in(SECURITY_VERIFY_KEY, Duration::from_millis(500))?;
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)) {
            log::warn!(
                "Optional security module enabled (verify_on_start = {})",
                self.verify_on_start
            );
            if self.verify_on_start
                && !self
                    .integrity
                    .as_ref()
                    .map(TextSectionIntegrity::verify)
                    .unwrap_or(false)
            {
                anyhow::bail!("security self-check failed during startup");
            }
        }
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == SECURITY_VERIFY_KEY {
            if !self
                .integrity
                .as_ref()
                .map(TextSectionIntegrity::verify)
                .unwrap_or(false)
            {
                anyhow::bail!("security self-check failed during runtime");
            }
            ctx.scheduler()
                .schedule_in(work.clone(), Duration::from_millis(500))?;
        }
        Ok(())
    }
}

fn security_anchor() {}
