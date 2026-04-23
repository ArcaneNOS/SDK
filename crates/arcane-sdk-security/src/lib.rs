pub mod aead;
pub mod guards;
pub mod integrity;
pub mod transport;

pub use aead::SessionAead;
pub use integrity::{CodeWindowIntegrity, TextSectionIntegrity};
pub use transport::{InstalledTransportHooks, install_transport_crypto};

use anyhow::Context;
use arcane_sdk_runtime::{
    GameContext, SdkConfig, SecurityConfig,
    feature::{Feature, FeatureInitContext, LifecycleEvent, SdkEvent},
    runtime::SdkAppBuilder,
    scheduler::ScheduledWork,
};
use guards::{ProcessGuards, terminate_due_to_security_violation};
use std::ffi::c_void;
use std::time::{Duration, Instant};
use windows_sys::Win32::Foundation::HMODULE;

const SECURITY_VERIFY_KEY: &str = "security.verify";
const HOST_INTEGRITY_WARMUP: Duration = Duration::from_secs(60);
const PROTECTED_CODE_WINDOW_SIZE: usize = 16;
const SYMBOL_WINSOCK_SEND: &[u8] = &[
    0xC1, 0x80, 0xA2, 0x5C, 0x6D, 0x06, 0x13, 0x08, 0xDB, 0xFF, 0x90,
];
const SYMBOL_WINSOCK_RECV: &[u8] = &[
    0xC1, 0x80, 0xA2, 0x5C, 0x6D, 0x06, 0x13, 0x09, 0xDB, 0xF2, 0x82,
];
const SYMBOL_PACKET_SEND: &[u8] = &[0xC6, 0x88, 0xAF, 0x44, 0x67, 0x11, 0x2B, 0x3E, 0xD0, 0xF5];
const SYMBOL_PACKET_RECV: &[u8] = &[0xC6, 0x88, 0xAF, 0x44, 0x67, 0x11, 0x2A, 0x3E, 0xDD, 0xE7];

pub fn install_security(builder: &mut SdkAppBuilder, config: &SdkConfig) {
    if config.security.enabled {
        builder.register_feature(SecurityFeature::new(config.security.clone()));
    }
}

pub struct SecurityFeature {
    config: SecurityConfig,
    guards: ProcessGuards,
    integrity: Vec<IntegrityTarget>,
    protected_code: Vec<ProtectedCodeTarget>,
}

impl SecurityFeature {
    pub fn new(config: SecurityConfig) -> Self {
        Self {
            guards: ProcessGuards::new(config.clone()),
            config,
            integrity: Vec::new(),
            protected_code: Vec::new(),
        }
    }

    fn verify_integrity(&mut self, phase: &str) -> anyhow::Result<()> {
        let now = Instant::now();
        let mut disabled_targets = Vec::new();
        for (index, target) in self.integrity.iter_mut().enumerate() {
            if !target.monitor.verify() {
                if phase == "runtime" {
                    match target.try_rebaseline(now) {
                        Ok(true) => {
                            log::warn!(
                                "Security runtime warmup refreshed {} code integrity baseline",
                                target.label
                            );
                            continue;
                        }
                        Ok(false) => {}
                        Err(error) if target.best_effort => {
                            log::warn!(
                                "Security {phase} integrity monitoring disabled for {}: {error:#}",
                                target.label
                            );
                            disabled_targets.push(index);
                            continue;
                        }
                        Err(error) => return Err(error),
                    }
                }

                if target.best_effort {
                    log::warn!(
                        "Security {phase} integrity verification disabled for {} after a false positive or unsupported layout",
                        target.label
                    );
                    disabled_targets.push(index);
                    continue;
                }
                anyhow::bail!(
                    "security {phase} check failed: {} code section changed",
                    target.label
                );
            }
        }
        for index in disabled_targets.into_iter().rev() {
            self.integrity.remove(index);
        }
        for target in &self.protected_code {
            if !target.monitor.verify() {
                anyhow::bail!(
                    "security {phase} check failed: protected {} code window changed",
                    target.label
                );
            }
        }
        Ok(())
    }

    fn capture_protected_code(&mut self, ctx: &GameContext) -> anyhow::Result<()> {
        if !self.protected_code.is_empty() {
            return Ok(());
        }

        for (label, encoded_symbol) in [
            ("transport send wrapper", SYMBOL_WINSOCK_SEND),
            ("transport recv wrapper", SYMBOL_WINSOCK_RECV),
            ("packet send entry", SYMBOL_PACKET_SEND),
            ("packet recv entry", SYMBOL_PACKET_RECV),
        ] {
            let Some(address) = ctx.client().resolve_symbol_encoded(encoded_symbol) else {
                log::warn!("Security protected code monitor skipped missing {label} symbol");
                continue;
            };
            let monitor = CodeWindowIntegrity::capture(address, PROTECTED_CODE_WINDOW_SIZE)
                .with_context(|| format!("capturing protected {label} code window"))?;
            self.protected_code.push(ProtectedCodeTarget {
                label: label.to_owned(),
                monitor,
            });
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
            self.integrity = vec![IntegrityTarget {
                label: "arcane-sdk-security".to_owned(),
                monitor: TextSectionIntegrity::capture_current_module(
                    security_anchor as *const c_void,
                )
                .context("capturing arcane-sdk-security .text integrity")?,
                module: None,
                rebaseline_until: None,
                best_effort: false,
            }];
            match TextSectionIntegrity::capture_loaded_module(
                ctx.client().executable().base_address as HMODULE,
            )
            .context("capturing host executable .text integrity")
            {
                Ok(monitor) => self.integrity.push(IntegrityTarget {
                    label: "host executable".to_owned(),
                    monitor,
                    module: Some(ctx.client().executable().base_address),
                    rebaseline_until: Some(Instant::now() + HOST_INTEGRITY_WARMUP),
                    best_effort: true,
                }),
                Err(error) => {
                    log::warn!("Security host executable integrity monitoring disabled: {error:#}");
                }
            }
            ctx.schedule_in(SECURITY_VERIFY_KEY, self.guards.scan_interval())?;
            Ok(())
        })())
    }

    fn handle_event(&mut self, _ctx: &GameContext, event: &SdkEvent) -> anyhow::Result<()> {
        if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeStarted)) {
            fail_closed((|| {
                log::warn!(
                    "Security module enabled (verify_on_start={}, block_debugger={}, block_suspicious_modules={}, block_new_modules={}, block_virtual_machine={}, scan_interval_ms={}, module_baseline_warmup_ms={})",
                    self.config.verify_on_start,
                    self.config.block_debugger,
                    self.config.block_suspicious_modules,
                    self.config.block_new_modules,
                    self.config.block_virtual_machine,
                    self.config.scan_interval_ms,
                    self.config.module_baseline_warmup_ms
                );
                if self.config.verify_on_start {
                    self.verify_integrity("startup")?;
                }
                self.guards.enforce_startup()?;
                Ok(())
            })())?;
        } else if matches!(event, SdkEvent::Lifecycle(LifecycleEvent::RuntimeReady)) {
            fail_closed(self.capture_protected_code(_ctx))?;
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
    best_effort: bool,
}

struct ProtectedCodeTarget {
    label: String,
    monitor: CodeWindowIntegrity,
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
