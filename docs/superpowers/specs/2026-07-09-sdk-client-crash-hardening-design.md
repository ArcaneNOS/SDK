# SDK Client Crash Hardening Design

**Date:** 2026-07-09

**Status:** Approved

## Goal

Keep every currently enabled Arcane SDK feature while removing SDK-originated unsafe client mutations, fixing the known production crash families, and making any previously unknown client failure actionable from production evidence.

The closed-source client cannot be guaranteed never to crash. This design instead establishes a strict SDK safety boundary: SDK-added code must not mutate native client objects from the wrong thread, after their owning screen or world generation ends, or when the exact hook ABI cannot be proven for the production binary.

## Production Baseline

The affected release is public manifest version `2026.07.08.195742`. Direct CDN downloads and the local authoritative runtime match byte-for-byte:

- `Arcane.exe`: size `4,073,984`, SHA-256 `19ba79fb2eca94a58ce4535211ccbcad6b7334df1c2d094360b6b54cc49f4f23`
- `EWSF.EWS` / `arcane_sdk_dll.dll`: size `2,832,384`, SHA-256 `84b0f30b5e4ba6d6f118fd5fa175820c1cdf82630115f7fbca7528234e706a50`

The Ghidra project loaded at `http://localhost:8081/sse` maps the same preferred base `0x00400000` and the production code layout. Ghidra output was cross-checked against disassembly of `C:\Arcane\Arcane.exe` whenever the Ghidra database lacked a clean function boundary.

## Root-Cause Findings

| Fault | Proven client behavior | Design response |
| --- | --- | --- |
| `0x00409673`, `0x00409726` | Delphi/FastMM `FreeMem` reads corrupted allocator metadata. The repeating `0x88xxxxxx` targets are downstream evidence of an earlier invalid SDK write, not valid patch sites. | Never patch the allocator. Eliminate off-thread and stale-object SDK writes, then use stack/context evidence to identify any remaining writer. |
| `0x005A0941` and adjacent `0x005A0AE6` path | Hit-visual update reuses an entity pointer and dereferences `entity + 0xBC` or its vtable callback. The existing entry precheck can race with the stock function re-reading the pointer. | Replace the check-then-use design with a single guarded decision at the actual risky branch or a producer-side lifetime fix. A stale visual record is completed/dropped; valid hit animations remain unchanged. |
| `0x0073322C` | Status/target computation dereferences a stale entity passed in `EDX`/held in `EDI`. | Resolve or validate the entity against the current world generation immediately before use; invalid targets return the stock “no status” result. |
| `0x0058008A` | A native UI refresh dereferences a null member loaded from `this + 0xE8`. | Defer that refresh until the member exists; do not disable the window or feature. |
| `0x005700A6` | A world/player-dependent update reaches `player + 0xA9` while the current player pointer is null. | Skip the current update outside a live world and retry on a later UI tick. |
| `0x00480241` | The stock glyph lookup returns null and the renderer immediately dereferences the glyph record. | Preserve text rendering and use the stock-compatible missing-glyph/skip path for only that character. |

The existing bridge already documents that writable-memory checks alone did not prevent freed selector buttons from being reused and stamped with SDK styling values. Several prior guard commits did not eliminate the allocator signature, so adding another broad pointer-range check is not an acceptable architecture.

## Safety Architecture

### 1. Separate packet state from native UI commits

Packet send/receive hooks may parse packets, update owned Rust state, set atomic pending flags, and invalidate a screen/world generation. They must not call native widget mutation functions.

All native UI creation, layout, visibility, styling, and teardown commits run from the client UI thread through the existing Windows message hook. The runtime records the UI thread ID at hook installation and rejects native mutation work on any other thread. A rejected off-thread request remains pending for the next UI-thread tick.

This preserves the current feature set while removing concurrent packet/UI mutation as a source of use-after-free and heap corruption.

### 2. Replace raw cached pointers with generation-scoped native leases

Every cached client object used after its creation callback is represented by a `NativeObjectLease` containing:

