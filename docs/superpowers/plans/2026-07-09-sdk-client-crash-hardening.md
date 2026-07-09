# SDK Client Crash Hardening Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Preserve every enabled Arcane SDK feature while eliminating off-thread/stale native-object mutations, fixing every supplied production crash contract, and producing safe actionable evidence for unknown crashes.

**Architecture:** Packet hooks update SDK-owned desired state and atomically request work; the existing Windows message hook is the only native UI commit plane. Native client objects are represented by generation-scoped leases, hook installation validates exact production bytes transactionally, and an allocation-free exception bridge signals an out-of-process dump writer without changing exception disposition.

**Tech Stack:** Rust 2024 on `i686-pc-windows-msvc`, MSVC C/x86 inline assembly, `windows-sys 0.61`, Cargo tests, Python 3 `unittest`/`pefile`/Capstone, PowerShell build/deploy scripts, Ghidra MCP, Cloudflare/B2 launcher CDN tooling.

---

## File Structure

### New files

- `crates/arcane-crash-protocol/Cargo.toml` — shared fixed-layout crash record ABI.
- `crates/arcane-crash-protocol/src/lib.rs` — crash record, x86 register snapshot, state constants, and layout tests.
- `crates/arcane-crash-reporter/Cargo.toml` — out-of-process Windows dump writer.
- `crates/arcane-crash-reporter/src/lib.rs` — argument parsing, dump naming, shared-memory record reconstruction, and `MiniDumpWriteDump` wrapper.
- `crates/arcane-crash-reporter/src/main.rs` — reporter process entry point.
- `crates/arcane-crash-reporter/tests/integration.rs` — disposable child-process/shared-memory/minidump and exception-disposition proof.
- `crates/arcane-sdk-dll/src/crash_report.rs` — allocation-free VEH, pre-opened text log, shared-memory/event setup, helper launch, and hook/generation metadata.
- `crates/arcane-sdk-dll/src/native_ui_commit.rs` — UI-thread ID capture and pending native-commit bitset.
- `crates/arcane-sdk-dll/native/native_safety.h` — `ArcaneNativeLease` and native safety API.
- `crates/arcane-sdk-dll/native/native_safety.c` — committed-range, vtable, owner, identity, generation, and thread validation.
- `scripts/audit_native_pointer_leases.py` — fails when a native object cache remains a raw global pointer.
- `scripts/test_audit_native_pointer_leases.py` — audit regression tests.
- `scripts/test_crash_hook_contracts.py` — production-byte and branch-destination tests for every new crash hook.

### Modified files

- `Cargo.toml` — add the crash protocol and reporter workspace members/dependencies.
- `Cargo.lock` — lock the two workspace crates.
- `crates/arcane-sdk-bindings/src/manifest.rs` — add exact hook contract metadata.
- `crates/arcane-sdk-bindings/src/client.rs` — resolve and verify hook contracts against the mapped production image.
- `crates/arcane-sdk-bindings/tests/manifest_validation.rs` — require exact bytes/length for crash-critical symbols.
- `crates/arcane-sdk-dll/Cargo.toml` — depend on `arcane-crash-protocol`.
- `crates/arcane-sdk-dll/build.rs` — compile `native_safety.c` and link the required Windows libraries.
- `crates/arcane-sdk-dll/src/lib.rs` — move crash handling into `crash_report`, route native UI work to `native_ui_commit`, install transactional hook groups, publish hook/generation evidence, and remove packet-thread native calls.
- `crates/arcane-sdk-dll/native/bridge.c` — consume leases, central safety functions, and exact guarded crash-path hooks.
- `manifests/client.toml` — add exact production contracts for each guarded crash path.
- `scripts/build.ps1` — build/package `arcane-crash-reporter.exe` with both SDK DLL names.
- `scripts/assert-dual-client-packaging.ps1` — require the reporter artifact and new native source.
- `scripts/deploy-arcane-sdk-when-client-exits.ps1` — deploy the reporter beside the SDK.
- `scripts/deploy-ewsf-when-client-exits.ps1` — deploy the reporter in the EWSF path too.
- `scripts/publish-launcher-update.ps1` — verify the reporter hash when it changes.

## Task 1: Freeze the Production Crash Contracts

**Files:**
- Create: `scripts/test_crash_hook_contracts.py`
- Modify: `manifests/client.toml`

- [ ] **Step 1: Write the failing production-byte tests**

Create `scripts/test_crash_hook_contracts.py` with this complete address table and assertions:

```python
import pathlib
import struct
import unittest

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

ROOT = pathlib.Path(__file__).resolve().parents[1]
EXE = pathlib.Path(r"C:\Arcane\Arcane.exe")
EXPECTED_SHA256 = "19ba79fb2eca94a58ce4535211ccbcad6b7334df1c2d094360b6b54cc49f4f23"

CONTRACTS = {
    "HitVisualAuxBranch": (0x005A093B, bytes.fromhex("8B 96 BC 00 00 00 83 7A 04 00 0F 8F 05 04 00 00")),
    "HitVisualCallbackKind4": (0x005A0ADE, bytes.fromhex("8B D0 8B C6 B1 01 8B 30 FF 56 48")),
    "HitVisualCallbackDefault": (0x005A0D41, bytes.fromhex("8B D0 8B C6 B1 01 8B 30 FF 56 48")),
    "StaleTargetStatusEntry": (0x007331EC, bytes.fromhex("53 56 57 8B FA 8B F0 33 DB")),
    "NativeUiMemberRefreshGuard": (0x00580081, bytes.fromhex("8D 55 F8 8B 86 E8 00 00 00 0F BF 00")),
    "WorldPlayerUpdateGuard": (0x0057009E, bytes.fromhex("A1 A4 DD 91 00 8B 40 20 80 B8 A9 00 00 00 08 0F 85 89 00 00 00")),
    "MissingGlyphGuard": (0x00480222, bytes.fromhex("8B F8 A1 58 12 78 00")),
}

class CrashHookContracts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pe = pefile.PE(str(EXE), fast_load=True)
        cls.base = cls.pe.OPTIONAL_HEADER.ImageBase
        cls.disassembler = Cs(CS_ARCH_X86, CS_MODE_32)

    def test_production_hash_is_the_approved_release(self):
        import hashlib
        self.assertEqual(hashlib.sha256(EXE.read_bytes()).hexdigest(), EXPECTED_SHA256)

    def test_exact_contract_bytes_match_production(self):
        for name, (va, expected) in CONTRACTS.items():
            with self.subTest(name=name):
                actual = self.pe.get_data(va - self.base, len(expected))
                self.assertEqual(actual, expected)

    def test_contracts_end_on_instruction_boundaries(self):
        for name, (va, expected) in CONTRACTS.items():
            with self.subTest(name=name):
                decoded = list(self.disassembler.disasm(expected, va))
                self.assertTrue(decoded)
                self.assertEqual(sum(instruction.size for instruction in decoded), len(expected))

    def test_fastmm_faults_are_not_hook_contracts(self):
        self.assertNotIn(0x00409673, {va for va, _ in CONTRACTS.values()})
        self.assertNotIn(0x00409726, {va for va, _ in CONTRACTS.values()})

if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: Run the tests and verify the manifest requirement is missing**

Run:

```powershell
python scripts/test_crash_hook_contracts.py -v
```

Expected: the binary/hash/instruction tests pass; the later manifest-validation task is still absent, proving this task only freezes current production evidence.

- [ ] **Step 3: Add the exact crash symbols to the manifest**

Append these entries near `HitVisualUpdate` in `manifests/client.toml`:

```toml
[symbols.HitVisualAuxBranch]
resolved_va = 0x005A093B
deref_depth = 0
expected_bytes = "8B96BC000000837A04000F8F05040000"
overwrite_len = 16
abi = "ebx=visual esi=entity eax=visual_kind; invalid->0x005A0D4C; aux_positive->0x005A0D50; aux_nonpositive->0x005A094B"

