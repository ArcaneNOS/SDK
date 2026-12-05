use anyhow::Context;
use arcane_sdk_runtime::SecurityConfig;
use once_cell::sync::Lazy;
use std::collections::BTreeSet;
use std::ffi::OsString;
use std::mem::size_of;
use std::os::windows::ffi::OsStringExt;
use std::path::PathBuf;
use std::slice;
use std::time::{Duration, Instant};
use windows_sys::Win32::Foundation::{CloseHandle, HANDLE, HMODULE, INVALID_HANDLE_VALUE};
#[cfg(target_arch = "x86_64")]
use windows_sys::Win32::System::Diagnostics::Debug::CONTEXT_DEBUG_REGISTERS_AMD64;
#[cfg(target_arch = "x86")]
use windows_sys::Win32::System::Diagnostics::Debug::CONTEXT_DEBUG_REGISTERS_X86;
use windows_sys::Win32::System::Diagnostics::Debug::{
    CONTEXT, CheckRemoteDebuggerPresent, GetThreadContext, IsDebuggerPresent,
};
use windows_sys::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, TH32CS_SNAPTHREAD, THREADENTRY32, Thread32First, Thread32Next,
};
use windows_sys::Win32::System::LibraryLoader::GetModuleFileNameW;
use windows_sys::Win32::System::ProcessStatus::K32EnumProcessModules;
use windows_sys::Win32::System::Registry::{
    HKEY, HKEY_LOCAL_MACHINE, KEY_QUERY_VALUE, REG_EXPAND_SZ, REG_SZ, RegCloseKey, RegOpenKeyExW,
    RegQueryValueExW,
};
use windows_sys::Win32::System::Threading::{
    GetCurrentProcess, GetCurrentProcessId, GetCurrentThreadId, OpenThread, ResumeThread,
    SuspendThread, THREAD_GET_CONTEXT, THREAD_QUERY_INFORMATION, THREAD_SUSPEND_RESUME,
    TerminateProcess,
};

const MIN_SCAN_INTERVAL_MS: u64 = 100;
const SECURITY_VIOLATION_EXIT_CODE: u32 = 0xA113_0001;
static BIOS_KEY_PATH: Lazy<String> =
    Lazy::new(|| decode_obfuscated_guard_string(ENCODED_BIOS_KEY_PATH));
static BIOS_VALUE_NAMES: Lazy<Vec<String>> = Lazy::new(|| {
    ENCODED_BIOS_VALUE_NAMES
        .iter()
        .map(|encoded| decode_obfuscated_guard_string(encoded))
        .collect()
});
static VIRTUAL_MACHINE_MARKERS: Lazy<Vec<String>> = Lazy::new(|| {
    ENCODED_VIRTUAL_MACHINE_MARKERS
        .iter()
        .map(|encoded| decode_obfuscated_guard_string(encoded))
        .collect()
});
static MICROSOFT_HV_VENDOR: Lazy<String> =
    Lazy::new(|| decode_obfuscated_guard_string(ENCODED_MICROSOFT_HV_VENDOR));

