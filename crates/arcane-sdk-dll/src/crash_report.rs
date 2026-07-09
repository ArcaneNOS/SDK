use anyhow::Context;
use arcane_crash_protocol::{
    CRASH_STACK_CAPACITY, CRASH_STATE_EMPTY, CRASH_STATE_READY, CrashRecord, CrashSharedBlock,
};
use std::ffi::{OsStr, c_void};
use std::fs::{File, OpenOptions};
use std::mem::size_of;
use std::os::windows::ffi::OsStrExt;
use std::os::windows::io::AsRawHandle;
use std::os::windows::process::CommandExt;
use std::path::Path;
use std::process::{Command, Stdio};
use std::ptr::{addr_of, null, null_mut};
use std::sync::atomic::{AtomicBool, AtomicPtr, AtomicU32, AtomicU64, AtomicUsize, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};
use windows_sys::Win32::Foundation::{CloseHandle, HANDLE, INVALID_HANDLE_VALUE};
use windows_sys::Win32::Storage::FileSystem::WriteFile;
use windows_sys::Win32::System::Diagnostics::Debug::{
    AddVectoredExceptionHandler, EXCEPTION_CONTINUE_SEARCH, EXCEPTION_POINTERS,
    RemoveVectoredExceptionHandler,
};
use windows_sys::Win32::System::Memory::{
    CreateFileMappingW, FILE_MAP_ALL_ACCESS, MEM_COMMIT, MEMORY_BASIC_INFORMATION,
    MEMORY_MAPPED_VIEW_ADDRESS, MapViewOfFile, PAGE_GUARD, PAGE_NOACCESS, PAGE_READWRITE,
    UnmapViewOfFile, VirtualQuery,
};
use windows_sys::Win32::System::Threading::{
    CREATE_NO_WINDOW, CreateEventW, GetCurrentProcessId, GetCurrentThreadId, SetEvent,
    WaitForSingleObject,
};

const ACCESS_VIOLATION: u32 = 0xC000_0005;
const DUMP_WAIT_MS: u32 = 500;
const MAX_HOOKS: usize = 128;

static CRASH_LOG_HANDLE: AtomicUsize = AtomicUsize::new(0);
static CRASH_SHARED_BLOCK: AtomicPtr<CrashSharedBlock> = AtomicPtr::new(null_mut());
static CRASH_READY_EVENT: AtomicUsize = AtomicUsize::new(0);
static CRASH_COMPLETE_EVENT: AtomicUsize = AtomicUsize::new(0);
static CRASH_IN_HANDLER: AtomicBool = AtomicBool::new(false);
static CRASH_DUMP_WAIT_CLAIMED: AtomicBool = AtomicBool::new(false);
static CRASH_SEQUENCE: AtomicU32 = AtomicU32::new(0);
static CRASH_UI_THREAD_ID: AtomicU32 = AtomicU32::new(0);
static CRASH_SCREEN_GENERATION: AtomicU32 = AtomicU32::new(0);
static CRASH_WORLD_GENERATION: AtomicU32 = AtomicU32::new(0);
static CRASH_ACTIVE_HOOK_WORDS: [AtomicU32; 4] = [const { AtomicU32::new(0) }; 4];
static CRASH_EXECUTABLE_HASH_WORDS: [AtomicU32; 8] = [const { AtomicU32::new(0) }; 8];
static CRASH_SDK_HASH_WORDS: [AtomicU32; 8] = [const { AtomicU32::new(0) }; 8];
static CRASH_CLIENT_BASE: AtomicUsize = AtomicUsize::new(0);
static CRASH_CLIENT_SIZE: AtomicUsize = AtomicUsize::new(0);
static CRASH_SDK_BASE: AtomicUsize = AtomicUsize::new(0);
static CRASH_SDK_SIZE: AtomicUsize = AtomicUsize::new(0);
static CRASH_SIGNATURES: CrashSignatureSet = CrashSignatureSet {
    slots: [const { AtomicU64::new(0) }; 16],
};

