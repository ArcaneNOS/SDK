use arcane_sdk_bindings::{ClientManifest, LayoutValidator};
use std::path::PathBuf;

fn manifest_path() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../manifests/client.toml")
}

#[test]
fn generated_manifest_matches_ported_layouts() {
    let manifest = ClientManifest::load(manifest_path()).expect("manifest should load");
    assert_eq!(manifest.fingerprint.file_version, "0.9.3.3252");
    LayoutValidator::new(&manifest)
        .validate_ported_core_layouts()
        .expect("ported layouts should match the generated manifest");
}

#[test]
fn manifest_contains_direct_character_creation_requirement_patch_symbols() {
    let manifest = ClientManifest::load(manifest_path()).expect("manifest should load");

    for (name, expected_va) in [
        ("CharCreateCtorMartialRequirementPatch", 0x0077_02DA),
        ("CharCreateSelectionRequirementPatch", 0x0077_0C98),
    ] {
        let symbol = manifest
            .symbol(name)
            .unwrap_or_else(|| panic!("missing {name} symbol"));
        assert_eq!(symbol.resolved_va, expected_va, "{name} VA changed");
        assert_eq!(symbol.deref_depth, 0, "{name} must be a direct patch VA");
    }
}

#[test]
fn manifest_contains_transport_winsock_wrapper_symbols() {
    let manifest = ClientManifest::load(manifest_path()).expect("manifest should load");

    for (name, expected_va) in [
        ("WinsockRecv", 0x004D_AD3C),
        ("WinsockSend", 0x004D_AD84),
        ("WinsockSelect", 0x004D_AED0),
    ] {
        let symbol = manifest
            .symbol(name)
            .unwrap_or_else(|| panic!("missing {name} symbol"));
        assert_eq!(symbol.resolved_va, expected_va, "{name} VA changed");
        assert_eq!(
            symbol.deref_depth, 0,
            "{name} must be a wrapper function entry"
        );
    }
}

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
        assert_eq!(
            contract.expected_bytes.len(),
            contract.overwrite_len as usize
        );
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
