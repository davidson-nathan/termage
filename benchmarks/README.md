# Termage benchmarks

All benchmark sources, runners and saved results live here. CMake places the executables under `build/benchmarks/`.

The runner uses the existing C `bench_render` target. It covers Blockfit, Halfblock, Dot-cell, Kitty, iTerm2 and Sixel with still and animated inputs. The standard suite includes photo, gradient and localized changes. The quick suite is useful for checking the setup.

## Run a comparison

From the repository root, with Python 3, CMake, a C compiler, Git and tar available:

```sh
python3 benchmarks/build.py --ref da2249d0f2e67179793d4a06daebda6c6120f520 --output /tmp/termage-baseline
python3 benchmarks/build.py --output /tmp/termage-current
python3 benchmarks/run.py --baseline /tmp/termage-baseline/build/benchmarks/bench_render \
  --current /tmp/termage-current/build/benchmarks/bench_render --suite standard
```

Use fresh output paths for each build. The build helper snapshots tracked and non-ignored untracked working files, including staged and unstaged edits, without modifying the repository. Ignored files are excluded. For the specified historical commit it adds the benchmark harness and timing hooks to the temporary copy. Other commits must already contain the `bench_render` target and compatible output.

For a current-only run, omit `--baseline`. Use `--suite quick` for a shorter run or `--output /path/to/new.csv` to choose the result file. The runner refuses to overwrite an existing file.

Detection has a separate runner because it measures terminal probe latency and checks protocol responses.

```sh
python3 benchmarks/run_detect.py --baseline /tmp/termage-baseline/build/benchmarks/bench_detect \
  --current /tmp/termage-current/build/benchmarks/bench_detect --runs 5
```

Detection CSVs also go under `benchmarks/results/`.

## Results

Each run writes one CSV under `benchmarks/results/` by default. Pass `--raw-dir /path/to/new-directory` to also save raw JSON and metadata. The CSV includes binary hashes and settings for new runs. Metadata describes the checkout running the script and cannot prove which source produced an externally supplied binary.

The saved [December comparison](results/2026-12-18.csv) includes render, forced-PNG Kitty and detection results. It compares commit `da2249d` with the working tree at `43fa721` including staged changes. Render builds used GCC Release, vendored codecs and CPU 0. The standard suite used five alternating runs, 80×24 cells, 10 measured frames and three warmup frames. Forced PNG used three runs. Detection used five runs.

Values are medians across runs. Render CPU and wall metrics are frame medians or p95 values as named. Positive `reduction_pct` means the current value is lower. The historical baseline needed a temporary harness adapter. Actual terminal I/O was excluded. See [optimization notes](optimizations.md) for the source-level explanation.

## Measurement details

- Each case runs all six backends. Repetitions alternate version order. The summary takes the median of each run's frame median and reports CPU time reduction relative to the baseline.
- CPU and wall times cover drawing and flushing, with a counting callback for output. Input loading, frame preparation, submission and animation waits are outside the timed region. The benchmark measures simulated output bytes, including protocol overhead.
- Animation measurements depend on playback scheduling and retained state. Zero bytes can indicate reuse. The historical baseline has no dropped-frame counter, so its zeros are unavailable values.
- Run on an otherwise quiet machine with matching compiler settings and environment. CPU affinity can be set externally, for example with `taskset -c 0 python3 benchmarks/run.py ...` where CPU 0 is available. Small changes can be noise.
- Edit `suites.json` to adjust dimensions, frame counts, repetitions or cases. Supported modes are `still` and `anim`, and workloads are `photo`, `gradient` and `localized`.

The underlying executable also supports individual protocols and renderer settings. Run it with no arguments for defaults or consult the [renderer documentation](../docs/renderers.md) for options.

Run the framework unit tests with `python3 -m unittest discover -s benchmarks -p 'test_*.py'`.
