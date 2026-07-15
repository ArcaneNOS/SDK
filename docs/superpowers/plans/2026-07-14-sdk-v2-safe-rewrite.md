# Arcane SDK V2 All-C++ Rewrite Plan

Target: `C:\Arcane\Arcane.exe` 0.9.3.3252
Architecture: x86 MSVC C++ agent plus isolated x64 MSVC C++ host
Delivery: `EWSF.EWS`, `EWSF.stock`, `arcane_sdk_dll.dll`,
`arcane-sdk-host.exe`, `arcane-sdk.toml`, and `sdk-v2-target.json`

## Non-negotiable Rules

- V2 production artifacts contain no Rust, Cargo, .NET, or managed runtime.
- No client mutation is enabled from an unverified or stale address.
- No native pointer crosses IPC.
- Hooks are fixed-time, bounded, nonblocking, allocation-free, and fail-open.
- Native widgets and Delphi strings remain owned by the client conventions that
  created them.
- Unrelated V1 and user worktree changes are preserved.
- Validation is focused by changed feature family; broad suites are not the default.

## Phase 1: Inventory and Exact Target

Status: complete.

- Inventory loader exports, hooks, patches, client calls, packet headers, UI objects,
  configuration, SDK artifacts, and server auth dependencies.
- Pin filename, version, size, SHA-256, image base, and architecture.
- Record every retained feature in `sdk-v2/contracts/feature-parity.md`.
- Freeze V1 feature additions while the owner moves to V2.

## Phase 2: Ghidra Contract Pack

Status: complete for the current foundation; feature-specific verification continues.

- Verify packet send/receive, NoS0577, native TNT constructors/methods, HUD root, and
  Delphi string routines in the exact imported program.
- Generate C++ contract tables from the manifest.
- Verify expected bytes again from the on-disk PE before any mutation.
- Mark unresolved sites disabled; do not infer function boundaries from old offsets.

## Phase 3: All-C++ Process Foundation

Status: complete.

- Build a forwarding x86 `EWSF.EWS` loader.
- Build a statically linked x86 agent and x64 host.
- Add RAII handle/virtual-memory ownership and fixed-capacity queues.
- Add an owner-only named pipe, nonce/PID/hash handshake, bounded frames, and strict
  sequence validation.
- Add transactional x86 detours with expected-byte checks, overlap rejection,
  trampoline sealing, rollback, and instruction-cache flushing.
- Compile with `/W4 /WX /GS /sdl /guard:cf /GL /LTCG`.

## Phase 4: Login Authorization Coordination

Status: complete.

- Preserve the existing NoS0577 server contract while removing the compiled client
  HMAC secret.
- Extract the short-lived nonce from the signed login token already present in NoS0577.
- Derive/validate the machine binding server-side.
- Rewrite the login packet with client allocator/clear functions only.
- Keep any legacy server fallback explicitly environment-gated.

## Phase 5: Reusable Native UI

Status: functional; stock item-icon binding and typed native API extraction are complete,
while graphic-button image styling remains.

- Implement generational `TntPanel`, `TntWindow`, `TntLabel`, `TntButton`,
  `TntGraphicButton`, `TntIconButton`, `TntGauge`, and `TntIconSlot` models.
- Serialize changed full trees as bounded transactional batches.
- Dispatch all client UI work onto the actual game UI thread.
- Construct children with verified native parent ownership.
- Validate root generation, kind, bounds, text length, and expected native bytes.
- Bind callbacks to stable in-agent action contexts and return only logical actions to
  the host.
- Use the Ghidra-verified stock item lookup and slot initializer for real item icons.
- Next: verify real graphic-button state images.
- Keep `tnt_native_backend.cpp` limited to construction/property/lease orchestration;
  common contract/object/bounds checks now live in `tnt_native_api.cpp`.

## Phase 6: Host Configuration and Capability Gating

Status: complete.