const ENCODED_BIOS_KEY_PATH: &[u8] = &[
    0xDE, 0xA8, 0x9E, 0x6B, 0x55, 0x24, 0x2A, 0x1E, 0xE2, 0xCD, 0xB0, 0x92, 0x79, 0x4E, 0x32, 0x0A,
    0xF6, 0xED, 0xD5, 0xB0, 0x9C, 0x69, 0x54, 0x38, 0x37, 0xD2, 0xF0, 0x82, 0x97, 0x81, 0x6C, 0x51,
    0x3F, 0x06, 0xFF,
];
const ENCODED_BIOS_VALUE_NAMES: &[&[u8]] = &[
    &[
        0xC5, 0x90, 0xBF, 0x5B, 0x67, 0x08, 0x35, 0x3A, 0xD0, 0xE4, 0x92, 0xB6, 0x49, 0x79, 0x15,
        0x31, 0xC3, 0xCB,
    ],
    &[
        0xC5, 0x90, 0xBF, 0x5B, 0x67, 0x08, 0x28, 0x29, 0xD1, 0xF5, 0x81, 0xB4, 0x5E, 0x43, 0x01,
        0x2E, 0xC3,
    ],
    &[0xD4, 0xA0, 0x83, 0x7C, 0x54, 0x00, 0x16, 0x3F, 0xD1, 0xE3],
    &[
        0xD4, 0x88, 0xBF, 0x4A, 0x40, 0x0A, 0x19, 0x29, 0xDA, 0xDC, 0x95, 0xB9, 0x5F, 0x6B, 0x01,
        0x20, 0xD2, 0xCC, 0xEE, 0x9A, 0xA0,
    ],
    &[
        0xD4, 0x88, 0xBF, 0x4A, 0x40, 0x0A, 0x19, 0x29, 0xDA, 0xC1, 0x86, 0xB8, 0x4E, 0x78, 0x03,
        0x37,
    ],
];
const ENCODED_VIRTUAL_MACHINE_MARKERS: &[&[u8]] = &[
    &[0xE0, 0x84, 0xBB, 0x4E, 0x70, 0x00],
    &[0xE0, 0x80, 0xBE, 0x5B, 0x77, 0x04, 0x14, 0x39, 0xD1, 0xE9],
    &[
        0xE0, 0x80, 0xBE, 0x5B, 0x77, 0x04, 0x14, 0x7B, 0xD3, 0xF0, 0x97, 0xBF, 0x43, 0x63, 0x05,
    ],
    &[0xE0, 0x8B, 0xA3, 0x57],
    &[0xE7, 0x8C, 0xA1, 0x5A],
    &[0xFD, 0x9F, 0xA1],
    &[0xEE, 0x8C, 0xA2],
    &[0xF4, 0x86, 0xAF, 0x47, 0x71],
    &[0xE6, 0x88, 0xBE, 0x4E, 0x6E, 0x09, 0x1D, 0x37, 0xCD],
];
const ENCODED_MICROSOFT_HV_VENDOR: &[u8] = &[
    0xDB, 0x80, 0xAF, 0x5D, 0x6D, 0x16, 0x17, 0x3D, 0xCA, 0xB1, 0xBC, 0xA1,
];

pub struct ProcessGuards {
    config: SecurityConfig,
    module_baseline: Option<ModuleBaseline>,
    virtual_machine_checked: bool,
}

struct ModuleBaseline {
    known_modules: BTreeSet<String>,
    warmup_until: Option<Instant>,
}

enum ModuleObservation {
    Stable,
    WarmupExpanded(Vec<String>),
    Unexpected(Vec<String>),
}

impl ModuleBaseline {
    fn capture(now: Instant, known_modules: BTreeSet<String>, warmup: Duration) -> Self {
        Self {
            known_modules,
            warmup_until: if warmup.is_zero() {
                None
            } else {
                Some(now + warmup)
            },
        }
    }

    fn observe(&mut self, now: Instant, current_modules: &BTreeSet<String>) -> ModuleObservation {
        let added = current_modules
            .difference(&self.known_modules)
            .cloned()
            .collect::<Vec<_>>();
        if added.is_empty() {
            return ModuleObservation::Stable;
        }

        match self.warmup_until {
            Some(deadline) if now <= deadline => {
                self.known_modules.extend(added.iter().cloned());
                ModuleObservation::WarmupExpanded(added)
            }
            _ => {
                self.warmup_until = None;
                ModuleObservation::Unexpected(added)
            }
        }
    }
}

pub fn terminate_due_to_security_violation(error: anyhow::Error) -> ! {
    log::error!("Security violation detected: {error:#}");

    unsafe {
        let _ = TerminateProcess(GetCurrentProcess(), SECURITY_VIOLATION_EXIT_CODE);
    }

    std::process::abort();
}

impl ProcessGuards {
    pub fn new(config: SecurityConfig) -> Self {
        Self {
            config,
            module_baseline: None,
            virtual_machine_checked: false,
        }
    }

    pub fn scan_interval(&self) -> Duration {
        Duration::from_millis(self.config.scan_interval_ms.max(MIN_SCAN_INTERVAL_MS))
    }