[symbols.HitVisualCallbackKind4]
resolved_va = 0x005A0ADE
deref_depth = 0
expected_bytes = "8BD08BC6B1018B30FF5648"
overwrite_len = 11
abi = "ebx=visual esi=entity eax=visual_kind; valid->0x005A0AE9; invalid->0x005A0D4C"

[symbols.HitVisualCallbackDefault]
resolved_va = 0x005A0D41
deref_depth = 0
expected_bytes = "8BD08BC6B1018B30FF5648"
overwrite_len = 11
abi = "ebx=visual esi=entity eax=visual_kind; valid->0x005A0D4C; invalid->0x005A0D4C"

[symbols.StaleTargetStatusEntry]
resolved_va = 0x007331EC
deref_depth = 0
expected_bytes = "5356578BFA8BF033DB"
overwrite_len = 9
abi = "eax=context edx=entity; valid->0x007331F5; invalid->return eax=0"

[symbols.NativeUiMemberRefreshGuard]
resolved_va = 0x00580081
deref_depth = 0
expected_bytes = "8D55F88B86E80000000FBF00"
overwrite_len = 12
abi = "esi=window; member present->0x0058008D; member absent->0x005800B0"

[symbols.WorldPlayerUpdateGuard]
resolved_va = 0x0057009E
deref_depth = 0
expected_bytes = "A1A4DD91008B402080B8A9000000080F8589000000"
overwrite_len = 21
abi = "player live and state=8->0x005700B3; absent/not-ready->0x0057013C"

[symbols.MissingGlyphGuard]
resolved_va = 0x00480222
deref_depth = 0
expected_bytes = "8BF8A158127800"
overwrite_len = 7
abi = "eax=glyph; glyph present->0x00480229; null->0x004804C3"
```

- [ ] **Step 4: Re-run the frozen byte tests**

Run: `python scripts/test_crash_hook_contracts.py -v`

Expected: `4` tests pass.

- [ ] **Step 5: Commit the production evidence**

```powershell
git add -- scripts/test_crash_hook_contracts.py manifests/client.toml
git commit -m "test: freeze production crash hook contracts"
```

## Task 2: Add Typed Manifest Hook Contracts

**Files:**
- Modify: `crates/arcane-sdk-bindings/src/manifest.rs`
- Modify: `crates/arcane-sdk-bindings/src/client.rs`
- Modify: `crates/arcane-sdk-bindings/tests/manifest_validation.rs`

- [ ] **Step 1: Write failing manifest contract tests**

Add these tests to `crates/arcane-sdk-bindings/tests/manifest_validation.rs`:

```rust
#[test]
fn crash_critical_symbols_have_exact_hook_contracts() {
    let manifest = ClientManifest::from_toml_str(include_str!("../../../manifests/client.toml"))
        .expect("production manifest parses");
    for name in [
        "HitVisualAuxBranch",
        "HitVisualCallbackKind4",
        "HitVisualCallbackDefault",
        "StaleTargetStatusEntry",
        "NativeUiMemberRefreshGuard",
        "WorldPlayerUpdateGuard",
        "MissingGlyphGuard",
    ] {
        let symbol = manifest.symbol(name).expect("crash symbol exists");
        let contract = symbol
            .hook_contract()
            .expect("hook contract parses")
            .expect("hook contract exists");
        assert_eq!(contract.expected_bytes.len(), contract.overwrite_len as usize);
        assert!(!contract.abi.trim().is_empty());
    }
}

#[test]
fn malformed_expected_bytes_are_rejected() {
    let input = r#"
        [metadata]
        sdk_name="x"
        generator="x"
        generated_at_utc="x"
        target_triple="i686-pc-windows-msvc"
        [fingerprint]
        executable_name="Arcane.exe"
        file_version="x"
        sha256="00"
        disk_size=1
        preferred_base_address=0x00400000
        [symbols.Bad]
        resolved_va=0x00401000
        expected_bytes="ABC"
        overwrite_len=2
        abi="eax=input"
    "#;
    let manifest = ClientManifest::from_toml_str(input).expect("toml shape parses");
    assert!(manifest.symbol("Bad").unwrap().hook_contract().is_err());
}
```

- [ ] **Step 2: Verify RED**

Run:

```powershell
cargo test -p arcane-sdk-bindings --target i686-pc-windows-msvc crash_critical_symbols_have_exact_hook_contracts -- --exact
```

Expected: FAIL because `ManifestSymbol::hook_contract` and contract fields do not exist.

- [ ] **Step 3: Implement the typed contract**

Add fields and parsing to `manifest.rs`:

```rust
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HookContract {
    pub expected_bytes: Vec<u8>,
    pub overwrite_len: u32,
    pub abi: String,
}

#[derive(Debug, thiserror::Error)]
pub enum HookContractError {
    #[error("expected_bytes must contain an even number of hex digits")]
    OddHexLength,
    #[error("expected_bytes contains invalid hex")]
    InvalidHex,
    #[error("expected byte count {actual} does not match overwrite_len {expected}")]
    LengthMismatch { actual: usize, expected: u32 },
    #[error("hook ABI must not be empty")]
    EmptyAbi,
}