struct CrashLine {
    bytes: [u8; 2048],
    len: usize,
}

impl CrashLine {
    const fn new() -> Self {
        Self {
            bytes: [0; 2048],
            len: 0,
        }
    }

    fn literal(&mut self, value: &[u8]) {
        self.push(value);
    }

    fn hex32(&mut self, value: u32) {
        const HEX: &[u8; 16] = b"0123456789ABCDEF";
        let mut encoded = [0u8; 8];
        for (index, slot) in encoded.iter_mut().enumerate() {
            *slot = HEX[((value >> ((7 - index) * 4)) & 0xF) as usize];
        }
        self.push(&encoded);
    }

    fn decimal_u32(&mut self, mut value: u32) {
        let mut encoded = [0u8; 10];
        let mut cursor = encoded.len();
        loop {
            cursor -= 1;
            encoded[cursor] = b'0' + (value % 10) as u8;
            value /= 10;
            if value == 0 {
                break;
            }
        }
        self.push(&encoded[cursor..]);
    }

    fn push(&mut self, value: &[u8]) {
        let remaining = self.bytes.len().saturating_sub(self.len);
        let count = remaining.min(value.len());
        self.bytes[self.len..self.len + count].copy_from_slice(&value[..count]);
        self.len += count;
    }

    fn as_bytes(&self) -> &[u8] {
        &self.bytes[..self.len]
    }
}

#[derive(Default)]
struct CrashSignatureSet {
    slots: [AtomicU64; 16],
}

impl CrashSignatureSet {
    fn claim(&self, fault: u32, access: u32, target: u32) -> bool {
        let signature = ((fault as u64) << 32) ^ ((access as u64) << 28) ^ target as u64;
        for slot in &self.slots {
            let observed = slot.load(Ordering::Acquire);
            if observed == signature {
                return false;
            }
            if observed == 0
                && slot
                    .compare_exchange(0, signature, Ordering::AcqRel, Ordering::Acquire)
                    .is_ok()
            {
                return true;
            }
        }
        false
    }
}

#[derive(Clone, Copy)]
pub struct CrashReporterCapabilities {
    text_enabled: bool,
    dump_enabled: bool,
}

impl CrashReporterCapabilities {
    const fn from_startup(text_ready: bool, ipc_ready: bool, helper_ready: bool) -> Self {
        Self {
            text_enabled: text_ready,
            dump_enabled: ipc_ready && helper_ready,
        }
    }

    pub const fn text_enabled(self) -> bool {
        self.text_enabled
    }

    pub const fn dump_enabled(self) -> bool {
        self.dump_enabled
    }

    pub const fn sdk_bootstrap_allowed(self) -> bool {
        true
    }
}

const fn handler_disposition(_exception_code: u32) -> i32 {
    windows_sys::Win32::System::Diagnostics::Debug::EXCEPTION_CONTINUE_SEARCH
}

struct OwnedHandle(HANDLE);

impl OwnedHandle {
    fn new(handle: HANDLE, operation: &'static str) -> anyhow::Result<Self> {
        if handle.is_null() {
            return Err(std::io::Error::last_os_error()).context(operation);
        }
        Ok(Self(handle))
    }
}

impl Drop for OwnedHandle {
    fn drop(&mut self) {
        unsafe {
            CloseHandle(self.0);
        }
    }
}

struct OwnedView(MEMORY_MAPPED_VIEW_ADDRESS);

impl OwnedView {
    fn map(mapping: HANDLE) -> anyhow::Result<Self> {
        let view = unsafe {
            MapViewOfFile(
                mapping,
                FILE_MAP_ALL_ACCESS,
                0,
                0,
                size_of::<CrashSharedBlock>(),
            )
        };
        if view.Value.is_null() {
            return Err(std::io::Error::last_os_error()).context("MapViewOfFile(crash block)");
        }
        Ok(Self(view))
    }

    fn block(&self) -> *mut CrashSharedBlock {
        self.0.Value.cast()
    }
}

