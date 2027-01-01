use std::env;
use std::ffi::CString;
use std::os::raw::c_char;

extern "C" {
    fn db_gui_run(argc: i32, argv: *mut *mut c_char, start_path: *const c_char) -> i32;
}

const VERSION: &str = env!("CARGO_PKG_VERSION");

fn print_help() {
    println!("Blood Orca GUI {VERSION}");
    println!();
    println!("Uso:");
    println!("  blood-orca-gui [CAMINHO]");
    println!();
    println!("Opções:");
    println!("  -h, --help       Mostra esta ajuda");
    println!("  -V, --version    Mostra a versão");
    println!();
    println!("Abre a interface gráfica estilo Dolphin (Rust + Qt6).");
}

fn main() {
    let raw_args: Vec<String> = env::args().collect();

    if raw_args.iter().any(|a| a == "--help" || a == "-h") {
        print_help();
        return;
    }
    if raw_args.iter().any(|a| a == "--version" || a == "-V") {
        println!("blood-orca-gui {VERSION}");
        return;
    }

    let start = raw_args
        .iter()
        .skip(1)
        .find(|a| !a.starts_with('-'))
        .cloned()
        .or_else(|| env::var("HOME").ok())
        .unwrap_or_else(|| ".".to_string());

    // Qt expects the program name as argv[0].
    let mut c_args: Vec<CString> = Vec::new();
    let prog = raw_args
        .first()
        .cloned()
        .unwrap_or_else(|| "blood-orca-gui".to_string());
    c_args.push(CString::new(prog).unwrap_or_else(|_| CString::new("blood-orca-gui").unwrap()));

    let mut argv: Vec<*mut c_char> = c_args
        .iter_mut()
        .map(|a| a.as_ptr() as *mut c_char)
        .collect();

    let start_c = CString::new(start).unwrap_or_else(|_| CString::new(".").unwrap());
    let code = unsafe { db_gui_run(argv.len() as i32, argv.as_mut_ptr(), start_c.as_ptr()) };
    std::process::exit(code);
}