impl ManifestSymbol {
    pub fn hook_contract(&self) -> Result<Option<HookContract>, HookContractError> {
        let Some(encoded) = self.expected_bytes.as_deref() else {
            return Ok(None);
        };
        if encoded.len() % 2 != 0 {
            return Err(HookContractError::OddHexLength);
        }
        let bytes = hex::decode(encoded).map_err(|_| HookContractError::InvalidHex)?;
        let overwrite_len = self.overwrite_len.unwrap_or(bytes.len() as u32);
        if bytes.len() != overwrite_len as usize {
            return Err(HookContractError::LengthMismatch {
                actual: bytes.len(),
                expected: overwrite_len,
            });
        }
        let abi = self.abi.clone().unwrap_or_default();
        if abi.trim().is_empty() {
            return Err(HookContractError::EmptyAbi);
        }
        Ok(Some(HookContract { expected_bytes: bytes, overwrite_len, abi }))
    }
}
```

Add these fields to `ManifestSymbol`:

```rust
#[serde(default)]
pub expected_bytes: Option<String>,
#[serde(default)]
pub overwrite_len: Option<u32>,
#[serde(default)]
pub abi: Option<String>,
```

Ensure `hex.workspace = true` remains present and add `anyhow.workspace = true` to `crates/arcane-sdk-bindings/Cargo.toml`.

- [ ] **Step 4: Add mapped-image verification**

Add this complete method to `VerifiedClient` in `client.rs`:

Import `crate::manifest::HookContract` at the top of `client.rs`, then add:

```rust
pub fn verify_hook_contract(&self, name: &str) -> anyhow::Result<(usize, HookContract)> {
    let symbol = self
        .manifest()
        .symbol(name)
        .ok_or_else(|| anyhow::anyhow!("manifest is missing {name}"))?;
    let contract = symbol
        .hook_contract()
        .map_err(|error| anyhow::anyhow!("invalid {name} hook contract: {error}"))?
        .ok_or_else(|| anyhow::anyhow!("manifest symbol {name} has no hook contract"))?;
    let target = self
        .resolve_symbol(name)
        .ok_or_else(|| anyhow::anyhow!("could not resolve {name}"))?;
    let actual = unsafe {
        std::slice::from_raw_parts(target as *const u8, contract.expected_bytes.len())
    };
    anyhow::ensure!(
        actual == contract.expected_bytes.as_slice(),
        "{name} hook bytes mismatch at 0x{target:08X}: expected {}, got {}",
        hex::encode_upper(&contract.expected_bytes),
        hex::encode_upper(actual)
    );
    Ok((target, contract))
}
```

- [ ] **Step 5: Verify GREEN**

Run: `cargo test -p arcane-sdk-bindings --target i686-pc-windows-msvc`

Expected: all binding tests pass, including the two new contract tests.

- [ ] **Step 6: Commit**

```powershell
git add -- crates/arcane-sdk-bindings/Cargo.toml crates/arcane-sdk-bindings/src/manifest.rs crates/arcane-sdk-bindings/src/client.rs crates/arcane-sdk-bindings/tests/manifest_validation.rs Cargo.lock
git commit -m "feat: validate exact native hook contracts"
```

## Task 3: Introduce the Fixed Crash Record Protocol

**Files:**
- Create: `crates/arcane-crash-protocol/Cargo.toml`
- Create: `crates/arcane-crash-protocol/src/lib.rs`
- Modify: `Cargo.toml`

- [ ] **Step 1: Add the crate with failing layout tests**

Create the crate manifest:

```toml
[package]
name = "arcane-crash-protocol"
version.workspace = true
edition.workspace = true
rust-version.workspace = true
license.workspace = true
authors.workspace = true
```

Create `src/lib.rs` first with only the constants and tests referencing the missing structs:

```rust
#![no_std]

pub const CRASH_PROTOCOL_MAGIC: u32 = 0x4853_5243;
pub const CRASH_PROTOCOL_VERSION: u32 = 1;
pub const CRASH_STACK_CAPACITY: usize = 32;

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
```

Add the protocol crate to the workspace members in root `Cargo.toml`:

```toml
"crates/arcane-crash-protocol",
```

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-crash-protocol --target i686-pc-windows-msvc`

Expected: FAIL with unresolved types `CrashSharedBlock`, `CrashRegistersX86`, and `CrashRecord`.

- [ ] **Step 3: Implement the fixed ABI**

Replace `src/lib.rs` with:

```rust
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
                eax: 0, ebx: 0, ecx: 0, edx: 0, esi: 0,
                edi: 0, ebp: 0, esp: 0, eip: 0, eflags: 0,
            },
            stack_len: 0,
            stack: [0; CRASH_STACK_CAPACITY],
        }
    }
}

impl Default for CrashRecord {
    fn default() -> Self { Self::new() }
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
```

- [ ] **Step 4: Verify GREEN**

Run: `cargo test -p arcane-crash-protocol --target i686-pc-windows-msvc`

Expected: `2` tests pass.

- [ ] **Step 5: Commit**

```powershell
git add -- Cargo.toml Cargo.lock crates/arcane-crash-protocol
git commit -m "feat: define fixed crash reporter protocol"
```

## Task 4: Build the Out-of-Process Dump Writer

**Files:**
- Create: `crates/arcane-crash-reporter/Cargo.toml`
- Create: `crates/arcane-crash-reporter/src/lib.rs`
- Create: `crates/arcane-crash-reporter/src/main.rs`
- Modify: `Cargo.toml`

- [ ] **Step 1: Write failing reporter logic tests**

Create `Cargo.toml`:

```toml
[package]
name = "arcane-crash-reporter"
version.workspace = true
edition.workspace = true
rust-version.workspace = true
license.workspace = true
authors.workspace = true

[dependencies]
anyhow.workspace = true
arcane-crash-protocol = { path = "../arcane-crash-protocol" }
windows-sys.workspace = true
```

Add `"crates/arcane-crash-reporter",` to the root workspace members after creating this manifest.

Create `src/lib.rs` with tests first:

```rust
#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_exact_reporter_arguments() {
        let args = ReporterArgs::parse([
            "reporter", "--pid", "42", "--mapping", "Local\\ArcaneCrash-42-ab",
            "--ready-event", "Local\\ArcaneCrashReady-42-ab",
            "--complete-event", "Local\\ArcaneCrashComplete-42-ab",
            "--output", r"C:\Arcane\crashes",
        ]).unwrap();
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
}
```

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-crash-reporter --target i686-pc-windows-msvc`

Expected: FAIL because `ReporterArgs`, `parse`, and `dump_file_name` do not exist.

- [ ] **Step 3: Implement argument parsing and dump naming**

Implement `ReporterArgs`, `parse`, and `dump_file_name` exactly as exercised by the tests. Reject missing/duplicate switches and `pid == 0`; do not accept positional arguments.

Use this public surface:

```rust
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
        use anyhow::{Context, ensure};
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
                    pid = Some(value.to_string_lossy().parse::<u32>().context("invalid --pid")?);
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
        ensure!(!complete_event.is_empty(), "--complete-event must not be empty");

        Ok(Self { pid, mapping, ready_event, complete_event, output })
    }
}