impl Drop for OwnedView {
    fn drop(&mut self) {
        unsafe {
            UnmapViewOfFile(self.0);
        }
    }
}

struct CrashIpc {
    _mapping: OwnedHandle,
    ready: OwnedHandle,
    complete: OwnedHandle,
    view: OwnedView,
}

struct CrashIpcNames {
    mapping: String,
    ready: String,
    complete: String,
}

pub struct CrashReporterRuntime {
    _log_file: Option<File>,
    _ipc: Option<CrashIpc>,
    veh: *mut c_void,
    capabilities: CrashReporterCapabilities,
}

unsafe impl Send for CrashReporterRuntime {}

impl CrashReporterRuntime {
    pub fn install(module_handle: usize, module_dir: &Path) -> Self {
        let log_file = OpenOptions::new()
            .create(true)
            .append(true)
            .open(module_dir.join("arcane-sdk.crash.log"))
            .ok();
        let Some(log_file) = log_file else {
            return Self {
                _log_file: None,
                _ipc: None,
                veh: null_mut(),
                capabilities: CrashReporterCapabilities::from_startup(false, false, false),
            };
        };

        CRASH_LOG_HANDLE.store(log_file.as_raw_handle() as usize, Ordering::Release);
        CRASH_SDK_BASE.store(module_handle, Ordering::Release);
        CRASH_SDK_SIZE.store(image_size(module_handle).unwrap_or(0), Ordering::Release);
        CRASH_DUMP_WAIT_CLAIMED.store(false, Ordering::Release);

        let ipc_and_names = create_ipc().ok();
        let (ipc, helper_ready) = if let Some((ipc, names)) = ipc_and_names {
            if launch_reporter(module_dir, &names).is_ok() {
                CRASH_SHARED_BLOCK.store(ipc.view.block(), Ordering::Release);
                CRASH_READY_EVENT.store(ipc.ready.0 as usize, Ordering::Release);
                CRASH_COMPLETE_EVENT.store(ipc.complete.0 as usize, Ordering::Release);
                (Some(ipc), true)
            } else {
                (None, false)
            }
        } else {
            (None, false)
        };

        let veh = unsafe { AddVectoredExceptionHandler(1, Some(crash_vectored_handler)) };
        if veh.is_null() {
            clear_handler_resources();
            return Self {
                _log_file: Some(log_file),
                _ipc: None,
                veh,
                capabilities: CrashReporterCapabilities::from_startup(false, false, false),
            };
        }

        Self {
            _log_file: Some(log_file),
            _ipc: ipc,
            veh,
            capabilities: CrashReporterCapabilities::from_startup(true, helper_ready, helper_ready),
        }
    }

    pub const fn capabilities(&self) -> CrashReporterCapabilities {
        self.capabilities
    }
}

impl Drop for CrashReporterRuntime {
    fn drop(&mut self) {
        if !self.veh.is_null() {
            unsafe {
                RemoveVectoredExceptionHandler(self.veh);
            }
            self.veh = null_mut();
        }
        clear_handler_resources();
    }
}

fn clear_handler_resources() {
    CRASH_LOG_HANDLE.store(0, Ordering::Release);
    CRASH_SHARED_BLOCK.store(null_mut(), Ordering::Release);
    CRASH_READY_EVENT.store(0, Ordering::Release);
    CRASH_COMPLETE_EVENT.store(0, Ordering::Release);
}

fn wide(value: impl AsRef<OsStr>) -> Vec<u16> {
    value.as_ref().encode_wide().chain(Some(0)).collect()
}

