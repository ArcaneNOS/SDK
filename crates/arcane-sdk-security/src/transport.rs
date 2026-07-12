use crate::aead::{DirectionalKeyMaterial, SessionAead};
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
    FD_SET, INVALID_SOCKET, MSG_PEEK, SEND_RECV_FLAGS, SOCKADDR, SOCKADDR_IN, SOCKET, SOCKET_ERROR,
    TIMEVAL, WSAEWOULDBLOCK, WSAGetLastError, WSASetLastError, getpeername, getsockname, select,
};
use windows_sys::Win32::Security::Cryptography::{
    BCRYPT_KEY_HANDLE, BCRYPT_OAEP_PADDING_INFO, BCRYPT_PAD_OAEP, BCRYPT_RSA_ALGORITHM,
    BCRYPT_RSAKEY_BLOB, BCRYPT_RSAPUBLIC_BLOB, BCRYPT_RSAPUBLIC_MAGIC, BCRYPT_SHA256_ALGORITHM,
    BCRYPT_USE_SYSTEM_PREFERRED_RNG, BCryptCloseAlgorithmProvider, BCryptDestroyKey, BCryptEncrypt,
    BCryptGenRandom, BCryptImportKeyPair, BCryptOpenAlgorithmProvider,
};
use windows_sys::Win32::System::Diagnostics::Debug::FlushInstructionCache;
use windows_sys::Win32::System::Memory::{PAGE_EXECUTE_READWRITE, VirtualProtect};
use windows_sys::Win32::System::Threading::GetCurrentProcess;
use zeroize::Zeroize;

const SEND_WRAPPER_CALL_OFFSETS: &[usize] = &[0x29, 0x5F];
const RECV_WRAPPER_CALL_OFFSETS: &[usize] = &[0x28];
// The stock network pump (FUN_004daed0) gates every recv on select() readability of the
// *kernel* socket. Because our recv hook drains the kernel into userspace AEAD buffers, the
// kernel can read as "not readable" while we still hold fully decrypted packets, stranding them
// forever (the classic intercept-buffering + select() starvation freeze). We patch this single
// select() callsite so buffered receive data is surfaced as readable. Callsite-patching (not the
// IAT) is mandatory: it must not redirect the SDK's own select() calls in wait_for_read, which run
// while the TRANSPORT lock is held and would otherwise deadlock/recurse.
const SELECT_WRAPPER_CALL_OFFSETS: &[usize] = &[0xB6];
const FD_SET_CAPACITY: usize = 64;
const RAW_BUFFER_CAPACITY: usize = (u16::MAX as usize) + 2;
const MAX_FRAME_PLAINTEXT: usize = (u16::MAX as usize) - 24;
const FRAME_WIRE_OVERHEAD: usize = RAW_BUFFER_CAPACITY - MAX_FRAME_PLAINTEXT;
const SERVER_HELLO_MAGIC: &[u8; 4] = &[0x3B, 0x31, 0x47, 0x36];
const CLIENT_HELLO_MAGIC: &[u8; 4] = &[0x3B, 0x31, 0x57, 0x36];
const HANDSHAKE_ACK: &[u8; 4] = &[0x3B, 0x31, 0x55, 0x36];
const SERVER_HELLO_SIZE: usize = 4 + 32 + 64;
const CLIENT_HELLO_SIZE: usize = 4 + 256;
const HANDSHAKE_IO_TIMEOUT_SECONDS: i32 = 15;
const POST_HANDSHAKE_READ_TIMEOUT_SECONDS: i32 = 5;
const HKDF_SALT: &[u8] = &[
    0x3B, 0x17, 0x77, 0x66, 0x58, 0x44, 0x84, 0xB1, 0x93, 0xF3, 0xFF, 0xCF, 0xC1, 0x2B, 0x3C, 0x56,
    0x1C, 0x26,
];
const CLIENT_TO_SERVER_KEY_INFO: &[u8] = &[
    0x1B, 0x17, 0x77, 0x66, 0x58, 0x44, 0xFD, 0xB7, 0x80, 0xFC, 0xE2, 0xCC, 0xDE, 0x36, 0x3A, 0x0F,
    0x47, 0x63, 0x37, 0x18, 0x45, 0xE3, 0xB3, 0xDC, 0x89, 0xE8, 0xC5,
];
const SERVER_TO_CLIENT_KEY_INFO: &[u8] = &[
    0x1B, 0x17, 0x77, 0x66, 0x58, 0x44, 0xFD, 0xB7, 0x80, 0xFC, 0xE2, 0xCC, 0xDE, 0x36, 0x3A, 0x0F,
    0x47, 0x63, 0x37, 0x18, 0x55, 0xE3, 0xA3, 0xDC, 0x89, 0xE8, 0xC5,
];
const CLIENT_TO_SERVER_NONCE_INFO: &[u8] = &[
    0x1B, 0x17, 0x77, 0x66, 0x58, 0x44, 0xFD, 0xB7, 0x80, 0xFC, 0xE2, 0xCC, 0xDE, 0x36, 0x3A, 0x0F,
    0x47, 0x63, 0x37, 0x18, 0x45, 0xE3, 0xB3, 0xDC, 0x8C, 0xE2, 0xD2, 0xCC, 0x3B,
];
const SERVER_TO_CLIENT_NONCE_INFO: &[u8] = &[
    0x1B, 0x17, 0x77, 0x66, 0x58, 0x44, 0xFD, 0xB7, 0x80, 0xFC, 0xE2, 0xCC, 0xDE, 0x36, 0x3A, 0x0F,
    0x47, 0x63, 0x37, 0x18, 0x55, 0xE3, 0xA3, 0xDC, 0x8C, 0xE2, 0xD2, 0xCC, 0x3B,
];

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
type SelectFn =
    unsafe extern "system" fn(i32, *mut FD_SET, *mut FD_SET, *mut FD_SET, *const TIMEVAL) -> i32;
pub type SendPlaintextRewriteHook = fn(&[u8]) -> Option<Vec<u8>>;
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
    original_select: Option<SelectFn>,
    send_rewrite_hook: Option<SendPlaintextRewriteHook>,
    rsa_key: Option<BCryptKey>,
    rsa_algorithm: Option<BCryptAlgorithm>,
    send_patches: Vec<CallPatch>,
    recv_patches: Vec<CallPatch>,
    select_patches: Vec<CallPatch>,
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

unsafe impl Send for BCryptAlgorithm {}
unsafe impl Send for BCryptKey {}

struct GeneratedEcdhKey {
    secret: EphemeralSecret,
    public_xy: [u8; 64],
}

#[derive(Clone)]
struct DerivedSessionKeys {
    client_to_server: DirectionalKeyMaterial,
    server_to_client: DirectionalKeyMaterial,
}

fn decode_protocol_tag(encoded: &[u8; 4]) -> [u8; 4] {
    let mut decoded = *encoded;
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= protocol_mask(index);
    }
    decoded
}