    pub fn enforce_startup(&mut self) -> anyhow::Result<()> {
        self.enforce("startup")
    }

    pub fn enforce_runtime(&mut self) -> anyhow::Result<()> {
        self.enforce("runtime")
    }

    fn enforce(&mut self, phase: &str) -> anyhow::Result<()> {
        if self.config.block_debugger {
            ensure_no_debugger(phase)?;
            ensure_no_thread_breakpoints(phase)?;
        }
        let loaded_modules =
            if self.config.block_suspicious_modules || self.config.block_new_modules {
                Some(enumerate_loaded_modules()?)
            } else {
                None
            };
        if self.config.block_suspicious_modules {
            ensure_no_suspicious_modules(
                phase,
                loaded_modules.as_deref().unwrap_or(&[]),
                &self.config.suspicious_module_names,
            )?;
        }
        if self.config.block_new_modules {
            self.ensure_no_new_modules(phase, loaded_modules.as_deref().unwrap_or(&[]))?;
        }
        if self.should_check_virtual_machine() {
            ensure_no_virtual_machine(phase, &self.config.allowed_hypervisor_vendors)?;
            self.mark_virtual_machine_checked();
        }
        Ok(())
    }

    fn should_check_virtual_machine(&self) -> bool {
        self.config.block_virtual_machine && !self.virtual_machine_checked
    }

    fn mark_virtual_machine_checked(&mut self) {
        self.virtual_machine_checked = true;
    }

    fn ensure_no_new_modules(
        &mut self,
        phase: &str,
        loaded_modules: &[PathBuf],
    ) -> anyhow::Result<()> {
        let observed_modules =
            observed_module_identities(loaded_modules, &self.config.allowed_runtime_module_names);
        let now = Instant::now();
        let baseline = self.module_baseline.get_or_insert_with(|| {
            ModuleBaseline::capture(
                now,
                observed_modules.clone(),
                Duration::from_millis(self.config.module_baseline_warmup_ms),
            )
        });

        match baseline.observe(now, &observed_modules) {
            ModuleObservation::Stable => Ok(()),
            ModuleObservation::WarmupExpanded(added) => {
                log::warn!(
                    "Security {phase} warmup absorbed newly loaded modules: {}",
                    summarize_module_identities(&added)
                );
                Ok(())
            }
            ModuleObservation::Unexpected(added) => {
                anyhow::bail!(
                    "security {phase} check failed: new module loaded ({})",
                    summarize_module_identities(&added)
                );
            }
        }
    }
}

fn ensure_no_debugger(phase: &str) -> anyhow::Result<()> {
    if unsafe { IsDebuggerPresent() } != 0 {
        anyhow::bail!("security {phase} check failed: debugger detected via IsDebuggerPresent");
    }

    let mut remote_present = 0i32;
    let ok = unsafe { CheckRemoteDebuggerPresent(GetCurrentProcess(), &mut remote_present) };
    anyhow::ensure!(
        ok != 0,
        "security {phase} check failed: CheckRemoteDebuggerPresent query failed"
    );
    if remote_present != 0 {
        anyhow::bail!(
            "security {phase} check failed: debugger detected via CheckRemoteDebuggerPresent"
        );
    }

    Ok(())
}

fn ensure_no_thread_breakpoints(phase: &str) -> anyhow::Result<()> {
    let current_process_id = unsafe { GetCurrentProcessId() };
    let current_thread_id = unsafe { GetCurrentThreadId() };

    for thread_id in ToolhelpSnapshot::capture_threads()?
        .into_iter()
        .filter(|entry| entry.th32OwnerProcessID == current_process_id)
        .map(|entry| entry.th32ThreadID)
        .filter(|thread_id| *thread_id != current_thread_id)
    {
        let registers = match thread_debug_register_state(thread_id) {
            Ok(registers) => registers,
            Err(error) if is_transient_thread_inspection_error(&error) => {
                log::debug!(
                    "Security {phase} check skipped transient debug-register inspection failure for thread {thread_id}: {error:#}"
                );
                continue;
            }
            Err(error) => {
                return Err(error).with_context(|| {
                    format!("failed inspecting thread {thread_id} debug registers")
                });
            }
        };
        if registers.is_active() {
            anyhow::bail!(
                "security {phase} check failed: debug registers active on thread {thread_id}"
            );
        }
    }

    Ok(())
}