pub fn dump_file_name(record: &arcane_crash_protocol::CrashRecord) -> String {
    format!(
        "Arcane-{}-{}-{:08X}-{:08X}.dmp",
        record.process_id, record.thread_id,
        record.exception_code, record.exception_address,
    )
}
```

- [ ] **Step 4: Implement the Windows reporter loop**

Add `run(args: ReporterArgs) -> anyhow::Result<()>` that:

1. opens the named file mapping/events;
2. maps `CrashSharedBlock` read/write;
3. opens the target with `PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE | SYNCHRONIZE`;
4. waits for either the ready event or process termination;
5. validates magic/version and atomically claims the one dump attempt with `InterlockedCompareExchange`;
6. reconstructs x86 `CONTEXT`, `EXCEPTION_RECORD`, and `EXCEPTION_POINTERS` from `CrashRecord`;
7. writes `MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules | MiniDumpWithIndirectlyReferencedMemory | MiniDumpIgnoreInaccessibleMemory`;
8. signals completion and exits.

The function must delete a zero-length/failed dump and always signal completion after claiming the record.

Create `main.rs`:

```rust
fn main() {
    let result = arcane_crash_reporter::ReporterArgs::parse(std::env::args_os())
        .and_then(arcane_crash_reporter::run);
    if let Err(error) = result {
        eprintln!("arcane crash reporter: {error:#}");
        std::process::exit(1);
    }
}
```

- [ ] **Step 5: Write the disposable-child reporter integration test**

Create `tests/integration.rs` with one parent test named `controlled_access_violation_writes_readable_dump_and_preserves_disposition`. Use the integration-test executable itself as the disposable child so no production process is faulted:

1. The parent creates a unique temporary output directory and unique mapping/event names using its PID plus a monotonic timestamp.
2. The parent creates the mapping and ready/complete events, launches `current_exe()` with `ARCANE_CRASH_TEST_CHILD=1`, and launches `env!("CARGO_BIN_EXE_arcane-crash-reporter")` with the child's PID and those object names.
3. The child branch pre-opens `arcane-sdk.crash.log`, maps `CrashSharedBlock`, installs a minimal test VEH, and performs a volatile write through address zero.
4. The test VEH copies the supplied x86 exception/context fields into `CrashRecord`, writes exactly one fixed crash line, signals the ready event, waits for completion, and returns `EXCEPTION_CONTINUE_SEARCH`.
5. The parent asserts the reporter exits successfully and the child terminates with status `0xC0000005`; this proves the handler did not swallow or rewrite normal exception disposition.
6. The parent asserts there is exactly one non-empty `.dmp` and one crash line, then calls `MiniDumpReadDumpStream` for `ExceptionStream` and verifies the exception code, thread ID, and instruction pointer match the published record.
7. All handles and the temporary directory are cleaned up by RAII even when an assertion fails. The parent enforces a 10-second deadline and kills only its disposable child/reporter if either hangs.

Before faulting, the child calls `SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)` so Windows Error Reporting cannot block the test. Keep the child-only handler in this integration test; production VEH behavior is covered separately in Task 5. Use unique names and do not run or attach to `Arcane.exe`.

The reporter crate must remain local-only: do not add an HTTP client, socket dependency, upload endpoint, or any network API. Its complete dependency surface is the three entries shown in Step 1.

- [ ] **Step 6: Verify GREEN and build x86 reporter**

Run:

```powershell
cargo test -p arcane-crash-reporter --target i686-pc-windows-msvc
cargo build -p arcane-crash-reporter --release --target i686-pc-windows-msvc
```

Expected: unit and integration tests pass, the disposable child exits with the original access-violation status, the dump streams match the crash record, and `target\i686-pc-windows-msvc\release\arcane-crash-reporter.exe` exists.

- [ ] **Step 7: Commit**

```powershell
git add -- Cargo.toml Cargo.lock crates/arcane-crash-reporter
git commit -m "feat: add out-of-process crash dump writer"
```

## Task 5: Replace the Heap-Allocating VEH

**Files:**
- Create: `crates/arcane-sdk-dll/src/crash_report.rs`
- Modify: `crates/arcane-sdk-dll/src/lib.rs`
- Modify: `crates/arcane-sdk-dll/Cargo.toml`

- [ ] **Step 1: Write failing fixed-buffer and deduplication tests**

In the new module, add tests for a `CrashLine` fixed buffer and `CrashSignatureSet` before defining them:

```rust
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
}
```

Add an injected-platform startup test named `missing_reporter_degrades_to_text_only_without_blocking_sdk`. Its fake platform succeeds at pre-opening the crash log, fails helper launch with `ERROR_FILE_NOT_FOUND`, and asserts installation still returns a live text-only runtime, reports `dump_enabled() == false`, and never returns an SDK-bootstrap error. Add a handler-decision test asserting access violations and non-access-violation exceptions both resolve to `EXCEPTION_CONTINUE_SEARCH`.

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc crash_report::tests -- --nocapture`

Expected: FAIL because the module/types do not exist.

- [ ] **Step 3: Implement allocation-free crash capture**

Implement:

```rust
struct CrashLine {
    bytes: [u8; 2048],
    len: usize,
}

impl CrashLine {
    const fn new() -> Self { Self { bytes: [0; 2048], len: 0 } }
    fn literal(&mut self, value: &[u8]) { self.push(value); }
    fn hex32(&mut self, value: u32) {
        const HEX: &[u8; 16] = b"0123456789ABCDEF";
        let mut encoded = [0u8; 8];
        for (index, slot) in encoded.iter_mut().enumerate() {
            *slot = HEX[((value >> ((7 - index) * 4)) & 0xF) as usize];
        }
        self.push(&encoded);
    }
    fn push(&mut self, value: &[u8]) {
        let remaining = self.bytes.len().saturating_sub(self.len);
        let count = remaining.min(value.len());
        self.bytes[self.len..self.len + count].copy_from_slice(&value[..count]);
        self.len += count;
    }
    fn as_bytes(&self) -> &[u8] { &self.bytes[..self.len] }
}

#[derive(Default)]
struct CrashSignatureSet {
    slots: [std::sync::atomic::AtomicU64; 16],
}

impl CrashSignatureSet {
    fn claim(&self, fault: u32, access: u32, target: u32) -> bool {
        let signature = ((fault as u64) << 32) ^ ((access as u64) << 28) ^ target as u64;
        for slot in &self.slots {
            let observed = slot.load(std::sync::atomic::Ordering::Acquire);
            if observed == signature { return false; }
            if observed == 0 && slot.compare_exchange(
                0, signature,
                std::sync::atomic::Ordering::AcqRel,
                std::sync::atomic::Ordering::Acquire,
            ).is_ok() { return true; }
        }
        false
    }
}
```

