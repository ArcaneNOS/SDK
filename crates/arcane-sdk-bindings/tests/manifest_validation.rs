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
