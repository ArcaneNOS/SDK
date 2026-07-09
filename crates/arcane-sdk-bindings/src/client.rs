use crate::manifest::{ClientManifest, HookContract, ManifestSymbol, SingletonEntry};
use parking_lot::Mutex;
use sha2::{Digest, Sha256};
use std::collections::HashMap;
use std::ffi::{OsString, c_void};
use std::fs::File;
use std::io::Read;
use std::mem::size_of;
use std::os::windows::ffi::OsStringExt;
use std::path::PathBuf;
use std::slice;
use std::sync::Arc;
use windows_sys::Win32::Foundation::HMODULE;
use windows_sys::Win32::System::LibraryLoader::{GetModuleFileNameW, GetModuleHandleW};
use windows_sys::Win32::System::Memory::{
    MEM_COMMIT, MEMORY_BASIC_INFORMATION, PAGE_GUARD, PAGE_NOACCESS, VirtualQuery,
};
use windows_sys::Win32::System::ProcessStatus::{
    K32EnumProcessModules, K32GetModuleInformation, MODULEINFO,
};
use windows_sys::Win32::System::Threading::{GetCurrentProcess, Sleep};

const IMAGE_DOS_SIGNATURE: u16 = 0x5A4D;
const IMAGE_NT_SIGNATURE: u32 = 0x0000_4550;
const IMAGE_SCN_MEM_EXECUTE: u32 = 0x2000_0000;
const IMAGE_SCN_MEM_WRITE: u32 = 0x8000_0000;

#[derive(Debug, Clone)]
pub struct ClientBindings {
    manifest: ClientManifest,
}

impl ClientBindings {
    pub fn new(manifest: ClientManifest) -> Self {
        Self { manifest }
    }

    pub fn manifest(&self) -> &ClientManifest {
        &self.manifest
    }

    pub fn verify_current_process(&self) -> Result<VerifiedClient, ClientVerificationError> {
        let executable = CurrentExecutable::detect()?;
        self.verify_executable(executable, None)
    }

    pub fn verify_loaded_module(
        &self,
        module_name_hint: Option<&str>,
    ) -> Result<VerifiedClient, ClientVerificationError> {
        let module_name = module_name_hint
            .filter(|name| !name.trim().is_empty())
            .unwrap_or(&self.manifest.fingerprint.executable_name);
        let executable = CurrentExecutable::detect_loaded_module(module_name)?;
        self.verify_executable(executable, module_name_hint)
    }

    fn verify_executable(
        &self,
        executable: CurrentExecutable,
        module_name_hint: Option<&str>,
    ) -> Result<VerifiedClient, ClientVerificationError> {
        let manifest_executable_name = &self.manifest.fingerprint.executable_name;
        let explicit_module_name_matches = module_name_hint
            .map(str::trim)
            .filter(|name| !name.is_empty())
            .map(|name| executable.file_name.eq_ignore_ascii_case(name))
            .unwrap_or(false);

        if !explicit_module_name_matches && executable.file_name != *manifest_executable_name {
            return Err(ClientVerificationError::ExecutableNameMismatch {
                expected: manifest_executable_name.clone(),
                actual: executable.file_name.clone(),
                path: executable.path.clone(),
            });
        }

        if executable.sha256 != self.manifest.fingerprint.sha256 {
            return Err(ClientVerificationError::HashMismatch {
                expected: self.manifest.fingerprint.sha256.clone(),
                actual: executable.sha256.clone(),
                path: executable.path.clone(),
            });
        }

        if executable.disk_size != self.manifest.fingerprint.disk_size {
            return Err(ClientVerificationError::DiskSizeMismatch {
                expected: self.manifest.fingerprint.disk_size,
                actual: executable.disk_size,
                path: executable.path.clone(),
            });
        }

        Ok(VerifiedClient {
            manifest: self.manifest.clone(),
            executable,
            cache: Arc::new(VerifiedClientCache::default()),
        })
    }
}

#[derive(Debug, Clone)]
pub struct VerifiedClient {
    pub manifest: ClientManifest,
    pub executable: CurrentExecutable,
    cache: Arc<VerifiedClientCache>,
}

#[derive(Debug, Default)]
struct VerifiedClientCache {
    class_vtables: Mutex<HashMap<String, Option<usize>>>,
    singleton_locations: Mutex<HashMap<String, Option<usize>>>,
}

impl VerifiedClient {
    pub fn manifest(&self) -> &ClientManifest {
        &self.manifest
    }

