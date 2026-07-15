# Arcane SDK V2 All-C++ Isolated Rewrite Design

Status: implemented and packaged for the exact target
Target game: `C:\Arcane\Arcane.exe` 0.9.3.3252
Target SHA-256: `19BA79FB2ECA94A58CE4535211CCBCAD6B7334DF1C2D094360B6B54CC49F4F23`
In-process target: MSVC C++20 x86
Out-of-process target: MSVC C++20 x64

## Decision

SDK V2 is all C++. Rust, Cargo, .NET, and a managed runtime are absent from the
production V2 artifact set.

The language change is paired with a process boundary:

- `EWSF.EWS` is a tiny x86 compatibility loader;
- `arcane_sdk_dll.dll` is a constrained x86 agent inside `Arcane.exe`;
- `arcane-sdk-host.exe` is an isolated x64 C++ process containing packet models,
  feature state, configuration, view trees, and reusable APIs;
- one versioned, authenticated, bounded named pipe connects the agent and host.

The host cannot directly corrupt game memory. The agent still can, so all foreign
memory operations stay in small typed gateways that verify the exact executable and
expected instruction bytes before installation or use.

## Compatibility Contract

V2 keeps the client-facing names expected by the current installation:

- `EWSF.EWS` exports `ShowNostaleSplash` and `FreeNostaleSplash`;
- `EWSF.stock` is the unmodified stock splash library;
- `arcane_sdk_dll.dll` is the x86 agent;
- `arcane-sdk-host.exe` is the x64 host;
- `arcane-sdk.toml` is the bounded host configuration;
- `sdk-v2-target.json` records client and artifact hashes.

Existing server packet formats remain compatible unless a row in
`sdk-v2/contracts/feature-parity.md` explicitly replaces one. The NoS0577 flow no
longer embeds a shared HMAC secret in the client: V2 extracts the server-issued nonce
already carried by the signed login token. After validating the JWT, the server
matches that signed nonce to the packet and derives the stable machine tag with its
server-only HMAC secret. Legacy ninth-token HMAC proofs remain accepted for older
clients. Private signing material and authorization decisions remain server-side.

## Architecture

```mermaid
flowchart LR
    G["Arcane.exe"]
    G --> S["EWSF.EWS compatibility loader"]
    S --> A["x86 C++ agent"]
    A -->|"fixed queue, bounded frames"| P["authenticated named pipe"]
    P --> H["x64 C++ host"]
    H -->|"bounded commands and UI transactions"| P
    A --> C["verified client ABI gateways"]
    C --> G
```

The SDK compatibility bootstrap starts and monitors the host from the agent after
loader lock. This keeps the rewrite self-contained in the SDK package.

## Process Responsibilities

### SDK Compatibility Bootstrap

The x86 agent verifies the exact game image, creates a cryptographically random
session nonce and pipe name, starts the sibling `arcane-sdk-host.exe`, binds the
session to the expected game/host PIDs and hash, and observes the host handle for the
life of the SDK session. Host loss clears optional snapshots and leaves stock paths
available.

### x64 C++ Host

The host owns:

- bounded configuration parsing and feature capability gating;
- packet tokenization, decoding, validation, and state reducers;
- scheduling and derived state;
- reusable TNT component trees and UI diff batching;
- outbound packet builders for native actions;
- lifecycle and feature health counters;
- future host-only integrations such as Discord presence.

The host never receives a client pointer or executes a client ABI call.

### x86 C++ Agent

The agent owns only in-process work:

- exact executable fingerprint verification;
- transactional hook installation and rollback;
- register/stack-preserving packet detours;
- fixed-capacity event and command queues;
- UI-thread dispatch;
- native widget creation and typed client calls;
- client allocator/string ownership for outbound packets;
- bounded transport handshake, framing, and socket-buffer ownership;
- fail-open behavior when the host is absent or a command is invalid.

The pipe thread never calls a native TNT method. UI work is queued and applied on
the game UI thread.

## Memory and Ownership Rules

1. Native TNT parents own native widgets. The SDK records leases; it does not free a
   parent-owned widget.
2. A lease contains feature ID, logical widget ID, generation, kind, native pointer,
   and parent root. A changed root invalidates all leases.
3. Delphi strings are created and cleared only with verified client routines. CRT
   ownership never crosses into Delphi and Delphi ownership never crosses into CRT.
4. Render/gameplay hooks do not allocate, block, lock, log, parse full packets, touch
   the filesystem, or wait for IPC. The three transport wrappers are the explicit
   exception: they serialize fixed connection state and may wait only on the socket
   with bounded handshake/frame-completion timeouts.
5. All pipe payloads, packet copies, token counts, UI trees, text fields, list pages,
   and queues have compile-time maxima.
6. Unknown commands, invalid generations, unexpected bytes, unavailable features,
   and an unknown executable fingerprint produce no native mutation.
7. Native calls are centralized by ABI and exact-client contract; feature code does
   not contain addresses, offsets, or inline assembly.

The host may use normal C++ value types and RAII because it is isolated. Agent code
uses RAII for handles and virtual memory plus fixed arrays/queues on mutation paths.

## Executable and Ghidra Contract

The supported binary is identified by filename, version, disk size, preferred base,
architecture, and SHA-256. Generated contract data lives in
`sdk-v2/include/arcane/contracts/client_contract.generated.hpp`; Ghidra verification
evidence lives in `sdk-v2/contracts/arcane-0.9.3.3252.ghidra.json`.

Before a hook or native backend is enabled, V2 verifies both the executable identity
and the exact bytes at every required site. A failed requirement disables that slice;
it does not install a partial group.

