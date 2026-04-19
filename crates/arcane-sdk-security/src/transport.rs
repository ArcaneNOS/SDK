use crate::aead::SessionAead;
use anyhow::Context;
use hkdf::Hkdf;
use once_cell::sync::Lazy;
use p256::ecdh::EphemeralSecret;
use p256::elliptic_curve::rand_core::OsRng;
use p256::{EncodedPoint, PublicKey};
use parking_lot::Mutex;
use sha2::{Digest, Sha256};
use std::collections::HashMap;
use std::ffi::c_void;
use std::mem::{size_of, transmute};
use std::ptr::{copy_nonoverlapping, null, null_mut};
use std::slice;
use windows_sys::Win32::Foundation::NTSTATUS;
use windows_sys::Win32::Networking::WinSock::{
    FD_SET, INVALID_SOCKET, SEND_RECV_FLAGS, SOCKADDR, SOCKADDR_IN, SOCKET, SOCKET_ERROR, TIMEVAL,
    WSAEWOULDBLOCK, WSAGetLastError, getpeername, getsockname, select,
};
use windows_sys::Win32::Security::Cryptography::{
    BCRYPT_OAEP_PADDING_INFO, BCRYPT_PAD_OAEP, BCRYPT_RSA_ALGORITHM, BCRYPT_RSAKEY_BLOB,
    BCRYPT_RSAPUBLIC_BLOB, BCRYPT_RSAPUBLIC_MAGIC, BCRYPT_SHA256_ALGORITHM,
    BCRYPT_USE_SYSTEM_PREFERRED_RNG, BCryptCloseAlgorithmProvider, BCryptDestroyKey, BCryptEncrypt,
    BCryptGenRandom, BCryptImportKeyPair, BCryptOpenAlgorithmProvider,
};
use windows_sys::Win32::System::Diagnostics::Debug::FlushInstructionCache;
use windows_sys::Win32::System::Memory::{PAGE_EXECUTE_READWRITE, VirtualProtect};
use windows_sys::Win32::System::Threading::GetCurrentProcess;

const SEND_WRAPPER_CALL_OFFSETS: &[usize] = &[0x29, 0x5F];
const RECV_WRAPPER_CALL_OFFSETS: &[usize] = &[0x28];
const RAW_BUFFER_CAPACITY: usize = 0x10000;
const MAX_FRAME_PLAINTEXT: usize = (u16::MAX as usize) - 16;
const HANDSHAKE_MAGIC: &[u8; 4] = b"KEYS";
const HANDSHAKE_ACK: &[u8; 8] = b"KEYVALID";
const HKDF_SALT: &[u8] = b"NostaleAEAD-v2";
const HKDF_INFO: &[u8] = b"session-key";

const RSA_MODULUS: [u8; 256] = [
    0xC0, 0x72, 0x70, 0x62, 0x96, 0x8B, 0xF4, 0xC0, 0x47, 0x47, 0x1C, 0xCD, 0x2D, 0x99, 0x9B, 0xFA,
    0xBC, 0xC2, 0x87, 0x76, 0x65, 0xE4, 0x68, 0xB9, 0x2F, 0xA2, 0x17, 0xCB, 0x2D, 0x94, 0x3A, 0x60,
    0x8B, 0xFC, 0xDE, 0x5A, 0xD6, 0xB0, 0x1D, 0x7C, 0x09, 0x9E, 0xC0, 0x69, 0x98, 0xE9, 0xF1, 0xAC,
    0xA6, 0xA5, 0x47, 0x4A, 0x03, 0x88, 0x98, 0xE0, 0x5F, 0x9A, 0xA8, 0xDE, 0x04, 0x9F, 0x88, 0xA3,
    0x57, 0x10, 0x09, 0xDB, 0x5D, 0x78, 0x53, 0x79, 0x5C, 0x92, 0x28, 0x7F, 0x16, 0x58, 0x02, 0xF4,
    0xC6, 0x35, 0x23, 0x1E, 0x4C, 0xB3, 0xFD, 0x18, 0xFF, 0x43, 0x39, 0xD0, 0x7C, 0x54, 0x66, 0x00,
    0x1E, 0xF8, 0x5A, 0x3B, 0xA1, 0x6A, 0xE3, 0x6C, 0x57, 0x81, 0x37, 0xAE, 0x94, 0x40, 0xA0, 0x2F,
    0xE9, 0x3F, 0xA4, 0x88, 0x6B, 0x0F, 0x1B, 0x06, 0xD0, 0x9C, 0x7F, 0x4C, 0xA9, 0x25, 0x87, 0x2C,
    0xF9, 0xB6, 0x83, 0x0A, 0x7F, 0x86, 0x88, 0x51, 0xC3, 0x06, 0xC3, 0x18, 0x32, 0x40, 0x9B, 0xEB,
    0x6A, 0x0E, 0x29, 0x2A, 0x29, 0xF7, 0x74, 0x3F, 0xFA, 0xB2, 0x93, 0xA7, 0x44, 0x00, 0x81, 0xBD,
    0xD9, 0xE9, 0x61, 0xE3, 0xAA, 0xA7, 0x50, 0x0D, 0x7C, 0x03, 0x3B, 0xA1, 0xC9, 0x26, 0xCA, 0xD4,
    0xF2, 0x93, 0x2C, 0x9E, 0x8D, 0xD3, 0xF4, 0x36, 0xB6, 0x65, 0x9B, 0x3F, 0xB0, 0xAF, 0xF6, 0x6B,
    0xD0, 0xA2, 0xB7, 0xD9, 0xE0, 0xE7, 0xCD, 0x1F, 0xE8, 0x34, 0xBF, 0x1C, 0x03, 0xFE, 0x70, 0xCD,
    0x1C, 0x65, 0x10, 0x10, 0x23, 0x50, 0xD6, 0x86, 0xA4, 0x62, 0x0F, 0x03, 0x12, 0xBF, 0x74, 0xAC,
    0x33, 0x2D, 0x4F, 0x7D, 0xC0, 0x5E, 0x56, 0x91, 0xED, 0xB0, 0xCC, 0x95, 0x8F, 0xFB, 0x0F, 0x12,
    0x45, 0xBB, 0x7F, 0x46, 0x6E, 0xFE, 0x0A, 0x29, 0x3F, 0x3D, 0x9A, 0x84, 0xD5, 0x7B, 0x55, 0x49,
];

