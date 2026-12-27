# MAA Matcher early-exit benchmark

[中文](README.md)

This repository reproduces correctness and performance measurements for an early-exit optimization in MAA's single-result `Matcher`. The change stops processing templates after the first template reaches its own threshold while preserving the public interfaces.

- MAA baseline: `b0bc1f3057811b81ed0006f7d48d66ba5856b8f8`
- MaaUtils: `f093a19d07db89f2a03bf0ec50c2061a49758783`
- Patch: [patches/matcher-early-exit.patch](patches/matcher-early-exit.patch)
- Measurement date: 2026-12-27

## Summary

- Debug and RelWithDebInfo builds and baseline comparisons completed.
- Correctness records match for first, middle and last hits, no hit, multiple simultaneous hits, ROI, masks, RGBCount, HSVCount, MultiMatcher and a StartUp game screenshot.
- Controlled roguelike cases reduced matching time by about 85%–95% on first-template hits and by 37%–46% on middle-template hits.
- Last-template hits and misses still process every template, with essentially unchanged timings.
- In complete live Sarkaz exploration runs, 15 baseline runs followed by 15 optimized runs showed a 26% reduction in mean completion time and a 42% reduction in best (shortest) completion time.

See [docs/results.md](docs/results.md) for the test methods and detailed measurements. Raw outputs from the controlled tests are under [results](results).

## Repository layout

```text
.
├── src/                    # Four benchmark executables
├── patches/                # Patch applicable to the pinned MAA baseline
├── inputs/                 # Real game backgrounds and SHA-256 checksums
├── results/
│   ├── correctness/        # Raw correctness records
│   └── performance/        # Raw records from controlled benchmarks
├── tools/                  # Correctness filtering and comparison utilities
└── docs/                   # Reproduction steps, methods and results
```

The benchmarks use an external MAA checkout through `MAA_SOURCE_DIR`. MaaDeps, build outputs and shared libraries are not included.

## Build on Linux x86_64

Prepare the MAA checkout, submodules and MaaDeps first, then run:

```bash
export BENCHMARK_DIR=/path/to/maa-matcher-benchmark
export MAA_SOURCE_DIR=/path/to/MaaAssistantArknights

cmake -S "$BENCHMARK_DIR" -B "$BENCHMARK_DIR/build" \
  -G "Ninja Multi-Config" \
  -D MAA_SOURCE_DIR="$MAA_SOURCE_DIR" \
  -D CMAKE_TOOLCHAIN_FILE="$MAA_SOURCE_DIR/src/MaaUtils/MaaDeps/cmake/maa-x64-linux-toolchain.cmake" \
  -D MAADEPS_TRIPLET=maa-x64-linux

cmake --build "$BENCHMARK_DIR/build" --config Debug \
  --target matcher_regression roguelike_benchmark actual_task_benchmark vision_baseline
```

Add `-D CMAKE_MAKE_PROGRAM=/path/to/ninja` at configure time if Ninja is not on `PATH`.

The complete baseline, patch and execution procedure is documented in [docs/reproduction.md](docs/reproduction.md).

## Correctness comparison

```bash
export CONFIG=Debug
export MAA_DEPS="$MAA_SOURCE_DIR/src/MaaUtils/MaaDeps"
export SYSROOT_LIB="$MAA_DEPS/x-tools/x86_64-linux-gnu/x86_64-linux-gnu/sysroot/usr/lib"
export LD_LIBRARY_PATH="$BENCHMARK_DIR/build/bin/$CONFIG:$SYSROOT_LIB:$LD_LIBRARY_PATH"

mkdir -p "$BENCHMARK_DIR/user-dirs/optimized"

"$BENCHMARK_DIR/build/$CONFIG/matcher_regression" \
  "$MAA_SOURCE_DIR" \
  "$BENCHMARK_DIR/inputs/startup-home-redacted.png" \
  "$BENCHMARK_DIR/user-dirs/optimized"
```

Compare two result files with:

```bash
python3 "$BENCHMARK_DIR/tools/compare_correctness.py" baseline.txt optimized.txt
```

Only `CASE` and `MULTI` records are compared. Logs and timings do not affect the correctness result.

## Privacy and scope

The account name and ID in the StartUp screenshot are redacted. The redacted area is outside the recognition ROI, and all recorded results were verified again after redaction. Device UUIDs, full logs, local connection overlays and absolute local paths are not published.

Screenshots are provided for recognition and performance reproduction. Rights in the underlying game assets remain with their respective owners.

## License

This repository is distributed under the [GNU Affero General Public License v3.0](LICENSE), matching MAA. Existing MAA source, resources and patched code retain their original copyright and license terms.
