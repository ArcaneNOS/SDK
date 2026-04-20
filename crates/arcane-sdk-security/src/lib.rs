pub mod aead;
pub mod guards;
pub mod integrity;
pub mod transport;

pub use aead::SessionAead;
pub use integrity::TextSectionIntegrity;
pub use transport::{InstalledTransportHooks, install_transport_crypto};

use arcane_sdk_runtime::{
    GameContext, SdkConfig, SecurityConfig,
    feature::{Feature, FeatureInitContext, LifecycleEvent, SdkEvent},
    runtime::SdkAppBuilder,
    scheduler::ScheduledWork,
};
use guards::ProcessGuards;
use std::ffi::c_void;
use windows_sys::Win32::Foundation::HMODULE;

const SECURITY_VERIFY_KEY: &str = "security.verify";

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

    fn verify_integrity(&self, phase: &str) -> anyhow::Result<()> {
        for target in &self.integrity {
            if !target.monitor.verify() {
                anyhow::bail!(
                    "security {phase} check failed: {} .text section changed",
                    target.label
                );
            }
        }
        Ok(())
    }
}

impl Feature for SecurityFeature {
    fn name(&self) -> &'static str {
        "SecurityFeature"
    }

    fn init(&mut self, ctx: &mut FeatureInitContext<'_>) -> anyhow::Result<()> {
        self.integrity = vec![
            IntegrityTarget {
                label: "arcane-sdk-security".to_owned(),
                monitor: TextSectionIntegrity::capture_current_module(
                    security_anchor as *const c_void,
                )?,
            },
            IntegrityTarget {
                label: ctx.client().executable().file_name.clone(),
                monitor: TextSectionIntegrity::capture_loaded_module(
                    ctx.client().executable().base_address as HMODULE,
                )?,
            },
        ];
        ctx.schedule_in(SECURITY_VERIFY_KEY, self.guards.scan_interval())?;
        Ok(())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)) {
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
        }
        Ok(())
    }

    fn scheduled_work(&mut self, ctx: &GameContext, work: &ScheduledWork) -> anyhow::Result<()> {
        if work.key == SECURITY_VERIFY_KEY {
            self.verify_integrity("runtime")?;
            self.guards.enforce_runtime()?;
            ctx.scheduler()
                .schedule_in(work.clone(), self.guards.scan_interval())?;
        }
        Ok(())
    }
}

fn security_anchor() {}

struct IntegrityTarget {
    label: String,
    monitor: TextSectionIntegrity,
}
