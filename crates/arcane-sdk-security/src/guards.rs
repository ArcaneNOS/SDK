use anyhow::Context;
use arcane_sdk_runtime::SecurityConfig;
use std::ffi::OsString;
use std::os::windows::ffi::OsStringExt;
use std::path::PathBuf;
use std::slice;
use std::time::Duration;
use windows_sys::Win32::Foundation::HMODULE;
use windows_sys::Win32::System::Diagnostics::Debug::{
    CheckRemoteDebuggerPresent, IsDebuggerPresent,
};
use windows_sys::Win32::System::LibraryLoader::GetModuleFileNameW;
use windows_sys::Win32::System::ProcessStatus::K32EnumProcessModules;
use windows_sys::Win32::System::Registry::{
    HKEY, HKEY_LOCAL_MACHINE, KEY_QUERY_VALUE, REG_EXPAND_SZ, REG_SZ, RegCloseKey, RegOpenKeyExW,
    RegQueryValueExW,
};
use windows_sys::Win32::System::Threading::GetCurrentProcess;

const MIN_SCAN_INTERVAL_MS: u64 = 100;
const BIOS_KEY_PATH: &str = r"HARDWARE\DESCRIPTION\System\BIOS";
const BIOS_VALUE_NAMES: &[&str] = &[
    "SystemManufacturer",
    "SystemProductName",
    "BIOSVendor",
    "BaseBoardManufacturer",
    "BaseBoardProduct",
];
const VIRTUAL_MACHINE_MARKERS: &[&str] = &[
    "vmware",
    "virtualbox",
    "virtual machine",
    "vbox",
    "qemu",
    "kvm",
    "xen",
    "bochs",
    "parallels",
];

pub struct ProcessGuards {
    config: SecurityConfig,
}

impl ProcessGuards {
    pub fn new(config: SecurityConfig) -> Self {
        Self { config }
    }

    pub fn scan_interval(&self) -> Duration {
        Duration::from_millis(self.config.scan_interval_ms.max(MIN_SCAN_INTERVAL_MS))
    }

    pub fn enforce_startup(&self) -> anyhow::Result<()> {
        self.enforce("startup")
    }

    pub fn enforce_runtime(&self) -> anyhow::Result<()> {
        self.enforce("runtime")
    }

    fn enforce(&self, phase: &str) -> anyhow::Result<()> {
        if self.config.block_debugger {
            ensure_no_debugger(phase)?;
        }
        if self.config.block_suspicious_modules {
            ensure_no_suspicious_modules(phase, &self.config.suspicious_module_names)?;
        }
        if self.config.block_virtual_machine {
            ensure_no_virtual_machine(phase, &self.config.allowed_hypervisor_vendors)?;
        }
        Ok(())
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

fn ensure_no_suspicious_modules(phase: &str, blocked_modules: &[String]) -> anyhow::Result<()> {
    let loaded_modules = enumerate_loaded_modules()?;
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

        if vendor.eq_ignore_ascii_case("Microsoft Hv") {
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

fn vendor_is_allowlisted(vendor: &str, allowed_vendors: &[String]) -> bool {
    allowed_vendors
        .iter()
        .any(|candidate| candidate.trim().eq_ignore_ascii_case(vendor))
}

fn read_virtual_firmware_markers() -> Vec<String> {
    let Some(key) = open_registry_key(HKEY_LOCAL_MACHINE, BIOS_KEY_PATH) else {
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
    fn firmware_marker_detection_is_case_insensitive() {
        assert!(virtualization_marker("VMware, Inc."));
        assert!(virtualization_marker("Virtual Machine"));
        assert!(!virtualization_marker("Dell Inc."));
    }
}
