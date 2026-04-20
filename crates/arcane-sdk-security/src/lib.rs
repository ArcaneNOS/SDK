pub mod aead;
pub mod guards;
pub mod integrity;
pub mod transport;

pub use aead::SessionAead;
pub use integrity::TextSectionIntegrity;
pub use transport::{install_transport_crypto, InstalledTransportHooks};

use anyhow::Context;
use arcane_sdk_runtime::{
    feature::{Feature, FeatureInitContext, LifecycleEvent, SdkEvent},
    runtime::SdkAppBuilder,
    scheduler::ScheduledWork,
    GameContext, SdkConfig, SecurityConfig,
};
use guards::{terminate_due_to_security_violation, ProcessGuards};
use std::ffi::c_void;
use std::time::{Duration, Instant};
use windows_sys::Win32::Foundation::HMODULE;

const SECURITY_VERIFY_KEY: &str = "security.verify";
const HOST_INTEGRITY_WARMUP: Duration = Duration::from_secs(60);

pub fn install_security(builder: &mut SdkAppBuilder, config: &SdkConfig) {
    if config.security.enabled {
        builder.register_feature(SecurityFeature::new(config.security.clone()));
    }
}

pub struct SecurityFeature {
    config: SecurityConfig,
    guards: ProcessGuards,
    integrity: Vec<IntegrityTarget>,
}

impl SecurityFeature {
    pub fn new(config: SecurityConfig) -> Self {
        Self {
            guards: ProcessGuards::new(config.clone()),
            config,
            integrity: Vec::new(),
        }
    }

    fn verify_integrity(&mut self, phase: &str) -> anyhow::Result<()> {
        let now = Instant::now();
        for target in &mut self.integrity {
            if !target.monitor.verify() {
                if phase == "runtime" && target.try_rebaseline(now)? {
                    log::warn!(
                        "Security runtime warmup refreshed {} code integrity baseline",
                        target.label
                    );
                    continue;
                }
                anyhow::bail!(
                    "security {phase} check failed: {} code section changed",
                    target.label
                );
            }
        }
        Ok(())
    }
}

fn fail_closed<T>(result: anyhow::Result<T>) -> anyhow::Result<T> {
    match result {
        Ok(value) => Ok(value),
        Err(error) => terminate_due_to_security_violation(error),
    }
}

impl Feature for SecurityFeature {
    fn name(&self) -> &'static str {
        "SecurityFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        fail_closed((|| {
            self.integrity = vec![
                IntegrityTarget {
                    label: "arcane-sdk-security".to_owned(),
                    monitor: TextSectionIntegrity::capture_current_module(
                        security_anchor as *const c_void,
                    )
                    .context("capturing arcane-sdk-security .text integrity")?,
                    module: None,
                    rebaseline_until: None,
                },
                IntegrityTarget {
                    label: "host executable".to_owned(),
                    monitor: TextSectionIntegrity::capture_loaded_module(
                        ctx.client().executable().base_address as HMODULE,
                    )
                    .context("capturing host executable .text integrity")?,
                    module: Some(ctx.client().executable().base_address),
                    rebaseline_until: Some(Instant::now() + HOST_INTEGRITY_WARMUP),
                },
            ];
            ctx.schedule_in(SECURITY_VERIFY_KEY, self.guards.scan_interval())?;
            Ok(())
        })())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)) {
            fail_closed((|| {
                log::warn!(
                    "Security module enabled (verify_on_start={}, block_debugger={}, block_suspicious_modules={}, block_virtual_machine={}, scan_interval_ms={})",
                    self.config.verify_on_start,
                    self.config.block_debugger,
                    self.config.block_suspicious_modules,
                    self.config.block_virtual_machine,
                    self.config.scan_interval_ms
                );
                if self.config.verify_on_start {
                    self.verify_integrity("startup")?;
                }
                self.guards.enforce_startup()?;
                Ok(())
            })())?;
        }
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == SECURITY_VERIFY_KEY {
            fail_closed((|| {
                self.verify_integrity("runtime")?;
                self.guards.enforce_runtime()?;
                ctx.scheduler()
                    .schedule_in(work.clone(), self.guards.scan_interval())?;
                Ok(())
            })())?;
        }
        Ok(())
    }
}

fn security_anchor() {}

struct IntegrityTarget {
    label: String,
    monitor: TextSectionIntegrity,
    module: Option<usize>,
    rebaseline_until: Option<Instant>,
}

impl IntegrityTarget {
    fn try_rebaseline(&mut self, now: Instant) -> anyhow::Result<bool> {
        let Some(deadline) = self.rebaseline_until else {
            return Ok(false);
        };
        if now > deadline {
            self.rebaseline_until = None;
            return Ok(false);
        }

        let Some(module) = self.module else {
            self.rebaseline_until = None;
            return Ok(false);
        };

        self.monitor = TextSectionIntegrity::capture_loaded_module(module as HMODULE)
            .with_context(|| format!("refreshing {} code integrity baseline", self.label))?;
        Ok(true)
    }
}
