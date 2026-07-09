use anyhow::{Context, ensure};
use arcane_crash_protocol::{
    CRASH_PROTOCOL_MAGIC, CRASH_PROTOCOL_VERSION, CRASH_STATE_COMPLETE, CRASH_STATE_READY,
    CrashSharedBlock,
};
use std::ffi::{OsStr, c_void};
use std::os::windows::ffi::OsStrExt;
use std::os::windows::io::AsRawHandle;
use std::ptr::{addr_of, null};
use std::sync::atomic::{AtomicU32, Ordering};
use windows_sys::Win32::Foundation::{CloseHandle, HANDLE, WAIT_FAILED, WAIT_OBJECT_0};
use windows_sys::Win32::System::Diagnostics::Debug::{
    CONTEXT, CONTEXT_FULL_X86, EXCEPTION_POINTERS, EXCEPTION_RECORD,
    MINIDUMP_EXCEPTION_INFORMATION, MiniDumpIgnoreInaccessibleMemory,
    MiniDumpWithIndirectlyReferencedMemory, MiniDumpWithThreadInfo, MiniDumpWithUnloadedModules,
    MiniDumpWriteDump,
};
use windows_sys::Win32::System::Memory::{
    FILE_MAP_ALL_ACCESS, MEMORY_MAPPED_VIEW_ADDRESS, MapViewOfFile, OpenFileMappingW,
    UnmapViewOfFile,
};
use windows_sys::Win32::System::Threading::{
    EVENT_ALL_ACCESS, INFINITE, OpenEventW, OpenProcess, PROCESS_DUP_HANDLE,
    PROCESS_QUERY_INFORMATION, PROCESS_VM_READ, SetEvent, WaitForMultipleObjects,
};

const PROCESS_SYNCHRONIZE: u32 = 0x0010_0000;
const ACCESS_VIOLATION: u32 = 0xC000_0005;

struct OwnedHandle(HANDLE);