Implement `CrashReporterRuntime::install` during bootstrap to pre-open `arcane-sdk.crash.log`, create mapping/events, launch the helper hidden, and install the VEH. Put OS operations behind the small platform seam used by the startup test. Reporter absence or IPC/helper failure must degrade to pre-opened text-only capture and emit a bootstrap warning outside the handler; it must not abort SDK bootstrap, disable a feature, or change exception disposition. If even text-log setup fails, omit the VEH and continue SDK bootstrap unchanged.

The VEH must only read the supplied `EXCEPTION_POINTERS`, copy into a stack `CrashRecord`, walk at most 32 validated EBP frames, write the fixed line with `WriteFile`, publish the shared record when IPC is available, signal the ready event, wait at most 500 ms only for the first dump attempt, and return `EXCEPTION_CONTINUE_SEARCH`.

Move `crash_module_for_address` and all existing `CRASH_VEH_*` state out of `lib.rs`. Delete all `String`, `format!`, `OpenOptions`, and logger usage from the handler.

- [ ] **Step 4: Wire runtime metadata**

Expose these no-allocation setters from `crash_report.rs`:

```rust
pub fn set_ui_thread_id(thread_id: u32);
pub fn set_generations(screen: u32, world: u32);
pub fn set_hook_active(index: usize, active: bool);
pub fn set_release_hashes(executable: [u8; 32], sdk: [u8; 32]);
```

Call them from UI hook installation, generation changes, hook install/drop, and verified-client bootstrap.

- [ ] **Step 5: Verify GREEN**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc crash_report::tests -- --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc
```

Expected: new tests and all existing DLL tests pass.

- [ ] **Step 6: Commit**

```powershell
git add -- crates/arcane-sdk-dll/Cargo.toml crates/arcane-sdk-dll/src/crash_report.rs crates/arcane-sdk-dll/src/lib.rs Cargo.lock
git commit -m "feat: capture crashes without using the damaged heap"
```

## Task 6: Add Native Leases and the Raw-Pointer Audit

**Files:**
- Create: `crates/arcane-sdk-dll/native/native_safety.h`
- Create: `crates/arcane-sdk-dll/native/native_safety.c`
- Create: `scripts/audit_native_pointer_leases.py`
- Create: `scripts/test_audit_native_pointer_leases.py`
- Modify: `crates/arcane-sdk-dll/build.rs`
- Modify: `crates/arcane-sdk-dll/native/bridge.c`

- [ ] **Step 1: Write the failing C FFI lease tests in `lib.rs`**

Declare the C layout under `#[cfg(test)]` and add tests that allocate a read/write page, write a production-range fake vtable, validate it, change generation, recycle the vtable, and invoke validation from a different thread. Expected behaviors are `1, 0, 0, 0` respectively.

Use this exact C ABI:

```c
typedef struct ArcaneNativeLease {
    uintptr_t object;
    uintptr_t expected_vtable;
    uintptr_t owner;
    uintptr_t expected_owner_vtable;
    uintptr_t identity_address;
    uintptr_t identity_value;
    uint32_t generation;
    uint32_t ui_thread_id;
} ArcaneNativeLease;

int arcane_native_lease_validate(
    const ArcaneNativeLease* lease,
    uint32_t current_generation,
    uint32_t current_thread_id,
    size_t required_size,
    int require_write);
void arcane_native_lease_clear(ArcaneNativeLease* lease);
int arcane_native_memory_range_has_access(
    uintptr_t address,
    size_t size,
    int require_read,
    int require_write);
void arcane_native_safety_set_context(
    uint32_t ui_thread_id,
    uint32_t screen_generation,
    uint32_t world_generation);
uint32_t arcane_native_ui_thread_id(void);
uint32_t arcane_native_screen_generation(void);
uint32_t arcane_native_world_generation(void);
```

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_lease -- --nocapture`

Expected: link failure because `arcane_native_lease_validate`/`clear` are missing.

- [ ] **Step 3: Implement `native_safety.c`**

Move the existing page-walking `VirtualQuery` logic from `bridge.c` into exported functions in `native_safety.c`. `arcane_native_lease_validate` must enforce current UI thread/generation, committed access for the requested object span, exact object/owner vtables, executable-image vtable range derived from the PE `SizeOfImage`, and optional identity value. Wrap only the bounded object reads in `__try/__except`; return `0` on any exception.

Compile the file in `build.rs`:

```rust
.file("native/native_safety.c")
```

and add its `rerun-if-changed` line.

- [ ] **Step 4: Verify GREEN for lease tests**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_lease -- --nocapture`

Expected: all lease cases pass without an access violation.

- [ ] **Step 5: Write the failing raw-cache audit**

`audit_native_pointer_leases.py` must parse `bridge.c` and fail for `static uintptr_t g_*` globals unless their name ends in a code-only suffix:

```python
CODE_SUFFIXES = (
    "_original", "_continue", "_jump_back", "_return", "_call",
    "_fn", "_vtable", "_jump_table", "_out_of_range", "_success",
)
```

It must report object caches such as `g_community_quest_button`, `g_status_timer_window`, `g_title_favorite_owner`, and `g_gold_eater_window`. It must also scan fields inside persistent `typedef struct` cache records and reject object-shaped `uintptr_t` fields named `window`, `button`, `widget`, `root`, `owner`, `parent`, `panel`, `label`, `icon`, `entity`, or `visual` unless the field type is `ArcaneNativeLease`.

Run: `python scripts/audit_native_pointer_leases.py`

Expected: FAIL and list every remaining raw native object cache.

- [ ] **Step 6: Convert every reported cache to a lease**

Convert community quest, status timer, map boss, minimap refresh widget, slinfo/build selectors, title favorite, Fortuna, and raid-box window/button/label/panel caches to `ArcaneNativeLease`. Hook code-address globals remain raw and are allowlisted by suffix.

Replace direct cache assignments with a single capture helper:

```c
static int arcane_native_lease_capture(
    ArcaneNativeLease* lease,
    uintptr_t object,
    uintptr_t owner,
    uintptr_t identity_address,
    uintptr_t identity_value,
    uint32_t generation,
    uint32_t ui_thread_id,
    size_t required_size)
{
    arcane_native_lease_clear(lease);
    if (object == 0 ||
        !arcane_native_memory_range_has_access(object, required_size, 1, 0) ||
        (owner != 0 && !arcane_native_memory_range_has_access(owner, sizeof(uintptr_t), 0, 0)))
    {
        return 0;
    }
    __try
    {
        lease->object = object;
        lease->expected_vtable = *(uintptr_t*)object;
        lease->owner = owner;
        lease->expected_owner_vtable = owner == 0 ? 0 : *(uintptr_t*)owner;
        lease->identity_address = identity_address;
        lease->identity_value = identity_value;
        lease->generation = generation;
        lease->ui_thread_id = ui_thread_id;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        arcane_native_lease_clear(lease);
        return 0;
    }
    return arcane_native_lease_validate(
        lease, generation, ui_thread_id, required_size, 1);
}
```

