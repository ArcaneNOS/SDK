use sha2::{Digest, Sha256};
use std::ffi::c_void;
use std::mem::size_of;
use windows_sys::Win32::Foundation::HMODULE;
use windows_sys::Win32::System::LibraryLoader::{
    GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
    GetModuleHandleExA,
};

#[derive(Debug, Clone)]
pub struct TextSectionIntegrity {
    text_base: usize,
    text_size: usize,
    expected_hash: [u8; 32],
}

impl TextSectionIntegrity {
    pub fn capture_current_module(anchor: *const c_void) -> anyhow::Result<Self> {
        let module = module_from_address(anchor)?;
        Self::capture_loaded_module(module)
    }

    pub fn capture_loaded_module(module: HMODULE) -> anyhow::Result<Self> {
        anyhow::ensure!(!module.is_null(), "module handle is null");
        let (text_base, text_size) = loaded_text_section(module)?;
        let expected_hash = hash_region(text_base, text_size);
        Ok(Self {
            text_base,
            text_size,
            expected_hash,
        })
    }

    pub fn verify(&self) -> bool {
        hash_region(self.text_base, self.text_size) == self.expected_hash
    }

    pub fn text_base(&self) -> usize {
        self.text_base
    }

    pub fn text_size(&self) -> usize {
        self.text_size
    }
}

fn hash_region(base: usize, size: usize) -> [u8; 32] {
    let bytes = unsafe { std::slice::from_raw_parts(base as *const u8, size) };
    let digest = Sha256::digest(bytes);
    let mut hash = [0u8; 32];
    hash.copy_from_slice(&digest);
    hash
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

fn loaded_text_section(module: HMODULE) -> anyhow::Result<(usize, usize)> {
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
    for index in 0..section_count {
        let entry = unsafe { &*section.add(index) };
        if &entry.name[..5] == b".text" {
            let base = module as usize + entry.virtual_address as usize;
            let size = if entry.virtual_size != 0 {
                entry.virtual_size as usize
            } else {
                entry.size_of_raw_data as usize
            };
            anyhow::ensure!(size > 0, "text section is empty");
            return Ok((base, size));
        }
    }

    anyhow::bail!("failed locating .text section")
}

const IMAGE_DOS_SIGNATURE: u16 = 0x5A4D;
const IMAGE_NT_SIGNATURE: u32 = 0x0000_4550;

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
    _unused: [u8; 16],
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
}