    pub fn executable(&self) -> &CurrentExecutable {
        &self.executable
    }

    pub fn resolve_symbol_location(&self, name: &str) -> Option<usize> {
        self.manifest
            .symbol(name)
            .map(|symbol| self.resolve_symbol_entry_location(symbol))
    }

    pub fn resolve_symbol(&self, name: &str) -> Option<usize> {
        self.manifest
            .symbol(name)
            .map(|symbol| self.resolve_symbol_entry(symbol))
    }

    pub fn verify_hook_contract(&self, name: &str) -> anyhow::Result<(usize, HookContract)> {
        let symbol = self
            .manifest()
            .symbol(name)
            .ok_or_else(|| anyhow::anyhow!("manifest is missing {name}"))?;
        let contract = symbol
            .hook_contract()
            .map_err(|error| anyhow::anyhow!("invalid {name} hook contract: {error}"))?
            .ok_or_else(|| anyhow::anyhow!("manifest symbol {name} has no hook contract"))?;
        let target = self
            .resolve_symbol(name)
            .ok_or_else(|| anyhow::anyhow!("could not resolve {name}"))?;
        let actual = unsafe {
            std::slice::from_raw_parts(target as *const u8, contract.expected_bytes.len())
        };
        anyhow::ensure!(
            actual == contract.expected_bytes.as_slice(),
            "{name} hook bytes mismatch at 0x{target:08X}: expected {}, got {}",
            hex::encode_upper(&contract.expected_bytes),
            hex::encode_upper(actual)
        );
        Ok((target, contract))
    }

    pub fn resolve_symbol_location_encoded(&self, encoded: &[u8]) -> Option<usize> {
        let name = decode_lookup_name(encoded);
        self.resolve_symbol_location(&name)
    }

    pub fn resolve_symbol_encoded(&self, encoded: &[u8]) -> Option<usize> {
        let name = decode_lookup_name(encoded);
        self.resolve_symbol(&name)
    }

    pub fn resolve_singleton_location(&self, name: &str) -> Option<usize> {
        let mut cache = self.cache.singleton_locations.lock();
        if let Some(cached) = cache.get(name) {
            return *cached;
        }

        let entry = self.manifest.singleton(name)?;
        let vtable = self.resolve_class_vtable(&entry.class_name)?;
        let resolved = self.find_global_for_vtable(vtable, entry.indirection);
        if let Some(address) = resolved {
            cache.insert(name.to_owned(), Some(address));
        } else {
            cache.remove(name);
        }
        resolved
    }

    pub fn resolve_singleton_location_encoded(&self, encoded: &[u8]) -> Option<usize> {
        let name = decode_lookup_name(encoded);
        self.resolve_singleton_location(&name)
    }

    pub fn resolve_singleton_encoded(&self, encoded: &[u8]) -> Option<usize> {
        let name = decode_lookup_name(encoded);
        self.resolve_singleton(&name)
    }

    pub fn singleton_indirection_encoded(&self, encoded: &[u8]) -> Option<u8> {
        let name = decode_lookup_name(encoded);
        self.manifest
            .singleton(&name)
            .map(|entry| entry.indirection)
    }

    pub fn resolve_singleton(&self, name: &str) -> Option<usize> {
        let entry = self.manifest.singleton(name)?;
        let location = self.resolve_singleton_entry_location(entry)?;
        self.follow_indirection_checked(location, entry.indirection)
    }

    pub fn resolve_symbol_entry_location(&self, symbol: &ManifestSymbol) -> usize {
        let preferred = self.manifest.fingerprint.preferred_base_address as usize;
        let current_base = self.executable.base_address;
        let rva = symbol.resolved_va as usize - preferred;
        current_base + rva
    }

    pub fn resolve_symbol_entry(&self, symbol: &ManifestSymbol) -> usize {
        let mut address = self.resolve_symbol_entry_location(symbol);
        for _ in 0..symbol.deref_depth {
            if address == 0 {
                break;
            }
            address = unsafe { *(address as *const usize) };
        }
        address
    }

    pub fn follow_indirection_checked(&self, mut address: usize, depth: u8) -> Option<usize> {
        for _ in 0..depth {
            address = self.try_read_pointer(address)?;
            if address == 0 {
                return None;
            }
        }
        Some(address)
    }

    pub fn try_read_pointer(&self, address: usize) -> Option<usize> {
        if !is_readable(address, size_of::<usize>()) {
            return None;
        }
        Some(unsafe { std::ptr::read_unaligned(address as *const usize) })
    }