fn ensure_no_suspicious_modules(
    phase: &str,
    loaded_modules: &[PathBuf],
    blocked_modules: &[String],
) -> anyhow::Result<()> {
    if let Some((path, rule)) = loaded_modules.iter().find_map(|path| {
        let module_name = path
            .file_name()
            .and_then(|name| name.to_str())
            .unwrap_or_default();
        blocked_modules
            .iter()
            .find(|rule| module_matches_rule(module_name, path, rule))
            .map(|rule| (path, rule))
    }) {
        anyhow::bail!(
            "security {phase} check failed: blocked module loaded ({}, matched rule {})",
            path.display(),
            rule
        );
    }

    Ok(())
}

fn ensure_no_virtual_machine(phase: &str, allowed_vendors: &[String]) -> anyhow::Result<()> {
    let firmware_markers = read_virtual_firmware_markers();
    if let Some(vendor) = detect_hypervisor_vendor() {
        if vendor_is_allowlisted(&vendor, allowed_vendors) {
            return Ok(());
        }

        if vendor.eq_ignore_ascii_case(&MICROSOFT_HV_VENDOR) {
            if !firmware_markers.is_empty() {
                anyhow::bail!(
                    "security {phase} check failed: Hyper-V guest markers detected ({})",
                    firmware_markers.join(", ")
                );
            }
            return Ok(());
        }

        anyhow::bail!("security {phase} check failed: hypervisor detected ({vendor})");
    }

    if !firmware_markers.is_empty() {
        anyhow::bail!(
            "security {phase} check failed: virtual machine firmware markers detected ({})",
            firmware_markers.join(", ")
        );
    }

    Ok(())
}

fn enumerate_loaded_modules() -> anyhow::Result<Vec<PathBuf>> {
    let process = unsafe { GetCurrentProcess() };
    let mut modules = vec![std::ptr::null_mut(); 64];

    loop {
        let mut needed = 0u32;
        let ok = unsafe {
            K32EnumProcessModules(
                process,
                modules.as_mut_ptr(),
                (modules.len() * std::mem::size_of::<HMODULE>()) as u32,
                &mut needed,
            )
        };
        anyhow::ensure!(ok != 0, "failed enumerating process modules");

        let count = needed as usize / std::mem::size_of::<HMODULE>();
        if count <= modules.len() {
            modules.truncate(count);
            return modules
                .into_iter()
                .map(module_path)
                .collect::<anyhow::Result<Vec<_>>>();
        }

        modules.resize(count, std::ptr::null_mut());
    }
}

fn module_path(module: HMODULE) -> anyhow::Result<PathBuf> {
    let mut capacity = 260usize;
    loop {
        let mut buffer = vec![0u16; capacity];
        let len = unsafe { GetModuleFileNameW(module, buffer.as_mut_ptr(), buffer.len() as u32) };
        anyhow::ensure!(len != 0, "failed resolving module path");
        if len as usize + 1 < buffer.len() {
            buffer.truncate(len as usize);
            return Ok(PathBuf::from(OsString::from_wide(&buffer)));
        }

        capacity = capacity
            .checked_mul(2)
            .context("module path buffer size overflow")?;
        anyhow::ensure!(
            capacity <= 32 * 1024,
            "module path exceeds supported length"
        );
    }
}

fn module_matches_rule(module_name: &str, module_path: &PathBuf, rule: &str) -> bool {
    let rule = rule.trim().to_ascii_lowercase();
    if rule.is_empty() {
        return false;
    }

    let module_name = module_name.to_ascii_lowercase();
    if module_name == rule {
        return true;
    }

    let path = module_path.to_string_lossy().to_ascii_lowercase();
    path.contains(&rule)
}