fn decode_protocol_bytes(encoded: &[u8]) -> Vec<u8> {
    let mut decoded = encoded.to_vec();
    for (index, byte) in decoded.iter_mut().enumerate() {
        *byte ^= protocol_mask(index);
    }
    decoded
}

fn protocol_mask(index: usize) -> u8 {
    0x5D ^ (((index.wrapping_mul(17)).wrapping_add(0x27)) & 0xFF) as u8
}

pub fn install_transport_crypto(
    send_wrapper: usize,
    recv_wrapper: usize,
    select_wrapper: usize,
    send_rewrite_hook: Option<SendPlaintextRewriteHook>,
) -> anyhow::Result<InstalledTransportHooks> {
    anyhow::ensure!(send_wrapper != 0, "WinsockSend wrapper address is null");
    anyhow::ensure!(recv_wrapper != 0, "WinsockRecv wrapper address is null");
    anyhow::ensure!(select_wrapper != 0, "WinsockSelect wrapper address is null");

    remove_transport_runtime();

    let (rsa_algorithm, rsa_key) =
        import_rsa_public_key().context("failed importing transport RSA public key")?;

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

    let (select_patches, real_select) = match patch_known_callsites(
        select_wrapper,
        SELECT_WRAPPER_CALL_OFFSETS,
        hooked_select as usize,
    )
    .with_context(|| {
        format!(
            "failed installing select wrapper hook from known callsites for wrapper 0x{select_wrapper:08X}"
        )
    }) {
        Ok(result) => result,
        Err(error) => {
            drop(send_patches);
            drop(recv_patches);
            remove_transport_runtime();
            return Err(error);
        }
    };

    let original_send = unsafe { transmute::<usize, SendFn>(real_send) };
    let original_recv = unsafe { transmute::<usize, RecvFn>(real_recv) };
    let original_select = unsafe { transmute::<usize, SelectFn>(real_select) };
    {
        let mut runtime = TRANSPORT.lock();
        runtime.original_send = Some(original_send);
        runtime.original_recv = Some(original_recv);
        runtime.original_select = Some(original_select);
        runtime.send_rewrite_hook = send_rewrite_hook;
        runtime.rsa_algorithm = Some(rsa_algorithm);
        runtime.rsa_key = Some(rsa_key);
        runtime.connections.clear();
        runtime.send_patches = send_patches;
        runtime.recv_patches = recv_patches;
        runtime.select_patches = select_patches;
    }

    log::info!(
        "Rust transport crypto installed (send_wrapper=0x{send_wrapper:08X}, recv_wrapper=0x{recv_wrapper:08X}, select_wrapper=0x{select_wrapper:08X}, send=0x{real_send:08X}, recv=0x{real_recv:08X}, select=0x{real_select:08X})"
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
                "Transport AEAD reset for new socket=0x{socket:08X}, peer_port={}, local_port={}",
                peer.as_ref()
                    .map(|peer| u16::from_be(peer.port))
                    .unwrap_or_default(),
                local
                    .as_ref()
                    .map(|local| u16::from_be(local.port))
                    .unwrap_or_default()
            );
            return;
        }

        self.update_socket_metadata(peer, local);
    }

    fn update_socket_metadata(&mut self, peer: Option<PeerInfo>, local: Option<PeerInfo>) {
        let peer_changed = peer.is_some_and(|peer| {
            self.last_peer_known
                && (peer.addr != self.last_peer_addr || peer.port != self.last_peer_port)
        });
        let local_changed = local.is_some_and(|local| {
            self.last_local_known
                && (local.addr != self.last_local_addr || local.port != self.last_local_port)
        });

        if peer_changed || local_changed {
            log::info!(
                "Transport AEAD detected reused socket handle on socket=0x{:08X} (peer {}->{}, local {}->{}); resetting session",
                self.last_socket,
                if self.last_peer_known {
                    u16::from_be(self.last_peer_port)
                } else {
                    0
                },
                peer.map(|peer| u16::from_be(peer.port)).unwrap_or_default(),
                if self.last_local_known {
                    u16::from_be(self.last_local_port)
                } else {
                    0
                },
                local
                    .map(|local| u16::from_be(local.port))
                    .unwrap_or_default()
            );
            self.reset_for_socket(self.last_socket, peer, local);
            return;
        }

        if let Some(local) = local {
            if !self.last_local_known {
                self.last_local_known = true;
                self.last_local_addr = local.addr;
                self.last_local_port = local.port;
            }
        }

        if let Some(peer) = peer {
            if !self.last_peer_known {
                self.last_peer_known = true;
                self.last_peer_addr = peer.addr;
                self.last_peer_port = peer.port;
            }
        }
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
        self.recv_raw_buf.zeroize();
        self.recv_plain_buf.zeroize();
        self.recv_raw_len = 0;
        self.recv_plain_len = 0;
        self.recv_plain_off = 0;
    }

    fn copy_plain_to_user(
        &mut self,
        output: windows_sys::core::PSTR,
        requested_len: usize,
        consume: bool,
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
        if consume {
            self.recv_plain_off += to_copy;
            if self.recv_plain_off >= self.recv_plain_len {
                self.recv_plain_off = 0;
                self.recv_plain_len = 0;
            }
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

    fn begins_with_server_hello(&self) -> bool {
        let server_hello_magic = decode_protocol_tag(SERVER_HELLO_MAGIC);
        self.recv_raw_len >= SERVER_HELLO_SIZE
            && self.recv_raw_buf[..server_hello_magic.len()] == server_hello_magic
    }

    fn has_partial_raw_frame(&self) -> bool {
        self.recv_raw_len != 0
            && matches!(
                classify_buffered_frame(&self.recv_raw_buf[..self.recv_raw_len]),
                BufferedFrameState::NeedMore
            )
    }

    /// True when a subsequent `recv()` on this connection would return application bytes (>0)
    /// purely from data already pulled out of the kernel. The stock network pump only calls
    /// `recv()` when `select()` reports the kernel socket readable, so the select hook must report
    /// readability whenever this is true or the buffered data is stranded forever.
    fn has_deliverable_recv(&self) -> bool {
        // Already-decrypted plaintext waiting to be copied to the caller.
        if self.recv_plain_off < self.recv_plain_len {
            return true;
        }
        // A fully buffered AEAD frame that the next recv() call would decrypt and deliver.
        self.handshake_done
            && self.recv_raw_len >= 2
            && matches!(
                classify_buffered_frame(&self.recv_raw_buf[..self.recv_raw_len]),
                BufferedFrameState::Complete(_)
            )
    }

    fn next_socket_read_len(&self, requested_len: usize) -> usize {
        let available = RAW_BUFFER_CAPACITY.saturating_sub(self.recv_raw_len);
        if !self.handshake_done {
            return available;
        }

        // The stock client asks recv() for at most 0x2000 application bytes. Do not drain an
        // entire multi-frame login burst (up to 64 KiB) from Winsock in one call, because any
        // plaintext beyond the requested amount then depends on the select hook being invoked
        // again. One frame's wire overhead is enough to return the requested plaintext while
        // leaving subsequent frames in the kernel, where stock select() can see them normally.
        let target_buffered = requested_len.saturating_add(FRAME_WIRE_OVERHEAD);
        if self.recv_raw_len < target_buffered {
            return (target_buffered - self.recv_raw_len).min(available);
        }

        // Only an oversized compatibility frame can still be incomplete here. Let that legacy
        // fallback finish instead of turning a full userspace buffer into a permanent stall.
        available
    }

    fn take_buffered_server_hello(&mut self) -> Option<[u8; SERVER_HELLO_SIZE]> {
        if !self.begins_with_server_hello() {
            return None;
        }

        let mut hello = [0u8; SERVER_HELLO_SIZE];
        hello.copy_from_slice(&self.recv_raw_buf[..SERVER_HELLO_SIZE]);
        self.drop_raw_prefix(SERVER_HELLO_SIZE);
        Some(hello)
    }

    fn peek_ciphertext_plaintext(
        &self,
        original_recv: RecvFn,
        socket: SOCKET,
        requested_len: usize,
    ) -> anyhow::Result<Option<Vec<u8>>> {
        if !self.handshake_done {
            return Ok(None);
        }

        let mut candidate = Vec::with_capacity(RAW_BUFFER_CAPACITY);
        candidate.extend_from_slice(&self.recv_raw_buf[..self.recv_raw_len]);

        if candidate.len() < RAW_BUFFER_CAPACITY {
            let mut peek_buf = vec![0u8; RAW_BUFFER_CAPACITY - candidate.len()];
            let peeked = unsafe {
                original_recv(
                    socket,
                    peek_buf.as_mut_ptr().cast(),
                    peek_buf.len() as i32,
                    MSG_PEEK,
                )
            };

            if peeked < 0 {
                let wsa_error = unsafe { WSAGetLastError() };
                if wsa_error == WSAEWOULDBLOCK {
                    return Ok(None);
                }
                anyhow::bail!("MSG_PEEK failed with WSA error {wsa_error}");
            }

            if peeked == 0 {
                return Ok(None);
            }

            candidate.extend_from_slice(&peek_buf[..peeked as usize]);
        }

        let mut session = self
            .session
            .clone()
            .context("session key is missing for peek receive path")?;
        let mut processed = 0usize;
        let mut plaintext = Vec::new();

        while processed < candidate.len() && plaintext.len() < requested_len {
            let frame = &candidate[processed..];
            let total = match classify_buffered_frame(frame) {
                BufferedFrameState::NeedMore => break,
                BufferedFrameState::Complete(total) => total,
                BufferedFrameState::InvalidHeader(wire_len) => {
                    anyhow::bail!(
                        "received invalid AEAD frame header while peeking on socket=0x{socket:08X}: wire_len={wire_len}, raw_len={}, prefix={}",
                        candidate.len(),
                        hex_prefix(frame, 16)
                    );
                }
            };

            let decrypted = session
                .decrypt_recv_frame(&frame[..total])
                .with_context(|| {
                    format!(
                        "AEAD receive decryption failed while peeking on socket=0x{socket:08X} (raw_len={}, frame_len={}, prefix={})",
                        candidate.len(),
                        total,
                        hex_prefix(frame, 16)
                    )
                })?;
            plaintext.extend_from_slice(&decrypted);
            processed += total;
        }

        if plaintext.is_empty() {
            return Ok(None);
        }

        Ok(Some(plaintext))
    }

    fn process_buffered_recv_frames(&mut self, socket: SOCKET) -> anyhow::Result<()> {
        let mut processed = 0usize;
        if self.handshake_done {
            while processed < self.recv_raw_len {
                let candidate = &self.recv_raw_buf[processed..self.recv_raw_len];
                let total = match classify_buffered_frame(candidate) {
                    BufferedFrameState::NeedMore => break,
                    BufferedFrameState::Complete(total) => total,
                    BufferedFrameState::InvalidHeader(wire_len) => {
                        anyhow::bail!(
                            "received invalid AEAD frame header on socket=0x{socket:08X}: wire_len={wire_len}, raw_len={}, prefix={}",
                            self.recv_raw_len,
                            hex_prefix(candidate, 16)
                        );
                    }
                };

                let frame = &self.recv_raw_buf[processed..processed + total];
                let expected_recv_sequence = self
                    .session
                    .as_ref()
                    .map(|session| session.recv_sequence())
                    .unwrap_or_default();
                let plaintext = self
                    .session
                    .as_mut()
                    .context("session key is missing for receive path")?
                    .decrypt_recv_frame(&frame)
                    .with_context(|| {
                        format!(
                            "AEAD receive decryption failed on socket=0x{socket:08X} (raw_len={}, frame_len={}, recv_sequence={}, prefix={})",
                            self.recv_raw_len,
                            total,
                            expected_recv_sequence,
                            hex_prefix(frame, 16)
                        )
                    })?;
                self.append_plaintext(&plaintext)?;
                processed += total;
            }
        } else {
            let server_hello_magic = decode_protocol_tag(SERVER_HELLO_MAGIC);
            if self.recv_raw_len != 0
                && self.recv_raw_buf[..self.recv_raw_len.min(server_hello_magic.len())]
                    != server_hello_magic[..self.recv_raw_len.min(server_hello_magic.len())]
            {
                anyhow::bail!(
                    "received unexpected pre-handshake payload on socket=0x{socket:08X}: prefix={}",
                    hex_prefix(&self.recv_raw_buf[..self.recv_raw_len], 16)
                );
            }
        }

        if processed > 0 {
            self.recv_raw_len -= processed;
            let remaining_raw_len = self.recv_raw_len;
            if remaining_raw_len > 0 {
                self.recv_raw_buf
                    .copy_within(processed..processed + remaining_raw_len, 0);
            }
        }

        Ok(())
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

unsafe extern "system" fn hooked_select(
    nfds: i32,
    readfds: *mut FD_SET,
    writefds: *mut FD_SET,
    exceptfds: *mut FD_SET,
    timeout: *const TIMEVAL,
) -> i32 {
    let outcome = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        transport_select_impl(nfds, readfds, writefds, exceptfds, timeout)
    }));
    match outcome {
        Ok(result) => result,
        Err(_) => {
            // Degrade gracefully to stock select() so networking keeps working even if our
            // readability augmentation ever panics; just don't surface buffered data this tick.
            log::error!("transport select hook panicked");
            let original = TRANSPORT.lock().original_select;
            match original {
                Some(original_select) => unsafe {
                    original_select(nfds, readfds, writefds, exceptfds, timeout)
                },
                None => 0,
            }
        }
    }
}