const RSA_EXPONENT: [u8; 3] = [0x01, 0x00, 0x01];

type SendFn =
    unsafe extern "system" fn(SOCKET, windows_sys::core::PCSTR, i32, SEND_RECV_FLAGS) -> i32;
type RecvFn =
    unsafe extern "system" fn(SOCKET, windows_sys::core::PSTR, i32, SEND_RECV_FLAGS) -> i32;

static TRANSPORT: Lazy<Mutex<TransportRuntime>> =
    Lazy::new(|| Mutex::new(TransportRuntime::default()));
pub struct InstalledTransportHooks {
    armed: bool,
}

impl Drop for InstalledTransportHooks {
    fn drop(&mut self) {
        if self.armed {
            remove_transport_runtime();
        }
    }
}

unsafe impl Send for InstalledTransportHooks {}
unsafe impl Sync for InstalledTransportHooks {}

#[derive(Default)]
struct TransportRuntime {
    original_send: Option<SendFn>,
    original_recv: Option<RecvFn>,
    send_patches: Vec<CallPatch>,
    recv_patches: Vec<CallPatch>,
    connections: HashMap<SOCKET, ConnectionState>,
}

struct ConnectionState {
    last_socket: SOCKET,
    last_peer_known: bool,
    last_peer_addr: u32,
    last_peer_port: u16,
    last_local_known: bool,
    last_local_addr: u32,
    last_local_port: u16,
    handshake_done: bool,
    first_recv_after_handshake: bool,
    session: Option<SessionAead>,
    recv_raw_buf: [u8; RAW_BUFFER_CAPACITY],
    recv_raw_len: usize,
    recv_plain_buf: [u8; RAW_BUFFER_CAPACITY],
    recv_plain_len: usize,
    recv_plain_off: usize,
}

impl Default for ConnectionState {
    fn default() -> Self {
        Self {
            last_socket: INVALID_SOCKET,
            last_peer_known: false,
            last_peer_addr: 0,
            last_peer_port: 0,
            last_local_known: false,
            last_local_addr: 0,
            last_local_port: 0,
            handshake_done: false,
            first_recv_after_handshake: false,
            session: None,
            recv_raw_buf: [0; RAW_BUFFER_CAPACITY],
            recv_raw_len: 0,
            recv_plain_buf: [0; RAW_BUFFER_CAPACITY],
            recv_plain_len: 0,
            recv_plain_off: 0,
        }
    }
}

#[derive(Clone, Copy, Default)]
struct PeerInfo {
    addr: u32,
    port: u16,
}

