use arcane_crash_protocol::{CRASH_STATE_EMPTY, CRASH_STATE_READY, CrashRecord, CrashSharedBlock};
use std::ffi::{OsStr, c_void};
use std::os::windows::ffi::OsStrExt;
use std::os::windows::io::IntoRawHandle;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, ExitStatus};
use std::ptr::{addr_of, null, null_mut};
use std::sync::atomic::{AtomicPtr, AtomicU32, Ordering};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use windows_sys::Win32::Foundation::{CloseHandle, HANDLE, INVALID_HANDLE_VALUE};
use windows_sys::Win32::Storage::FileSystem::WriteFile;
use windows_sys::Win32::System::Diagnostics::Debug::{
    AddVectoredExceptionHandler, CONTEXT, EXCEPTION_CONTINUE_SEARCH, EXCEPTION_POINTERS,
    ExceptionStream, MINIDUMP_DIRECTORY, MINIDUMP_EXCEPTION_STREAM, MiniDumpReadDumpStream,
    SEM_FAILCRITICALERRORS, SEM_NOGPFAULTERRORBOX, SetErrorMode,
};
use windows_sys::Win32::System::Memory::{
    CreateFileMappingW, FILE_MAP_ALL_ACCESS, MEMORY_MAPPED_VIEW_ADDRESS, MapViewOfFile,
    PAGE_READWRITE, UnmapViewOfFile,
};
use windows_sys::Win32::System::Threading::{
    CreateEventW, EVENT_ALL_ACCESS, GetCurrentProcessId, GetCurrentThreadId, OpenEventW, SetEvent,
    WaitForSingleObject,
};

const TEST_NAME: &str =
    "controlled_access_violation_writes_readable_dump_and_preserves_disposition";
const ACCESS_VIOLATION: u32 = 0xC0000005;

static CHILD_BLOCK: AtomicPtr<CrashSharedBlock> = AtomicPtr::new(null_mut());
static CHILD_READY_EVENT: AtomicPtr<c_void> = AtomicPtr::new(null_mut());
static CHILD_COMPLETE_EVENT: AtomicPtr<c_void> = AtomicPtr::new(null_mut());
static CHILD_LOG: AtomicPtr<c_void> = AtomicPtr::new(null_mut());

struct OwnedHandle(HANDLE);

