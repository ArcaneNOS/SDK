use sha2::{Digest, Sha256};
use std::ffi::c_void;
use std::mem::size_of;
use windows_sys::Win32::Foundation::HMODULE;
use windows_sys::Win32::System::LibraryLoader::{
    GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
    GetModuleHandleExA,
};
use windows_sys::Win32::System::Memory::{
    MEM_COMMIT, MEMORY_BASIC_INFORMATION, PAGE_GUARD, PAGE_NOACCESS, VirtualQuery,
};

#[derive(Debug, Clone)]
pub struct TextSectionIntegrity {
    text_base: usize,
    text_size: usize,
    expected_hash: [u8; 32],
}

#[derive(Debug, Clone)]
pub struct CodeWindowIntegrity {
    base: usize,
    size: usize,
    expected_hash: [u8; 32],
}

impl TextSectionIntegrity {
    pub fn capture_current_module(anchor: *const c_void) -> anyhow::Result<Self> {
        let module = module_from_address(anchor)?;
        Self::capture_loaded_module(module)
    }

    pub fn capture_loaded_module(module: HMODULE) -> anyhow::Result<Self> {
        anyhow::ensure!(!module.is_null(), "module handle is null");
        let (text_base, text_size) = loaded_code_section(module)?;
        let expected_hash = hash_region(text_base, text_size);
        Ok(Self {
            text_base,
            text_size,
            expected_hash,
        })
    }

    pub fn verify(&self) -> bool {
        region_allows_integrity_scan(self.text_base, self.text_size)
            && hash_region(self.text_base, self.text_size) == self.expected_hash
    }

    pub fn text_base(&self) -> usize {
        self.text_base
    }

    pub fn text_size(&self) -> usize {
        self.text_size
    }
}

impl CodeWindowIntegrity {
    pub fn capture(base: usize, size: usize) -> anyhow::Result<Self> {
        anyhow::ensure!(base != 0, "code window base is null");
        anyhow::ensure!(size > 0, "code window size is zero");
        anyhow::ensure!(
            region_allows_integrity_scan(base, size),
            "code window region is not readable for integrity scan"
        );
        Ok(Self {
            base,
            size,
            expected_hash: hash_region(base, size),
        })
    }

    pub fn verify(&self) -> bool {
        region_allows_integrity_scan(self.base, self.size)
            && hash_region(self.base, self.size) == self.expected_hash
    }
}

fn hash_region(base: usize, size: usize) -> [u8; 32] {
    let bytes = unsafe { std::slice::from_raw_parts(base as *const u8, size) };
    let digest = Sha256::digest(bytes);
    let mut hash = [0u8; 32];
    hash.copy_from_slice(&digest);
    hash
}

fn region_allows_integrity_scan(base: usize, size: usize) -> bool {
    let mut cursor = base;
    let end = match base.checked_add(size) {
        Some(end) => end,
        None => return false,
    };

    while cursor < end {
        let mut info = MEMORY_BASIC_INFORMATION::default();
        let queried = unsafe {
            VirtualQuery(
                cursor as *const c_void,
                &mut info,
                size_of::<MEMORY_BASIC_INFORMATION>(),
            )
        };
        if queried != size_of::<MEMORY_BASIC_INFORMATION>() {
            return false;
        }
        if info.State != MEM_COMMIT {
            return false;
        }
        if !page_protection_allows_scan(info.Protect) {
            return false;
        }

        let region_base = info.BaseAddress as usize;
        let region_end = match region_base.checked_add(info.RegionSize) {
            Some(end) => end,
            None => return false,
        };
        if region_end <= cursor {
            return false;
        }
        cursor = region_end.min(end);
    }

    true
}

fn page_protection_allows_scan(protect: u32) -> bool {
    protect != 0 && (protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0
}

fn module_from_address(anchor: *const c_void) -> anyhow::Result<HMODULE> {
    let mut module: HMODULE = std::ptr::null_mut();
    let ok = unsafe {
        GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            anchor as *const u8,
            &mut module,
        )
    };
    anyhow::ensure!(
        ok != 0 && !module.is_null(),
        "failed resolving module from address"
    );
    Ok(module)
}

