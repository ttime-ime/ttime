/* On Linux, restrict the cdylib's dynamic symbol table to ttime_* (see
 * ttime.version). The staticlib used by IBus/Fcitx5/macOS/Windows is unchanged. */
fn main() {
    let os = std::env::var("CARGO_CFG_TARGET_OS").unwrap_or_default();
    if os != "linux" && os != "android" {
        return;
    }
    // rustc already passes its own version script on aarch64, and GNU ld rejects a
    // second, named one there ("anonymous version tag cannot be combined"). The
    // CI symbol check (scripts/check-ffi-symbols.sh) still guards the x86_64 build.
    if std::env::var("CARGO_CFG_TARGET_ARCH").as_deref() == Ok("aarch64") {
        return;
    }
    let manifest = std::path::PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").unwrap());
    let script = manifest.join("ttime.version");
    println!("cargo:rerun-if-changed={}", script.display());
    println!(
        "cargo:rustc-cdylib-link-arg=-Wl,--version-script={}",
        script.display()
    );
}