fn create_ipc() -> anyhow::Result<(CrashIpc, CrashIpcNames)> {
    let pid = unsafe { GetCurrentProcessId() };
    let nonce = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_nanos();
    let names = CrashIpcNames {
        mapping: format!("Local\\ArcaneCrash-{pid}-{nonce:x}"),
        ready: format!("Local\\ArcaneCrashReady-{pid}-{nonce:x}"),
        complete: format!("Local\\ArcaneCrashComplete-{pid}-{nonce:x}"),
    };
    let mapping_name = wide(&names.mapping);
    let ready_name = wide(&names.ready);
    let complete_name = wide(&names.complete);
    let mapping = OwnedHandle::new(
        unsafe {
            CreateFileMappingW(
                INVALID_HANDLE_VALUE,
                null(),
                PAGE_READWRITE,
                0,
                size_of::<CrashSharedBlock>() as u32,
                mapping_name.as_ptr(),
            )
        },
        "CreateFileMappingW(crash block)",
    )?;
    let view = OwnedView::map(mapping.0)?;
    unsafe {
        std::ptr::write(
            view.block(),
            CrashSharedBlock {
                state: CRASH_STATE_EMPTY,
                sequence: 0,
                dump_attempted: 0,
                record: CrashRecord::new(),
            },
        );
    }
    let ready = OwnedHandle::new(
        unsafe { CreateEventW(null(), 1, 0, ready_name.as_ptr()) },
        "CreateEventW(crash ready)",
    )?;
    let complete = OwnedHandle::new(
        unsafe { CreateEventW(null(), 1, 0, complete_name.as_ptr()) },
        "CreateEventW(crash complete)",
    )?;
    Ok((
        CrashIpc {
            _mapping: mapping,
            ready,
            complete,
            view,
        },
        names,
    ))
}

fn launch_reporter(module_dir: &Path, names: &CrashIpcNames) -> anyhow::Result<()> {
    let pid = unsafe { GetCurrentProcessId() };
    let helper = module_dir.join("arcane-crash-reporter.exe");
    let output = module_dir.join("crashes");
    let child = Command::new(&helper)
        .args(["--pid", &pid.to_string(), "--mapping", &names.mapping])
        .args(["--ready-event", &names.ready])
        .args(["--complete-event", &names.complete])
        .arg("--output")
        .arg(output)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .creation_flags(CREATE_NO_WINDOW)
        .spawn()
        .with_context(|| format!("launch crash reporter {}", helper.display()))?;
    drop(child);
    Ok(())
}

fn image_size(module_base: usize) -> Option<usize> {
    if module_base == 0 {
        return None;
    }
    unsafe {
        let dos_magic = std::ptr::read_unaligned(module_base as *const u16);
        if dos_magic != 0x5A4D {
            return None;
        }
        let nt_offset = std::ptr::read_unaligned((module_base + 0x3C) as *const u32) as usize;
        let nt = module_base.checked_add(nt_offset)?;
        if std::ptr::read_unaligned(nt as *const u32) != 0x0000_4550 {
            return None;
        }
        let optional_header = nt.checked_add(24)?;
        Some(std::ptr::read_unaligned((optional_header + 56) as *const u32) as usize)
    }
}

pub fn set_client_image(base: usize, size: u32) {
    CRASH_CLIENT_BASE.store(base, Ordering::Release);
    CRASH_CLIENT_SIZE.store(size as usize, Ordering::Release);
}

pub fn set_ui_thread_id(thread_id: u32) {
    CRASH_UI_THREAD_ID.store(thread_id, Ordering::Release);
}

pub fn set_generations(screen: u32, world: u32) {
    CRASH_SCREEN_GENERATION.store(screen, Ordering::Release);
    CRASH_WORLD_GENERATION.store(world, Ordering::Release);
}

pub fn set_hook_active(index: usize, active: bool) {
    if index >= MAX_HOOKS {
        return;
    }
    let word = &CRASH_ACTIVE_HOOK_WORDS[index / 32];
    let mask = 1u32 << (index % 32);
    if active {
        word.fetch_or(mask, Ordering::AcqRel);
    } else {
        word.fetch_and(!mask, Ordering::AcqRel);
    }
}

#[cfg(test)]
pub fn active_hook_words() -> [u32; 4] {
    std::array::from_fn(|index| CRASH_ACTIVE_HOOK_WORDS[index].load(Ordering::Acquire))
}