struct CallPatch {
    call_address: usize,
    original_relative: i32,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum BufferedFrameState {
    NeedMore,
    Complete(usize),
    InvalidHeader(u16),
}

struct BCryptAlgorithm(windows_sys::Win32::Security::Cryptography::BCRYPT_ALG_HANDLE);
struct BCryptKey(windows_sys::Win32::Security::Cryptography::BCRYPT_KEY_HANDLE);

struct GeneratedEcdhKey {
    secret: EphemeralSecret,
    public_xy: [u8; 64],
}

pub fn install_transport_crypto(
    send_wrapper: usize,
    recv_wrapper: usize,
) -> anyhow::Result<InstalledTransportHooks> {
    anyhow::ensure!(send_wrapper != 0, "WinsockSend wrapper address is null");
    anyhow::ensure!(recv_wrapper != 0, "WinsockRecv wrapper address is null");

    remove_transport_runtime();

    let (send_patches, real_send) = patch_known_callsites(
        send_wrapper,
        SEND_WRAPPER_CALL_OFFSETS,
        hooked_send as usize,
    )
    .with_context(|| {
        format!(
            "failed installing send wrapper hook from known callsites for wrapper 0x{send_wrapper:08X}"
        )
    })?;

    let (recv_patches, real_recv) = match patch_known_callsites(
        recv_wrapper,
        RECV_WRAPPER_CALL_OFFSETS,
        hooked_recv as usize,
    )
    .with_context(|| {
        format!(
            "failed installing recv wrapper hook from known callsites for wrapper 0x{recv_wrapper:08X}"
        )
    })
    {
        Ok(result) => result,
        Err(error) => {
            drop(send_patches);
            remove_transport_runtime();
            return Err(error);
        }
    };

    let original_send = unsafe { transmute::<usize, SendFn>(real_send) };
    let original_recv = unsafe { transmute::<usize, RecvFn>(real_recv) };

    {
        let mut runtime = TRANSPORT.lock();
        runtime.original_send = Some(original_send);
        runtime.original_recv = Some(original_recv);
        runtime.connections.clear();
        runtime.send_patches = send_patches;
        runtime.recv_patches = recv_patches;
    }

    log::info!(
        "Rust transport crypto installed (send_wrapper=0x{send_wrapper:08X}, recv_wrapper=0x{recv_wrapper:08X}, send=0x{real_send:08X}, recv=0x{real_recv:08X})"
    );

    Ok(InstalledTransportHooks { armed: true })
}

impl ConnectionState {
    fn check_connection(&mut self, socket: SOCKET) {
        let peer = peer_info(socket);
        let local = local_info(socket);
        if socket != self.last_socket {
            self.reset_for_socket(socket, peer, local);
            log::debug!(
                "Transport AEAD reset for socket=0x{socket:08X}, peer_port={}, local_port={}, peer_known={}, local_known={}",
                peer.as_ref()
                    .map(|peer| u16::from_be(peer.port))
                    .unwrap_or_default(),
                local
                    .as_ref()
                    .map(|local| u16::from_be(local.port))
                    .unwrap_or_default(),
                peer.is_some(),
                local.is_some()
            );
            return;
        }

        if let Some(local) = local {
            if !self.last_local_known {
                self.last_local_known = true;
                self.last_local_addr = local.addr;
                self.last_local_port = local.port;
            } else if local.addr != self.last_local_addr || local.port != self.last_local_port {
                log::warn!(
                    "Transport AEAD local endpoint changed on socket=0x{socket:08X} (old_port={}, new_port={}); resetting session",
                    u16::from_be(self.last_local_port),
                    u16::from_be(local.port)
                );
                self.reset_for_socket(socket, peer, Some(local));
                return;
            }
        }

        let Some(peer) = peer else {
            return;
        };

        if !self.last_peer_known {
            self.last_peer_known = true;
            self.last_peer_addr = peer.addr;
            self.last_peer_port = peer.port;
            log::info!(
                "Transport AEAD adopted peer info for socket=0x{socket:08X}, port={} without resetting the live session",
                u16::from_be(peer.port)
            );
            return;
        }

        if peer.addr != self.last_peer_addr || peer.port != self.last_peer_port {
            if self.should_preserve_session_for_peer_change(peer, local) {
                let old_port = u16::from_be(self.last_peer_port);
                let new_port = u16::from_be(peer.port);
                self.last_peer_addr = peer.addr;
                self.last_peer_port = peer.port;
                log::info!(
                    "Transport AEAD tolerated proxy port flip on socket=0x{socket:08X} (old_port={old_port}, new_port={new_port}); keeping live session"
                );
                return;
            }

            log::warn!(
                "Transport AEAD peer changed on socket=0x{socket:08X} (old_port={}, new_port={}); resetting session",
                u16::from_be(self.last_peer_port),
                u16::from_be(peer.port)
            );
            self.reset_for_socket(socket, Some(peer), local);
        }
    }

    fn should_preserve_session_for_peer_change(
        &self,
        peer: PeerInfo,
        local: Option<PeerInfo>,
    ) -> bool {
        if !self.handshake_done || self.session.is_none() || peer.addr != self.last_peer_addr {
            return false;
        }

        local.is_none_or(|local| {
            !self.last_local_known
                || (local.addr == self.last_local_addr && local.port == self.last_local_port)
        })
    }

    fn reset_for_socket(
        &mut self,
        socket: SOCKET,
        peer: Option<PeerInfo>,
        local: Option<PeerInfo>,
    ) {
        self.last_socket = socket;
        if let Some(peer) = peer {
            self.last_peer_known = true;
            self.last_peer_addr = peer.addr;
            self.last_peer_port = peer.port;
        } else {
            self.last_peer_known = false;
            self.last_peer_addr = 0;
            self.last_peer_port = 0;
        }
        if let Some(local) = local {
            self.last_local_known = true;
            self.last_local_addr = local.addr;
            self.last_local_port = local.port;
        } else {
            self.last_local_known = false;
            self.last_local_addr = 0;
            self.last_local_port = 0;
        }
        self.clear_crypto();
    }

    fn clear_crypto(&mut self) {
        self.handshake_done = false;
        self.first_recv_after_handshake = false;
        self.session = None;
        self.recv_raw_len = 0;
        self.recv_plain_len = 0;
        self.recv_plain_off = 0;
    }

