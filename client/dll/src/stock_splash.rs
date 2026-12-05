use anyhow::{Context, Result};
use once_cell::sync::Lazy;
use parking_lot::Mutex;
use std::ffi::CString;
use std::fs;
use std::path::PathBuf;
use std::time::{SystemTime, UNIX_EPOCH};
use windows_sys::Win32::Foundation::{FreeLibrary, HMODULE};
use windows_sys::Win32::System::LibraryLoader::{GetProcAddress, LoadLibraryA};

static STOCK_EWSF_BYTES: &[u8] =
    include_bytes!(concat!(env!("OUT_DIR"), "/patched_stock_ewsf.bin"));
static LOADED_STOCK_SPLASH: Lazy<Mutex<Option<LoadedStockSplash>>> = Lazy::new(|| Mutex::new(None));

type ShowSplashFn = unsafe extern "system" fn();
type FreeSplashFn = unsafe extern "system" fn() -> i32;

struct LoadedStockSplash {
    module: usize,
    path: PathBuf,
    show: ShowSplashFn,
    free: FreeSplashFn,
}

impl LoadedStockSplash {
    unsafe fn load() -> Result<Self> {
        let path = splash_module_path();
        fs::write(&path, STOCK_EWSF_BYTES)
            .with_context(|| format!("writing embedded stock splash module {}", path.display()))?;

        let module_path = CString::new(path.to_string_lossy().as_bytes())
            .context("encoding stock splash module path")?;
        let module = unsafe { LoadLibraryA(module_path.as_ptr() as *const u8) };
        if module.is_null() {
            let _ = fs::remove_file(&path);
            anyhow::bail!("loading embedded stock splash module {}", path.display());
        }

        let show = unsafe { GetProcAddress(module, b"ShowNostaleSplash\0".as_ptr()) }
            .context("resolving ShowNostaleSplash from embedded stock splash module")?;
        let free = unsafe { GetProcAddress(module, b"FreeNostaleSplash\0".as_ptr()) }
            .context("resolving FreeNostaleSplash from embedded stock splash module")?;

        Ok(Self {
            module: module as usize,
            path,
            show: unsafe { std::mem::transmute(show) },
            free: unsafe { std::mem::transmute(free) },
        })
    }
}

impl Drop for LoadedStockSplash {
    fn drop(&mut self) {
        unsafe {
            FreeLibrary(self.module as HMODULE);
        }
        let _ = fs::remove_file(&self.path);
    }
}

fn splash_module_path() -> PathBuf {
    let mut path = std::env::temp_dir();
    let unique = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|duration| duration.as_nanos())
        .unwrap_or_default();
    path.push(format!(
        "arcane_stock_splash_{}_{}.ews",
        std::process::id(),
        unique
    ));
    path
}

pub fn show() {
    let mut loaded = LOADED_STOCK_SPLASH.lock();
    if loaded.is_none() {
        match unsafe { LoadedStockSplash::load() } {
            Ok(module) => *loaded = Some(module),
            Err(error) => {
                eprintln!("stock splash load failed: {error:#}");
                return;
            }
        }
    }

    if let Some(module) = loaded.as_ref() {
        unsafe {
            (module.show)();
        }
    }
}

pub fn free() {
    let mut loaded = LOADED_STOCK_SPLASH.lock();
    if let Some(module) = loaded.as_ref() {
        unsafe {
            (module.free)();
        }
    }
    loaded.take();
}
