//! Build script for `termage-sys`.
//!
//! Default (`static` feature): compile the in-tree C sources and vendored
//! codecs the same way `CMakeLists.txt` does. The `dist/termage.c`
//! amalgamation is *not* used — it omits vendor codec sources (miniz, JPEG,
//! libwebp). Paths are resolved relative to the repository root
//! (`bindings/rust/termage-sys` → `../../..`).

use std::env;
use std::path::PathBuf;
mod version_resolver;

fn main() {
    let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let root = manifest_dir
        .join("../../..")
        .canonicalize()
        .expect("termage-sys: cannot resolve repository root from bindings/rust/termage-sys");

    let static_build = env::var_os("CARGO_FEATURE_STATIC").is_some();
    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let version = if static_build {
        version_resolver::resolve(&root)
    } else {
        println!("cargo:rerun-if-env-changed=TERMAGE_LIB_VERSION");
        let linked = env::var("TERMAGE_LIB_VERSION")
            .ok()
            .or_else(|| {
                std::process::Command::new("pkg-config")
                    .args(["--modversion", "termage"])
                    .output()
                    .ok()
                    .filter(|o| o.status.success())
                    .map(|o| String::from_utf8_lossy(&o.stdout).trim().to_owned())
            })
            .expect("external linking requires pkg-config or TERMAGE_LIB_VERSION");
        assert!(
            version_resolver::valid(&linked),
            "invalid linked Termage version"
        );
        linked
    };
    let numeric = version.split(['-', '+']).next().unwrap();
    let parts: Vec<&str> = numeric.split('.').collect();
    let (major, minor, patch) = (parts[0], parts[1], parts[2]);
    std::fs::write(out.join("termage_version_generated.h"), format!(
        "#ifndef TERMAGE_VERSION_GENERATED_H\n#define TERMAGE_VERSION_GENERATED_H\n#define TERMAGE_VERSION_MAJOR {major}\n#define TERMAGE_VERSION_MINOR {minor}\n#define TERMAGE_VERSION_PATCH {patch}\n#define TERMAGE_VERSION_STRING \"{version}\"\n#endif\n"
    )).unwrap();
    std::fs::write(out.join("version_generated.rs"), format!(
        "pub const TERMAGE_VERSION_MAJOR: u32 = {major};\npub const TERMAGE_VERSION_MINOR: u32 = {minor};\npub const TERMAGE_VERSION_PATCH: u32 = {patch};\npub const TERMAGE_VERSION_STRING: &str = \"{version}\";\n"
    )).unwrap();
    println!("cargo:rustc-cfg=termage_version_generated");
    println!("cargo:rustc-check-cfg=cfg(termage_version_generated)");
    println!("cargo:rerun-if-changed=version_resolver.rs");
    println!("cargo:rerun-if-env-changed=TERMAGE_RELEASE_VERSION");
    println!(
        "cargo:rerun-if-changed={}",
        root.join("scripts/version.sh").display()
    );
    println!(
        "cargo:rerun-if-changed={}",
        root.join(".termage-version").display()
    );
    println!("cargo:rerun-if-env-changed=PKG_CONFIG_PATH");
    println!("cargo:rerun-if-env-changed=TERMAGE_LIB_DIR");
    for git_path in [".git/HEAD", ".git/packed-refs", ".git/refs/tags"] {
        let path = root.join(git_path);
        if path.exists() {
            println!("cargo:rerun-if-changed={}", path.display());
        }
    }

    println!("cargo:rerun-if-changed={}", root.join("include").display());
    println!("cargo:rerun-if-changed={}", root.join("src").display());
    println!("cargo:rerun-if-changed={}", root.join("vendor").display());
    println!(
        "cargo:rerun-if-changed={}",
        root.join("CMakeLists.txt").display()
    );

    if !static_build {
        println!("cargo:rustc-link-lib=termage");
        if let Ok(dir) = env::var("TERMAGE_LIB_DIR") {
            println!("cargo:rustc-link-search=native={dir}");
        }
        return;
    }

    let include = root.join("include");
    let src = root.join("src");
    let vendor_miniz = root.join("vendor/miniz");
    let vendor_jpeg = root.join("vendor/jpeg");
    let vendor_webp = root.join("vendor/webp");
    let mut core = cc::Build::new();
    core.std("c17")
        .define("MINIZ_NO_STDIO", None)
        .define("TERMAGE_VERSION_FROM_GENERATED", None)
        .include(&out)
        .include(&include)
        .include(&src)
        .include(src.join("core"))
        .include(src.join("backends"))
        .include(src.join("codec"))
        .include(src.join("detect"))
        .include(src.join("passthrough"))
        .include(&vendor_miniz)
        .include(&vendor_jpeg)
        .include(&vendor_webp)
        .flag_if_supported("-Wall")
        .flag_if_supported("-Wextra")
        .flag_if_supported("-Wno-unused-parameter");

    let target_os = env::var("CARGO_CFG_TARGET_OS").expect("missing target OS");
    let generic_unix = env::var("CARGO_CFG_TARGET_FAMILY")
        .unwrap_or_default()
        .split(',')
        .any(|family| family == "unix")
        && !matches!(
            target_os.as_str(),
            "linux" | "macos" | "android" | "ios" | "tvos" | "watchos" | "visionos" | "emscripten"
        );
    assert!(
        matches!(target_os.as_str(), "linux" | "macos" | "windows") || generic_unix,
        "unsupported Termage target: {target_os}"
    );
    if generic_unix {
        core.define("_POSIX_C_SOURCE", "200809L").define("_XOPEN_SOURCE", "700");
    }
    let manifest = root.join("src/platform/sources.txt");
    println!("cargo:rerun-if-changed={}", manifest.display());
    let entries = std::fs::read_to_string(&manifest).expect("cannot read source manifest");
    for line in entries
        .lines()
        .filter(|line| !line.is_empty() && !line.starts_with('#'))
    {
        let (provider, relative) = line.split_once(' ').expect("invalid source entry");
        assert!(
            matches!(provider, "common" | "posix" | "linux" | "macos" | "windows" | "unix_generic"),
            "unknown provider"
        );
        if provider == "common"
            || (provider == "posix" && target_os != "windows")
            || provider == target_os
            || (provider == "unix_generic" && generic_unix)
        {
            let path = root.join(relative);
            println!("cargo:rerun-if-changed={}", path.display());
            core.file(path);
        }
    }
    core.compile("termage_core");

    // Vendor codecs: relaxed warnings (matches CMake set_source_files_properties).
    let mut vendor_misc = cc::Build::new();
    vendor_misc
        .std("c17")
        .define("MINIZ_NO_STDIO", None)
        .include(&include)
        .include(&src)
        .include(src.join("core"))
        .include(&vendor_miniz)
        .include(&vendor_jpeg)
        .include(&vendor_webp)
        .warnings(false)
        .file(vendor_miniz.join("miniz.c"))
        .file(vendor_jpeg.join("stb_image_impl.c"));
    println!(
        "cargo:rerun-if-changed={}",
        vendor_miniz.join("miniz.c").display()
    );
    println!(
        "cargo:rerun-if-changed={}",
        vendor_jpeg.join("stb_image_impl.c").display()
    );
    vendor_misc.compile("termage_vendor_misc");

    // libwebp decode/demux subset — HAVE_CONFIG_H so config.h disables SIMD/threads.
    let webp_sources: &[&str] = &[
        "src/dec/alpha_dec.c",
        "src/dec/buffer_dec.c",
        "src/dec/frame_dec.c",
        "src/dec/idec_dec.c",
        "src/dec/io_dec.c",
        "src/dec/quant_dec.c",
        "src/dec/tree_dec.c",
        "src/dec/vp8_dec.c",
        "src/dec/vp8l_dec.c",
        "src/dec/webp_dec.c",
        "src/dsp/alpha_processing.c",
        "src/dsp/cpu.c",
        "src/dsp/dec.c",
        "src/dsp/dec_clip_tables.c",
        "src/dsp/filters.c",
        "src/dsp/lossless.c",
        "src/dsp/rescaler.c",
        "src/dsp/upsampling.c",
        "src/dsp/yuv.c",
        "src/utils/bit_reader_utils.c",
        "src/utils/color_cache_utils.c",
        "src/utils/filters_utils.c",
        "src/utils/huffman_utils.c",
        "src/utils/palette.c",
        "src/utils/quant_levels_dec_utils.c",
        "src/utils/random_utils.c",
        "src/utils/rescaler_utils.c",
        "src/utils/thread_utils.c",
        "src/utils/utils.c",
        "src/demux/anim_decode.c",
        "src/demux/demux.c",
    ];

    let mut webp = cc::Build::new();
    webp.std("c17")
        .include(&include)
        .include(&src)
        .include(&vendor_webp)
        .define("HAVE_CONFIG_H", None)
        .warnings(false);
    for rel in webp_sources {
        let path = vendor_webp.join(rel);
        println!("cargo:rerun-if-changed={}", path.display());
        webp.file(&path);
    }
    webp.compile("termage_webp");

    // libwebp / math helpers.
    if target_os != "windows" {
        println!("cargo:rustc-link-lib=m");
    }
}
