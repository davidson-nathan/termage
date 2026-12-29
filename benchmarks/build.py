#!/usr/bin/env python3
"""Build render and detection benchmarks from an isolated source snapshot."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEGACY = "da2249d0f2e67179793d4a06daebda6c6120f520"


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args])


def copy_working_tree(dest):
    paths = git("ls-files", "-z", "--cached", "--others", "--exclude-standard").split(b"\0")
    for raw in paths:
        if not raw:
            continue
        path = Path(raw.decode())
        source = ROOT / path
        if not source.exists() and not source.is_symlink():
            continue  # tracked deletion
        target = dest / path
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target, follow_symlinks=False)


def add_legacy_harness(dest):
    # The historical tree needs the current optional clock adapter for the harness.
    platform = dest / "src/platform"
    platform.mkdir(parents=True, exist_ok=True)
    for name in ("platform.h", "time.h", "time_posix.c"):
        shutil.copy2(ROOT / "src/platform" / name, platform / name)
    # The specified historical commit predates bench_render and its timing hooks.
    (dest / "benchmarks").mkdir(exist_ok=True)
    shutil.copy2(ROOT / "benchmarks/bench-render.c", dest / "benchmarks/bench-render.c")
    shutil.copy2(ROOT / "benchmarks/bench_timing.c", dest / "benchmarks/bench_timing.c")
    harness = dest / "benchmarks/bench-render.c"
    text = harness.read_text()
    for old, new in [
        ("droppedBefore = ((Animation *)animation)->streamDroppedFrames;", "droppedBefore = 0U;"),
        ("result->droppedFrames = ((Animation *)animation)->streamDroppedFrames - droppedBefore;",
         "result->droppedFrames = droppedBefore; /* unavailable in baseline */")
    ]:
        if old not in text:
            raise RuntimeError("Legacy harness adapter needs updating")
        text = text.replace(old, new)
    harness.write_text(text)
    header = dest / "src/core/core.h"
    with header.open("a") as stream:
        stream.write("\n#ifdef TERMAGE_BENCH_INSTRUMENT\nvoid BenchTiming_Reset(void);\n"
                     "double BenchTiming_ScaleCompositeMs(void);\n"
                     "void BenchTiming_RecordScaleComposite(double milliseconds);\n#endif\n")
    scale = dest / "src/core/scale.c"
    text = scale.read_text()
    for old, new in [
        ("termage_status Scale_BoxToBuffer(", "static termage_status Scale_BoxToBufferImpl("),
        ("void Composite_OverBg(", "static void Composite_OverBgImpl(")
    ]:
        if text.count(old) != 1:
            raise RuntimeError("Legacy scale adapter needs updating")
        text = text.replace(old, new)
    scale.write_text('#define TERMAGE_BENCH_INSTRUMENT 1\n#include "platform/time.h"\n' + text + """
termage_status Scale_BoxToBuffer(const Image *src, uint32_t width, uint32_t height,
                                uint8_t *outPixels, size_t outCapacity)
{
    uint64_t start, end;
    bool timed = Platform_ThreadCpuNs(&start);
    termage_status status = Scale_BoxToBufferImpl(src, width, height, outPixels, outCapacity);
    if (timed && Platform_ThreadCpuNs(&end) && end >= start)
        BenchTiming_RecordScaleComposite((double)(end - start) / 1000000.0);
    return status;
}
void Composite_OverBg(Image *image, uint32_t bgRgba)
{
    uint64_t start, end;
    bool timed = Platform_ThreadCpuNs(&start);
    Composite_OverBgImpl(image, bgRgba);
    if (timed && Platform_ThreadCpuNs(&end) && end >= start)
        BenchTiming_RecordScaleComposite((double)(end - start) / 1000000.0);
}
""")
    with (dest / "CMakeLists.txt").open("a") as stream:
        stream.write("""
target_sources(termage_static PRIVATE benchmarks/bench_timing.c)
target_compile_definitions(termage_static PRIVATE TERMAGE_BENCH_INSTRUMENT=1)
add_executable(bench_render benchmarks/bench-render.c)
target_link_libraries(bench_render PRIVATE termage_static m ${TERMAGE_SYSTEM_CODEC_LIBRARIES})
target_include_directories(bench_render PRIVATE "${TERMAGE_PUBLIC_INCLUDE_DIR}" ${TERMAGE_PRIVATE_INCLUDE_DIRS})
target_compile_definitions(bench_render PRIVATE TERMAGE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" TERMAGE_BENCH_INSTRUMENT=1)
set_target_properties(bench_render PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/benchmarks")
set_target_properties(bench_detect PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/benchmarks")
""")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ref", help="Git commit to build; omit for the working tree")
    parser.add_argument("--output", required=True, type=Path, help="new directory outside the repository")
    parser.add_argument("--jobs", type=int, default=min(os.cpu_count() or 1, 6))
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")
    out = args.output.resolve()
    if out == ROOT or ROOT in out.parents:
        parser.error("--output must be outside the repository")
    ref = git("rev-parse", "--verify", args.ref + "^{commit}").decode().strip() if args.ref else None
    out.mkdir(parents=True, exist_ok=False)
    source = out / "source"
    source.mkdir()
    if ref:
        with tempfile.TemporaryFile() as archive:
            subprocess.run(["git", "-C", str(ROOT), "archive", ref], stdout=archive, check=True)
            archive.seek(0)
            subprocess.run(["tar", "-xf", "-", "-C", str(source)], stdin=archive, check=True)
        if ref == LEGACY:
            add_legacy_harness(source)
    else:
        copy_working_tree(source)
    build = out / "build"
    subprocess.run(["cmake", "-S", str(source), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release",
                    "-DTERMAGE_BUILD_TESTS=OFF", "-DTERMAGE_BUILD_CONFORMANCE=OFF"], check=True)
    subprocess.run(["cmake", "--build", str(build), "--target", "bench_render", "bench_detect", "--parallel",
                    str(args.jobs)], check=True)
    print(f"Executable: {build / 'benchmarks' / 'bench_render'}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        sys.exit(f"bench build: {exc}")