pub fn clear_hook_activity() {
    for word in &CRASH_ACTIVE_HOOK_WORDS {
        word.store(0, Ordering::Release);
    }
}

pub fn set_release_hashes(executable: [u8; 32], sdk: [u8; 32]) {
    store_hash(&CRASH_EXECUTABLE_HASH_WORDS, executable);
    store_hash(&CRASH_SDK_HASH_WORDS, sdk);
}

fn store_hash(words: &[AtomicU32; 8], hash: [u8; 32]) {
    for index in 0..8 {
        let start = index * 4;
        words[index].store(
            u32::from_le_bytes([
                hash[start],
                hash[start + 1],
                hash[start + 2],
                hash[start + 3],
            ]),
            Ordering::Release,
        );
    }
}

fn load_hash(words: &[AtomicU32; 8]) -> [u8; 32] {
    let mut hash = [0u8; 32];
    for index in 0..8 {
        let start = index * 4;
        hash[start..start + 4].copy_from_slice(&words[index].load(Ordering::Acquire).to_le_bytes());
    }
    hash
}

fn is_fatal_exception(code: u32) -> bool {
    matches!(
        code,
        ACCESS_VIOLATION | 0xC000_0409 | 0xC000_00FD | 0xC000_001D | 0xC000_0094 | 0xC000_0096
    )
}

fn memory_is_readable(address: usize, length: usize) -> bool {
    if address == 0 || length == 0 {
        return false;
    }
    let Some(end) = address.checked_add(length) else {
        return false;
    };
    let mut cursor = address;
    while cursor < end {
        let mut info = MEMORY_BASIC_INFORMATION::default();
        let queried = unsafe {
            VirtualQuery(
                cursor as *const c_void,
                &mut info,
                size_of::<MEMORY_BASIC_INFORMATION>(),
            )
        };
        if queried == 0
            || info.State != MEM_COMMIT
            || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0
        {
            return false;
        }
        let Some(region_end) = (info.BaseAddress as usize).checked_add(info.RegionSize) else {
            return false;
        };
        if region_end <= cursor {
            return false;
        }
        cursor = region_end.min(end);
    }
    true
}

fn capture_stack(record: &mut CrashRecord) {
    record.stack[0] = record.registers.eip;
    record.stack_len = 1;
    let mut frame = record.registers.ebp as usize;
    while (record.stack_len as usize) < CRASH_STACK_CAPACITY {
        if !memory_is_readable(frame, 8) {
            break;
        }
        let next = unsafe { std::ptr::read_unaligned(frame as *const u32) } as usize;
        let return_address = unsafe { std::ptr::read_unaligned((frame + 4) as *const u32) };
        if return_address == 0 {
            break;
        }
        record.stack[record.stack_len as usize] = return_address;
        record.stack_len += 1;
        if next <= frame || next.saturating_sub(frame) > 1024 * 1024 {
            break;
        }
        frame = next;
    }
}

fn module_for_address(address: usize) -> (&'static [u8], usize) {
    let client_base = CRASH_CLIENT_BASE.load(Ordering::Acquire);
    let client_size = CRASH_CLIENT_SIZE.load(Ordering::Acquire);
    if address >= client_base && address < client_base.saturating_add(client_size) {
        return (b"Arcane.exe", client_base);
    }
    let sdk_base = CRASH_SDK_BASE.load(Ordering::Acquire);
    let sdk_size = CRASH_SDK_SIZE.load(Ordering::Acquire);
    if address >= sdk_base && address < sdk_base.saturating_add(sdk_size) {
        return (b"EWSF.EWS", sdk_base);
    }
    (b"<unknown>", 0)
}