    pub fn try_read_value<T: Copy>(&self, address: usize) -> Option<T> {
        if !is_readable(address, size_of::<T>()) {
            return None;
        }
        Some(unsafe { std::ptr::read_unaligned(address as *const T) })
    }

    pub(crate) fn image_slice(&self, address: usize, size: usize) -> Option<&[u8]> {
        if !self.is_image_range_readable(address, size) {
            return None;
        }

        let offset = address.checked_sub(self.executable.base_address)?;
        let end = offset.checked_add(size)?;
        self.image_bytes().get(offset..end)
    }

    pub(crate) fn is_image_range_readable(&self, address: usize, size: usize) -> bool {
        self.contains_image_range(address, size) && is_readable(address, size)
    }

    pub unsafe fn read_value<T: Copy>(&self, address: usize) -> T {
        unsafe { std::ptr::read(address as *const T) }
    }

    pub unsafe fn write_value<T: Copy>(&self, address: usize, value: T) {
        unsafe { std::ptr::write(address as *mut T, value) };
    }

    fn resolve_singleton_entry_location(&self, entry: &SingletonEntry) -> Option<usize> {
        let vtable = self.resolve_class_vtable(&entry.class_name)?;
        self.find_global_for_vtable(vtable, entry.indirection)
    }

    pub fn resolve_class_vtable(&self, class_name: &str) -> Option<usize> {
        let mut cache = self.cache.class_vtables.lock();
        if let Some(cached) = cache.get(class_name) {
            return *cached;
        }

        let class_name_len = u8::try_from(class_name.len()).ok()?;
        let mut pattern = Vec::with_capacity(class_name.len() + 1);
        pattern.push(class_name_len);
        pattern.extend_from_slice(class_name.as_bytes());

        let image = self.image_bytes();
        let pattern_offset = find_subslice(image, &pattern)?;
        let pattern_address = self.executable.base_address + pattern_offset;
        let metadata_address =
            find_class_metadata_reference(self.executable.base_address, pattern_address)?;
        let resolved = self.try_read_pointer(metadata_address);
        cache.insert(class_name.to_owned(), resolved);
        resolved
    }

    pub fn resolve_class_vtable_encoded(&self, encoded: &[u8]) -> Option<usize> {
        let name = decode_lookup_name(encoded);
        self.resolve_class_vtable(&name)
    }

    pub fn find_global_for_vtable(&self, vtable: usize, indirection: u8) -> Option<usize> {
        if vtable == 0 || indirection == 0 {
            return None;
        }

        for section in self.image_sections()? {
            if (section.characteristics & IMAGE_SCN_MEM_WRITE) == 0 {
                continue;
            }
            if (section.characteristics & IMAGE_SCN_MEM_EXECUTE) != 0 {
                continue;
            }

            let raw_section_start = self.executable.base_address + section.virtual_address as usize;
            let section_start = align_up(raw_section_start, size_of::<usize>());
            let section_end = raw_section_start.checked_add(section.virtual_size as usize)?;
            let mut address = section_start;
            while address + size_of::<usize>() <= section_end {
                if let Some(instance) = self.follow_indirection_checked(address, indirection) {
                    if let Some(instance_vtable) = self.try_read_pointer(instance) {
                        if instance_vtable == vtable {
                            return Some(address);
                        }
                    }
                }
                address += size_of::<usize>();
            }
        }

        None
    }

    fn contains_image_range(&self, address: usize, size: usize) -> bool {
        if size == 0 || address < self.executable.base_address {
            return false;
        }

        let end = match address.checked_add(size) {
            Some(value) => value,
            None => return false,
        };
        let image_end = match self
            .executable
            .base_address
            .checked_add(self.executable.image_size as usize)
        {
            Some(value) => value,
            None => return false,
        };

        end <= image_end
    }

    fn image_bytes(&self) -> &[u8] {
        unsafe {
            slice::from_raw_parts(
                self.executable.base_address as *const u8,
                self.executable.image_size as usize,
            )
        }
    }