Verified packet boundaries currently include:

- `PacketSend` at `0x004EB078`;
- `PacketRecv` at `0x004DB62C`;
- NoS0577 call sites at `0x004EBE67` and `0x004EBE77`.

Verified transport boundaries include the two `send` calls at `0x004DADAD` and
`0x004DADE3`, the `recv` call at `0x004DAD64`, and the `select` call at
`0x004DAF86`. All four are committed as one exact-byte transaction. The module uses
eight fixed connection slots, fixed 65,537-byte frame/plaintext buffers, deterministic
socket-handle reuse detection, and no per-packet heap ownership.

Transport key exchange matches the existing server contract: public RSA-2048
OAEP-SHA256 protects the 128-byte client hello, ephemeral P-256 ECDH feeds HKDF-SHA256,
and directional ChaCha20-Poly1305 frames carry a big-endian length and sequence. The
RSA public key and HKDF labels are public protocol material. RSA private material and
authorization/HMAC secrets remain server-side.

Verified reusable UI primitives include panel, label, form, text/custom/graphic
button, gauge, bounds, visibility, interactivity, panel skin, gauge range/value, and
client WideString conversion. Feature code consumes semantic contracts rather than
duplicating those addresses.

## IPC

One owner-only named pipe carries versioned POD frames:

```text
magic | major | minor | type | flags | payload_size | sequence | payload
```

Authentication binds the random 256-bit nonce, expected host PID, game PID, current
user ACL, agent build, and exact client SHA-256. Payloads are capped at 1024 bytes.
Sequence numbers must increase. The agent uses a fixed queue and never waits inside a
hook. UI trees are transmitted as begin/continuation/end transactions with at most
four records per batch and 128 widgets per tree.

There is no shared-memory dependency. Target blocking, guard interaction, and
rank/reputation icons use authenticated begin/continuation/end snapshot commands.
The agent validates the complete fixed-capacity generation before publishing it into
atomic arrays. Guarded map, server/channel, and player-character telemetry crosses
the pipe only as bounded POD values; no live client pointer is serialized. Hooks
perform bounded, allocation-free reads and fail open if a write is in flight.

## Reusable C++ SDK and TNT Components

Host feature code builds declarative trees with:

- `TntPanel`
- `TntWindow`
- `TntLabel`
- `TntButton`
- `TntGraphicButton`
- `TntIconButton`
- `TntGauge`
- `TntIconSlot`

Each component has a logical generational ID, parent ID, bounds, visibility,
interactivity, text/value data, and optional action. The agent translates the tree to
verified client objects on the UI thread. A complete tree is staged and becomes
active only after its transaction validates.

`TntIconSlot` uses the verified stock item lookup and slot initializer and remains
parent-owned like the surrounding native widgets. `TntGraphicButton` keeps graphic
button behavior reusable while leaving unverified custom state imagery on the stock
presentation path.

## Configuration

The host reads at most 64 KiB from `arcane-sdk.toml`. Missing configuration uses
defaults. Malformed known boolean or numeric values stop host startup. Unknown keys
are ignored for forward compatibility. A compile-time availability table masks the
configuration: a user toggle cannot activate a V2 feature whose implementation or
native contract is unfinished.

## Failure Behavior

| Failure | Result |
|---|---|
| Unknown client hash/version/size | No hooks or native UI calls |
| Hook byte mismatch | No partial hook group is committed |
| Host exits or pipe closes | Agent stops optional command processing; stock path remains |
| Event queue full | Event is dropped and a fixed counter increments |
| Invalid frame/sequence/payload | Connection is rejected or closed |
| UI queue overflow | Renderer is desynchronized and remounted from a later full tree |
| Invalid/stale widget lease | Operation is rejected; tree may be remounted |
| Invalid configuration | Host exits with `ERROR_BAD_CONFIGURATION` |
| Unavailable feature enabled in config | Capability mask keeps it disabled |

## Source Structure and Size Rules

The V1 15k-line files are frozen except for production fixes. V2 separates:

- `src/loader`: compatibility exports only;
- `src/agent/hooking`: detour engine and transaction ownership;
- `src/agent/transport`: socket I/O, connection buffers, handshake, CNG crypto,
  callsite ownership, and `select` readability adaptation as separate modules;
- `src/agent`: verification, IPC, UI dispatch, typed ABI gateways;
- `src/host/features`: one bounded model/reducer/view slice per feature family;
- `include/arcane/ui`: reusable component and wire contracts;
- `include/arcane/ipc`: process-neutral POD protocol;
- `include/arcane/contracts`: generated exact-client contracts.

Targets are 400 physical lines for mutation-heavy agent files and 600 for host model
files. A larger file must contain one cohesive mechanism and is split before adding a
second responsibility. Common TNT contract/object/bounds checks are already isolated
in `tnt_native_api.cpp`; the backend stays limited to construction/property/lease
orchestration.

## Acceptance Gates

V2 is ready for general rollout only when:

- every retained parity row is `complete`, `native` with an explicitly accepted
  cosmetic limitation, or `removed` with an explicit legacy boundary;
- all client mutations are contract-backed and exact-byte checked;
- agent queues, buffers, widget trees, tokens, and packet models are bounded;
- host and agent pass MSVC `/W4 /WX`, `/GS`, `/sdl`, CFG, and release LTCG;
- the package contains no Rust, Cargo, .NET, or unmanaged third-party runtime;
- SDK-local loader/agent/host startup and stock rollback are exercised;
- focused contract/model/action tests pass for each migrated feature family.