fn fill_record(
    pointers: &EXCEPTION_POINTERS,
    exception: &windows_sys::Win32::System::Diagnostics::Debug::EXCEPTION_RECORD,
) -> CrashRecord {
    let context = unsafe { &*pointers.ContextRecord };
    let mut record = CrashRecord::new();
    record.process_id = unsafe { GetCurrentProcessId() };
    record.thread_id = unsafe { GetCurrentThreadId() };
    record.ui_thread_id = CRASH_UI_THREAD_ID.load(Ordering::Acquire);
    record.exception_code = exception.ExceptionCode as u32;
    record.exception_address = exception.ExceptionAddress as usize as u32;
    if record.exception_code == ACCESS_VIOLATION && exception.NumberParameters >= 2 {
        record.access_kind = exception.ExceptionInformation[0] as u32;
        record.access_target = exception.ExceptionInformation[1] as u32;
    }
    record.screen_generation = CRASH_SCREEN_GENERATION.load(Ordering::Acquire);
    record.world_generation = CRASH_WORLD_GENERATION.load(Ordering::Acquire);
    for (target, source) in record
        .active_hook_words
        .iter_mut()
        .zip(CRASH_ACTIVE_HOOK_WORDS.iter())
    {
        *target = source.load(Ordering::Acquire);
    }
    record.executable_sha256 = load_hash(&CRASH_EXECUTABLE_HASH_WORDS);
    record.sdk_sha256 = load_hash(&CRASH_SDK_HASH_WORDS);
    record.registers.eax = context.Eax;
    record.registers.ebx = context.Ebx;
    record.registers.ecx = context.Ecx;
    record.registers.edx = context.Edx;
    record.registers.esi = context.Esi;
    record.registers.edi = context.Edi;
    record.registers.ebp = context.Ebp;
    record.registers.esp = context.Esp;
    record.registers.eip = context.Eip;
    record.registers.eflags = context.EFlags;
    capture_stack(&mut record);
    record
}

fn format_crash_line(record: &CrashRecord) -> CrashLine {
    let mut line = CrashLine::new();
    let fault = record.exception_address as usize;
    let (module, module_base) = module_for_address(fault);
    line.literal(b"[CRASH] code=0x");
    line.hex32(record.exception_code);
    line.literal(b" thread=");
    line.decimal_u32(record.thread_id);
    line.literal(b" fault=0x");
    line.hex32(record.exception_address);
    line.literal(b" module=");
    line.literal(module);
    line.literal(b" base=0x");
    line.hex32(module_base as u32);
    line.literal(b" offset=0x");
    line.hex32(fault.wrapping_sub(module_base) as u32);
    if record.exception_code == ACCESS_VIOLATION {
        line.literal(b" access=");
        match record.access_kind {
            0 => line.literal(b"read"),
            1 => line.literal(b"write"),
            8 => line.literal(b"execute"),
            other => {
                line.literal(b"op0x");
                line.hex32(other);
            }
        }
        line.literal(b" target=0x");
        line.hex32(record.access_target);
    }
    line.literal(b" screen_gen=");
    line.decimal_u32(record.screen_generation);
    line.literal(b" world_gen=");
    line.decimal_u32(record.world_generation);
    line.literal(b"\r\n");
    line
}

struct HandlerGuard;

impl Drop for HandlerGuard {
    fn drop(&mut self) {
        CRASH_IN_HANDLER.store(false, Ordering::Release);
    }
}