fn observed_module_identities(paths: &[PathBuf], ignored_rules: &[String]) -> BTreeSet<String> {
    paths
        .iter()
        .filter(|path| !module_is_baseline_exempt(path, ignored_rules))
        .map(module_identity)
        .collect()
}

fn module_is_baseline_exempt(module_path: &PathBuf, ignored_rules: &[String]) -> bool {
    module_is_ignored(module_path, ignored_rules) || module_is_windows_runtime_module(module_path)
}

fn module_is_ignored(module_path: &PathBuf, ignored_rules: &[String]) -> bool {
    let module_name = module_path
        .file_name()
        .and_then(|name| name.to_str())
        .unwrap_or_default();
    ignored_rules
        .iter()
        .any(|rule| module_matches_rule(module_name, module_path, rule))
}

fn module_is_windows_runtime_module(module_path: &PathBuf) -> bool {
    let windows_root = windows_directory_prefix();
    let module_path = module_identity(module_path);
    module_path == windows_root
        || module_path
            .strip_prefix(&windows_root)
            .is_some_and(|rest| rest.starts_with('\\'))
}

fn windows_directory_prefix() -> String {
    std::env::var_os("WINDIR")
        .or_else(|| std::env::var_os("SystemRoot"))
        .and_then(normalized_windows_directory)
        .unwrap_or_else(|| r"c:\windows".to_owned())
}

fn normalized_windows_directory(value: OsString) -> Option<String> {
    let value = value
        .to_string_lossy()
        .replace('/', "\\")
        .to_ascii_lowercase();
    let value = value.trim_end_matches('\\').to_owned();
    (!value.is_empty()).then_some(value)
}

fn module_identity(path: &PathBuf) -> String {
    path.to_string_lossy()
        .replace('/', "\\")
        .to_ascii_lowercase()
}

fn summarize_module_identities(identities: &[String]) -> String {
    const MAX_ITEMS: usize = 3;
    let mut sample = identities
        .iter()
        .take(MAX_ITEMS)
        .cloned()
        .collect::<Vec<_>>()
        .join(", ");
    if identities.len() > MAX_ITEMS {
        sample.push_str(&format!(", +{} more", identities.len() - MAX_ITEMS));
    }
    sample
}

fn vendor_is_allowlisted(vendor: &str, allowed_vendors: &[String]) -> bool {
    allowed_vendors
        .iter()
        .any(|candidate| candidate.trim().eq_ignore_ascii_case(vendor))
}

fn read_virtual_firmware_markers() -> Vec<String> {
    let Some(key) = open_registry_key(HKEY_LOCAL_MACHINE, &BIOS_KEY_PATH) else {
        return Vec::new();
    };

    BIOS_VALUE_NAMES
        .iter()
        .filter_map(|value_name| {
            let value = query_registry_string(&key, value_name)?;
            virtualization_marker(&value).then(|| format!("{value_name}={value}"))
        })
        .collect()
}

fn virtualization_marker(value: &str) -> bool {
    let value = value.trim().to_ascii_lowercase();
    !value.is_empty()
        && VIRTUAL_MACHINE_MARKERS
            .iter()
            .any(|marker| value.contains(marker))
}

fn thread_debug_register_state(thread_id: u32) -> anyhow::Result<ThreadDebugRegisters> {
    let thread = OwnedHandle::open_thread(thread_id)?;

    let suspend_count = unsafe { SuspendThread(thread.0) };
    anyhow::ensure!(
        suspend_count != u32::MAX,
        "SuspendThread failed for thread {thread_id}"
    );

    let mut context = CONTEXT::default();
    context.ContextFlags = thread_debug_context_flags();

    let get_context_result = unsafe { GetThreadContext(thread.0, &mut context) };
    let resume_result = unsafe { ResumeThread(thread.0) };
    anyhow::ensure!(
        resume_result != u32::MAX,
        "ResumeThread failed for thread {thread_id}"
    );
    anyhow::ensure!(
        get_context_result != 0,
        "GetThreadContext failed for thread {thread_id}"
    );

    Ok(ThreadDebugRegisters::from_context(&context))
}

