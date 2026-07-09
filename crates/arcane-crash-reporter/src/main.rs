fn main() {
    let result = arcane_crash_reporter::ReporterArgs::parse(std::env::args_os())
        .and_then(arcane_crash_reporter::run);
    if let Err(error) = result {
        eprintln!("arcane crash reporter: {error:#}");
        std::process::exit(1);
    }
}