- Parse at most 64 KiB of the existing TOML shape in C++.
- Package the config next to the host and pass its exact path.
- Use defaults if absent; reject malformed known values.
- Mask requested toggles against an explicit implemented-feature table.
- Publish that complete feature map to the agent after the authenticated handshake;
  every native branch defaults to stock behavior until its gate arrives.
- Keep unresolved native features unavailable even when their old config key is true.

## Phase 7: Feature Migration Slices

Status: in progress.

Each slice must move in this order:

1. route and bound packet input;
2. parse into a feature-owned state model;
3. define transition/cleanup rules;
4. build a reusable component tree;
5. bind validated actions;
6. add the exact native contract only if required;
7. add focused evidence and update the parity ledger.

Completed model/native slices:

- connection state;
- community quests;
- event/status timers;
- specialist build sets with outbound actions;
- Gold Eater with outbound spin action;
- map boss counter;
- raid box drop preview;
- FT/PT Holy gauge;
- target-block, guard-talk, and rank-icon bounded models, atomic snapshots, actions,
  and exact native hooks;
- quickslot mount and family-reward exact native gates;
- minimap layout and map/server/channel guarded native state;
- role/name color plus the shared reputation/rank renderer transaction;
- bounded player-character identity from the exact `TPlayerObjManager` global;
- reversible 23-site upgrade progress timing transaction;
- server-compatible RSA/P-256/HKDF/ChaCha20-Poly1305 transport with transactional
  `send`/`recv`/`select` callsite ownership;
- battle-pass mission/reward/timer packets;
- raid-list and published-raid packet variants.

Next migration order:

1. stock button imagery;
2. map mutation and remaining character/customization presentation;
3. standard-info presentation;
4. upgrade booster and item-buff slots;
5. companion/Ancelloan skill bars;
6. title, wing, and fairy render snapshots;
7. rarity, resolution, and glow;
8. host-only Discord presence.

Rows marked `disabled` stay disabled until Ghidra establishes an exact instruction
boundary and ABI for this binary.

## Phase 8: Synchronous Snapshot Plane

Status: complete for target blocking, guard interaction, and role/rank/reputation icons.

- Do not add shared memory for normal packet/UI traffic.
- Transmit compact POD snapshots in authenticated begin/continuation/end batches.
- Stage and validate a complete revision before atomically publishing fixed arrays.
- Hooks use bounded sequence-checked reads or choose stock behavior.
- No parsing, allocation, callbacks, or IPC wait occurs in the render hook.

## Phase 9: SDK Loader and Package Integration

Status: complete; compatibility bootstrap and the verified SDK package script exist.

- Package the stock splash separately and forward its exact exports.
- Package all five runtime/config artifacts plus hash metadata.
- Keep host startup and monitoring inside the SDK agent.
- Pass nonce, pipe name, game PID, and configuration path through bounded arguments;
  bind the authenticated handshake to the actual host PID.
- Verify missing/invalid host leaves the stock game path available.
- Keep V1 and stock rollback selectable until V2 parity is accepted.

## Phase 10: Focused Validation and Rollout

Status: focused foundation/model tests pass; live canary and delivery proof pending.

Required focused checks:

- login rewrite, length updates, and server nonce validation;
- packet model bounds and state transitions;
- UI wire transaction validation and action packet construction;
- configuration gating and unavailable-feature masking;
- strict x86 agent and x64 host release builds;
- exact artifact hashes and absence of Rust/.NET dependencies;
- exact client fingerprint rejection;
- server-protocol HKDF and ChaCha20-Poly1305 vectors;
- fragmented transport receive ownership and replay rejection;
- controlled host loss and queue overflow behavior;
- live canary of native window construction and UI-thread ownership;
- SDK loader/agent/host startup and stock rollback using the final package.

General rollout waits for the parity ledger, canary, SDK package hash proof, and
rollback exercise. A local build alone is not production proof.