    fn image_sections(&self) -> Option<&[ImageSectionHeader]> {
        let base = self.executable.base_address;
        if !is_readable(base, size_of::<ImageDosHeader>()) {
            return None;
        }

        let dos_header = unsafe { &*(base as *const ImageDosHeader) };
        if dos_header.e_magic != IMAGE_DOS_SIGNATURE {
            return None;
        }

        let nt_headers = base.checked_add(dos_header.e_lfanew as usize)?;
        if !is_readable(nt_headers, 4 + size_of::<ImageFileHeader>()) {
            return None;
        }

        let signature = unsafe { *(nt_headers as *const u32) };
        if signature != IMAGE_NT_SIGNATURE {
            return None;
        }

        let file_header = unsafe { &*((nt_headers + 4) as *const ImageFileHeader) };
        let section_headers = nt_headers.checked_add(
            4 + size_of::<ImageFileHeader>() + file_header.size_of_optional_header as usize,
        )?;
        let section_count = file_header.number_of_sections as usize;
        if !is_readable(
            section_headers,
            section_count.checked_mul(size_of::<ImageSectionHeader>())?,
        ) {
            return None;
        }

        Some(unsafe {
            slice::from_raw_parts(section_headers as *const ImageSectionHeader, section_count)
        })
    }
}

fn decode_lookup_name(encoded: &[u8]) -> String {
    let mut decoded = encoded.to_vec();
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= 0xA7 ^ (((index.wrapping_mul(29)).wrapping_add(0x31)) & 0xFF) as u8;
    }
    String::from_utf8(decoded).expect("encoded lookup name must be utf-8")
}

#[derive(Debug, Clone)]
pub struct CurrentExecutable {
    pub path: PathBuf,
    pub file_name: String,
    pub sha256: String,
    pub disk_size: u64,
    pub base_address: usize,
    pub image_size: u32,
}

impl CurrentExecutable {
    pub fn detect() -> Result<Self, ClientVerificationError> {
        let module = current_executable_module()?;
        Self::detect_from_module(module)
    }

    pub fn detect_loaded_module(module_name: &str) -> Result<Self, ClientVerificationError> {
        let host_module = current_executable_module()?;
        let host_path = module_path(host_module)?;
        let expected_name = module_name.trim();

        for _ in 0..100 {
            for module in enumerate_process_modules()? {
                let path = module_path(module)?;
                if path_matches_module_name(&path, expected_name) {
                    return Self::detect_from_module(module);
                }
            }

            unsafe {
                Sleep(50);
            }
        }

        let loaded_modules = enumerate_process_modules()?
            .into_iter()
            .filter_map(|module| module_path(module).ok())
            .filter_map(|path| {
                path.file_name()
                    .map(|name| name.to_string_lossy().into_owned())
            })
            .collect::<Vec<_>>();

        Err(ClientVerificationError::LoadedModuleNotFound {
            expected: expected_name.to_owned(),
            host: host_path,
            loaded_modules: if loaded_modules.is_empty() {
                "<none>".to_owned()
            } else {
                loaded_modules.join(", ")
            },
        })
    }

    fn detect_from_module(module: HMODULE) -> Result<Self, ClientVerificationError> {
        let path = module_path(module)?;
        let metadata = std::fs::metadata(&path).map_err(|source| ClientVerificationError::Io {
            path: path.clone(),
            source,
        })?;
        let file_name = path
            .file_name()
            .and_then(|name| name.to_str())
            .ok_or_else(|| ClientVerificationError::PathEncoding(path.clone()))?
            .to_owned();

        Ok(Self {
            file_name,
            sha256: sha256_file(&path)?,
            disk_size: metadata.len(),
            base_address: module as usize,
            image_size: module_image_size(module)?,
            path,
        })
    }
}

#[derive(Debug, thiserror::Error)]
pub enum ClientVerificationError {
    #[error("failed resolving the current executable module")]
    MissingExecutableModule,
    #[error("failed getting the current executable path")]
    MissingExecutablePath,
    #[error("current executable path is not valid UTF-16: {0}")]
    PathEncoding(PathBuf),
    #[error("failed reading {path}: {source}")]
    Io {
        path: PathBuf,
        #[source]
        source: std::io::Error,
    },
    #[error("expected executable name {expected} but found {actual} at {path}")]
    ExecutableNameMismatch {
        expected: String,
        actual: String,
        path: PathBuf,
    },
    #[error("expected SHA-256 {expected} but found {actual} at {path}")]
    HashMismatch {
        expected: String,
        actual: String,
        path: PathBuf,
    },
    #[error("expected disk size {expected} but found {actual} at {path}")]
    DiskSizeMismatch {
        expected: u64,
        actual: u64,
        path: PathBuf,
    },
    #[error("failed enumerating process modules")]
    ModuleEnumerationUnavailable,
    #[error(
        "failed finding loaded module {expected} in host process {host}; loaded modules: {loaded_modules}"
    )]
    LoadedModuleNotFound {
        expected: String,
        host: PathBuf,
        loaded_modules: String,
    },
    #[error("failed querying image information for the target module")]
    ModuleInformationUnavailable,
}