fn is_transient_thread_inspection_error(error: &anyhow::Error) -> bool {
    let message = format!("{error:#}");
    message.contains("OpenThread failed")
        || message.contains("SuspendThread failed")
        || message.contains("GetThreadContext failed")
        || message.contains("ResumeThread failed")
}

#[cfg(target_arch = "x86")]
fn thread_debug_context_flags() -> u32 {
    CONTEXT_DEBUG_REGISTERS_X86
}

#[cfg(target_arch = "x86_64")]
fn thread_debug_context_flags() -> u32 {
    CONTEXT_DEBUG_REGISTERS_AMD64
}

fn decode_obfuscated_guard_string(encoded: &[u8]) -> String {
    let mut decoded = encoded.to_vec();
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= guard_string_mask(index);
    }
    String::from_utf8(decoded).expect("encoded guard string must be utf-8")
}

fn guard_string_mask(index: usize) -> u8 {
    0xA7 ^ (((index.wrapping_mul(29)).wrapping_add(0x31)) & 0xFF) as u8
}

fn open_registry_key(root: HKEY, path: &str) -> Option<RegistryKey> {
    let path = wide_null(path);
    let mut key = std::ptr::null_mut();
    let status = unsafe { RegOpenKeyExW(root, path.as_ptr(), 0, KEY_QUERY_VALUE, &mut key) };
    if status != 0 || key.is_null() {
        return None;
    }
    Some(RegistryKey(key))
}

fn query_registry_string(key: &RegistryKey, value_name: &str) -> Option<String> {
    let value_name = wide_null(value_name);
    let mut value_type = 0u32;
    let mut byte_len = 0u32;
    let status = unsafe {
        RegQueryValueExW(
            key.0,
            value_name.as_ptr(),
            std::ptr::null_mut(),
            &mut value_type,
            std::ptr::null_mut(),
            &mut byte_len,
        )
    };
    if status != 0 || byte_len < 2 || !(value_type == REG_SZ || value_type == REG_EXPAND_SZ) {
        return None;
    }

    let mut bytes = vec![0u8; byte_len as usize];
    let status = unsafe {
        RegQueryValueExW(
            key.0,
            value_name.as_ptr(),
            std::ptr::null_mut(),
            &mut value_type,
            bytes.as_mut_ptr(),
            &mut byte_len,
        )
    };
    if status != 0 || !(value_type == REG_SZ || value_type == REG_EXPAND_SZ) {
        return None;
    }

    let wide_len = (byte_len as usize / std::mem::size_of::<u16>()).min(bytes.len() / 2);
    if wide_len == 0 {
        return None;
    }

    let wide = unsafe { slice::from_raw_parts(bytes.as_ptr().cast::<u16>(), wide_len) };
    let string_len = wide.iter().position(|ch| *ch == 0).unwrap_or(wide.len());
    let value = String::from_utf16_lossy(&wide[..string_len]);
    let value = value.trim().to_owned();
    (!value.is_empty()).then_some(value)
}

fn wide_null(input: &str) -> Vec<u16> {
    input.encode_utf16().chain(std::iter::once(0)).collect()
}

struct RegistryKey(HKEY);

impl Drop for RegistryKey {
    fn drop(&mut self) {
        unsafe {
            let _ = RegCloseKey(self.0);
        }
    }
}

#[derive(Clone, Copy, Debug, Default)]
struct ThreadDebugRegisters {
    dr0: u64,
    dr1: u64,
    dr2: u64,
    dr3: u64,
    dr7: u64,
}

impl ThreadDebugRegisters {
    fn is_active(&self) -> bool {
        (self.dr0 | self.dr1 | self.dr2 | self.dr3) != 0 || (self.dr7 & 0xFF) != 0
    }
}

#[cfg(any(target_arch = "x86", target_arch = "x86_64"))]
impl ThreadDebugRegisters {
    fn from_context(context: &CONTEXT) -> Self {
        Self {
            dr0: context.Dr0 as u64,
            dr1: context.Dr1 as u64,
            dr2: context.Dr2 as u64,
            dr3: context.Dr3 as u64,
            dr7: context.Dr7 as u64,
        }
    }
}

struct ToolhelpSnapshot(HANDLE);