fn transport_select_impl(
    nfds: i32,
    readfds: *mut FD_SET,
    writefds: *mut FD_SET,
    exceptfds: *mut FD_SET,
    timeout: *const TIMEVAL,
) -> i32 {
    // Snapshot which polled read sockets are holding buffered receive data, then release the lock
    // before the (potentially blocking) select() call so we never hold TRANSPORT across a syscall.
    let mut deliverable: [SOCKET; FD_SET_CAPACITY] = [0; FD_SET_CAPACITY];
    let mut deliverable_len = 0usize;
    let original_select = {
        let runtime = TRANSPORT.lock();
        let original_select = match runtime.original_select {
            Some(original_select) => original_select,
            // Hook is being torn down; the callsite is about to be restored. Report "nothing
            // ready" for this tick rather than dispatching through a missing pointer.
            None => return 0,
        };
        if !readfds.is_null() {
            let set = unsafe { &*readfds };
            let count = (set.fd_count as usize).min(set.fd_array.len());
            for &socket in set.fd_array[..count].iter() {
                if deliverable_len >= deliverable.len() {
                    break;
                }
                if let Some(connection) = runtime.connections.get(&socket) {
                    if connection.has_deliverable_recv() {
                        deliverable[deliverable_len] = socket;
                        deliverable_len += 1;
                    }
                }
            }
        }
        original_select
    };

    // If we already hold deliverable data, never let select() block waiting on the (drained)
    // kernel socket: poll with a zero timeout, then inject the readable sockets ourselves.
    let zero_timeout = TIMEVAL {
        tv_sec: 0,
        tv_usec: 0,
    };
    let effective_timeout = if deliverable_len == 0 {
        timeout
    } else {
        &zero_timeout as *const TIMEVAL
    };

    let mut result =
        unsafe { original_select(nfds, readfds, writefds, exceptfds, effective_timeout) };

    if deliverable_len > 0 && !readfds.is_null() {
        // A genuine select() error is irrelevant when we know data is pending; rebuild from zero.
        if result < 0 {
            result = 0;
        }
        let set = unsafe { &mut *readfds };
        for &socket in deliverable[..deliverable_len].iter() {
            if !fd_set_contains(set, socket) && (set.fd_count as usize) < set.fd_array.len() {
                set.fd_array[set.fd_count as usize] = socket;
                set.fd_count += 1;
                result += 1;
            }
        }
    }

    result
}

