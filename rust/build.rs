// 从 native_menu.h 生成 Rust 绑定，并链接真实的 libnative_menu.so。
use std::env;
use std::path::PathBuf;

fn main() {
    let crate_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").expect("CARGO_MANIFEST_DIR"));
    let header = crate_dir.join("../include/native_menu.h");
    // 组件库由 zig build 产出；测试与示例链接它而不是另做替身。
    let lib_dir = crate_dir.join("../zig-out/lib");
    println!("cargo:rerun-if-changed={}", header.display());
    println!("cargo:rerun-if-changed={}/libnative_menu.so", lib_dir.display());

    let bindings = bindgen::Builder::default()
        .header(header.to_string_lossy().into_owned())
        .allowlist_type("NativeMenu.*")
        .allowlist_var("NATIVE_MENU.*")
        .allowlist_function("NativeMenu_.*")
        .prepend_enum_name(false)
        .generate()
        .expect("native_menu.h 生成绑定失败");

    let out = PathBuf::from(env::var("OUT_DIR").expect("OUT_DIR")).join("bindings.rs");
    bindings.write_to_file(&out).expect("写入绑定文件失败");

    println!("cargo:rustc-link-search=native={}", lib_dir.display());
    println!("cargo:rustc-link-lib=dylib=native_menu");
    println!("cargo:rustc-link-arg=-Wl,-rpath,{}", lib_dir.display());
}
