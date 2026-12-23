# Termage benchmarks

This directory contains benchmark runners, build helpers, and saved results.
CMake builds the executables under `build/benchmarks/`.

## Compare rendering performance

The `bench_render` target covers BlockFit, Halfblock, Dot-cell, Kitty, iTerm2,
and SIXEL with still and animated inputs. The standard suite includes photo,
gradient, and localized-change workloads. Use the quick suite to check setup.

From the repository root, with Python 3, CMake, a C compiler, Git, and tar
available, run

```sh
python3 benchmarks/build.py --ref da2249d0f2e67179793d4a06daebda6c6120f520 --output /tmp/termage-baseline
python3 benchmarks/build.py --output /tmp/termage-current
python3 benchmarks/run.py --baseline /tmp/termage-baseline/build/benchmarks/bench_render \
  --current /tmp/termage-current/build/benchmarks/bench_render --suite standard
```

Use fresh output paths. The build helper snapshots tracked and non-ignored
untracked files, including staged and unstaged changes. It adds the harness and
timing hooks to a temporary copy of the historical commit shown above. Other
commits must already provide a compatible benchmark target.

For a current-only run, omit `--baseline`. Use `--suite quick` for a shorter
run or `--output /path/to/new.csv` to choose a result file. The runner refuses
to overwrite an existing file.

## Measure detection

The detection runner measures terminal probe latency and checks responses.

```sh
python3 benchmarks/run_detect.py --baseline /tmp/termage-baseline/build/benchmarks/bench_detect \
  --current /tmp/termage-current/build/benchmarks/bench_detect --runs 5
```

Detection CSVs are also written under `benchmarks/results/`.

## Interpret results

Each run writes a CSV under `benchmarks/results/` by default. Use
`--raw-dir /path/to/new-directory` to save raw JSON and metadata. New CSVs
include binary hashes and settings. Checkout metadata alone cannot establish
which source produced an externally supplied binary.

The [December comparison](results/2026-12-18.csv) includes rendering, forced-PNG
Kitty, and detection results. It compares `da2249d` with the working tree at
`43fa721`, including staged changes. Render builds used GCC Release, vendored
codecs, and CPU 0. The standard suite used five alternating runs, 80×24 cells,
10 measured frames, and three warmup frames. Forced PNG used three runs and
detection used five.

Values are medians across runs. Render CPU and wall metrics report frame medians
or p95 values as named. A positive `reduction_pct` means the current value is
lower. The historical baseline required a temporary harness adapter. Actual
terminal I/O was excluded. See [optimization notes](optimizations.md) for details.

## Measurement details

- Each case runs all six backends. Repetitions alternate version order. The
  summary reports the median of each run's frame median.
- CPU and wall times cover drawing and flushing through a counting callback.
  Loading, frame preparation, submission, and animation waits are outside the
  timed region. Output byte counts include protocol overhead.
- Animation results depend on scheduling and retained state. Zero bytes can
  indicate reuse. The historical baseline has no dropped-frame counter, so its
  zero values are unavailable measurements.
- Use a quiet machine and matching compiler settings. Where CPU 0 is available,
  `taskset -c 0 python3 benchmarks/run.py ...` can pin the runner. Small
  differences may reflect noise.
- Edit `suites.json` to adjust dimensions, frame counts, repetitions, or cases.
  Modes are `still` and `anim`. Workloads are `photo`, `gradient`, and
  `localized`.

Run `bench_render` without arguments for defaults. See the
[renderer guide](../docs/renderers.md) for settings.

## Test the runner

```sh
python3 -m unittest discover -s benchmarks -p 'test_*.py'
```