fn fd_set_contains(set: &FD_SET, socket: SOCKET) -> bool {
    let count = (set.fd_count as usize).min(set.fd_array.len());
    set.fd_array[..count]
        .iter()
        .any(|&candidate| candidate == socket)
}

fn legacy_loopback_send(
    original_send: SendFn,
    socket: SOCKET,
    buffer: windows_sys::core::PCSTR,
    len: i32,
    flags: SEND_RECV_FLAGS,
) -> i32 {
    unsafe { original_send(socket, buffer, len, flags) }
}

fn legacy_loopback_recv(
    original_recv: RecvFn,
    socket: SOCKET,
    buffer: windows_sys::core::PSTR,
    len: i32,
    flags: SEND_RECV_FLAGS,
) -> i32 {
    unsafe { original_recv(socket, buffer, len, flags) }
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
    if socket_uses_legacy_loopback_transport(socket) {
        log::debug!("Transport AEAD bypassed for loopback send socket=0x{socket:08X}");
        return Ok(legacy_loopback_send(
            original_send,
            socket,
            buffer,
            len,
            flags,
        ));
    }

    let original_recv = runtime
        .original_recv
        .context("transport recv hook is not initialized")?;
    let rsa_key = runtime
        .rsa_key
        .as_ref()
        .map(|key| key.0)
        .context("transport RSA key is not initialized")?;
    let send_rewrite_hook = runtime.send_rewrite_hook;

    let connection = runtime
        .connections
        .entry(socket)
        .or_insert_with(ConnectionState::default);
    connection.check_connection(socket);

    if connection.handshake_done {
        if let Some(server_hello) = peek_pending_server_hello(original_recv, socket)? {
            log::info!(
                "Transport AEAD observed a fresh server hello on socket=0x{socket:08X}; restarting the session"
            );
            connection.clear_crypto();
            perform_handshake(
                connection,
                socket,
                original_send,
                original_recv,
                rsa_key,
                Some(server_hello),
            )
            .context("failed restarting transport session after a fresh server hello")?;
        }
    }

    if !connection.handshake_done {
        log::info!("Rust transport handshake start for send socket=0x{socket:08X}");
        if let Err(error) = perform_handshake(
            connection,
            socket,
            original_send,
            original_recv,
            rsa_key,
            None,
        ) {
            connection.clear_crypto();
            anyhow::bail!("send-side handshake failed: {error:#}");
        }
    }

    if flags != 0 || len <= 0 || buffer.is_null() || (len as usize) > MAX_FRAME_PLAINTEXT {
        return Ok(unsafe { original_send(socket, buffer, len, flags) });
    }

    let plaintext = unsafe { slice::from_raw_parts(buffer.cast::<u8>(), len as usize) };
    let rewritten_plaintext;
    let plaintext = if let Some(rewrite_hook) = send_rewrite_hook {
        if let Some(candidate) = rewrite_hook(plaintext) {
            if candidate.len() <= MAX_FRAME_PLAINTEXT {
                rewritten_plaintext = candidate;
                rewritten_plaintext.as_slice()
            } else {
                log::warn!(
                    "transport plaintext rewrite ignored oversized candidate old={} new={}",
                    plaintext.len(),
                    candidate.len()
                );
                plaintext
            }
        } else {
            plaintext
        }
    } else {
        plaintext
    };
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
    let original_send = runtime
        .original_send
        .context("transport send hook is not initialized")?;
    let original_recv = runtime
        .original_recv
        .context("transport recv hook is not initialized")?;
    if socket_uses_legacy_loopback_transport(socket) {
        log::debug!("Transport AEAD bypassed for loopback recv socket=0x{socket:08X}");
        return Ok(legacy_loopback_recv(
            original_recv,
            socket,
            buffer,
            len,
            flags,
        ));
    }

    let rsa_key = runtime
        .rsa_key
        .as_ref()
        .map(|key| key.0)
        .context("transport RSA key is not initialized")?;

    if len == 0 {
        return Ok(0);
    }
    if len < 0 || buffer.is_null() {
        unsafe {
            WSASetLastError(WSAEWOULDBLOCK);
        }
        return Ok(SOCKET_ERROR);
    }
    let is_peek = (flags & MSG_PEEK) == MSG_PEEK;
    let unsupported_flags = flags & !MSG_PEEK;
    if unsupported_flags != 0 {
        log::warn!(
            "transport recv hook ignoring unsupported recv flags=0x{flags:08X} on socket=0x{socket:08X}; preserving AEAD stream alignment"
        );
    }

    let connection = runtime
        .connections
        .entry(socket)
        .or_insert_with(ConnectionState::default);
    connection.check_connection(socket);

    if is_peek {
        if let Some(copied) = connection.copy_plain_to_user(buffer, len as usize, false) {
            return Ok(copied);
        }

        if let Some(plaintext) =
            connection.peek_ciphertext_plaintext(original_recv, socket, len as usize)?
        {
            let to_copy = plaintext.len().min(len as usize);
            unsafe {
                copy_nonoverlapping(plaintext.as_ptr(), buffer.cast::<u8>(), to_copy);
            }
            return Ok(to_copy as i32);
        }

        if connection.handshake_done {
            unsafe {
                WSASetLastError(WSAEWOULDBLOCK);
            }
            return Ok(SOCKET_ERROR);
        }

        return Ok(unsafe { original_recv(socket, buffer, len, MSG_PEEK) });
    }

    loop {
        if let Some(copied) = connection.copy_plain_to_user(buffer, len as usize, true) {
            return Ok(copied);
        }

        if let Some(server_hello) = connection.take_buffered_server_hello() {
            if connection.handshake_done {
                log::info!(
                    "Transport AEAD detected a buffered server hello on socket=0x{socket:08X}; restarting the session"
                );
                connection.clear_crypto();
            }

            perform_handshake(
                connection,
                socket,
                original_send,
                original_recv,
                rsa_key,
                Some(server_hello),
            )
            .context("failed completing handshake from a buffered server hello")?;
            continue;
        }

        connection.process_buffered_recv_frames(socket)?;
        if let Some(copied) = connection.copy_plain_to_user(buffer, len as usize, true) {
            return Ok(copied);
        }

        let space = connection.next_socket_read_len(len as usize);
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
                0,
            )
        };

        if recvd <= 0 {
            let wsa_error = unsafe { WSAGetLastError() };
            let should_wait = wsa_error == WSAEWOULDBLOCK
                && (connection.first_recv_after_handshake || connection.has_partial_raw_frame());
            if should_wait {
                connection.first_recv_after_handshake = false;
                if wait_for_read(socket, POST_HANDSHAKE_READ_TIMEOUT_SECONDS)? {
                    continue;
                }
                unsafe {
                    WSASetLastError(WSAEWOULDBLOCK);
                }
                return Ok(SOCKET_ERROR);
            }

            if recvd == 0 || wsa_error != WSAEWOULDBLOCK {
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
    if wire_len < 24 {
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
    rsa_key: BCRYPT_KEY_HANDLE,
    initial_server_hello: Option<[u8; SERVER_HELLO_SIZE]>,
) -> anyhow::Result<()> {
    let mut server_hello_magic = decode_protocol_tag(SERVER_HELLO_MAGIC);
    let mut client_hello_magic = decode_protocol_tag(CLIENT_HELLO_MAGIC);
    let mut handshake_ack = decode_protocol_tag(HANDSHAKE_ACK);
    let server_hello = match initial_server_hello {
        Some(server_hello) => server_hello,
        None => {
            let mut server_hello = [0u8; SERVER_HELLO_SIZE];
            anyhow::ensure!(
                recv_exact(original_recv, socket, &mut server_hello)?,
                "failed receiving server hello"
            );
            server_hello
        }
    };

    anyhow::ensure!(
        &server_hello[..server_hello_magic.len()] == server_hello_magic,
        "invalid server hello magic"
    );

    let mut server_challenge = [0u8; 32];
    let mut server_public = [0u8; 64];
    server_challenge
        .copy_from_slice(&server_hello[server_hello_magic.len()..server_hello_magic.len() + 32]);
    server_public.copy_from_slice(&server_hello[server_hello_magic.len() + 32..SERVER_HELLO_SIZE]);
    log::debug!("transport server hello received");

    let mut client_random = generate_session_random()?;
    let ecdh_key = generate_ecdh_keypair()?;
    log::debug!("transport client hello prepared");

    let mut payload = [0u8; 128];
    payload[..32].copy_from_slice(&client_random);
    payload[32..64].copy_from_slice(&server_challenge);
    payload[64..128].copy_from_slice(&ecdh_key.public_xy);

    let mut ciphertext = rsa_encrypt_payload(&payload, rsa_key)?;
    let mut handshake = [0u8; CLIENT_HELLO_SIZE];
    handshake[..client_hello_magic.len()].copy_from_slice(&client_hello_magic);
    handshake[4..].copy_from_slice(&ciphertext);
    anyhow::ensure!(
        send_all(original_send, socket, &handshake)?,
        "failed sending client hello payload"
    );

    let mut shared_secret = compute_shared_secret(&ecdh_key.secret, &server_public)?;
    let keys = derive_session_keys(&shared_secret, &client_random, &server_challenge)?;
    shared_secret.zeroize();
    log::debug!("transport session material derived");

    let mut session = SessionAead::new(
        keys.client_to_server.key,
        keys.client_to_server.nonce_prefix,
        keys.server_to_client.key,
        keys.server_to_client.nonce_prefix,
    );
    let mut ack_frame = [0u8; 30];
    anyhow::ensure!(
        recv_exact(original_recv, socket, &mut ack_frame)?,
        "failed receiving handshake ack"
    );
    log::debug!("transport handshake ack frame received");
    let ack_plain = session
        .decrypt_recv_frame(&ack_frame)
        .context("failed decrypting handshake ack")?;
    anyhow::ensure!(
        ack_plain.as_slice() == handshake_ack,
        "unexpected handshake ack payload"
    );

    server_challenge.zeroize();
    server_public.zeroize();
    client_random.zeroize();
    payload.zeroize();
    ciphertext.zeroize();
    handshake.zeroize();
    server_hello_magic.zeroize();
    client_hello_magic.zeroize();
    handshake_ack.zeroize();

    connection.session = Some(session);
    connection.handshake_done = true;
    connection.first_recv_after_handshake = true;
    connection.recv_raw_len = 0;
    connection.recv_plain_len = 0;
    connection.recv_plain_off = 0;

    log::info!("Rust transport handshake completed for socket=0x{socket:08X}");
    Ok(())
}

fn peek_pending_server_hello(
    original_recv: RecvFn,
    socket: SOCKET,
) -> anyhow::Result<Option<[u8; SERVER_HELLO_SIZE]>> {
    let server_hello_magic = decode_protocol_tag(SERVER_HELLO_MAGIC);
    if !wait_for_read(socket, 0)? {
        return Ok(None);
    }

    let mut peeked = [0u8; SERVER_HELLO_SIZE];
    let peeked_len = unsafe {
        original_recv(
            socket,
            peeked.as_mut_ptr().cast(),
            SERVER_HELLO_SIZE as i32,
            MSG_PEEK,
        )
    };
    if peeked_len < SERVER_HELLO_SIZE as i32 {
        return Ok(None);
    }

    if &peeked[..server_hello_magic.len()] != server_hello_magic {
        return Ok(None);
    }

    anyhow::ensure!(
        recv_exact(original_recv, socket, &mut peeked)?,
        "failed consuming a pending server hello"
    );
    Ok(Some(peeked))
}

fn derive_session_keys(
    shared_secret: &[u8; 32],
    client_random: &[u8; 32],
    server_challenge: &[u8; 32],
) -> anyhow::Result<DerivedSessionKeys> {
    let mut ikm = [0u8; 96];
    ikm[..32].copy_from_slice(shared_secret);
    ikm[32..64].copy_from_slice(client_random);
    ikm[64..96].copy_from_slice(server_challenge);

    let mut hkdf_salt = decode_protocol_bytes(HKDF_SALT);
    let hkdf = Hkdf::<Sha256>::new(Some(&hkdf_salt), &ikm);
    let mut client_to_server_key = [0u8; 32];
    let mut server_to_client_key = [0u8; 32];
    let mut client_to_server_nonce_prefix = [0u8; 4];
    let mut server_to_client_nonce_prefix = [0u8; 4];
    let mut client_to_server_key_info = decode_protocol_bytes(CLIENT_TO_SERVER_KEY_INFO);
    let mut server_to_client_key_info = decode_protocol_bytes(SERVER_TO_CLIENT_KEY_INFO);
    let mut client_to_server_nonce_info = decode_protocol_bytes(CLIENT_TO_SERVER_NONCE_INFO);
    let mut server_to_client_nonce_info = decode_protocol_bytes(SERVER_TO_CLIENT_NONCE_INFO);

    hkdf.expand(&client_to_server_key_info, &mut client_to_server_key)
        .map_err(|_| anyhow::anyhow!("HKDF client-to-server key expansion failed"))?;
    hkdf.expand(&server_to_client_key_info, &mut server_to_client_key)
        .map_err(|_| anyhow::anyhow!("HKDF server-to-client key expansion failed"))?;
    hkdf.expand(
        &client_to_server_nonce_info,
        &mut client_to_server_nonce_prefix,
    )
    .map_err(|_| anyhow::anyhow!("HKDF client-to-server nonce expansion failed"))?;
    hkdf.expand(
        &server_to_client_nonce_info,
        &mut server_to_client_nonce_prefix,
    )
    .map_err(|_| anyhow::anyhow!("HKDF server-to-client nonce expansion failed"))?;

    let derived = DerivedSessionKeys {
        client_to_server: DirectionalKeyMaterial::new(
            client_to_server_key,
            client_to_server_nonce_prefix,
        ),
        server_to_client: DirectionalKeyMaterial::new(
            server_to_client_key,
            server_to_client_nonce_prefix,
        ),
    };
    hkdf_salt.zeroize();
    client_to_server_key_info.zeroize();
    server_to_client_key_info.zeroize();
    client_to_server_nonce_info.zeroize();
    server_to_client_nonce_info.zeroize();
    ikm.zeroize();
    Ok(derived)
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

fn import_rsa_public_key() -> anyhow::Result<(BCryptAlgorithm, BCryptKey)> {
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
    blob.zeroize();
    ensure_status(status, "BCryptImportKeyPair(RSA)")?;
    Ok((algorithm, BCryptKey(key)))
}

fn rsa_encrypt_payload(payload: &[u8; 128], key: BCRYPT_KEY_HANDLE) -> anyhow::Result<[u8; 256]> {
    let mut padding = BCRYPT_OAEP_PADDING_INFO {
        pszAlgId: BCRYPT_SHA256_ALGORITHM,
        pbLabel: null_mut(),
        cbLabel: 0,
    };

    let mut ciphertext = [0u8; 256];
    let mut written = 0u32;
    let status = unsafe {
        BCryptEncrypt(
            key,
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
    peer_sec1.zeroize();
    raw.zeroize();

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
    let (mut send_patches, mut recv_patches, mut select_patches) = {
        let mut runtime = TRANSPORT.lock();
        runtime.original_send = None;
        runtime.original_recv = None;
        runtime.original_select = None;
        runtime.send_rewrite_hook = None;
        runtime.connections.clear();
        runtime.rsa_key = None;
        runtime.rsa_algorithm = None;
        (
            std::mem::take(&mut runtime.send_patches),
            std::mem::take(&mut runtime.recv_patches),
            std::mem::take(&mut runtime.select_patches),
        )
    };
    send_patches.clear();
    recv_patches.clear();
    select_patches.clear();
}

fn peer_info(socket: SOCKET) -> Option<PeerInfo> {
    socket_info(socket, true)
}

fn local_info(socket: SOCKET) -> Option<PeerInfo> {
    socket_info(socket, false)
}

fn socket_uses_legacy_loopback_transport(socket: SOCKET) -> bool {
    peer_info(socket).is_some_and(|peer| is_loopback_ipv4_addr(peer.addr))
}

fn is_loopback_ipv4_addr(addr: u32) -> bool {
    addr.to_ne_bytes()[0] == 127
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
        if result > 0 {
            sent += result as usize;
            continue;
        }

        if result == 0 {
            return Ok(false);
        }

        let wsa_error = unsafe { WSAGetLastError() };
        if wsa_error == WSAEWOULDBLOCK {
            if wait_for_write(socket, HANDSHAKE_IO_TIMEOUT_SECONDS)? {
                continue;
            }
        }

        return Ok(false);
    }
    Ok(true)
}

fn recv_exact(original_recv: RecvFn, socket: SOCKET, buffer: &mut [u8]) -> anyhow::Result<bool> {
    let mut total = 0usize;
    while total < buffer.len() {
        if !wait_for_read(socket, HANDSHAKE_IO_TIMEOUT_SECONDS)? {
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

fn wait_for_write(socket: SOCKET, timeout_seconds: i32) -> anyhow::Result<bool> {
    let mut writefds = FD_SET::default();
    writefds.fd_count = 1;
    writefds.fd_array[0] = socket;
    let timeout = TIMEVAL {
        tv_sec: timeout_seconds,
        tv_usec: 0,
    };

    let ready = unsafe { select(0, null_mut(), &mut writefds, null_mut(), &timeout) };
    if ready == SOCKET_ERROR {
        anyhow::bail!("select() failed while waiting for handshake send readiness");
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

#[cfg(test)]
mod tests {
    use super::*;
    use crate::aead::encrypt_frame_with_material;

    fn test_material(byte: u8, prefix: [u8; 4]) -> DirectionalKeyMaterial {
        DirectionalKeyMaterial::new([byte; 32], prefix)
    }

    fn make_peer(addr: u32, port_host: u16) -> PeerInfo {
        PeerInfo {
            addr,
            port: port_host.to_be(),
        }
    }

    fn established_connection() -> ConnectionState {
        ConnectionState {
            last_socket: 0xF94,
            last_peer_known: true,
            last_peer_addr: 0x0102_0304,
            last_peer_port: 4000u16.to_be(),
            last_local_known: true,
            last_local_addr: 0x7F00_0001,
            last_local_port: 50557u16.to_be(),
            handshake_done: true,
            first_recv_after_handshake: false,
            session: Some(SessionAead::new(
                [0x11; 32],
                [0x10, 0x11, 0x12, 0x13],
                [0x22; 32],
                [0x20, 0x21, 0x22, 0x23],
            )),
            recv_raw_buf: [0; RAW_BUFFER_CAPACITY],
            recv_raw_len: 0,
            recv_plain_buf: [0; RAW_BUFFER_CAPACITY],
            recv_plain_len: 0,
            recv_plain_off: 0,
        }
    }

    #[test]
    fn endpoint_updates_reset_the_session() {
        let mut connection = established_connection();
        let peer = make_peer(0x0102_0304, 4001);
        let jittered_local = make_peer(0x7F00_0001, 50558);

        connection.update_socket_metadata(Some(peer), Some(jittered_local));

        assert!(!connection.handshake_done);
        assert!(connection.session.is_none());
        assert_eq!(connection.last_local_port, 50558u16.to_be());
        assert_eq!(connection.last_peer_port, 4001u16.to_be());
    }

    #[test]
    fn new_socket_resets_the_session() {
        let mut connection = established_connection();
        let peer = make_peer(0x0102_0304, 4100);
        let local = make_peer(0x7F00_0001, 60500);

        connection.reset_for_socket(0xFA0, Some(peer), Some(local));

        assert!(!connection.handshake_done);
        assert!(connection.session.is_none());
        assert_eq!(connection.last_socket, 0xFA0);
        assert_eq!(connection.last_local_port, 60500u16.to_be());
        assert_eq!(connection.last_peer_port, 4100u16.to_be());
    }

    #[test]
    fn buffered_server_hello_is_extracted() {
        let mut connection = ConnectionState::default();
        let server_hello_magic = decode_protocol_tag(SERVER_HELLO_MAGIC);
        let mut server_hello = [0u8; SERVER_HELLO_SIZE];
        server_hello[..server_hello_magic.len()].copy_from_slice(&server_hello_magic);
        server_hello[server_hello_magic.len()..server_hello_magic.len() + 32]
            .copy_from_slice(&[0xAA; 32]);
        server_hello[server_hello_magic.len() + 32..].copy_from_slice(&[0xBB; 64]);

        connection.recv_raw_buf[..SERVER_HELLO_SIZE].copy_from_slice(&server_hello);
        connection.recv_raw_len = SERVER_HELLO_SIZE;

        let extracted = connection
            .take_buffered_server_hello()
            .expect("server hello should be extracted");
        assert_eq!(extracted, server_hello);
        assert_eq!(connection.recv_raw_len, 0);
    }

    #[test]
    fn derive_session_keys_separates_directions() {
        let derived = derive_session_keys(&[0x11; 32], &[0x22; 32], &[0x33; 32])
            .expect("session keys should derive");

        assert_ne!(derived.client_to_server.key, derived.server_to_client.key);
        assert_ne!(
            derived.client_to_server.nonce_prefix,
            derived.server_to_client.nonce_prefix
        );
    }

    #[test]
    fn recv_material_can_build_a_server_frame() {
        let session = SessionAead::new(
            [0x11; 32],
            [0x10, 0x11, 0x12, 0x13],
            [0x22; 32],
            [0x20, 0x21, 0x22, 0x23],
        );
        let mut recv_sequence = 0;
        let frame = encrypt_frame_with_material(
            &session.recv_material(),
            &mut recv_sequence,
            b"walk 12 34 56",
        )
        .expect("server frame should encrypt");

        assert_eq!(recv_sequence, 1);
        assert_eq!(
            u16::from_be_bytes([frame[0], frame[1]]) as usize,
            frame.len() - 2
        );
    }

    #[test]
    fn known_material_matches_expected_wire_prefix() {
        let material = test_material(0x42, [0x10, 0x20, 0x30, 0x40]);
        let mut sequence = 0;
        let frame = encrypt_frame_with_material(&material, &mut sequence, b"AKA1")
            .expect("frame should encrypt");

        assert_eq!(&hex_prefix(&frame, 10), "00-1C-00-00-00-00-00-00-00-00");
    }

    #[test]
    fn loopback_ipv4_detection_uses_winsock_wire_order() {
        assert!(is_loopback_ipv4_addr(0x0100_007F));
        assert!(is_loopback_ipv4_addr(0x0200_007F));
        assert!(!is_loopback_ipv4_addr(0x0102_0304));
        assert!(!is_loopback_ipv4_addr(0xC0A8_0001));
        assert!(!is_loopback_ipv4_addr(0x7F03_0201));
    }

    #[test]
    fn connected_loopback_socket_uses_legacy_transport_bypass() {
        use std::net::{TcpListener, TcpStream};
        use std::os::windows::io::AsRawSocket;

        let listener = TcpListener::bind("127.0.0.1:0").expect("bind loopback listener");
        let address = listener.local_addr().expect("listener address");
        let client = TcpStream::connect(address).expect("connect loopback client");
        let (server, _) = listener.accept().expect("accept loopback client");

        assert!(socket_uses_legacy_loopback_transport(
            client.as_raw_socket() as SOCKET
        ));
        assert!(socket_uses_legacy_loopback_transport(
            server.as_raw_socket() as SOCKET
        ));
    }

    #[test]
    fn peek_copy_does_not_consume_plaintext() {
        let mut connection = ConnectionState::default();
        connection.recv_plain_buf[..7].copy_from_slice(b"NsTeST ");
        connection.recv_plain_len = 7;

        let mut peek_buf = [0u8; 4];
        let peeked = connection
            .copy_plain_to_user(peek_buf.as_mut_ptr().cast(), peek_buf.len(), false)
            .expect("peek should copy bytes");
        assert_eq!(peeked, 4);
        assert_eq!(&peek_buf, b"NsTe");
        assert_eq!(connection.recv_plain_off, 0);
        assert_eq!(connection.recv_plain_len, 7);

        let mut read_buf = [0u8; 7];
        let read = connection
            .copy_plain_to_user(read_buf.as_mut_ptr().cast(), read_buf.len(), true)
            .expect("real read should consume bytes");
        assert_eq!(read, 7);
        assert_eq!(&read_buf, b"NsTeST ");
        assert_eq!(connection.recv_plain_off, 0);
        assert_eq!(connection.recv_plain_len, 0);
    }

    #[test]
    fn buffered_complete_frame_is_returned_before_next_socket_read() {
        let mut connection = established_connection();
        let material = connection
            .session
            .as_ref()
            .expect("session")
            .recv_material();
        let mut sequence = 0;
        let frame = encrypt_frame_with_material(&material, &mut sequence, b"NsTeST ")
            .expect("frame should encrypt");
        connection.recv_raw_buf[..frame.len()].copy_from_slice(&frame);
        connection.recv_raw_len = frame.len();

        connection
            .process_buffered_recv_frames(connection.last_socket)
            .expect("buffered frame should decrypt");

        let mut out = [0u8; 7];
        let copied = connection
            .copy_plain_to_user(out.as_mut_ptr().cast(), out.len(), true)
            .expect("plaintext should be available");

        assert_eq!(copied, 7);
        assert_eq!(&out, b"NsTeST ");
        assert_eq!(connection.recv_raw_len, 0);
        assert_eq!(connection.recv_plain_len, 0);
    }

    #[test]
    fn max_size_server_frame_fits_in_raw_receive_buffer() {
        let mut connection = established_connection();
        let material = connection
            .session
            .as_ref()
            .expect("session")
            .recv_material();
        let mut sequence = 0;
        let plaintext = vec![0x41; MAX_FRAME_PLAINTEXT];
        let frame = encrypt_frame_with_material(&material, &mut sequence, &plaintext)
            .expect("maximum plaintext should encrypt");

        assert_eq!(frame.len(), (u16::MAX as usize) + 2);
        assert!(
            frame.len() <= connection.recv_raw_buf.len(),
            "maximum valid AEAD frame must fit in the raw receive buffer"
        );

        connection.recv_raw_buf[..frame.len()].copy_from_slice(&frame);
        connection.recv_raw_len = frame.len();

        connection
            .process_buffered_recv_frames(connection.last_socket)
            .expect("maximum buffered frame should decrypt");

        assert_eq!(connection.recv_plain_len, plaintext.len());
        assert_eq!(connection.recv_raw_len, 0);
    }

    #[test]
    fn established_receive_limits_kernel_read_to_requested_plaintext_plus_frame_overhead() {
        let mut connection = established_connection();

        assert_eq!(
            connection.next_socket_read_len(0x2000),
            0x2000 + FRAME_WIRE_OVERHEAD
        );

        connection.recv_raw_len = 4000;
        assert_eq!(
            connection.next_socket_read_len(0x2000),
            0x2000 + FRAME_WIRE_OVERHEAD - 4000
        );
    }

    #[test]
    fn pre_handshake_receive_keeps_full_raw_capacity() {
        let connection = ConnectionState::default();

        assert_eq!(connection.next_socket_read_len(0x2000), RAW_BUFFER_CAPACITY);
    }

    #[test]
    fn recv_hot_path_never_raw_passthroughs_consuming_flags() {
        let source = include_str!("transport.rs");
        let recv_impl = source
            .split("fn transport_recv_impl")
            .nth(1)
            .and_then(|tail| tail.split("fn classify_buffered_frame").next())
            .expect("transport_recv_impl should be present");

        assert!(
            !recv_impl.contains("original_recv(socket, buffer, len, flags)"),
            "encrypted recv must never consume raw ciphertext through the stock recv pointer; doing so skips an AEAD sequence and permanently desyncs the receive stream"
        );
    }

    #[test]
    fn recv_hot_path_waits_for_first_post_handshake_or_partial_frame() {
        let source = include_str!("transport.rs");
        let recv_impl = source
            .split("fn transport_recv_impl")
            .nth(1)
            .and_then(|tail| tail.split("fn classify_buffered_frame").next())
            .expect("transport_recv_impl should be present");

        assert!(
            recv_impl.contains("connection.first_recv_after_handshake")
                && recv_impl.contains("wait_for_read(socket, POST_HANDSHAKE_READ_TIMEOUT_SECONDS)"),
            "the first encrypted server frame after handshake must be allowed to arrive before the stock login recv path gives up"
        );
        assert!(
            recv_impl.contains("|| connection.has_partial_raw_frame()"),
            "partial AEAD frames must wait for completion because stock recv cannot consume encrypted fragments"
        );
    }

    #[test]
    fn buffered_plaintext_is_reported_as_select_readable() {
        let mut connection = established_connection();
        assert!(
            !connection.has_deliverable_recv(),
            "an idle connection must not be reported readable"
        );

        connection.recv_plain_buf[..5].copy_from_slice(b"hello");
        connection.recv_plain_len = 5;
        connection.recv_plain_off = 0;
        assert!(
            connection.has_deliverable_recv(),
            "undelivered decrypted plaintext must be reported readable so the stock select-gated pump drains it"
        );

        connection.recv_plain_off = 5;
        assert!(
            !connection.has_deliverable_recv(),
            "fully consumed plaintext must not be reported readable"
        );
    }

    #[test]
    fn buffered_complete_frame_is_reported_as_select_readable() {
        let mut connection = established_connection();
        let material = connection
            .session
            .as_ref()
            .expect("session")
            .recv_material();
        let mut sequence = 0;
        let frame = encrypt_frame_with_material(&material, &mut sequence, b"NsTeST ")
            .expect("frame should encrypt");
        connection.recv_raw_buf[..frame.len()].copy_from_slice(&frame);
        connection.recv_raw_len = frame.len();
        assert!(
            connection.has_deliverable_recv(),
            "a fully buffered AEAD frame must be reported readable so recv() is invoked to decrypt it"
        );

        // A partial frame still needs more kernel bytes, which the unmodified select() already sees.
        connection.recv_raw_len = 1;
        assert!(
            !connection.has_deliverable_recv(),
            "a partial frame must not be reported readable; the kernel still drives that wakeup"
        );
        assert!(
            connection.has_partial_raw_frame(),
            "a partial AEAD frame must be tracked so recv waits for the remaining ciphertext"
        );
    }

    #[test]
    fn fd_set_contains_matches_only_present_sockets() {
        let mut set = FD_SET {
            fd_count: 0,
            fd_array: [0; FD_SET_CAPACITY],
        };
        set.fd_array[0] = 0x1234;
        set.fd_array[1] = 0x5678;
        set.fd_count = 2;
        assert!(fd_set_contains(&set, 0x1234));
        assert!(fd_set_contains(&set, 0x5678));
        assert!(!fd_set_contains(&set, 0x9ABC));
    }

    #[test]
    fn select_hook_surfaces_buffered_receive_data() {
        let source = include_str!("transport.rs");
        assert!(
            source.contains("unsafe extern \"system\" fn hooked_select"),
            "a select() hook must exist to surface buffered receive data to the stock pump"
        );
        assert!(
            source.contains("SELECT_WRAPPER_CALL_OFFSETS"),
            "the select() callsite must be patched alongside send/recv"
        );
        let install = source
            .split("pub fn install_transport_crypto")
            .nth(1)
            .and_then(|tail| tail.split("\nimpl ConnectionState").next())
            .unwrap_or(source);
        assert!(
            install.contains("select_wrapper") && install.contains("hooked_select as usize"),
            "install_transport_crypto must patch the select wrapper callsite"
        );
    }
}