fn current_executable_module() -> Result<HMODULE, ClientVerificationError> {
    let module = unsafe { GetModuleHandleW(std::ptr::null()) };
    if module.is_null() {
        return Err(ClientVerificationError::MissingExecutableModule);
    }
    Ok(module)
}

fn module_path(module: HMODULE) -> Result<PathBuf, ClientVerificationError> {
    let mut buffer = vec![0u16; 260];
    let len = unsafe { GetModuleFileNameW(module, buffer.as_mut_ptr(), buffer.len() as u32) };
    if len == 0 {
        return Err(ClientVerificationError::MissingExecutablePath);
    }
    buffer.truncate(len as usize);
    Ok(PathBuf::from(OsString::from_wide(&buffer)))
}

fn module_image_size(module: HMODULE) -> Result<u32, ClientVerificationError> {
    let mut info = MODULEINFO {
        lpBaseOfDll: std::ptr::null_mut(),
        SizeOfImage: 0,
        EntryPoint: std::ptr::null_mut(),
    };
    let ok = unsafe {
        K32GetModuleInformation(
            GetCurrentProcess(),
            module,
            &mut info,
            std::mem::size_of::<MODULEINFO>() as u32,
        )
    };
    if ok == 0 {
        return Err(ClientVerificationError::ModuleInformationUnavailable);
    }
    Ok(info.SizeOfImage)
}

fn enumerate_process_modules() -> Result<Vec<HMODULE>, ClientVerificationError> {
    let process = unsafe { GetCurrentProcess() };
    let mut modules = vec![std::ptr::null_mut(); 64];

    loop {
        let mut needed = 0u32;
        let ok = unsafe {
            K32EnumProcessModules(
                process,
                modules.as_mut_ptr(),
                (modules.len() * size_of::<HMODULE>()) as u32,
                &mut needed,
            )
        };
        if ok == 0 {
            return Err(ClientVerificationError::ModuleEnumerationUnavailable);
        }

        let count = needed as usize / size_of::<HMODULE>();
        if count <= modules.len() {
            modules.truncate(count);
            return Ok(modules);
        }

        modules.resize(count, std::ptr::null_mut());
    }
}

fn path_matches_module_name(path: &PathBuf, expected_module_name: &str) -> bool {
    path.file_name()
        .and_then(|name| name.to_str())
        .map(|name| name.eq_ignore_ascii_case(expected_module_name))
        .unwrap_or(false)
}

fn sha256_file(path: &PathBuf) -> Result<String, ClientVerificationError> {
    let mut file = File::open(path).map_err(|source| ClientVerificationError::Io {
        path: path.clone(),
        source,
    })?;
    let mut hasher = Sha256::new();
    let mut buffer = [0u8; 8192];
    loop {
        let read = file
            .read(&mut buffer)
            .map_err(|source| ClientVerificationError::Io {
                path: path.clone(),
                source,
            })?;
        if read == 0 {
            break;
        }
        hasher.update(&buffer[..read]);
    }
    Ok(hex::encode_upper(hasher.finalize()))
}

#[repr(C)]
struct ImageDosHeader {
    e_magic: u16,
    _unused: [u8; 58],
    e_lfanew: i32,
}

#[repr(C)]
struct ImageFileHeader {
    _machine: u16,
    number_of_sections: u16,
    _time_date_stamp: u32,
    _pointer_to_symbol_table: u32,
    _number_of_symbols: u32,
    size_of_optional_header: u16,
    _characteristics: u16,
}

#[repr(C)]
struct ImageSectionHeader {
    _name: [u8; 8],
    virtual_size: u32,
    virtual_address: u32,
    _size_of_raw_data: u32,
    _pointer_to_raw_data: u32,
    _pointer_to_relocations: u32,
    _pointer_to_linenumbers: u32,
    _number_of_relocations: u16,
    _number_of_linenumbers: u16,
    characteristics: u32,
}

fn align_up(value: usize, alignment: usize) -> usize {
    debug_assert!(alignment.is_power_of_two());
    (value + (alignment - 1)) & !(alignment - 1)
}

