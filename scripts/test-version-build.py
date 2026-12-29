#!/usr/bin/env python3
"""Check version propagation in isolated builds of the working source."""
import ctypes
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def run(args, cwd, env):
    subprocess.run(args, cwd=cwd, env=env, check=True)


def copy_sources(destination):
    paths = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT).decode().split("\0")
    for name in paths:
        if not name:
            continue
        source = ROOT / name
        if not source.is_file():
            continue
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)


def main():
    with tempfile.TemporaryDirectory(prefix="termage-version-") as temporary:
        work = Path(temporary)
        source = work / "source"
        copy_sources(source)
        for index, version in enumerate(("1.2.3", "1.2.3-rc.1", "1.2.3-dev.4+g0123456789ab")):
            build = work / f"build-{index}"
            env = dict(os.environ, TERMAGE_RELEASE_VERSION=version, GOPROXY="off",
                       GOSUMDB="off", GOWORK="off", CARGO_NET_OFFLINE="true",
                       CARGO_TARGET_DIR=str(work / f"cargo-{index}"))
            print(f"Checking version {version}", flush=True)
            run(["cmake", "-S", ".", "-B", str(build), "-DTERMAGE_BUILD_TESTS=OFF"], source, env)
            run(["cmake", "--build", str(build), "--target", "termage_shared", "--parallel", "2"], source, env)
            library = build / ("libtermage.dylib" if sys.platform == "darwin" else "libtermage.so")
            native = ctypes.CDLL(str(library))
            native.termage_version.restype = ctypes.c_char_p
            actual = native.termage_version().decode()
            if actual != version:
                raise SystemExit(f"C version {actual!r}, expected {version!r}")

            run(["make", "go-version"], source, env)
            test = source / "bindings/go/version_e2e_test.go"
            test.write_text(
                'package termage\nimport "testing"\n'
                'func TestVersionE2E(t *testing.T) { if got := Version(); got != '
                + json.dumps(version) + ' { t.Fatalf("got %q", got) } }\n'
            )
            run(["go", "test", "-tags", "termage_version_generated", "-run", "^TestVersionE2E$", "-count=1", "."],
                source / "bindings/go", env)

            example = source / "bindings/rust/termage/examples/version_e2e.rs"
            example.write_text(
                'fn main() { let expected = std::env::args().nth(1).unwrap(); '
                'assert_eq!(termage::version(), expected); '
                'assert_eq!(termage::VERSION_STRING, expected); }\n'
            )
            run(["cargo", "run", "--quiet", "--locked", "--manifest-path",
                 "bindings/rust/Cargo.toml", "-p", "termage", "--example", "version_e2e", "--", version],
                source, env)

            node = shutil.which("node")
            headers = []
            if node:
                headers = [Path(node).resolve().parent.parent / "include/node", Path("/usr/include/node")]
            include = next((p for p in headers if (p / "node_api.h").is_file()), None)
            if include:
                package = source / "bindings/nodejs"
                run([sys.executable, "tools/amalgamate.py", "--out-dir", str(package / "csrc"),
                     "--version", version], source, env)
                addon = work / f"termage-{index}.node"
                sources = [str(p) for p in sorted((package / "src").glob("*.c"))]
                flags = ["-bundle", "-undefined", "dynamic_lookup"] if sys.platform == "darwin" else ["-shared", "-fPIC"]
                run([env.get("CC", "cc"), *flags, "-std=c17", "-DNAPI_VERSION=8",
                     "-DNODE_GYP_MODULE_NAME=termage", "-I" + str(include),
                     "-I" + str(package / "csrc"), *sources, str(package / "csrc/termage.c"),
                     "-lm", "-o", str(addon)], source, env)
                run([node, "-e", "if(require(process.argv[1]).version() !== process.argv[2]) process.exit(1)",
                     str(addon), version], source, env)
            else:
                print("Node addon check skipped (Node headers unavailable)", flush=True)

            if importlib.util.find_spec("cffi"):
                package = source / "bindings/python"
                manifest = package / "pyproject.toml"
                original = manifest.read_text()
                import re
                manifest.write_text(re.sub(r'(?m)^version = "[^"]+"', f'version = "{version}"', original, count=1))
                # The amalgamation is generated with the same version as the Python package.
                run([sys.executable, "tools/amalgamate.py", "--out-dir", str(package / "csrc"),
                     "--version", version], source, env)
                run([sys.executable, "setup.py", "build_ext", "--build-lib", "src"], package, env)
                python_env = dict(env, PYTHONPATH=str(package / "src"))
                run([sys.executable, "-c", "import termage,sys; assert termage.c_version() == sys.argv[1]", version],
                    package, python_env)
            else:
                print("Python binding check skipped (cffi unavailable)", flush=True)
    print("Termage version build checks passed")


if __name__ == "__main__":
    main()