- object pointer;
- expected class vtable;
- owner pointer and expected owner vtable where applicable;
- screen/world generation;
- creation UI thread ID;
- feature-specific identity token, such as click-handler context or entity ID/type.

Before every native read or write, the lease must prove all of the following:

1. execution is on the captured UI thread;
2. the generation still matches the active screen/world generation;
3. the full accessed range is committed and has the required access;
4. object and owner vtables match the captured classes and point into the production executable image;
5. the feature-specific identity still matches.

Map changes, character/channel transitions, close callbacks, owner destruction, and explicit clear packets advance the relevant generation and invalidate all older leases. A failed validation clears the lease and feature-local native state without touching client memory.

No periodic runtime may store or mutate an unleased raw widget/entity pointer.

### 3. Centralize native mutation

Native reads and writes go through a small bridge layer with one responsibility: validate a lease and perform a bounded mutation. Feature code supplies desired state, not arbitrary pointer arithmetic.

The bridge is fail-closed:

- invalid or uncertain identity: clear the lease and return without writing;
- unavailable target object: keep desired state pending for a later UI tick;
- unexpected native exception inside the bounded access: report the hook/feature signature, invalidate the lease, and return through the explicitly designed fallback branch;
- no global exception swallowing and no changes to unrelated stock exception behavior.

### 4. Make every hook an explicit ABI contract

Each installed hook defines and verifies:

- exact production bytes to be overwritten;
- overwrite length ending on instruction boundaries;
- input registers and stack arguments;
- registers, flags, and stack space that must be preserved;
- original branch behavior and all continuation addresses;
- feature-specific safe fallback behavior.

Hook installation validates the complete contract before changing code. Installation is transactional per feature: if any required hook fails validation or installation, every hook already installed for that feature is removed and original bytes are restored.

For the approved production binary all features are expected to install. On a future unknown client binary, a mismatched individual feature fails closed rather than installing an unsafe hook.

## Feature Preservation

No current SDK feature is removed or globally disabled.

- Hit visuals continue for live entities; only stale queued records are discarded.
- Target selection and target status remain; despawned targets return no status.
- Community quest, status timer, map-boss, minimap, specialist build selector, title favorite, companion skill bars, role/rank icons, battle pass, wings, motion/emote, Fortuna, and other current native UI behavior remain enabled.
- A missing screen/world/widget dependency defers one commit and retries on the next UI tick.
- A missing font glyph affects only that character.

The safety fallback is always the smallest skipped native operation, never removal of the containing feature.

## Data Flow

1. A packet hook copies validated packet data into SDK-owned state.
2. The packet hook updates a generation or pending-bit atomically and returns without touching native UI.
3. The UI-thread message hook drains pending work.
4. The feature acquires or revalidates its native leases.
5. The centralized bridge performs the bounded native mutation.
6. On validation failure, the lease is cleared and the work is either dropped as stale or retained for a later UI tick according to feature semantics.
7. Close/transition signals advance the generation before any later UI commit can reuse old pointers.

## Production Crash Evidence

The current vectored exception handler formats Rust strings, opens files, and can take allocator-dependent paths while handling suspected heap corruption. It will be replaced by a bounded evidence path:

- fixed-size, preallocated crash slots;
- no heap allocation, Rust formatting, mutex, or shared logger use in the exception handler;
- UTC timestamp, PID, fault thread ID, captured UI thread ID, exception code/address/access target, register context, bounded stack addresses, SDK/executable hashes, active feature/hook bitset, and screen/world generation;
- deduplication by module/offset/access signature;
- `EXCEPTION_CONTINUE_SEARCH` for all observed client exceptions;
- a small `arcane-crash-reporter.exe` helper, launched once during SDK initialization, waits on pre-created shared memory and event handles; the exception handler only copies its fixed record and signals the helper;
- at most one minidump attempt per client process, with a bounded completion wait so repeated handled exceptions cannot repeatedly freeze the game;
- the helper holds no SDK feature state, exits with its parent client, performs no network upload, and is optional at runtime;
- helper absence, timeout, or dump failure leaves normal client exception handling unchanged and retains the allocation-free text record.