impl ToolhelpSnapshot {
    fn capture_threads() -> anyhow::Result<Vec<THREADENTRY32>> {
        let snapshot = unsafe { CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0) };
        anyhow::ensure!(
            snapshot != INVALID_HANDLE_VALUE,
            "CreateToolhelp32Snapshot failed"
        );
        let snapshot = Self(snapshot);

        let mut entry = THREADENTRY32 {
            dwSize: size_of::<THREADENTRY32>() as u32,
            ..Default::default()
        };
        let mut threads = Vec::new();

        let first = unsafe { Thread32First(snapshot.0, &mut entry) };
        if first == 0 {
            return Ok(threads);
        }

        loop {
            threads.push(entry);
            entry.dwSize = size_of::<THREADENTRY32>() as u32;
            let next = unsafe { Thread32Next(snapshot.0, &mut entry) };
            if next == 0 {
                break;
            }
        }

        Ok(threads)
    }
}

impl Drop for ToolhelpSnapshot {
    fn drop(&mut self) {
        unsafe {
            let _ = CloseHandle(self.0);
        }
    }
}

struct OwnedHandle(HANDLE);

impl OwnedHandle {
    fn open_thread(thread_id: u32) -> anyhow::Result<Self> {
        let handle = unsafe {
            OpenThread(
                THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
                0,
                thread_id,
            )
        };
        anyhow::ensure!(
            !handle.is_null(),
            "OpenThread failed for thread {thread_id}"
        );
        Ok(Self(handle))
    }
}

impl Drop for OwnedHandle {
    fn drop(&mut self) {
        unsafe {
            let _ = CloseHandle(self.0);
        }
    }
}

#[cfg(any(target_arch = "x86", target_arch = "x86_64"))]
fn detect_hypervisor_vendor() -> Option<String> {
    #[cfg(target_arch = "x86")]
    use std::arch::x86::__cpuid;
    #[cfg(target_arch = "x86_64")]
    use std::arch::x86_64::__cpuid;

    let feature_leaf = unsafe { __cpuid(1) };
    if (feature_leaf.ecx & (1 << 31)) == 0 {
        return None;
    }

    let vendor_leaf = unsafe { __cpuid(0x4000_0000) };
    let mut vendor = [0u8; 12];
    vendor[..4].copy_from_slice(&vendor_leaf.ebx.to_le_bytes());
    vendor[4..8].copy_from_slice(&vendor_leaf.ecx.to_le_bytes());
    vendor[8..12].copy_from_slice(&vendor_leaf.edx.to_le_bytes());

    let vendor = String::from_utf8_lossy(&vendor);
    let vendor = vendor.trim_matches('\0').trim().to_owned();
    (!vendor.is_empty()).then_some(vendor)
}

