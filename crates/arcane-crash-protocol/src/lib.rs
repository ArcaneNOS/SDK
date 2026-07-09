#![no_std]

pub const CRASH_PROTOCOL_MAGIC: u32 = 0x4853_5243;
pub const CRASH_PROTOCOL_VERSION: u32 = 1;
pub const CRASH_STACK_CAPACITY: usize = 32;
pub const CRASH_STATE_EMPTY: u32 = 0;
pub const CRASH_STATE_READY: u32 = 1;
pub const CRASH_STATE_COMPLETE: u32 = 2;

#[repr(C, align(4))]
#[derive(Clone, Copy, Default)]
pub struct CrashRegistersX86 {
    pub eax: u32,
    pub ebx: u32,
    pub ecx: u32,
    pub edx: u32,
    pub esi: u32,
    pub edi: u32,
    pub ebp: u32,
    pub esp: u32,
    pub eip: u32,
    pub eflags: u32,
}

#[repr(C, align(4))]
#[derive(Clone, Copy)]
pub struct CrashRecord {
    pub magic: u32,
    pub version: u32,
    pub process_id: u32,
    pub thread_id: u32,
    pub ui_thread_id: u32,
    pub exception_code: u32,
    pub exception_address: u32,
    pub access_kind: u32,
    pub access_target: u32,
    pub screen_generation: u32,
    pub world_generation: u32,
    pub active_hook_words: [u32; 4],
    pub executable_sha256: [u8; 32],
    pub sdk_sha256: [u8; 32],
    pub registers: CrashRegistersX86,
    pub stack_len: u32,
    pub stack: [u32; CRASH_STACK_CAPACITY],
}

impl CrashRecord {
    pub const fn new() -> Self {
        Self {
            magic: CRASH_PROTOCOL_MAGIC,
            version: CRASH_PROTOCOL_VERSION,
            process_id: 0,
            thread_id: 0,
            ui_thread_id: 0,
            exception_code: 0,
            exception_address: 0,
            access_kind: 0,
            access_target: 0,
            screen_generation: 0,
            world_generation: 0,
            active_hook_words: [0; 4],
            executable_sha256: [0; 32],
            sdk_sha256: [0; 32],
            registers: CrashRegistersX86 {
                eax: 0,
                ebx: 0,
                ecx: 0,
                edx: 0,
                esi: 0,
                edi: 0,
                ebp: 0,
                esp: 0,
                eip: 0,
                eflags: 0,
            },
            stack_len: 0,
            stack: [0; CRASH_STACK_CAPACITY],
        }
    }
}

impl Default for CrashRecord {
    fn default() -> Self {
        Self::new()
    }
}

#[repr(C, align(4))]
pub struct CrashSharedBlock {
    pub state: u32,
    pub sequence: u32,
    pub dump_attempted: u32,
    pub record: CrashRecord,
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::mem::{align_of, size_of};

    #[test]
    fn shared_layout_is_fixed_and_four_byte_aligned() {
        assert_eq!(align_of::<CrashSharedBlock>(), 4);
        assert_eq!(size_of::<CrashRegistersX86>(), 40);
        assert_eq!(size_of::<CrashRecord>(), 296);
        assert_eq!(size_of::<CrashSharedBlock>(), 308);
    }

    #[test]
    fn new_record_has_protocol_identity() {
        let record = CrashRecord::new();
        assert_eq!(record.magic, CRASH_PROTOCOL_MAGIC);
        assert_eq!(record.version, CRASH_PROTOCOL_VERSION);
    }
}
