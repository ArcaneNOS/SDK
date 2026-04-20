use std::env;
use std::fs;
use std::path::{Path, PathBuf};

fn obfuscation_byte(index: usize) -> u8 {
    0xC3 ^ (((index.wrapping_mul(73)).wrapping_add(0x5A)) & 0xFF) as u8
}

fn write_obfuscated_blob(input_path: &Path, output_path: &Path) -> Result<(), String> {
    let mut bytes = fs::read(input_path)
        .map_err(|error| format!("reading embedded input {}: {error}", input_path.display()))?;
    for (index, byte) in bytes.iter_mut().enumerate() {
        *byte ^= obfuscation_byte(index);
    }
    fs::write(output_path, bytes)
        .map_err(|error| format!("writing obfuscated blob {}: {error}", output_path.display()))
}

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("manifest dir"));
    let out_dir = PathBuf::from(env::var("OUT_DIR").expect("out dir"));

    let role_color_config = manifest_dir.join("../../config/RoleColorConfig.ini");
    let wing_config = manifest_dir.join("../../config/WingConfig.ini");
    let battle_pass_config = manifest_dir.join("../../config/BattlePassConfig.ini");

    write_obfuscated_blob(
        &role_color_config,
        &out_dir.join("embedded_role_color_config.bin"),
    )
    .expect("building obfuscated role color config blob");
    write_obfuscated_blob(&wing_config, &out_dir.join("embedded_wing_config.bin"))
        .expect("building obfuscated wing config blob");
    write_obfuscated_blob(
        &battle_pass_config,
        &out_dir.join("embedded_battle_pass_config.bin"),
    )
    .expect("building obfuscated battle pass config blob");

    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-changed={}", role_color_config.display());
    println!("cargo:rerun-if-changed={}", wing_config.display());
    println!("cargo:rerun-if-changed={}", battle_pass_config.display());
}