impl OwnedHandle {
    fn open(handle: HANDLE, what: &str) -> anyhow::Result<Self> {
        if handle.is_null() {
            return Err(std::io::Error::last_os_error()).context(what.to_owned());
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

struct CompletionSignal {
    block: *mut CrashSharedBlock,
    event: HANDLE,
}

impl Drop for CompletionSignal {
    fn drop(&mut self) {
        if !self.block.is_null() {
            let state = unsafe { &*addr_of!((*self.block).state).cast::<AtomicU32>() };
            state.store(CRASH_STATE_COMPLETE, Ordering::Release);
        }
        unsafe {
            SetEvent(self.event);
        }
    }
}

fn wide(value: impl AsRef<OsStr>) -> Vec<u16> {
    value.as_ref().encode_wide().chain(Some(0)).collect()
}

use std::mem::size_of;

pub struct ReporterArgs {
    pub pid: u32,
    pub mapping: String,
    pub ready_event: String,
    pub complete_event: String,
    pub output: std::path::PathBuf,
}

impl ReporterArgs {
    pub fn parse<I, S>(args: I) -> anyhow::Result<Self>
    where
        I: IntoIterator<Item = S>,
        S: Into<std::ffi::OsString>,
    {
        let mut values = args.into_iter().map(Into::into);
        let _program = values.next();
        let mut pid = None;
        let mut mapping = None;
        let mut ready_event = None;
        let mut complete_event = None;
        let mut output = None;

        while let Some(key) = values.next() {
            let value = values
                .next()
                .with_context(|| format!("missing value for {}", key.to_string_lossy()))?;
            match key.to_string_lossy().as_ref() {
                "--pid" => {
                    ensure!(pid.is_none(), "duplicate --pid");
                    pid = Some(
                        value
                            .to_string_lossy()
                            .parse::<u32>()
                            .context("invalid --pid")?,
                    );
                }
                "--mapping" => {
                    ensure!(mapping.is_none(), "duplicate --mapping");
                    mapping = Some(value.to_string_lossy().into_owned());
                }
                "--ready-event" => {
                    ensure!(ready_event.is_none(), "duplicate --ready-event");
                    ready_event = Some(value.to_string_lossy().into_owned());
                }
                "--complete-event" => {
                    ensure!(complete_event.is_none(), "duplicate --complete-event");
                    complete_event = Some(value.to_string_lossy().into_owned());
                }
                "--output" => {
                    ensure!(output.is_none(), "duplicate --output");
                    output = Some(std::path::PathBuf::from(value));
                }
                other => anyhow::bail!("unknown reporter switch {other}"),
            }
        }

        let pid = pid.context("missing --pid")?;
        ensure!(pid != 0, "--pid must be non-zero");
        let mapping = mapping.context("missing --mapping")?;
        let ready_event = ready_event.context("missing --ready-event")?;
        let complete_event = complete_event.context("missing --complete-event")?;
        let output = output.context("missing --output")?;
        ensure!(!mapping.is_empty(), "--mapping must not be empty");
        ensure!(!ready_event.is_empty(), "--ready-event must not be empty");
        ensure!(
            !complete_event.is_empty(),
            "--complete-event must not be empty"
        );

        Ok(Self {
            pid,
            mapping,
            ready_event,
            complete_event,
            output,
        })
    }
}

pub fn dump_file_name(record: &arcane_crash_protocol::CrashRecord) -> String {
    format!(
        "Arcane-{}-{}-{:08X}-{:08X}.dmp",
        record.process_id, record.thread_id, record.exception_code, record.exception_address,
    )
}

pub fn run(args: ReporterArgs) -> anyhow::Result<()> {
    let mapping_name = wide(&args.mapping);
    let ready_name = wide(&args.ready_event);
    let complete_name = wide(&args.complete_event);
    let mapping = OwnedHandle::open(
        unsafe { OpenFileMappingW(FILE_MAP_ALL_ACCESS, 0, mapping_name.as_ptr()) },
        "OpenFileMappingW(crash block)",
    )?;
    let view = OwnedView::map(mapping.0)?;
    let ready = OwnedHandle::open(
        unsafe { OpenEventW(EVENT_ALL_ACCESS, 0, ready_name.as_ptr()) },
        "OpenEventW(ready)",
    )?;
    let complete = OwnedHandle::open(
        unsafe { OpenEventW(EVENT_ALL_ACCESS, 0, complete_name.as_ptr()) },
        "OpenEventW(complete)",
    )?;
    let process = OwnedHandle::open(
        unsafe {
            OpenProcess(
                PROCESS_QUERY_INFORMATION
                    | PROCESS_VM_READ
                    | PROCESS_DUP_HANDLE
                    | PROCESS_SYNCHRONIZE,
                0,
                args.pid,
            )
        },
        "OpenProcess(crashing client)",
    )?;

    let wait_handles = [ready.0, process.0];
    let wait = unsafe { WaitForMultipleObjects(2, wait_handles.as_ptr(), 0, INFINITE) };
    if wait == WAIT_OBJECT_0 + 1 {
        return Ok(());
    }
    if wait == WAIT_FAILED {
        return Err(std::io::Error::last_os_error()).context("WaitForMultipleObjects");
    }
    ensure!(wait == WAIT_OBJECT_0, "unexpected wait result {wait}");

    let block = view.block();
    let _completion = CompletionSignal {
        block,
        event: complete.0,
    };
    let state = unsafe { &*addr_of!((*block).state).cast::<AtomicU32>() };
    ensure!(
        state.load(Ordering::Acquire) == CRASH_STATE_READY,
        "crash block was signaled without a ready record"
    );
    let record = unsafe { std::ptr::read_volatile(addr_of!((*block).record)) };
    ensure!(
        record.magic == CRASH_PROTOCOL_MAGIC,
        "invalid crash protocol magic"
    );
    ensure!(
        record.version == CRASH_PROTOCOL_VERSION,
        "unsupported crash protocol version {}",
        record.version
    );
    ensure!(
        record.process_id == args.pid,
        "crash record PID {} does not match reporter PID {}",
        record.process_id,
        args.pid
    );

    let dump_attempted = unsafe { &*addr_of!((*block).dump_attempted).cast::<AtomicU32>() };
    if dump_attempted
        .compare_exchange(0, 1, Ordering::AcqRel, Ordering::Acquire)
        .is_err()
    {
        return Ok(());
    }

    std::fs::create_dir_all(&args.output)
        .with_context(|| format!("create crash output directory {}", args.output.display()))?;
    let dump_path = args.output.join(dump_file_name(&record));
    let mut context = CONTEXT {
        ContextFlags: CONTEXT_FULL_X86,
        ..Default::default()
    };
    context.Eax = record.registers.eax;
    context.Ebx = record.registers.ebx;
    context.Ecx = record.registers.ecx;
    context.Edx = record.registers.edx;
    context.Esi = record.registers.esi;
    context.Edi = record.registers.edi;
    context.Ebp = record.registers.ebp;
    context.Esp = record.registers.esp;
    context.Eip = record.registers.eip;
    context.EFlags = record.registers.eflags;

    let mut exception_record = EXCEPTION_RECORD {
        ExceptionCode: record.exception_code as i32,
        ExceptionAddress: record.exception_address as usize as *mut c_void,
        ..Default::default()
    };
    if record.exception_code == ACCESS_VIOLATION {
        exception_record.NumberParameters = 2;
        exception_record.ExceptionInformation[0] = record.access_kind as usize;
        exception_record.ExceptionInformation[1] = record.access_target as usize;
    }
    let mut exception_pointers = EXCEPTION_POINTERS {
        ExceptionRecord: &mut exception_record,
        ContextRecord: &mut context,
    };
    let exception_information = MINIDUMP_EXCEPTION_INFORMATION {
        ThreadId: record.thread_id,
        ExceptionPointers: &mut exception_pointers,
        ClientPointers: 0,
    };
    let dump_type = MiniDumpWithThreadInfo
        | MiniDumpWithUnloadedModules
        | MiniDumpWithIndirectlyReferencedMemory
        | MiniDumpIgnoreInaccessibleMemory;

    let dump = std::fs::File::create(&dump_path)
        .with_context(|| format!("create minidump {}", dump_path.display()))?;
    let wrote_dump = unsafe {
        MiniDumpWriteDump(
            process.0,
            args.pid,
            dump.as_raw_handle(),
            dump_type,
            &exception_information,
            null(),
            null(),
        )
    };
    let write_error = if wrote_dump == 0 {
        Some(std::io::Error::last_os_error())
    } else {
        None
    };
    drop(dump);

    if let Some(error) = write_error {
        let _ = std::fs::remove_file(&dump_path);
        return Err(error).with_context(|| format!("write minidump {}", dump_path.display()));
    }
    let length = std::fs::metadata(&dump_path)
        .with_context(|| format!("stat minidump {}", dump_path.display()))?
        .len();
    if length == 0 {
        let _ = std::fs::remove_file(&dump_path);
        anyhow::bail!("MiniDumpWriteDump created an empty file");
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_exact_reporter_arguments() {
        let args = ReporterArgs::parse([
            "reporter",
            "--pid",
            "42",
            "--mapping",
            "Local\\ArcaneCrash-42-ab",
            "--ready-event",
            "Local\\ArcaneCrashReady-42-ab",
            "--complete-event",
            "Local\\ArcaneCrashComplete-42-ab",
            "--output",
            r"C:\Arcane\crashes",
        ])
        .unwrap();
        assert_eq!(args.pid, 42);
        assert_eq!(args.output, std::path::PathBuf::from(r"C:\Arcane\crashes"));
    }

    #[test]
    fn dump_name_is_stable_and_collision_resistant() {
        let record = arcane_crash_protocol::CrashRecord {
            process_id: 42,
            thread_id: 7,
            exception_code: 0xC0000005,
            exception_address: 0x005A0941,
            ..Default::default()
        };
        assert_eq!(dump_file_name(&record), "Arcane-42-7-C0000005-005A0941.dmp");
    }

    fn valid_args() -> Vec<&'static str> {
        vec![
            "reporter",
            "--pid",
            "42",
            "--mapping",
            "mapping",
            "--ready-event",
            "ready",
            "--complete-event",
            "complete",
            "--output",
            "output",
        ]
    }

    #[test]
    fn rejects_zero_pid() {
        let mut args = valid_args();
        args[2] = "0";
        assert!(ReporterArgs::parse(args).is_err());
    }

    #[test]
    fn rejects_duplicate_switch() {
        let mut args = valid_args();
        args.extend(["--pid", "43"]);
        assert!(ReporterArgs::parse(args).is_err());
    }

    #[test]
    fn rejects_positional_argument() {
        let mut args = valid_args();
        args.extend(["unexpected", "value"]);
        assert!(ReporterArgs::parse(args).is_err());
    }

    #[test]
    fn rejects_missing_value() {
        let mut args = valid_args();
        args.pop();
        assert!(ReporterArgs::parse(args).is_err());
    }
}