fn find_subslice(haystack: &[u8], needle: &[u8]) -> Option<usize> {
    if needle.is_empty() {
        return None;
    }
    if needle.len() == 1 {
        return memchr::memchr(needle[0], haystack);
    }

    let anchor_index = needle.len() - 1;
    let anchor = needle[anchor_index];
    let mut cursor = anchor_index;
    while cursor < haystack.len() {
        let anchor_offset = memchr::memchr(anchor, &haystack[cursor..])?;
        let anchor_position = cursor + anchor_offset;
        let start = anchor_position - anchor_index;
        let end = start + needle.len();
        if end <= haystack.len() && &haystack[start..end] == needle {
            return Some(start);
        }
        cursor = anchor_position + 1;
    }

    None
}

fn find_class_metadata_reference(base: usize, pattern_address: usize) -> Option<usize> {
    let mut cursor = pattern_address.checked_sub(size_of::<usize>())?;
    while cursor >= base {
        let value = unsafe { std::ptr::read_unaligned(cursor as *const usize) };
        if value == pattern_address && cursor >= base + 0x20 {
            return Some(cursor - 0x20);
        }
        if cursor == base {
            break;
        }
        cursor -= 1;
    }
    None
}

fn is_readable(address: usize, size: usize) -> bool {
    if address == 0 || size == 0 {
        return false;
    }

    let end = match address.checked_add(size) {
        Some(value) => value,
        None => return false,
    };
    let mut cursor = address;
    while cursor < end {
        let mut info: MEMORY_BASIC_INFORMATION = unsafe { std::mem::zeroed() };
        let queried = unsafe {
            VirtualQuery(
                cursor as *const c_void,
                &mut info,
                size_of::<MEMORY_BASIC_INFORMATION>(),
            )
        };
        if queried == 0 || info.State != MEM_COMMIT {
            return false;
        }
        if (info.Protect & PAGE_NOACCESS) != 0 || (info.Protect & PAGE_GUARD) != 0 {
            return false;
        }

        let region_start = info.BaseAddress as usize;
        let region_end = match region_start.checked_add(info.RegionSize) {
            Some(value) => value,
            None => return false,
        };
        if region_end <= cursor {
            return false;
        }
        cursor = region_end;
    }

    true
}

#[cfg(test)]
mod tests {
    use super::{ClientBindings, CurrentExecutable, path_matches_module_name};
    use crate::manifest::{ClientManifest, ExecutableFingerprint};
    use std::path::PathBuf;

    #[test]
    fn module_name_match_is_case_insensitive() {
        let path = PathBuf::from(r"C:\Arcane\NostaleClientX.exe");
        assert!(path_matches_module_name(&path, "nostaleclientx.exe"));
        assert!(!path_matches_module_name(&path, "localhost.exe"));
    }

    #[test]
    fn explicit_module_name_alias_keeps_hash_verification() {
        let bindings = ClientBindings::new(ClientManifest {
            fingerprint: ExecutableFingerprint {
                executable_name: "localhost.exe".to_owned(),
                sha256: "ABCDEF".to_owned(),
                disk_size: 4096,
                ..ExecutableFingerprint::default()
            },
            ..ClientManifest::default()
        });
        let executable = CurrentExecutable {
            path: PathBuf::from(r"C:\Arcane\localhost.arcane.2.exe"),
            file_name: "localhost.arcane.2.exe".to_owned(),
            sha256: "ABCDEF".to_owned(),
            disk_size: 4096,
            base_address: 0,
            image_size: 0,
        };

        let verified = bindings
            .verify_executable(executable, Some("localhost.arcane.2.exe"))
            .expect("explicit module name should allow a same-binary launch copy");

        assert_eq!(verified.executable().file_name, "localhost.arcane.2.exe");
    }

    #[test]
    fn executable_name_mismatch_still_fails_without_alias() {
        let bindings = ClientBindings::new(ClientManifest {
            fingerprint: ExecutableFingerprint {
                executable_name: "localhost.exe".to_owned(),
                sha256: "ABCDEF".to_owned(),
                disk_size: 4096,
                ..ExecutableFingerprint::default()
            },
            ..ClientManifest::default()
        });
        let executable = CurrentExecutable {
            path: PathBuf::from(r"C:\Arcane\localhost.arcane.2.exe"),
            file_name: "localhost.arcane.2.exe".to_owned(),
            sha256: "ABCDEF".to_owned(),
            disk_size: 4096,
            base_address: 0,
            image_size: 0,
        };

        let result = bindings.verify_executable(executable, None);

        assert!(result.is_err());
    }
}