    fn copy_plain_to_user(
        &mut self,
        output: windows_sys::core::PSTR,
        requested_len: usize,
    ) -> Option<i32> {
        if self.recv_plain_off >= self.recv_plain_len {
            return None;
        }

        let available = self.recv_plain_len - self.recv_plain_off;
        let to_copy = available.min(requested_len);
        unsafe {
            copy_nonoverlapping(
                self.recv_plain_buf.as_ptr().add(self.recv_plain_off),
                output.cast::<u8>(),
                to_copy,
            );
        }
        self.recv_plain_off += to_copy;
        if self.recv_plain_off >= self.recv_plain_len {
            self.recv_plain_off = 0;
            self.recv_plain_len = 0;
        }
        Some(to_copy as i32)
    }

    fn append_plaintext(&mut self, plaintext: &[u8]) -> anyhow::Result<()> {
        let remaining = self
            .recv_plain_buf
            .len()
            .saturating_sub(self.recv_plain_len);
        anyhow::ensure!(
            plaintext.len() <= remaining,
            "receive plaintext buffer overflow"
        );
        let end = self.recv_plain_len + plaintext.len();
        self.recv_plain_buf[self.recv_plain_len..end].copy_from_slice(plaintext);
        self.recv_plain_len = end;
        Ok(())
    }

    fn drop_raw_prefix(&mut self, count: usize) {
        if count == 0 {
            return;
        }
        if count >= self.recv_raw_len {
            self.recv_raw_len = 0;
            return;
        }

        self.recv_raw_buf.copy_within(count..self.recv_raw_len, 0);
        self.recv_raw_len -= count;
    }

    fn has_partial_raw_frame(&self) -> bool {
        self.recv_raw_len != 0
            && matches!(
                classify_buffered_frame(&self.recv_raw_buf[..self.recv_raw_len]),
                BufferedFrameState::NeedMore
            )
    }

