use crate::{VerifiedClient, ffi};
use std::ffi::{CStr, CString, NulError, c_void};
use std::ptr::NonNull;
use windows_sys::Win32::Foundation::HMODULE;
use windows_sys::Win32::System::LibraryLoader::{
    GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
    GetModuleHandleExW, GetProcAddress,
};
const SYMBOL_PACKET_SEND: &[u8] = &[0xC6, 0x88, 0xAF, 0x44, 0x67, 0x11, 0x2B, 0x3E, 0xD0, 0xF5];
const SYMBOL_PACKET_RECV: &[u8] = &[0xC6, 0x88, 0xAF, 0x44, 0x67, 0x11, 0x2A, 0x3E, 0xDD, 0xE7];
const SYMBOL_PACKET_THIS: &[u8] = &[0xC6, 0x88, 0xAF, 0x44, 0x67, 0x11, 0x2C, 0x33, 0xD7, 0xE2];

type InstallTrampolineFn = unsafe extern "C" fn(
    target: *mut c_void,
    hook: *const c_void,
    len: u32,
    execute_original_bytes: i32,
) -> *mut ffi::ArcaneTrampolineHandle;
type RemoveTrampolineFn = unsafe extern "C" fn(handle: *mut ffi::ArcaneTrampolineHandle) -> i32;
type NativePacketCallFn = unsafe extern "C" fn(
    call_addr: *mut c_void,
    packet_this: *mut c_void,
    packet: *const i8,
) -> i32;
type NativeMotionListPushBackFn = unsafe extern "C" fn(list: *mut c_void, item: *mut c_void) -> i32;
type NativeEmoteActivateFn = unsafe extern "C" fn(local_id: u8) -> i32;
type NativeResolveCompanionSkillFn =
    unsafe extern "C" fn(resolve_addr: *mut c_void, mode: i32, skill_id: i32) -> *mut c_void;