#[cfg(not(any(target_arch = "x86", target_arch = "x86_64")))]
fn detect_hypervisor_vendor() -> Option<String> {
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn module_rule_matches_filename_and_path() {
        let path = PathBuf::from(r"C:\Games\Arcane\frida-gadget.dll");
        assert!(module_matches_rule(
            "frida-gadget.dll",
            &path,
            "frida-gadget.dll"
        ));
        assert!(module_matches_rule("frida-gadget.dll", &path, "frida"));
        assert!(!module_matches_rule("arcane.dll", &path, "x64dbg.dll"));
    }

    #[test]
    fn ignored_runtime_modules_are_excluded_from_observation() {
        let modules = vec![
            PathBuf::from(r"C:\Arcane\EWSF.EWS"),
            PathBuf::from(r"C:\Users\Erwann\AppData\Local\HookTool\payload\hook-acde.dll"),
        ];
        let observed = observed_module_identities(&modules, &[r"hooktool".to_owned()]);
        assert_eq!(observed.len(), 1);
        assert!(observed.contains(r"c:\arcane\ewsf.ews"));
    }

    #[test]
    fn windows_runtime_modules_are_excluded_from_observation() {
        let modules = vec![
            PathBuf::from(r"C:\Arcane\EWSF.EWS"),
            PathBuf::from(r"C:\Windows\System32\textshaping.dll"),
        ];
        let observed = observed_module_identities(&modules, &[]);
        assert_eq!(observed.len(), 1);
        assert!(observed.contains(r"c:\arcane\ewsf.ews"));
    }

    #[test]
    fn module_baseline_stays_stable_when_inventory_matches() {
        let now = Instant::now();
        let known = BTreeSet::from([
            r"c:\arcane\ewsf.ews".to_owned(),
            r"c:\windows\system32\kernel32.dll".to_owned(),
        ]);
        let mut baseline = ModuleBaseline::capture(now, known.clone(), Duration::from_secs(30));
        assert!(matches!(
            baseline.observe(now + Duration::from_secs(1), &known),
            ModuleObservation::Stable
        ));
    }

    #[test]
    fn module_baseline_absorbs_new_modules_during_warmup() {
        let now = Instant::now();
        let mut baseline = ModuleBaseline::capture(
            now,
            BTreeSet::from([r"c:\arcane\ewsf.ews".to_owned()]),
            Duration::from_secs(30),
        );
        let current = BTreeSet::from([
            r"c:\arcane\ewsf.ews".to_owned(),
            r"c:\windows\system32\winmm.dll".to_owned(),
        ]);
        assert!(matches!(
            baseline.observe(now + Duration::from_secs(5), &current),
            ModuleObservation::WarmupExpanded(_)
        ));
        assert!(
            baseline
                .known_modules
                .contains(r"c:\windows\system32\winmm.dll")
        );
    }

    #[test]
    fn module_baseline_rejects_new_modules_after_warmup() {
        let now = Instant::now();
        let mut baseline = ModuleBaseline::capture(
            now,
            BTreeSet::from([r"c:\arcane\ewsf.ews".to_owned()]),
            Duration::from_secs(1),
        );
        let current = BTreeSet::from([
            r"c:\arcane\ewsf.ews".to_owned(),
            r"c:\users\erwann\appdata\local\hooktool\payload\hook-acde.dll".to_owned(),
        ]);
        assert!(matches!(
            baseline.observe(now + Duration::from_secs(2), &current),
            ModuleObservation::Unexpected(_)
        ));
    }

    #[test]
    fn firmware_marker_detection_is_case_insensitive() {
        assert!(virtualization_marker("VMware, Inc."));
        assert!(virtualization_marker("Virtual Machine"));
        assert!(!virtualization_marker("Dell Inc."));
    }

    #[test]
    fn debug_registers_only_trigger_when_enabled() {
        assert!(!ThreadDebugRegisters::default().is_active());
        assert!(
            ThreadDebugRegisters {
                dr0: 0x1234,
                ..Default::default()
            }
            .is_active()
        );
        assert!(
            ThreadDebugRegisters {
                dr7: 0x1,
                ..Default::default()
            }
            .is_active()
        );
    }

    #[test]
    fn process_guard_uses_one_module_snapshot_per_enforce_scan() {
        let source = include_str!("guards.rs");
        let enforce_body = source
            .split("fn enforce(&mut self, phase: &str) -> anyhow::Result<()> {")
            .nth(1)
            .and_then(|tail| tail.split("fn ensure_no_new_modules").next())
            .expect("ProcessGuards::enforce should exist");

        assert_eq!(
            enforce_body.matches("enumerate_loaded_modules()?").count(),
            1,
            "runtime security scan should enumerate loaded modules once and share the snapshot between module checks",
        );
        assert!(
            source.contains(
                "fn ensure_no_suspicious_modules(phase: &str, loaded_modules: &[PathBuf],"
            )
        );
        assert!(source.contains(
            "fn ensure_no_new_modules(&mut self, phase: &str, loaded_modules: &[PathBuf])"
        ));
    }

    #[test]
    fn virtual_machine_guard_is_one_shot_after_success() {
        let mut config = SecurityConfig::default();
        config.block_virtual_machine = true;

        let mut guards = ProcessGuards::new(config);
        assert!(guards.should_check_virtual_machine());
        guards.mark_virtual_machine_checked();
        assert!(!guards.should_check_virtual_machine());
    }
}