    fn find_recv_resync_offset(&self) -> Option<(usize, usize)> {
        let session = self.session.as_ref()?.clone();
        if self.recv_raw_len < 2 + 16 {
            return None;
        }

        for skip in 1..=self.recv_raw_len.saturating_sub(2 + 16) {
            let candidate = &self.recv_raw_buf[skip..self.recv_raw_len];
            let BufferedFrameState::Complete(total) = classify_buffered_frame(candidate) else {
                continue;
            };

            let mut probe = session.clone();
            if probe.decrypt_recv_frame(&candidate[..total]).is_ok() {
                return Some((skip, total));
            }
        }

        None
    }
}

impl Drop for BCryptAlgorithm {
    fn drop(&mut self) {
        unsafe {
            let _ = BCryptCloseAlgorithmProvider(self.0, 0);
        }
    }
}

impl Drop for BCryptKey {
    fn drop(&mut self) {
        unsafe {
            let _ = BCryptDestroyKey(self.0);
        }
    }
}

impl CallPatch {
    unsafe fn install(call_address: usize, new_target: usize) -> anyhow::Result<Self> {
        let original_relative =
            unsafe { std::ptr::read_unaligned((call_address + 1) as *const i32) };
        let next_instruction = call_address
            .checked_add(5)
            .context("call patch address overflow")?;
        let relative = (new_target as i64) - (next_instruction as i64);
        let relative = i32::try_from(relative)
            .context("hook target is out of range for a rel32 call patch")?;
        let mut old_protect = 0;
        let ok = unsafe {
            VirtualProtect(
                call_address as *const c_void,
                5,
                PAGE_EXECUTE_READWRITE,
                &mut old_protect,
            )
        };
        anyhow::ensure!(
            ok != 0,
            "VirtualProtect failed for call patch 0x{call_address:08X}"
        );

        unsafe {
            std::ptr::write_unaligned((call_address + 1) as *mut i32, relative);
            FlushInstructionCache(GetCurrentProcess(), call_address as *const c_void, 5);
            let _ = VirtualProtect(
                call_address as *const c_void,
                5,
                old_protect,
                &mut old_protect,
            );
        }

        Ok(Self {
            call_address,
            original_relative,
        })
    }
}

impl Drop for CallPatch {
    fn drop(&mut self) {
        unsafe {
            let mut old_protect = 0;
            if VirtualProtect(
                self.call_address as *const c_void,
                5,
                PAGE_EXECUTE_READWRITE,
                &mut old_protect,
            ) != 0
            {
                std::ptr::write_unaligned(
                    (self.call_address + 1) as *mut i32,
                    self.original_relative,
                );
                FlushInstructionCache(GetCurrentProcess(), self.call_address as *const c_void, 5);
                let _ = VirtualProtect(
                    self.call_address as *const c_void,
                    5,
                    old_protect,
                    &mut old_protect,
                );
            }
        }
    }
}

unsafe extern "system" fn hooked_send(
    socket: SOCKET,
    buffer: windows_sys::core::PCSTR,
    len: i32,
    flags: SEND_RECV_FLAGS,
) -> i32 {
    match std::panic::catch_unwind(|| transport_send_impl(socket, buffer, len, flags)) {
        Ok(Ok(result)) => result,
        Ok(Err(error)) => {
            log::error!("transport send hook failed: {error:#}");
            SOCKET_ERROR
        }
        Err(_) => {
            log::error!("transport send hook panicked");
            SOCKET_ERROR
        }
    }
}

unsafe extern "system" fn hooked_recv(
    socket: SOCKET,
    buffer: windows_sys::core::PSTR,
    len: i32,
    flags: SEND_RECV_FLAGS,
) -> i32 {
    match std::panic::catch_unwind(|| transport_recv_impl(socket, buffer, len, flags)) {
        Ok(Ok(result)) => result,
        Ok(Err(error)) => {
            log::error!("transport recv hook failed: {error:#}");
            SOCKET_ERROR
        }
        Err(_) => {
            log::error!("transport recv hook panicked");
            SOCKET_ERROR
        }
    }
}

fn transport_send_impl(
    socket: SOCKET,
    buffer: windows_sys::core::PCSTR,
    len: i32,
    flags: SEND_RECV_FLAGS,
) -> anyhow::Result<i32> {
    let mut runtime = TRANSPORT.lock();
    let original_send = runtime
        .original_send
        .context("transport send hook is not initialized")?;
    let original_recv = runtime
        .original_recv
        .context("transport recv hook is not initialized")?;

    let connection = runtime
        .connections
        .entry(socket)
        .or_insert_with(ConnectionState::default);
    connection.check_connection(socket);

    if !connection.handshake_done {
        log::info!("Rust transport handshake start for send socket=0x{socket:08X}");
        if let Err(error) = perform_handshake(connection, socket, original_send, original_recv) {
            connection.clear_crypto();
            anyhow::bail!("send-side handshake failed: {error:#}");
        }
    }

    if flags != 0 || len <= 0 || buffer.is_null() || (len as usize) > MAX_FRAME_PLAINTEXT {
        return Ok(unsafe { original_send(socket, buffer, len, flags) });
    }

    let plaintext = unsafe { slice::from_raw_parts(buffer.cast::<u8>(), len as usize) };
    let frame = connection
        .session
        .as_mut()
        .context("session key is missing after handshake")?
        .encrypt_send_frame(plaintext)?;

    if send_all(original_send, socket, &frame)? {
        Ok(len)
    } else {
        connection.clear_crypto();
        Ok(SOCKET_ERROR)
    }
}

fn transport_recv_impl(
    socket: SOCKET,
    buffer: windows_sys::core::PSTR,
    len: i32,
    flags: SEND_RECV_FLAGS,
) -> anyhow::Result<i32> {
    let mut runtime = TRANSPORT.lock();
    let original_recv = runtime
        .original_recv
        .context("transport recv hook is not initialized")?;

    if flags != 0 || len <= 0 || buffer.is_null() {
        return Ok(unsafe { original_recv(socket, buffer, len, flags) });
    }

    let connection = runtime
        .connections
        .entry(socket)
        .or_insert_with(ConnectionState::default);
    connection.check_connection(socket);

    if !connection.handshake_done {
        return Ok(unsafe { original_recv(socket, buffer, len, flags) });
    }

    if let Some(copied) = connection.copy_plain_to_user(buffer, len as usize) {
        return Ok(copied);
    }

    loop {
        let mut processed = 0usize;
        while processed < connection.recv_raw_len {
            let candidate = &connection.recv_raw_buf[processed..connection.recv_raw_len];
            let total = match classify_buffered_frame(candidate) {
                BufferedFrameState::NeedMore => break,
                BufferedFrameState::Complete(total) => total,
                BufferedFrameState::InvalidHeader(wire_len) => {
                    if processed == 0 {
                        if let Some((skip, resynced_total)) = connection.find_recv_resync_offset() {
                            log::warn!(
                                "transport recv resynchronized socket=0x{socket:08X} by dropping {skip} raw byte(s) before a {resynced_total}-byte AEAD frame"
                            );
                            connection.drop_raw_prefix(skip);
                            processed = 0;
                            continue;
                        }
                    }

                    anyhow::bail!(
                        "received invalid AEAD frame header on socket=0x{socket:08X}: wire_len={wire_len}, raw_len={}, prefix={}",
                        connection.recv_raw_len,
                        hex_prefix(candidate, 16)
                    );
                }
            };

            let frame = connection.recv_raw_buf[processed..processed + total].to_vec();
            let plaintext = match connection
                .session
                .as_mut()
                .context("session key is missing for receive path")?
                .decrypt_recv_frame(&frame)
            {
                Ok(plaintext) => plaintext,
                Err(error) => {
                    if processed == 0 {
                        if let Some((skip, resynced_total)) = connection.find_recv_resync_offset() {
                            log::warn!(
                                "transport recv resynchronized socket=0x{socket:08X} after AEAD failure by dropping {skip} raw byte(s) before a {resynced_total}-byte frame"
                            );
                            connection.drop_raw_prefix(skip);
                            processed = 0;
                            continue;
                        }
                    }

                    anyhow::bail!(
                        "AEAD receive decryption failed on socket=0x{socket:08X} (raw_len={}, frame_len={}, prefix={}): {error:#}",
                        connection.recv_raw_len,
                        total,
                        hex_prefix(&frame, 16)
                    );
                }
            };
            connection.append_plaintext(&plaintext)?;
            processed += total;
        }

        if processed > 0 {
            connection.recv_raw_len -= processed;
            let remaining_raw_len = connection.recv_raw_len;
            if remaining_raw_len > 0 {
                connection
                    .recv_raw_buf
                    .copy_within(processed..processed + remaining_raw_len, 0);
            }
        }

        if let Some(copied) = connection.copy_plain_to_user(buffer, len as usize) {
            return Ok(copied);
        }

        let space = RAW_BUFFER_CAPACITY.saturating_sub(connection.recv_raw_len);
        anyhow::ensure!(space > 0, "receive raw buffer overflow");

        let recvd = unsafe {
            original_recv(
                socket,
                connection
                    .recv_raw_buf
                    .as_mut_ptr()
                    .add(connection.recv_raw_len)
                    .cast(),
                space as i32,
                flags,
            )
        };

        if recvd <= 0 {
            let wsa_error = unsafe { WSAGetLastError() };
            let should_wait = wsa_error == WSAEWOULDBLOCK
                && (connection.first_recv_after_handshake || connection.has_partial_raw_frame());
            if should_wait {
                if wait_for_read(socket, 5)? {
                    connection.first_recv_after_handshake = false;
                    continue;
                }
            } else if recvd == 0 || wsa_error != WSAEWOULDBLOCK {
                connection.clear_crypto();
            }
            connection.first_recv_after_handshake = false;
            return Ok(recvd);
        }

        connection.first_recv_after_handshake = false;
        connection.recv_raw_len += recvd as usize;
    }
}

fn classify_buffered_frame(raw: &[u8]) -> BufferedFrameState {
    if raw.len() < 2 {
        return BufferedFrameState::NeedMore;
    }

    let wire_len = u16::from_be_bytes([raw[0], raw[1]]);
    if wire_len < 16 {
        return BufferedFrameState::InvalidHeader(wire_len);
    }

    let total = 2 + wire_len as usize;
    if raw.len() < total {
        return BufferedFrameState::NeedMore;
    }

    BufferedFrameState::Complete(total)
}

fn hex_prefix(data: &[u8], limit: usize) -> String {
    let mut output = String::new();
    for (index, byte) in data.iter().take(limit).enumerate() {
        if index != 0 {
            output.push('-');
        }
        output.push_str(&format!("{byte:02X}"));
    }
    output
}

fn perform_handshake(
    connection: &mut ConnectionState,
    socket: SOCKET,
    original_send: SendFn,
    original_recv: RecvFn,
) -> anyhow::Result<()> {
    let mut server_hello = [0u8; 96];
    anyhow::ensure!(
        recv_exact(original_recv, socket, &mut server_hello)?,
        "failed receiving server hello"
    );

    let mut server_challenge = [0u8; 32];
    let mut server_public = [0u8; 64];
    server_challenge.copy_from_slice(&server_hello[..32]);
    server_public.copy_from_slice(&server_hello[32..96]);
    log::debug!("transport server hello received");

    let client_random = generate_session_random()?;
    let ecdh_key = generate_ecdh_keypair()?;
    log::debug!("transport client hello prepared");

    let mut payload = [0u8; 128];
    payload[..32].copy_from_slice(&client_random);
    payload[32..64].copy_from_slice(&server_challenge);
    payload[64..128].copy_from_slice(&ecdh_key.public_xy);

    let ciphertext = rsa_encrypt_payload(&payload)?;
    let mut handshake = [0u8; 260];
    handshake[..4].copy_from_slice(HANDSHAKE_MAGIC);
    handshake[4..].copy_from_slice(&ciphertext);
    anyhow::ensure!(
        send_all(original_send, socket, &handshake)?,
        "failed sending KEYS handshake payload"
    );

    let shared_secret = compute_shared_secret(&ecdh_key.secret, &server_public)?;
    let mut ikm = [0u8; 96];
    ikm[..32].copy_from_slice(&shared_secret);
    ikm[32..64].copy_from_slice(&client_random);
    ikm[64..96].copy_from_slice(&server_challenge);

    let hkdf = Hkdf::<Sha256>::new(Some(HKDF_SALT), &ikm);
    let mut session_key = [0u8; 32];
    hkdf.expand(HKDF_INFO, &mut session_key)
        .map_err(|_| anyhow::anyhow!("HKDF session-key expansion failed"))?;
    log::debug!("transport session material derived");

    let mut session = SessionAead::new(session_key);
    let mut ack_frame = [0u8; 26];
    anyhow::ensure!(
        recv_exact(original_recv, socket, &mut ack_frame)?,
        "failed receiving handshake ack"
    );
    log::debug!("transport handshake ack frame received");
    let ack_plain = session
        .decrypt_recv_frame(&ack_frame)
        .context("failed decrypting handshake ack")?;
    anyhow::ensure!(
        ack_plain.as_slice() == HANDSHAKE_ACK,
        "unexpected handshake ack payload"
    );

    connection.session = Some(session);
    connection.handshake_done = true;
    connection.first_recv_after_handshake = true;
    connection.recv_raw_len = 0;
    connection.recv_plain_len = 0;
    connection.recv_plain_off = 0;

    log::info!("Rust transport handshake completed for socket=0x{socket:08X}");
    Ok(())
}

fn generate_session_random() -> anyhow::Result<[u8; 32]> {
    let mut output = [0u8; 32];
    let status = unsafe {
        BCryptGenRandom(
            null_mut(),
            output.as_mut_ptr(),
            output.len() as u32,
            BCRYPT_USE_SYSTEM_PREFERRED_RNG,
        )
    };
    ensure_status(status, "BCryptGenRandom")?;
    Ok(output)
}

fn rsa_encrypt_payload(payload: &[u8; 128]) -> anyhow::Result<[u8; 256]> {
    let algorithm = open_algorithm(BCRYPT_RSA_ALGORITHM)?;

    let blob_len = size_of::<BCRYPT_RSAKEY_BLOB>() + RSA_EXPONENT.len() + RSA_MODULUS.len();
    let mut blob = vec![0u8; blob_len];
    let header = blob.as_mut_ptr().cast::<BCRYPT_RSAKEY_BLOB>();
    unsafe {
        (*header).Magic = BCRYPT_RSAPUBLIC_MAGIC;
        (*header).BitLength = 2048;
        (*header).cbPublicExp = RSA_EXPONENT.len() as u32;
        (*header).cbModulus = RSA_MODULUS.len() as u32;
        (*header).cbPrime1 = 0;
        (*header).cbPrime2 = 0;
    }
    let exp_offset = size_of::<BCRYPT_RSAKEY_BLOB>();
    blob[exp_offset..exp_offset + RSA_EXPONENT.len()].copy_from_slice(&RSA_EXPONENT);
    blob[exp_offset + RSA_EXPONENT.len()..].copy_from_slice(&RSA_MODULUS);

    let mut key = null_mut();
    let status = unsafe {
        BCryptImportKeyPair(
            algorithm.0,
            null_mut(),
            BCRYPT_RSAPUBLIC_BLOB,
            &mut key,
            blob.as_ptr(),
            blob.len() as u32,
            0,
        )
    };
    ensure_status(status, "BCryptImportKeyPair(RSA)")?;
    let key = BCryptKey(key);

    let mut padding = BCRYPT_OAEP_PADDING_INFO {
        pszAlgId: BCRYPT_SHA256_ALGORITHM,
        pbLabel: null_mut(),
        cbLabel: 0,
    };

    let mut ciphertext = [0u8; 256];
    let mut written = 0u32;
    let status = unsafe {
        BCryptEncrypt(
            key.0,
            payload.as_ptr(),
            payload.len() as u32,
            (&mut padding as *mut BCRYPT_OAEP_PADDING_INFO).cast(),
            null_mut(),
            0,
            ciphertext.as_mut_ptr(),
            ciphertext.len() as u32,
            &mut written,
            BCRYPT_PAD_OAEP,
        )
    };
    ensure_status(status, "BCryptEncrypt(RSA OAEP-SHA256)")?;
    anyhow::ensure!(
        written as usize == ciphertext.len(),
        "unexpected RSA ciphertext length"
    );

    Ok(ciphertext)
}

fn generate_ecdh_keypair() -> anyhow::Result<GeneratedEcdhKey> {
    let secret = EphemeralSecret::random(&mut OsRng);
    let public = EncodedPoint::from(secret.public_key());
    let public_bytes = public.as_bytes();
    anyhow::ensure!(
        public_bytes.len() == 65 && public_bytes[0] == 0x04,
        "unexpected ECDH public SEC1 encoding"
    );
    let mut public_xy = [0u8; 64];
    public_xy.copy_from_slice(&public_bytes[1..65]);

    Ok(GeneratedEcdhKey { secret, public_xy })
}

fn compute_shared_secret(
    secret: &EphemeralSecret,
    peer_public_xy: &[u8; 64],
) -> anyhow::Result<[u8; 32]> {
    let mut peer_sec1 = [0u8; 65];
    peer_sec1[0] = 0x04;
    peer_sec1[1..].copy_from_slice(peer_public_xy);

    let peer_public = PublicKey::from_sec1_bytes(&peer_sec1)
        .context("invalid server ECDH public key encoding")?;
    let shared_secret = secret.diffie_hellman(&peer_public);
    let mut raw = [0u8; 32];
    raw.copy_from_slice(shared_secret.raw_secret_bytes());

    let digest = Sha256::digest(raw);
    let mut hashed = [0u8; 32];
    hashed.copy_from_slice(&digest);

    Ok(hashed)
}

fn open_algorithm(algorithm_id: windows_sys::core::PCWSTR) -> anyhow::Result<BCryptAlgorithm> {
    let mut algorithm = null_mut();
    let status = unsafe { BCryptOpenAlgorithmProvider(&mut algorithm, algorithm_id, null(), 0) };
    ensure_status(status, "BCryptOpenAlgorithmProvider")?;
    Ok(BCryptAlgorithm(algorithm))
}

fn patch_known_callsites(
    function_address: usize,
    call_offsets: &[usize],
    new_target: usize,
) -> anyhow::Result<(Vec<CallPatch>, usize)> {
    anyhow::ensure!(
        !call_offsets.is_empty(),
        "no known callsites provided for wrapper 0x{function_address:08X}"
    );

    let mut patches = Vec::with_capacity(call_offsets.len());
    let mut matched_target = None;

    for &offset in call_offsets {
        let call_address = function_address
            .checked_add(offset)
            .context("known wrapper callsite address overflow")?;
        let opcode = unsafe { *(call_address as *const u8) };
        anyhow::ensure!(
            opcode == 0xE8,
            "expected CALL at 0x{call_address:08X}, found opcode 0x{opcode:02X}"
        );

        let relative = unsafe { std::ptr::read_unaligned((call_address + 1) as *const i32) };
        let call_target = ((call_address + 5) as isize + relative as isize) as usize;
        let thunk_target = read_thunk_target(call_target).context(format!(
            "known wrapper callsite 0x{call_address:08X} does not target an import thunk"
        ))?;

        if matched_target.is_none() {
            matched_target = Some(thunk_target);
        } else if matched_target != Some(thunk_target) {
            log::warn!(
                "transport wrapper 0x{function_address:08X} known callsite 0x{call_address:08X} resolved different target 0x{thunk_target:08X}; continuing with original target 0x{:08X}",
                matched_target.unwrap_or_default()
            );
        }

        patches.push(unsafe { CallPatch::install(call_address, new_target)? });
    }

    Ok((
        patches,
        matched_target.context("known wrapper callsites did not resolve an original target")?,
    ))
}

fn read_thunk_target(thunk_address: usize) -> Option<usize> {
    let thunk = unsafe { slice::from_raw_parts(thunk_address as *const u8, 6) };
    if thunk[..2] != [0xFF, 0x25] {
        return None;
    }

    let iat_slot = unsafe { std::ptr::read_unaligned((thunk_address + 2) as *const u32) } as usize;
    let target = unsafe { std::ptr::read_unaligned(iat_slot as *const usize) };
    Some(target)
}

fn remove_transport_runtime() {
    let (mut send_patches, mut recv_patches) = {
        let mut runtime = TRANSPORT.lock();
        runtime.original_send = None;
        runtime.original_recv = None;
        runtime.connections.clear();
        (
            std::mem::take(&mut runtime.send_patches),
            std::mem::take(&mut runtime.recv_patches),
        )
    };
    send_patches.clear();
    recv_patches.clear();
}

fn peer_info(socket: SOCKET) -> Option<PeerInfo> {
    socket_info(socket, true)
}

fn local_info(socket: SOCKET) -> Option<PeerInfo> {
    socket_info(socket, false)
}

fn socket_info(socket: SOCKET, peer: bool) -> Option<PeerInfo> {
    let mut addr = SOCKADDR_IN::default();
    let mut addr_len = size_of::<SOCKADDR_IN>() as i32;
    let result = unsafe {
        if peer {
            getpeername(
                socket,
                (&mut addr as *mut SOCKADDR_IN).cast::<SOCKADDR>(),
                &mut addr_len,
            )
        } else {
            getsockname(
                socket,
                (&mut addr as *mut SOCKADDR_IN).cast::<SOCKADDR>(),
                &mut addr_len,
            )
        }
    };
    if result != 0 {
        return None;
    }

    Some(PeerInfo {
        addr: unsafe { addr.sin_addr.S_un.S_addr },
        port: addr.sin_port,
    })
}

fn send_all(original_send: SendFn, socket: SOCKET, data: &[u8]) -> anyhow::Result<bool> {
    let mut sent = 0usize;
    while sent < data.len() {
        let result =
            unsafe { original_send(socket, data[sent..].as_ptr(), (data.len() - sent) as i32, 0) };
        if result <= 0 {
            return Ok(false);
        }
        sent += result as usize;
    }
    Ok(true)
}

fn recv_exact(original_recv: RecvFn, socket: SOCKET, buffer: &mut [u8]) -> anyhow::Result<bool> {
    let mut total = 0usize;
    while total < buffer.len() {
        if !wait_for_read(socket, 5)? {
            return Ok(false);
        }

        let result = unsafe {
            original_recv(
                socket,
                buffer[total..].as_mut_ptr(),
                (buffer.len() - total) as i32,
                0,
            )
        };
        if result > 0 {
            total += result as usize;
            continue;
        }
        if result == 0 {
            return Ok(false);
        }
        if unsafe { WSAGetLastError() } == WSAEWOULDBLOCK {
            continue;
        }
        return Ok(false);
    }
    Ok(true)
}

fn wait_for_read(socket: SOCKET, timeout_seconds: i32) -> anyhow::Result<bool> {
    let mut readfds = FD_SET::default();
    readfds.fd_count = 1;
    readfds.fd_array[0] = socket;
    let timeout = TIMEVAL {
        tv_sec: timeout_seconds,
        tv_usec: 0,
    };

    let ready = unsafe { select(0, &mut readfds, null_mut(), null_mut(), &timeout) };
    if ready == SOCKET_ERROR {
        anyhow::bail!("select() failed while waiting for handshake traffic");
    }

    Ok(ready > 0)
}

fn ensure_status(status: NTSTATUS, operation: &str) -> anyhow::Result<()> {
    anyhow::ensure!(
        status == 0,
        "{operation} failed with NTSTATUS 0x{status:08X}"
    );
    Ok(())
}
