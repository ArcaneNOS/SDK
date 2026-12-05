use anyhow::Context;
use log::{LevelFilter, Metadata, Record};
use once_cell::sync::OnceCell;
use parking_lot::Mutex;
use std::fs::{File, OpenOptions};
use std::io::Write;
use std::path::Path;

struct Output {
    level: LevelFilter,
    file: Mutex<File>,
}

struct FileLogger(OnceCell<Output>);
static LOGGER: FileLogger = FileLogger(OnceCell::new());

impl log::Log for FileLogger {
    fn enabled(&self, metadata: &Metadata<'_>) -> bool {
        self.0
            .get()
            .is_some_and(|output| metadata.level() <= output.level)
    }

    fn log(&self, record: &Record<'_>) {
        let Some(output) = self.0.get() else { return };
        if record.level() <= output.level {
            let _ = writeln!(
                std::io::stderr().lock(),
                "[{}] {}",
                record.level(),
                record.args()
            );
            let _ = writeln!(output.file.lock(), "[{}] {}", record.level(), record.args());
        }
    }

    fn flush(&self) {
        if let Some(output) = self.0.get() {
            let _ = output.file.lock().flush();
        }
    }
}

pub fn init(path: impl AsRef<Path>, level: &str) -> anyhow::Result<()> {
    let path = path.as_ref();
    let output = LOGGER.0.get_or_try_init(|| -> anyhow::Result<Output> {
        if let Some(parent) = path
            .parent()
            .filter(|parent| !parent.as_os_str().is_empty())
        {
            std::fs::create_dir_all(parent)?;
        }
        let file = OpenOptions::new()
            .create(true)
            .append(true)
            .open(path)
            .with_context(|| format!("opening SDK log {}", path.display()))?;
        log::set_logger(&LOGGER)
            .map_err(|error| anyhow::anyhow!("installing SDK logger: {error}"))?;
        let level = level.parse().unwrap_or(LevelFilter::Info);
        Ok(Output {
            level,
            file: Mutex::new(file),
        })
    })?;
    log::set_max_level(output.level);
    Ok(())
}