#[derive(Debug, thiserror::Error)]
pub enum NativeBridgeError {
    #[error("missing manifest symbol {0}")]
    MissingSymbol(&'static str),
    #[error("runtime export {0} is unavailable")]
    MissingRuntimeExport(&'static str),
    #[error("failed installing trampoline hook at 0x{target:08X}")]
    TrampolineInstallFailed { target: usize },
    #[error("failed calling native packet {operation}")]
    NativePacketCallFailed { operation: &'static str },
    #[error("failed pushing a motion entry into the native list")]
    NativeMotionListPushBackFailed,
    #[error("failed activating native emote id 0x{local_id:02X}")]
    NativeEmoteActivateFailed { local_id: u8 },
    #[error("packet contains an interior NUL byte")]
    EmbeddedNul(#[from] NulError),
}

pub struct InstalledTrampoline {
    handle: NonNull<ffi::ArcaneTrampolineHandle>,
}

impl InstalledTrampoline {
    pub unsafe fn install(
        target: *mut c_void,
        hook: *const c_void,
        len: u32,
        execute_original_bytes: bool,
    ) -> Result<Self, NativeBridgeError> {
        let install = resolve_install_trampoline()?;
        let handle = unsafe { install(target, hook, len, i32::from(execute_original_bytes)) };
        let handle = NonNull::new(handle).ok_or(NativeBridgeError::TrampolineInstallFailed {
            target: target as usize,
        })?;
        Ok(Self { handle })
    }
}

impl Drop for InstalledTrampoline {
    fn drop(&mut self) {
        if let Ok(remove) = resolve_remove_trampoline() {
            unsafe {
                let _ = remove(self.handle.as_ptr());
            }
        }
    }
}

unsafe impl Send for InstalledTrampoline {}
unsafe impl Sync for InstalledTrampoline {}

#[derive(Debug, Clone)]
pub struct ClientPacketGateway {
    send_address: usize,
    recv_address: usize,
    packet_this_location: usize,
}

impl ClientPacketGateway {
    pub fn from_client(client: &VerifiedClient) -> Result<Self, NativeBridgeError> {
        let send_address = client
            .resolve_symbol_encoded(SYMBOL_PACKET_SEND)
            .ok_or(NativeBridgeError::MissingSymbol("PacketSend"))?;
        let recv_address = client
            .resolve_symbol_encoded(SYMBOL_PACKET_RECV)
            .ok_or(NativeBridgeError::MissingSymbol("PacketRecv"))?;
        let packet_this_location = client
            .resolve_symbol_location_encoded(SYMBOL_PACKET_THIS)
            .ok_or(NativeBridgeError::MissingSymbol("PacketThis"))?;

        Ok(Self {
            send_address,
            recv_address,
            packet_this_location,
        })
    }

    pub fn send(&self, packet: &str) -> Result<(), NativeBridgeError> {
        let packet = CString::new(packet)?;
        self.send_cstr(packet.as_c_str())
    }

    pub fn send_cstr(&self, packet: &CStr) -> Result<(), NativeBridgeError> {
        let send = resolve_native_packet_send()?;
        let ok = unsafe {
            send(
                self.send_address as *mut c_void,
                self.packet_this_location as *mut c_void,
                packet.as_ptr(),
            )
        };
        if ok == 0 {
            return Err(NativeBridgeError::NativePacketCallFailed { operation: "send" });
        }
        Ok(())
    }

    pub fn receive(&self, packet: &str) -> Result<(), NativeBridgeError> {
        let recv = resolve_native_packet_recv()?;
        let packet = CString::new(packet)?;
        let ok = unsafe {
            recv(
                self.recv_address as *mut c_void,
                self.packet_this_location as *mut c_void,
                packet.as_ptr(),
            )
        };
        if ok == 0 {
            return Err(NativeBridgeError::NativePacketCallFailed {
                operation: "receive",
            });
        }
        Ok(())
    }
}

/// Partner SP skill auto-cast ("green dot") accessor. Resolves a partner skill struct by id through
/// the client's skill registry (manifest symbol `PartnerSkillResolver` = `FUN_006e72a8`, mode 2) and
/// reads/writes the auto-cast flag at `+0x91`. The struct lives in the client's own heap and the SDK
/// runs in-process, so the resolved pointer is directly addressable. Returns/acts only when the
/// skill is currently registered (e.g. an SP partner is summoned). See memory
/// partner-skill-autocast-greendot.
#[derive(Debug, Clone)]
pub struct PartnerAutoCastAccessor {
    resolve_address: usize,
}

impl PartnerAutoCastAccessor {
    const PARTNER_SKILL_LIST_MODE: i32 = 2;
    const AUTO_CAST_FLAG_OFFSET: usize = 0x91;

    pub fn from_client(client: &VerifiedClient) -> Option<Self> {
        let resolve_address = client.resolve_symbol("PartnerSkillResolver")?;
        Some(Self { resolve_address })
    }

    fn resolve_struct(&self, skill_id: i32) -> Option<usize> {
        let resolve = resolve_native_companion_skill().ok()?;
        let ptr = unsafe {
            resolve(
                self.resolve_address as *mut c_void,
                Self::PARTNER_SKILL_LIST_MODE,
                skill_id,
            )
        };
        if ptr.is_null() {
            None
        } else {
            Some(ptr as usize)
        }
    }

    /// Reads the live auto-cast flag for `skill_id`. `None` if the skill is not registered.
    pub fn read(&self, skill_id: i32) -> Option<bool> {
        let base = self.resolve_struct(skill_id)?;
        let value =
            unsafe { core::ptr::read_volatile((base + Self::AUTO_CAST_FLAG_OFFSET) as *const u8) };
        Some(value != 0)
    }

    /// Writes the auto-cast flag for `skill_id` (1 = on, 0 = off). Returns `false` if the skill is
    /// not currently registered. The auto-cast loop and the green-dot render both treat any non-zero
    /// value as "on", so 0/1 is faithful.
    pub fn write(&self, skill_id: i32, on: bool) -> bool {
        let Some(base) = self.resolve_struct(skill_id) else {
            return false;
        };
        unsafe {
            core::ptr::write_volatile(
                (base + Self::AUTO_CAST_FLAG_OFFSET) as *mut u8,
                u8::from(on),
            );
        }
        true
    }
}

pub fn push_motion_list_item(
    list_address: usize,
    item_address: usize,
) -> Result<(), NativeBridgeError> {
    let push_back = resolve_native_motion_list_push_back()?;
    let ok = unsafe { push_back(list_address as *mut c_void, item_address as *mut c_void) };
    if ok == 0 {
        return Err(NativeBridgeError::NativeMotionListPushBackFailed);
    }
    Ok(())
}

pub fn activate_native_emote(local_id: u8) -> Result<(), NativeBridgeError> {
    let activate = resolve_native_emote_activate()?;
    let ok = unsafe { activate(local_id) };
    if ok == 0 {
        return Err(NativeBridgeError::NativeEmoteActivateFailed { local_id });
    }
    Ok(())
}

fn current_module() -> Result<HMODULE, NativeBridgeError> {
    let mut module = std::ptr::null_mut();
    let ok = unsafe {
        GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            current_module as usize as *const u16,
            &mut module,
        )
    };
    if ok == 0 || module.is_null() {
        return Err(NativeBridgeError::MissingRuntimeExport(
            "GetModuleHandleExW(current_module)",
        ));
    }
    Ok(module)
}

fn resolve_export(
    name: &'static [u8],
    label: &'static str,
) -> Result<*const c_void, NativeBridgeError> {
    let module = current_module()?;
    let symbol = unsafe { GetProcAddress(module, name.as_ptr()) };
    let symbol = symbol.ok_or(NativeBridgeError::MissingRuntimeExport(label))?;
    Ok(symbol as *const c_void)
}

fn resolve_install_trampoline() -> Result<InstallTrampolineFn, NativeBridgeError> {
    Ok(unsafe {
        std::mem::transmute(resolve_export(
            b"arcane_install_trampoline\0",
            "arcane_install_trampoline",
        )?)
    })
}

fn resolve_remove_trampoline() -> Result<RemoveTrampolineFn, NativeBridgeError> {
    Ok(unsafe {
        std::mem::transmute(resolve_export(
            b"arcane_remove_trampoline\0",
            "arcane_remove_trampoline",
        )?)
    })
}

fn resolve_native_packet_send() -> Result<NativePacketCallFn, NativeBridgeError> {
    Ok(unsafe {
        std::mem::transmute(resolve_export(
            b"arcane_native_packet_send\0",
            "arcane_native_packet_send",
        )?)
    })
}

fn resolve_native_packet_recv() -> Result<NativePacketCallFn, NativeBridgeError> {
    Ok(unsafe {
        std::mem::transmute(resolve_export(
            b"arcane_native_packet_recv\0",
            "arcane_native_packet_recv",
        )?)
    })
}

fn resolve_native_motion_list_push_back() -> Result<NativeMotionListPushBackFn, NativeBridgeError> {
    Ok(unsafe {
        std::mem::transmute(resolve_export(
            b"arcane_motion_list_push_back\0",
            "arcane_motion_list_push_back",
        )?)
    })
}

fn resolve_native_emote_activate() -> Result<NativeEmoteActivateFn, NativeBridgeError> {
    Ok(unsafe {
        std::mem::transmute(resolve_export(
            b"arcane_activate_native_emote\0",
            "arcane_activate_native_emote",
        )?)
    })
}

fn resolve_native_companion_skill() -> Result<NativeResolveCompanionSkillFn, NativeBridgeError> {
    Ok(unsafe {
        std::mem::transmute(resolve_export(
            b"arcane_resolve_companion_skill\0",
            "arcane_resolve_companion_skill",
        )?)
    })
}