unsafe extern "system" fn crash_vectored_handler(info: *mut EXCEPTION_POINTERS) -> i32 {
    if info.is_null() || CRASH_IN_HANDLER.swap(true, Ordering::AcqRel) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    let _guard = HandlerGuard;
    let pointers = unsafe { &*info };
    if pointers.ExceptionRecord.is_null() || pointers.ContextRecord.is_null() {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    let exception = unsafe { &*pointers.ExceptionRecord };
    let code = exception.ExceptionCode as u32;
    if !is_fatal_exception(code) {
        return handler_disposition(code);
    }

    let record = fill_record(pointers, exception);
    if !CRASH_SIGNATURES.claim(
        record.exception_address,
        record.access_kind,
        record.access_target,
    ) {
        return handler_disposition(code);
    }

    let line = format_crash_line(&record);
    let log = CRASH_LOG_HANDLE.load(Ordering::Acquire) as HANDLE;
    if !log.is_null() {
        let mut written = 0u32;
        unsafe {
            WriteFile(
                log,
                line.as_bytes().as_ptr(),
                line.as_bytes().len() as u32,
                &mut written,
                null_mut(),
            );
        }
    }

    let block = CRASH_SHARED_BLOCK.load(Ordering::Acquire);
    let ready = CRASH_READY_EVENT.load(Ordering::Acquire) as HANDLE;
    if !block.is_null() && !ready.is_null() {
        let state = unsafe { &*addr_of!((*block).state).cast::<AtomicU32>() };
        if state.load(Ordering::Acquire) == CRASH_STATE_EMPTY {
            unsafe {
                std::ptr::write_volatile(addr_of!((*block).record).cast_mut(), record);
                std::ptr::write_volatile(
                    addr_of!((*block).sequence).cast_mut(),
                    CRASH_SEQUENCE
                        .fetch_add(1, Ordering::AcqRel)
                        .wrapping_add(1),
                );
            }
            state.store(CRASH_STATE_READY, Ordering::Release);
            unsafe {
                SetEvent(ready);
            }
            if !CRASH_DUMP_WAIT_CLAIMED.swap(true, Ordering::AcqRel) {
                let complete = CRASH_COMPLETE_EVENT.load(Ordering::Acquire) as HANDLE;
                if !complete.is_null() {
                    unsafe {
                        WaitForSingleObject(complete, DUMP_WAIT_MS);
                    }
                }
            }
        }
    }

    handler_disposition(code)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn formats_crash_line_without_heap_growth() {
        let mut line = CrashLine::new();
        line.literal(b"[CRASH] code=0x");
        line.hex32(0xC0000005);
        line.literal(b" fault=0x");
        line.hex32(0x005A0941);
        assert_eq!(line.as_bytes(), b"[CRASH] code=0xC0000005 fault=0x005A0941");
    }

    #[test]
    fn deduplicates_module_offset_access_signature() {
        let signatures = CrashSignatureSet::default();
        assert!(signatures.claim(0x005A0941, 0, 0x0000000C));
        assert!(!signatures.claim(0x005A0941, 0, 0x0000000C));
        assert!(signatures.claim(0x0073322C, 0, 0x28080012));
    }

    #[test]
    fn missing_reporter_degrades_to_text_only_without_blocking_sdk() {
        let capabilities = CrashReporterCapabilities::from_startup(true, true, false);
        assert!(capabilities.text_enabled());
        assert!(!capabilities.dump_enabled());
        assert!(capabilities.sdk_bootstrap_allowed());
    }

    #[test]
    fn handler_decision_never_swallows_an_exception() {
        assert_eq!(
            handler_disposition(0xC0000005),
            windows_sys::Win32::System::Diagnostics::Debug::EXCEPTION_CONTINUE_SEARCH
        );
        assert_eq!(
            handler_disposition(0x0EEDFADE),
            windows_sys::Win32::System::Diagnostics::Debug::EXCEPTION_CONTINUE_SEARCH
        );
    }

    #[test]
    fn handler_hot_path_contains_no_heap_or_logger_calls() {
        let source = include_str!("crash_report.rs");
        let hot_path = source
            .split("fn memory_is_readable")
            .nth(1)
            .expect("crash hot path exists")
            .split("#[cfg(test)]")
            .next()
            .expect("crash hot path ends before tests");
        for forbidden in [
            "String::",
            "format!(",
            "OpenOptions",
            "Vec::",
            "Box::",
            "log::",
        ] {
            assert!(
                !hot_path.contains(forbidden),
                "crash hot path must remain allocation/logger free: {forbidden}"
            );
        }
    }

    #[test]
    fn formats_decimal_thread_id_without_heap_growth() {
        let mut line = CrashLine::new();
        line.literal(b" thread=");
        line.decimal_u32(15288);
        assert_eq!(line.as_bytes(), b" thread=15288");
    }
}
