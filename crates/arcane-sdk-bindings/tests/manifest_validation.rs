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