Every access must call `arcane_native_lease_validate` with the exact accessed span before using `.object`. Close/clear paths call `arcane_native_lease_clear` and advance the relevant generation before returning.

The Rust UI commit plane calls `arcane_native_safety_set_context` whenever it captures the UI thread or advances a screen/world generation. Naked hooks obtain current values only through the three no-allocation getters above.

- [ ] **Step 7: Verify the audit and all native tests**

Run:

```powershell
python scripts/test_audit_native_pointer_leases.py -v
python scripts/audit_native_pointer_leases.py
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc
```

Expected: audit reports zero raw native object caches; all tests pass.

- [ ] **Step 8: Commit**

```powershell
git add -- crates/arcane-sdk-dll/build.rs crates/arcane-sdk-dll/native/native_safety.h crates/arcane-sdk-dll/native/native_safety.c crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs scripts/audit_native_pointer_leases.py scripts/test_audit_native_pointer_leases.py
git commit -m "refactor: enforce native object leases"
```

## Task 7: Confine Native UI Work to the UI Thread

**Files:**
- Create: `crates/arcane-sdk-dll/src/native_ui_commit.rs`
- Modify: `crates/arcane-sdk-dll/src/lib.rs`

- [ ] **Step 1: Write failing queue tests**

Create tests for this API before implementation:

```rust
let queue = NativeUiCommitQueue::default();
queue.capture_ui_thread(100);
queue.request(UI_COMMIT_COMMUNITY | UI_COMMIT_STATUS_TIMER);
assert_eq!(queue.take_for_thread(200), 0);
assert_eq!(queue.pending(), UI_COMMIT_COMMUNITY | UI_COMMIT_STATUS_TIMER);
assert_eq!(queue.take_for_thread(100), UI_COMMIT_COMMUNITY | UI_COMMIT_STATUS_TIMER);
assert_eq!(queue.pending(), 0);
```

Also add a source regression that extracts the bodies of `arcane_capture_sent_packet`, `arcane_capture_recv_packet`, and every `fn handle_recv_packet` implementation in `lib.rs`. Assert none contains direct `arcane_set_`, `arcane_hide_`, `arcane_sync_`, `.poll_spin_animation()`, or any `unsafe` native-bridge invocation. The scanner must fail if it cannot find the two capture functions or if it finds zero receive-handler implementations, so a parser miss cannot produce a false pass.

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_ui_commit -- --nocapture`

Expected: FAIL because the queue is absent and packet hooks still call native UI.

- [ ] **Step 3: Implement the pending-bit queue**

Use this complete state shape:

```rust
pub const UI_COMMIT_COMMUNITY: u64 = 1 << 0;
pub const UI_COMMIT_STATUS_TIMER: u64 = 1 << 1;
pub const UI_COMMIT_MAP_BOSS: u64 = 1 << 2;
pub const UI_COMMIT_MINIMAP: u64 = 1 << 3;
pub const UI_COMMIT_SPECIALIST: u64 = 1 << 4;
pub const UI_COMMIT_TITLE_FAVORITE: u64 = 1 << 5;
pub const UI_COMMIT_COMPANION: u64 = 1 << 6;
pub const UI_COMMIT_GOLD_EATER: u64 = 1 << 7;
pub const UI_COMMIT_RAID_BOX: u64 = 1 << 8;
pub const UI_COMMIT_CLOSE_TRANSITIONS: u64 = 1 << 9;

#[derive(Default)]
pub struct NativeUiCommitQueue {
    ui_thread_id: std::sync::atomic::AtomicU32,
    pending: std::sync::atomic::AtomicU64,
}

impl NativeUiCommitQueue {
    pub fn capture_ui_thread(&self, thread_id: u32) {
        self.ui_thread_id.store(thread_id, std::sync::atomic::Ordering::Release);
    }
    pub fn request(&self, bits: u64) {
        self.pending.fetch_or(bits, std::sync::atomic::Ordering::AcqRel);
    }
    pub fn take_for_thread(&self, thread_id: u32) -> u64 {
        if thread_id == 0 || thread_id != self.ui_thread_id.load(std::sync::atomic::Ordering::Acquire) {
            return 0;
        }
        self.pending.swap(0, std::sync::atomic::Ordering::AcqRel)
    }
    pub fn pending(&self) -> u64 {
        self.pending.load(std::sync::atomic::Ordering::Acquire)
    }
}
```

- [ ] **Step 4: Move packet-path native calls to the message hook**

Packet handlers update desired Rust state and call `NATIVE_UI_COMMITS.request(feature_bit)` using the named constants above. Move all native FFI calls for community/status/map/minimap/specialist/title/companion/Fortuna/raid-box work into `apply_native_ui_commits(bits)`, invoked only from `arcane_thread_message_filter` with `GetCurrentThreadId()`.

Transition packets first advance screen/world generations and request `UI_COMMIT_CLOSE_TRANSITIONS`; close commits drain before all create/update bits in the same UI tick.

Make the message filter mandatory whenever any native UI feature is enabled:

```rust
let requires_native_ui = bootstrap.config.features.ui.enabled
    || bootstrap.config.features.community_quests.enabled
    || bootstrap.config.features.battle_pass.enabled
    || packet_gateway.is_some();
let filter = install_window_message_filter(motion_dispatcher.as_ref(), requires_native_ui)?;
anyhow::ensure!(
    !requires_native_ui || filter.is_some(),
    "native UI commit plane could not capture the client UI thread"
);
native_hooks._window_message_filter = filter;
```

Do not keep the current warn-and-continue branch: if the required commit plane cannot install, drop the newly installed native hooks and leave stock code restored.

- [ ] **Step 5: Verify GREEN**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc native_ui_commit -- --nocapture
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc packet_capture_hot_path -- --nocapture
```

Expected: queue behavior passes; capture hooks and every receive handler contain no native UI calls.

- [ ] **Step 6: Commit**

```powershell
git add -- crates/arcane-sdk-dll/src/native_ui_commit.rs crates/arcane-sdk-dll/src/lib.rs
git commit -m "fix: confine native UI commits to the client thread"
```

## Task 8: Install Close-to-Use Hit Visual and Target Guards

**Files:**
- Modify: `crates/arcane-sdk-dll/native/bridge.c`
- Modify: `crates/arcane-sdk-dll/src/lib.rs`

- [ ] **Step 1: Write failing native hook behavior tests**

Add C-callable test helpers and Rust tests covering:

- null/stale `entity + 0xBC` returns the invalid branch without touching `[aux + 4]`;
- valid aux value `> 0` selects `0x005A0D50`;
- valid aux value `<= 0` selects `0x005A094B`;
- invalid hit callback never performs the virtual call and selects `0x005A0D4C`;
- stale target entity returns zero;
- valid target preserves the original `EAX`/`EDX` contract and enters `0x007331F5`.

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc crash_guard -- --nocapture`

Expected: FAIL because the close-to-use hooks are missing.

- [ ] **Step 3: Implement the hit visual auxiliary branch hook**

At `HitVisualAuxBranch`, replace the stock check with a naked hook that snapshots `entity + 0xBC` and reads `aux + 4` inside one bounded `__try` helper. It must jump directly to the manifest-defined positive/nonpositive/invalid continuations and never return to `0x005A0941`.

Keep the entry hook as a cheap record/entity-ID filter, but remove its claim that a prior `VirtualQuery` makes later stock dereferences safe.

- [ ] **Step 4: Implement both protected callback hooks**

For the identical eleven-byte callback sequences at `0x005A0ADE` and `0x005A0D41`, call the entity virtual method inside `__try` with the original register contract (`EDX=visual_kind`, `EAX=entity`, `CL=1`). On exception or invalid vtable, mark `visual + 0x0C = 0xFF`, clear `visual + 0x08`, and use the stock completion path.

- [ ] **Step 5: Implement the target-status entry hook**

Validate the `EDX` entity lease against the current world generation and object-manager identity before reproducing the nine overwritten prologue bytes. Invalid entities return `EAX=0` with the original caller stack untouched.

- [ ] **Step 6: Install through verified contracts**

Resolve all four symbols with `VerifiedClient::verify_hook_contract`, pass the verified target/length to C installers, and store them in one feature-local vector so any failure drops every already-installed hit/target crash hook.

- [ ] **Step 7: Verify GREEN and ABI disassembly**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc crash_guard -- --nocapture
python scripts/test_crash_hook_contracts.py -v
```

Expected: all guard behaviors and byte-boundary tests pass.

- [ ] **Step 8: Commit**

```powershell
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "fix: guard hit and target objects at point of use"
```

## Task 9: Guard the Independent Null Member, World, and Glyph Paths

**Files:**
- Modify: `crates/arcane-sdk-dll/native/bridge.c`
- Modify: `crates/arcane-sdk-dll/src/lib.rs`

- [ ] **Step 1: Write failing branch-result tests**

Add focused tests proving:

- `NativeUiMemberRefreshGuard`: `window + 0xE8 == 0` selects `0x005800B0`; a readable member selects `0x0058008D` with the original signed word in `EAX`.
- `WorldPlayerUpdateGuard`: null manager/current player or state other than `8` selects `0x0057013C`; live state `8` selects `0x005700B3`.
- `MissingGlyphGuard`: null glyph selects `0x004804C3`; valid glyph leaves it in `EDI`, reloads the font global in `EAX`, and selects `0x00480229`.

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc stock_null_guard -- --nocapture`

Expected: FAIL because the three installers/hooks are absent.

- [ ] **Step 3: Implement exact naked hooks**

Implement the branch behavior above without calling heap-allocating code. Every pointer read uses `native_safety.c` bounded access. Valid branches reproduce every overwritten instruction; invalid branches jump to the exact stock skip/cleanup destination rather than returning from an unknown frame.

- [ ] **Step 4: Install transactionally with verified contracts**

Resolve the three manifest symbols with `verify_hook_contract`; if any install fails, drop all three handles and leave original stock bytes restored.

- [ ] **Step 5: Verify GREEN**

Run:

```powershell
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc stock_null_guard -- --nocapture
python scripts/test_crash_hook_contracts.py -v
```

Expected: all branch and production byte tests pass.

- [ ] **Step 6: Commit**

```powershell
git add -- crates/arcane-sdk-dll/native/bridge.c crates/arcane-sdk-dll/src/lib.rs
git commit -m "fix: guard independent stock null paths"
```

## Task 10: Track Hook Activity and Transactional Rollback

**Files:**
- Modify: `crates/arcane-sdk-dll/src/lib.rs`
- Modify: `crates/arcane-sdk-dll/native/bridge.c`

- [ ] **Step 1: Write failing rollback tests**

Build a test buffer with three hook targets. Make the second contract fail by one byte and assert:

```rust
assert_eq!(buffer, original_buffer);
assert_eq!(active_hook_words(), [0; 4]);
```

Also test a successful group sets only its assigned hook bits and dropping it clears those bits after original bytes are restored.

- [ ] **Step 2: Verify RED**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc hook_transaction -- --nocapture`

Expected: FAIL because grouped transactions/active bit tracking are absent.

- [ ] **Step 3: Implement `HookInstallTransaction`**

Use a vector of `InstalledJumpHook` plus a `[usize; 4]` bit list. `install` verifies before calling C and sets no global bits. `commit` sets all bits and returns `InstalledHookGroup`; dropping an uncommitted transaction relies on `InstalledJumpHook::drop` to restore bytes. Dropping the committed group first restores hooks in reverse order, then clears crash-report bits.

- [ ] **Step 4: Convert crash-critical and multi-hook features**

Use transactions for:

- hit visual/target guards;
- three independent stock null guards;
- title favorite callsites;
- partner/pet companion layout callsites;
- wing pre-resolve/display pair;
- quickslot inventory triple;
- all role/reputation icon setup hooks.

- [ ] **Step 5: Verify GREEN**

Run: `cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc hook_transaction -- --nocapture`

Expected: rollback and active-bit tests pass.

- [ ] **Step 6: Commit**

```powershell
git add -- crates/arcane-sdk-dll/src/lib.rs crates/arcane-sdk-dll/native/bridge.c
git commit -m "refactor: install native hooks transactionally"
```

## Task 11: Package and Deploy the Reporter with Both SDK Names

**Files:**
- Modify: `scripts/build.ps1`
- Modify: `scripts/assert-dual-client-packaging.ps1`
- Modify: `scripts/deploy-arcane-sdk-when-client-exits.ps1`
- Modify: `scripts/deploy-ewsf-when-client-exits.ps1`
- Modify: `scripts/publish-launcher-update.ps1`

- [ ] **Step 1: Extend packaging assertions first**

Make `assert-dual-client-packaging.ps1` require:

```powershell
$reporter = Join-Path $repoRoot 'target\i686-pc-windows-msvc\release\arcane-crash-reporter.exe'
if ($buildPs1 -notmatch 'arcane-crash-reporter\.exe') {
    throw 'build.ps1 must package arcane-crash-reporter.exe.'
}
if ($deployArcane -notmatch 'arcane-crash-reporter\.exe' -or $deployEwsf -notmatch 'arcane-crash-reporter\.exe') {
    throw 'both deploy paths must deploy arcane-crash-reporter.exe.'
}
```

- [ ] **Step 2: Verify RED**

Run: `powershell -ExecutionPolicy Bypass -File scripts/assert-dual-client-packaging.ps1`