The out-of-process dump writer avoids calling DbgHelp or the possibly corrupted client heap from the faulting process. It is diagnostic only: its absence or failure cannot disable SDK features or alter exception disposition.

## Error Handling

- Invalid lease: clear it, do not write, and retry only if the desired state remains current.
- Wrong thread: enqueue/preserve pending state for the UI thread.
- Hook contract mismatch: leave original bytes untouched and report the exact mismatch.
- Partial feature installation: rollback that feature’s installed hooks in reverse order.
- Diagnostic failure: retain the fixed text breadcrumb and continue the normal exception search.
- Repeated known stale record: deduplicate diagnostics and take the feature-specific no-op/drop branch.

## Test Strategy

Implementation follows red-green-refactor. No production crash fix is written before a failing regression test demonstrates the unsafe behavior.

### Lease and thread tests

- live object with matching generation/vtable/owner succeeds;
- freed or inaccessible object fails without a write;
- allocation recycled with a different vtable fails;
- owner changed or destroyed fails;
- stale screen/world generation fails;
- wrong-thread mutation becomes pending and succeeds only on a simulated UI tick;
- invalidation is idempotent and cannot resurrect an older lease.

Tests use allocated pages and guard/no-access pages so they exercise real memory protections, not only mocks.

### Known crash corpus

Each supplied fault family gets a focused regression fixture reproducing its bad input contract and proving the designed fallback:

- corrupt/stale visual entity and auxiliary pointer;
- stale target entity;
- null UI member;
- absent current player/world object;
- null glyph lookup result;
- cached widget allocation recycled into unrelated heap data.

The allocator fault itself is a negative assertion: no test or production patch may intercept `0x00409673`/`0x00409726`.

### Hook ABI tests

- validate exact bytes from the production `Arcane.exe` fixture;
- reject one-byte drift before mutation;
- verify overwrite lengths are complete instruction sequences;
- execute focused x86 hook harnesses to prove stack balance, register/flag preservation, and branch results;
- verify rollback restores original bytes exactly;
- disassemble the built hook stubs and assert their real branch destinations.

Existing source-string assertions may remain as documentation checks but are not sufficient proof for crash-critical hooks.

### Full verification

- focused regression tests must show red before the fix and green after it;
- complete Rust/native test suite;
- `Release|x86` SDK build;
- manifest and executable fingerprint validation;
- direct deploy into `C:\Arcane` with all current features enabled;
- smoke coverage of login/character select, map changes, channel/relog transitions, opening/closing each custom window, combat hit visuals, targeting, companion transitions, and text containing a missing glyph;
- verify no new crash/panic signatures and no feature regression in the smoke run;
- publish the approved artifacts and verify public `/client/` manifest and downloaded artifact hashes against the locally tested files.

Remote production crashes that cannot be reproduced locally are not declared fixed from unit tests alone. They are considered addressed only when the exact unsafe contract is covered and the replacement production evidence no longer reports the signature across the agreed observation window.

## Success Criteria

1. Every currently enabled SDK feature remains available on the approved production client.
2. Native UI mutation occurs only on the captured UI thread.
3. Cached native objects are generation-scoped leases; crash-critical periodic code performs no raw cached-pointer writes.
4. Every modified hook has an executable ABI regression test and transactional rollback.
5. All supplied fault families have a focused failing-then-passing regression.
6. The SDK never patches or swallows the FastMM allocator faults.
7. A new unknown production crash yields release, hook, register, stack, and generation evidence without relying on the damaged heap.
8. Local, packaged, and public CDN artifacts are byte-identical after verification.

## Non-Goals

- Rewriting the stock client memory manager.
- Globally suppressing access violations.
- Disabling SDK features to make the logs quiet.
- Broad client refactors unrelated to native object lifetime or the reported crash paths.
- Claiming that unrelated closed-source client defects are impossible.
