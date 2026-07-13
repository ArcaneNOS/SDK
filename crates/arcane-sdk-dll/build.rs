use image::{DynamicImage, ImageFormat, imageops::FilterType};
use std::env;
use std::fs;
use std::io::Cursor;
use std::path::{Path, PathBuf};

const STOCK_SPLASH_WIDTH: u32 = 624;
const STOCK_SPLASH_HEIGHT: u32 = 244;
const STOCK_SPLASH_BMP_LEN: usize = 456_822;
const STOCK_SPLASH_MARKER: &[u8] = b"Picture.Data\x0a\x82\xf8\x06\x00\x07TBitmapv\xf8\x06\x00";
const COMMUNITY_QUEST_ICON_WIDTH: u32 = 36;
const COMMUNITY_QUEST_ICON_HEIGHT: u32 = 36;
const STATUS_TIMER_ICON_WIDTH: u32 = 36;
const STATUS_TIMER_ICON_HEIGHT: u32 = 36;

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

fn render_stock_splash_bitmap(path: &Path) -> Result<Vec<u8>, String> {
    let image = image::open(path)
        .map_err(|error| format!("reading splash image {}: {error}", path.display()))?;
    let resized = image
        .resize_exact(
            STOCK_SPLASH_WIDTH,
            STOCK_SPLASH_HEIGHT,
            FilterType::Lanczos3,
        )
        .to_rgb8();

    let mut buffer = Vec::new();
    DynamicImage::ImageRgb8(resized)
        .write_to(&mut Cursor::new(&mut buffer), ImageFormat::Bmp)
        .map_err(|error| format!("encoding stock splash bitmap: {error}"))?;

    if buffer.len() != STOCK_SPLASH_BMP_LEN {
        return Err(format!(
            "expected patched splash bitmap to be {STOCK_SPLASH_BMP_LEN} bytes, got {}",
            buffer.len()
        ));
    }

    Ok(buffer)
}

fn patch_stock_splash_module(module_bytes: &mut [u8], splash_bitmap: &[u8]) -> Result<(), String> {
    let marker_offset = module_bytes
        .windows(STOCK_SPLASH_MARKER.len())
        .position(|window| window == STOCK_SPLASH_MARKER)
        .ok_or_else(|| {
            "failed locating stock splash bitmap marker in vendored EWSF.EWS".to_string()
        })?;
    let bitmap_offset = marker_offset + STOCK_SPLASH_MARKER.len();
    let bitmap_end = bitmap_offset + splash_bitmap.len();
    if bitmap_end > module_bytes.len() {
        return Err("patched stock splash bitmap would extend past vendored EWSF.EWS".to_string());
    }
    if !module_bytes[bitmap_offset..bitmap_end].starts_with(b"BM") {
        return Err("stock splash bitmap marker did not point to a BMP payload".to_string());
    }
    module_bytes[bitmap_offset..bitmap_end].copy_from_slice(splash_bitmap);
    Ok(())
}

fn render_button_icon(
    path: &Path,
    width: u32,
    height: u32,
    label: &str,
) -> Result<Vec<u8>, String> {
    let image = image::open(path)
        .map_err(|error| format!("reading {label} icon {}: {error}", path.display()))?;
    let resized = image
        .resize_exact(width, height, FilterType::Lanczos3)
        .to_rgba8();

    Ok(resized.into_raw())
}

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("manifest dir"));
    let out_dir = PathBuf::from(env::var("OUT_DIR").expect("out dir"));
    let splash_png = manifest_dir.join("../../config/splash.png");
    let community_quest_icon = manifest_dir.join("../../config/community_quest_icon.png");
    let status_timer_icon = manifest_dir.join("../../config/status_timer_icon.png");
    let embedded_sdk_config = manifest_dir.join("../../config/arcane-sdk.toml");
    let embedded_manifest = env::var_os("ARCANE_SDK_EMBEDDED_MANIFEST")
        .map(PathBuf::from)
        .unwrap_or_else(|| manifest_dir.join("../../manifests/client.toml"));
    let stock_ewsf = manifest_dir.join("../../vendor/stock/EWSF.EWS");
    let patched_stock_ewsf = out_dir.join("patched_stock_ewsf.bin");
    let obfuscated_sdk_config = out_dir.join("embedded_sdk_config.bin");
    let obfuscated_manifest = out_dir.join("embedded_manifest.bin");
    let community_quest_icon_rgba = out_dir.join("community_quest_icon.rgba");
    let status_timer_icon_rgba = out_dir.join("status_timer_icon.rgba");

    write_obfuscated_blob(&embedded_sdk_config, &obfuscated_sdk_config)
        .expect("building obfuscated embedded sdk config blob");
    write_obfuscated_blob(&embedded_manifest, &obfuscated_manifest)
        .expect("building obfuscated embedded manifest blob");

    let splash_bitmap = render_stock_splash_bitmap(&splash_png)
        .expect("building patched stock splash bitmap from config/splash.png");
    let community_icon = render_button_icon(
        &community_quest_icon,
        COMMUNITY_QUEST_ICON_WIDTH,
        COMMUNITY_QUEST_ICON_HEIGHT,
        "community quest",
    )
    .expect("building community quest icon from config/community_quest_icon.png");
    fs::write(&community_quest_icon_rgba, community_icon)
        .expect("writing community quest icon RGBA payload");
    let status_icon = render_button_icon(
        &status_timer_icon,
        STATUS_TIMER_ICON_WIDTH,
        STATUS_TIMER_ICON_HEIGHT,
        "status timer",
    )
    .expect("building status timer icon from config/status_timer_icon.png");
    fs::write(&status_timer_icon_rgba, status_icon)
        .expect("writing status timer icon RGBA payload");

    let mut stock_bytes =
        fs::read(&stock_ewsf).expect("reading vendored stock EWSF.EWS for splash embedding");
    patch_stock_splash_module(&mut stock_bytes, &splash_bitmap)
        .expect("patching vendored stock EWSF.EWS splash bitmap");
    fs::write(&patched_stock_ewsf, stock_bytes).expect("writing patched stock EWSF payload");

    cc::Build::new()
        .file("native/bridge.c")
        .file("native/native_safety.c")
        .file("native/trampoline.c")
        .file("native/loader_shim.c")
        .compile("arcane_sdk_native");

    println!("cargo:rustc-link-arg-cdylib=/WHOLEARCHIVE:arcane_sdk_native.lib");
    println!("cargo:rustc-link-lib=user32");
    println!("cargo:rustc-link-lib=gdi32");

    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-env-changed=ARCANE_SDK_EMBEDDED_MANIFEST");
    println!("cargo:rerun-if-changed=native/bridge.c");
    println!("cargo:rerun-if-changed=native/native_safety.c");
    println!("cargo:rerun-if-changed=native/native_safety.h");
    println!("cargo:rerun-if-changed=native/trampoline.c");
    println!("cargo:rerun-if-changed=native/loader_shim.c");
    println!("cargo:rerun-if-changed={}", embedded_sdk_config.display());
    println!("cargo:rerun-if-changed={}", embedded_manifest.display());
    println!("cargo:rerun-if-changed={}", splash_png.display());
    println!("cargo:rerun-if-changed={}", community_quest_icon.display());
    println!("cargo:rerun-if-changed={}", status_timer_icon.display());
    println!("cargo:rerun-if-changed={}", stock_ewsf.display());
}