impl OwnedHandle {
    fn new(handle: HANDLE, what: &str) -> Self {
        assert!(
            !handle.is_null(),
            "{what} failed: {}",
            std::io::Error::last_os_error()
        );
        Self(handle)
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
    fn block(&self) -> *mut CrashSharedBlock {
        self.0.Value.cast()
    }
}

struct TempOutput(PathBuf);

impl Drop for TempOutput {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

impl Drop for OwnedView {
    fn drop(&mut self) {
        unsafe {
            UnmapViewOfFile(self.0);
        }
    }
}

fn wide(value: impl AsRef<OsStr>) -> Vec<u16> {
    value.as_ref().encode_wide().chain(Some(0)).collect()
}

unsafe extern "system" fn child_veh(info: *mut EXCEPTION_POINTERS) -> i32 {
    if info.is_null() {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    let pointers = unsafe { &*info };
    if pointers.ExceptionRecord.is_null() || pointers.ContextRecord.is_null() {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    let exception = unsafe { &*pointers.ExceptionRecord };
    if exception.ExceptionCode as u32 != ACCESS_VIOLATION {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    let block = CHILD_BLOCK.load(Ordering::Acquire);
    if block.is_null() {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    let state = unsafe { &*addr_of!((*block).state).cast::<AtomicU32>() };
    if state.load(Ordering::Acquire) != CRASH_STATE_EMPTY {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    let context = unsafe { &*pointers.ContextRecord };
    let mut record = CrashRecord::new();
    record.process_id = unsafe { GetCurrentProcessId() };
    record.thread_id = unsafe { GetCurrentThreadId() };
    record.exception_code = exception.ExceptionCode as u32;
    record.exception_address = context.Eip;
    if exception.NumberParameters >= 2 {
        record.access_kind = exception.ExceptionInformation[0] as u32;
        record.access_target = exception.ExceptionInformation[1] as u32;
    }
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

    unsafe {
        std::ptr::write_volatile(addr_of!((*block).record).cast_mut(), record);
        std::ptr::write_volatile(addr_of!((*block).sequence).cast_mut(), 1);
    }

    let line = b"[CRASH] code=0xC0000005 target=0x00000000\r\n";
    let log = CHILD_LOG.load(Ordering::Acquire);
    if !log.is_null() {
        let mut written = 0;
        unsafe {
            WriteFile(
                log,
                line.as_ptr(),
                line.len() as u32,
                &mut written,
                null_mut(),
            );
        }
    }

    state.store(CRASH_STATE_READY, Ordering::Release);
    let ready = CHILD_READY_EVENT.load(Ordering::Acquire);
    if !ready.is_null() {
        unsafe {
            SetEvent(ready);
        }
    }
    let complete = CHILD_COMPLETE_EVENT.load(Ordering::Acquire);
    if !complete.is_null() {
        unsafe {
            WaitForSingleObject(complete, 10_000);
        }
    }
    EXCEPTION_CONTINUE_SEARCH
}

fn run_child() -> ! {
    unsafe {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    }

    let mapping_name = std::env::var("ARCANE_CRASH_MAPPING").unwrap();
    let ready_name = std::env::var("ARCANE_CRASH_READY").unwrap();
    let complete_name = std::env::var("ARCANE_CRASH_COMPLETE").unwrap();
    let log_path = PathBuf::from(std::env::var_os("ARCANE_CRASH_LOG").unwrap());

    let mapping = OwnedHandle::new(
        unsafe {
            windows_sys::Win32::System::Memory::OpenFileMappingW(
                FILE_MAP_ALL_ACCESS,
                0,
                wide(&mapping_name).as_ptr(),
            )
        },
        "OpenFileMappingW(child)",
    );
    let view = OwnedView(unsafe {
        MapViewOfFile(
            mapping.0,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            size_of::<CrashSharedBlock>(),
        )
    });
    assert!(!view.0.Value.is_null(), "MapViewOfFile(child) failed");
    let ready = OwnedHandle::new(
        unsafe { OpenEventW(EVENT_ALL_ACCESS, 0, wide(&ready_name).as_ptr()) },
        "OpenEventW(ready)",
    );
    let complete = OwnedHandle::new(
        unsafe { OpenEventW(EVENT_ALL_ACCESS, 0, wide(&complete_name).as_ptr()) },
        "OpenEventW(complete)",
    );
    let log = std::fs::File::create(log_path).unwrap().into_raw_handle();

    CHILD_BLOCK.store(view.block(), Ordering::Release);
    CHILD_READY_EVENT.store(ready.0, Ordering::Release);
    CHILD_COMPLETE_EVENT.store(complete.0, Ordering::Release);
    CHILD_LOG.store(log, Ordering::Release);
    let handler = unsafe { AddVectoredExceptionHandler(1, Some(child_veh)) };
    assert!(!handler.is_null(), "AddVectoredExceptionHandler failed");

    unsafe {
        core::arch::asm!("mov dword ptr [eax], 1", in("eax") 0u32);
    }
    std::process::abort();
}

fn wait_child(child: &mut Child, deadline: Instant, label: &str) -> ExitStatus {
    loop {
        if let Some(status) = child.try_wait().unwrap() {
            return status;
        }
        if Instant::now() >= deadline {
            let _ = child.kill();
            panic!("{label} exceeded the integration-test deadline");
        }
        std::thread::sleep(Duration::from_millis(20));
    }
}

fn assert_dump_matches_record(path: &Path, record: &CrashRecord) {
    let bytes = std::fs::read(path).unwrap();
    assert!(!bytes.is_empty(), "minidump is empty");
    let mut directory: *mut MINIDUMP_DIRECTORY = null_mut();
    let mut stream: *mut c_void = null_mut();
    let mut stream_size = 0u32;
    let found = unsafe {
        MiniDumpReadDumpStream(
            bytes.as_ptr().cast(),
            ExceptionStream as u32,
            &mut directory,
            &mut stream,
            &mut stream_size,
        )
    };
    assert_ne!(found, 0, "minidump has no exception stream");
    assert!(stream_size as usize >= size_of::<MINIDUMP_EXCEPTION_STREAM>());

    let exception_stream = stream.cast::<MINIDUMP_EXCEPTION_STREAM>();
    let thread_id = unsafe { std::ptr::read_unaligned(addr_of!((*exception_stream).ThreadId)) };
    let exception_code = unsafe {
        std::ptr::read_unaligned(addr_of!((*exception_stream).ExceptionRecord.ExceptionCode))
    };
    let exception_address = unsafe {
        std::ptr::read_unaligned(addr_of!(
            (*exception_stream).ExceptionRecord.ExceptionAddress
        ))
    };
    let context_location =
        unsafe { std::ptr::read_unaligned(addr_of!((*exception_stream).ThreadContext)) };
    assert_eq!(thread_id, record.thread_id);
    assert_eq!(exception_code, record.exception_code);
    assert_eq!(exception_address as u32, record.exception_address);
    assert!(context_location.DataSize as usize >= size_of::<CONTEXT>());
    let context_end = context_location.Rva as usize + size_of::<CONTEXT>();
    assert!(
        context_end <= bytes.len(),
        "context RVA is outside the dump"
    );
    let context = unsafe {
        std::ptr::read_unaligned(
            bytes
                .as_ptr()
                .add(context_location.Rva as usize)
                .cast::<CONTEXT>(),
        )
    };
    assert_eq!(context.Eip, record.registers.eip);
}

use std::mem::size_of;

#[test]
fn controlled_access_violation_writes_readable_dump_and_preserves_disposition() {
    if std::env::var_os("ARCANE_CRASH_TEST_CHILD").is_some() {
        run_child();
    }

    let unique = format!(
        "{}-{}",
        std::process::id(),
        SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap()
            .as_nanos()
    );
    let mapping_name = format!("Local\\ArcaneCrash-{unique}");
    let ready_name = format!("Local\\ArcaneCrashReady-{unique}");
    let complete_name = format!("Local\\ArcaneCrashComplete-{unique}");
    let output = std::env::temp_dir().join(format!("arcane-crash-reporter-{unique}"));
    std::fs::create_dir_all(&output).unwrap();
    let _output_cleanup = TempOutput(output.clone());
    let log_path = output.join("arcane-sdk.crash.log");

    let mapping = OwnedHandle::new(
        unsafe {
            CreateFileMappingW(
                INVALID_HANDLE_VALUE,
                null(),
                PAGE_READWRITE,
                0,
                size_of::<CrashSharedBlock>() as u32,
                wide(&mapping_name).as_ptr(),
            )
        },
        "CreateFileMappingW",
    );
    let view = OwnedView(unsafe {
        MapViewOfFile(
            mapping.0,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            size_of::<CrashSharedBlock>(),
        )
    });
    assert!(!view.0.Value.is_null(), "MapViewOfFile(parent) failed");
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
    let _ready = OwnedHandle::new(
        unsafe { CreateEventW(null(), 1, 0, wide(&ready_name).as_ptr()) },
        "CreateEventW(ready)",
    );
    let _complete = OwnedHandle::new(
        unsafe { CreateEventW(null(), 1, 0, wide(&complete_name).as_ptr()) },
        "CreateEventW(complete)",
    );

    let mut child = Command::new(std::env::current_exe().unwrap())
        .arg("--exact")
        .arg(TEST_NAME)
        .arg("--nocapture")
        .env("ARCANE_CRASH_TEST_CHILD", "1")
        .env("ARCANE_CRASH_MAPPING", &mapping_name)
        .env("ARCANE_CRASH_READY", &ready_name)
        .env("ARCANE_CRASH_COMPLETE", &complete_name)
        .env("ARCANE_CRASH_LOG", &log_path)
        .spawn()
        .unwrap();

    let mut reporter = Command::new(env!("CARGO_BIN_EXE_arcane-crash-reporter"))
        .args([
            "--pid",
            &child.id().to_string(),
            "--mapping",
            &mapping_name,
            "--ready-event",
            &ready_name,
            "--complete-event",
            &complete_name,
            "--output",
        ])
        .arg(&output)
        .spawn()
        .unwrap();

    let deadline = Instant::now() + Duration::from_secs(10);
    let reporter_status = wait_child(&mut reporter, deadline, "reporter");
    let child_status = wait_child(&mut child, deadline, "controlled crash child");
    assert!(
        reporter_status.success(),
        "reporter failed: {reporter_status}"
    );
    assert_eq!(
        child_status.code().map(|code| code as u32),
        Some(ACCESS_VIOLATION),
        "the child exception disposition changed: {child_status}"
    );

    let record = unsafe { std::ptr::read_volatile(addr_of!((*view.block()).record)) };
    let log = std::fs::read_to_string(&log_path).unwrap();
    assert_eq!(log.lines().count(), 1, "expected one fixed crash line");
    let dumps: Vec<_> = std::fs::read_dir(&output)
        .unwrap()
        .filter_map(Result::ok)
        .map(|entry| entry.path())
        .filter(|path| path.extension() == Some(OsStr::new("dmp")))
        .collect();
    assert_eq!(dumps.len(), 1, "expected one minidump: {dumps:?}");
    assert_dump_matches_record(&dumps[0], &record);
}
