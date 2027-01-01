use std::process::Command;

fn pkg_flags(pkg: &str, flag: &str) -> Vec<String> {
    let out = Command::new("pkg-config")
        .args([flag, pkg])
        .output()
        .unwrap_or_else(|e| panic!("pkg-config failed for {pkg}: {e}"));
    if !out.status.success() {
        panic!("pkg-config {flag} {pkg} failed: {}", String::from_utf8_lossy(&out.stderr));
    }
    String::from_utf8_lossy(&out.stdout)
        .split_whitespace()
        .map(|s| s.to_string())
        .collect()
}

fn main() {
    println!("cargo:rerun-if-changed=cpp/gui.cpp");
    println!("cargo:rerun-if-changed=cpp/gui.h");

    // Generate moc for Q_OBJECT header
    let moc_out = std::env::var("OUT_DIR").unwrap() + "/moc_gui.cpp";
    let candidates = [
        "moc-qt6".to_string(),
        "moc".to_string(),
        "/usr/lib/qt6/libexec/moc".to_string(),
        "/usr/lib/qt6/moc".to_string(),
        "/usr/lib/qt6/bin/moc".to_string(),
    ];
    let mut moc_path = String::new();
    let mut ok = false;
    for cand in candidates {
        let st = Command::new(&cand).args(["-o", &moc_out, "cpp/gui.h"]).status();
        if let Ok(s) = st {
            if s.success() { moc_path = moc_out.clone(); ok = true; break; }
        }
    }
    if !ok {
        panic!("moc (Qt6) not found. Tried moc-qt6/moc /usr/lib/qt6/libexec/moc /usr/lib/qt6/moc");
    }

    let mut build = cc::Build::new();
    build.cpp(true)
        .file("cpp/gui.cpp")
        .file(&moc_path)
        .flag_if_supported("-std=c++17")
        .flag_if_supported("-fPIC");

    for flag in pkg_flags("Qt6Widgets", "--cflags") {
        build.flag(&flag);
    }
    // includes
    for flag in pkg_flags("Qt6Gui", "--cflags") {
        if !flag.is_empty() { build.flag(&flag); }
    }

    build.compile("dolphinbloodgui");

    for lib in pkg_flags("Qt6Widgets", "--libs") {
        if let Some(path) = lib.strip_prefix("-L") {
            println!("cargo:rustc-link-search=native={path}");
        } else if let Some(name) = lib.strip_prefix("-l") {
            println!("cargo:rustc-link-lib={name}");
        } else {
            // framework or other flag, ignore
        }
    }
    println!("cargo:rustc-link-lib=stdc++");
}