Expected: FAIL because reporter packaging is absent.

- [ ] **Step 3: Build/package reporter**

In `build.ps1`, build both packages in one Cargo call and copy the reporter to `dist\arcane-crash-reporter.exe`. Validate it exists and is at least `32KB`; keep the DLL minimum at `1MB`.

Add the reporter to both deploy scripts’ copy lists. Do not add it to legacy cleanup. Extend publish verification so any changed reporter path is hash-checked like the DLLs.

- [ ] **Step 4: Verify GREEN and build release**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/assert-dual-client-packaging.ps1
powershell -ExecutionPolicy Bypass -File scripts/build.ps1
```

Expected: packaging checks pass and all three files exist in `dist`: `EWSF.EWS`, `arcane_sdk_dll.dll`, and `arcane-crash-reporter.exe`.

- [ ] **Step 5: Commit**

```powershell
git add -- scripts/build.ps1 scripts/assert-dual-client-packaging.ps1 scripts/deploy-arcane-sdk-when-client-exits.ps1 scripts/deploy-ewsf-when-client-exits.ps1 scripts/publish-launcher-update.ps1
git commit -m "build: package Arcane crash reporter"
```

## Task 12: Full Verification, Local Deployment, Smoke, and CDN Publication

**Files:**
- Verify: all changed files
- Deploy: `C:\Arcane\EWSF.EWS`
- Deploy: `C:\Arcane\arcane_sdk_dll.dll`
- Deploy: `C:\Arcane\arcane-crash-reporter.exe`
- Publish: `https://cdn.arcanegn.com/client/`

- [ ] **Step 1: Run every focused test fresh**

```powershell
python scripts/test_crash_hook_contracts.py -v
python scripts/test_audit_native_pointer_leases.py -v
python scripts/audit_native_pointer_leases.py
cargo test -p arcane-crash-protocol --target i686-pc-windows-msvc
cargo test -p arcane-crash-reporter --target i686-pc-windows-msvc
cargo test -p arcane-sdk-bindings --target i686-pc-windows-msvc
cargo test -p arcane-sdk-dll --target i686-pc-windows-msvc
powershell -ExecutionPolicy Bypass -File scripts/assert-dual-client-packaging.ps1
```

Expected: every command exits `0`; no ignored failure is accepted.

- [ ] **Step 2: Run the full release build**

Run: `powershell -ExecutionPolicy Bypass -File scripts/build.ps1`

Expected: Release x86 DLL and reporter build successfully and package to `dist`.

- [ ] **Step 3: Verify no FastMM interception was added**

Run:

```powershell
rg -n "00409673|00409726" crates manifests scripts
```

Expected: matches exist only in tests/design comments asserting those allocator sites are not patched; no manifest hook symbol or installer targets them.

Also verify the reporter stays local-only:

```powershell
$networkReferences = rg -n "reqwest|ureq|winhttp|wininet|winsock|socket\(|upload" crates/arcane-crash-reporter crates/arcane-sdk-dll/src/crash_report.rs
if ($LASTEXITCODE -eq 0) { throw "crash reporting must not contain a network/upload path`n$networkReferences" }
if ($LASTEXITCODE -ne 1) { throw "rg failed with exit code $LASTEXITCODE" }
```

Expected: `rg` exits `1` because there is no network or upload path.

- [ ] **Step 4: Deploy locally after the client exits**

Run: `powershell -ExecutionPolicy Bypass -File scripts/deploy-arcane-sdk-when-client-exits.ps1`

Expected: the three artifacts are copied to `C:\Arcane` and their SHA-256 values equal their `dist` counterparts.

- [ ] **Step 5: Run the all-features smoke matrix**

With the production config unchanged and all current features enabled, exercise:

1. login, character select, enter world;
2. map change, channel change, relog, return to character select;
3. community quest/status timer/map boss/minimap;
4. specialist selector/title favorite;
5. partner/pet skill bars and partner removal/SP transform;
6. Fortuna and raid-box windows open/close;
7. targeting and combat hit visuals during despawn/map transition;
8. text containing a deliberately unavailable glyph.

Expected: feature behavior remains present, no new `arcane-sdk.panic.log`, no known crash signature, and the UI-thread/lease diagnostics record no rejected valid operation.

- [ ] **Step 6: Prove crash evidence with a test-only child process**

Run:

```powershell
cargo test -p arcane-crash-reporter --target i686-pc-windows-msvc --test integration controlled_access_violation_writes_readable_dump_and_preserves_disposition -- --exact --nocapture
```

Expected: the disposable child—not `Arcane.exe`—terminates with `0xC0000005`, exactly one text record and one readable minidump are produced, and the dump exception stream reports the controlled instruction pointer and thread from the shared record.

- [ ] **Step 7: Review the final diff and commit verification fixes only if needed**

```powershell
git diff --check
git status --short
git log --oneline -12
```

Expected: only intentional source changes and the user’s pre-existing untracked dumps/logs remain.

- [ ] **Step 8: Publish the exact tested artifacts**

Run:

```powershell
$version = Get-Date -Format 'yyyy.MM.dd.HHmmss'
powershell -ExecutionPolicy Bypass -File scripts/publish-launcher-update.ps1 -GameFolder 'C:\Arcane' -Version $version -PatchNotes 'SDK client crash hardening and diagnostics'
```

Expected: manifest generation, B2 upload, Cloudflare purge, and CDN verification all succeed.

- [ ] **Step 9: Verify public bytes independently**

Download `/client/manifest.json`, `/client/EWSF.EWS`, `/client/arcane_sdk_dll.dll`, and `/client/arcane-crash-reporter.exe`; compare size and SHA-256 to `C:\Arcane`.

Expected: all public hashes are byte-identical to the locally smoke-tested artifacts.

- [ ] **Step 10: Observe production signatures**

Collect the new structured log/minidump from any affected user. Known signatures `0x00409673`, `0x00409726`, `0x005A0941`, `0x0073322C`, `0x0058008A`, `0x005700A6`, and `0x00480241` must not recur without the record identifying a still-active SDK hook and stack caller.

If allocator signatures remain, use the captured caller stack to write a new failing lease regression for the exact writer before changing production code again.

---

## Plan Self-Review Checklist

- Spec coverage: production parity, all reported fault families, UI-thread confinement, leases, transactional ABI verification, feature preservation, crash evidence, local smoke, and CDN hash proof are mapped to Tasks 1–12.
- Type consistency: `CrashRecord`, `CrashSharedBlock`, `CrashRegistersX86`, `ArcaneNativeLease`, `NativeUiCommitQueue`, and `HookInstallTransaction` use one spelling throughout.
- Scope: FastMM is explicitly not patched; feature removal and global AV swallowing are excluded.
- Verification: each production change has a failing test, an expected failure, minimal implementation, and a fresh passing command.