fn loaded_code_section(module: HMODULE) -> anyhow::Result<(usize, usize)> {
    let dos = module as *const ImageDosHeader;
    anyhow::ensure!(
        unsafe { (*dos).e_magic } == IMAGE_DOS_SIGNATURE,
        "invalid DOS header"
    );

    let nt = unsafe { (module as usize + (*dos).e_lfanew as usize) as *const ImageNtHeaders32 };
    anyhow::ensure!(
        unsafe { (*nt).signature } == IMAGE_NT_SIGNATURE,
        "invalid NT header"
    );

    let file_header = unsafe { &(*nt).file_header };
    let section = (nt as usize
        + size_of::<u32>()
        + size_of::<ImageFileHeader>()
        + file_header.size_of_optional_header as usize)
        as *const ImageSectionHeader;
    let section_count = file_header.number_of_sections as usize;
    let mut fallback = None;
    for index in 0..section_count {
        let entry = unsafe { &*section.add(index) };
        if !section_is_executable_code(entry) {
            continue;
        }

        let region = section_region(module, entry)?;
        if is_preferred_code_section_name(&entry.name) {
            return Ok(region);
        }
        if fallback.is_none() {
            fallback = Some(region);
        }
    }

    fallback.ok_or_else(|| anyhow::anyhow!("failed locating executable code section"))
}

fn section_region(module: HMODULE, entry: &ImageSectionHeader) -> anyhow::Result<(usize, usize)> {
    let base = module as usize + entry.virtual_address as usize;
    let size = if entry.virtual_size != 0 {
        entry.virtual_size as usize
    } else {
        entry.size_of_raw_data as usize
    };
    anyhow::ensure!(size > 0, "code section is empty");
    Ok((base, size))
}

fn section_is_executable_code(entry: &ImageSectionHeader) -> bool {
    (entry._characteristics & IMAGE_SCN_MEM_EXECUTE) != 0
        && (entry._characteristics & IMAGE_SCN_MEM_WRITE) == 0
}

fn is_preferred_code_section_name(name: &[u8; 8]) -> bool {
    trimmed_section_name(name) == b".text" || trimmed_section_name(name) == b"CODE"
}

fn trimmed_section_name(name: &[u8; 8]) -> &[u8] {
    let len = name
        .iter()
        .position(|byte| *byte == 0)
        .unwrap_or(name.len());
    &name[..len]
}

const IMAGE_DOS_SIGNATURE: u16 = 0x5A4D;
const IMAGE_NT_SIGNATURE: u32 = 0x0000_4550;
const IMAGE_SCN_MEM_EXECUTE: u32 = 0x2000_0000;
const IMAGE_SCN_MEM_WRITE: u32 = 0x8000_0000;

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
struct ImageNtHeaders32 {
    signature: u32,
    file_header: ImageFileHeader,
}

#[repr(C)]
struct ImageSectionHeader {
    name: [u8; 8],
    virtual_size: u32,
    virtual_address: u32,
    size_of_raw_data: u32,
    _pointer_to_raw_data: u32,
    _pointer_to_relocations: u32,
    _pointer_to_linenumbers: u32,
    _number_of_relocations: u16,
    _number_of_linenumbers: u16,
    _characteristics: u32,
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn captures_current_test_module_text_section() {
        let monitor = TextSectionIntegrity::capture_current_module(
            captures_current_test_module_text_section as *const c_void,
        )
        .expect("should capture text section");
        assert!(monitor.text_base() != 0);
        assert!(monitor.text_size() != 0);
        assert!(monitor.verify());
    }

    #[test]
    fn captures_current_test_module_code_window() {
        let monitor =
            CodeWindowIntegrity::capture(captures_current_test_module_code_window as usize, 16)
                .expect("should capture code window");
        assert!(monitor.verify());
    }

    #[test]
    fn rejects_guarded_and_inaccessible_pages() {
        assert!(!page_protection_allows_scan(0));
        assert!(!page_protection_allows_scan(PAGE_GUARD));
        assert!(!page_protection_allows_scan(PAGE_NOACCESS));
        assert!(!page_protection_allows_scan(PAGE_GUARD | PAGE_NOACCESS));
        assert!(page_protection_allows_scan(0x20));
    }

    #[test]
    fn image_section_header_matches_windows_layout() {
        assert_eq!(size_of::<ImageSectionHeader>(), 40);
    }

    #[test]
    fn preferred_code_section_names_cover_text_and_code() {
        let mut text = [0u8; 8];
        text[..5].copy_from_slice(b".text");
        assert!(is_preferred_code_section_name(&text));

        let mut code = [0u8; 8];
        code[..4].copy_from_slice(b"CODE");
        assert!(is_preferred_code_section_name(&code));

        let mut rdata = [0u8; 8];
        rdata[..6].copy_from_slice(b".rdata");
        assert!(!is_preferred_code_section_name(&rdata));
    }
}
