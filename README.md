# CPU Microarchitecture Simulator & AI Workload Profiler

[![CI](https://github.com/Prachet0806/CPU-Sim/actions/workflows/ci.yml/badge.svg?branch=main&event=push)](https://github.com/Prachet0806/CPU-Sim/actions/workflows/ci.yml)

This simulator measures how cache capacity, issue width, and branch prediction affect the cycle cost of synthetic workloads.

![L1 cache misses by capacity for 64 × 64 MatMul](results/sensitivity_curve.png)

| L1 capacity (KiB) | L1 misses | Miss rate | Total cycles |
|------------------:|----------:|----------:|-------------:|
| 1 | 275,072 | 51.66% | 28,798,980 |
| 2 | 270,976 | 50.89% | 28,405,764 |
| 4 | 270,976 | 50.89% | 28,405,764 |
| 8 | 270,848 | 50.87% | 28,393,476 |
| 16 | 40,104 | 7.53% | 6,242,052 |
| 32 | 768 | 0.14% | 2,465,796 |
| 64 | 768 | 0.14% | 2,465,796 |
| 128 | 768 | 0.14% | 2,465,796 |
| 256 | 768 | 0.14% | 2,465,796 |
| 512 | 768 | 0.14% | 2,465,796 |
| 1024 | 768 | 0.14% | 2,465,796 |

The model omits ISA execution, wrong-path instructions, out-of-order execution, and RTL timing.

The 64 × 64 MatMul sweep used a cold 8-way L1 with 64-byte lines, 4-cycle hits, 100-cycle misses, and issue width 1. Each run retired 794,624 instructions and made 532,480 cache accesses. Misses fell sharply at 16 KiB, then reached the 768 compulsory line fills at 32 KiB and stayed there through 1 MiB. The three matrices occupy 48 KiB in total, but the access order permits reuse at a smaller capacity. [Sweep CSV](results/cache_sensitivity.csv)

## Build and run

Building requires a C++17 compiler and CMake 3.15 or newer. The test suite requires Python 3. Use `-DBUILD_TESTS=OFF` for a simulator-only build.

```bash
cmake -S . -B build -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake -E chdir build ctest --output-on-failure -C Release
```

These commands use the Windows multi-config executable path. With a single-config generator on Linux or macOS, use `./build/cpu-sim`.

```bash
./build/Release/cpu-sim.exe --workload matmul --matmul-n 64 --cache-size 32768 --json
./build/Release/cpu-sim.exe --workload conv1d --conv1d-len 1000 --conv1d-kernel 3
./build/Release/cpu-sim.exe --workload branch --branch-pattern correlated --bp-predictor gshare --front-end-flush --json
./build/Release/cpu-sim.exe --config src/config/tests/conv1d_config.json
```

## Execution model

- The five-stage pipeline advances and retires instructions in order. It supports 1–8 instructions per cycle and detects same-address store-to-load hazards.
- The blocking L1 uses set-associative LRU and a single port. An access of latency `L` starting in cycle `t` occupies the port through `t + L - 1`. Its instruction can retire and the next access can start in `t + L`.
- MatMul, Conv1D, and the synthetic branch workload stream instructions on demand. MatMul and Conv1D emit loads, stores, and ALU operations only.
- The hazard counters count blocked instruction-cycle events. Several instructions can contribute events in the same elapsed cycle.

## Branch prediction

`static` always predicts taken. `bimodal` uses 256 two-bit saturating counters indexed by the static branch PC. `gshare` XORs the same PC index with eight bits of resolved global history. Both counter tables start weakly not taken. These predictors read direction in Fetch and train at Execute using the original lookup index. The default `probabilistic` predictor retains the configurable, seeded accuracy model.

The loop pattern repeats seven taken outcomes followed by one exit. The alternating pattern flips the outcome at one static PC. In the correlated pattern, four recurring branch PCs emit `A, B, A, B` outcomes with reproducible pseudorandom A and B bits. The random pattern emits a reproducible pseudorandom bit at one static PC.

The default mode adds the configured penalty to the reported cycle total. With `--front-end-flush`, an Execute-stage misprediction squashes younger in-flight instructions and pauses Fetch for the configured number of cycles while older instructions continue. The simulator then replays the squashed instructions in order from the original trace. The cycle limit includes recovery cycles through the final retirement.

Accuracy below is measured over 10,000 branches per cell, issue width 1, and a 15-cycle penalty. Each run starts with a fresh predictor.

### Abstract penalty (default)

| Pattern | Static taken | 2-bit bimodal | Gshare |
|---------|-------------:|--------------:|-------:|
| Loop | 87.50% | 87.48% | 99.86% |
| Alternating | 50.00% | 99.99% | 99.95% |
| Correlated | 50.40% | 51.20% | 65.40% |
| Random | 50.49% | 49.82% | 49.77% |

### Front-end flush

Recovery changes which outcomes have resolved by the time the next branch reaches Fetch.

| Pattern | Static taken | 2-bit bimodal | Gshare |
|---------|-------------:|--------------:|-------:|
| Loop | 87.50% | 87.49% | 99.82% |
| Alternating | 50.00% | 0.00% | 50.00% |
| Correlated | 50.40% | 51.20% | 61.76% |
| Random | 50.49% | 50.73% | 50.76% |

For the alternating trace, bimodal sees the update from two branches earlier in the default pipeline, where it matches the current outcome. Flush recovery makes each misprediction's update visible to the next branch, leaving that counter oscillating between the two weak states.

## Configuration

| Option | Description | Default |
|--------|-------------|---------|
| `--cache-size <bytes>` | L1 capacity, power of two | 32768 |
| `--cache-line-size <bytes>` | Cache line size, power of two | 64 |
| `--cache-assoc <ways>` | Associativity, power of two | 8 |
| `--cache-hit-latency <cycles>` | Hit latency | 4 |
| `--cache-miss-latency <cycles>` | Miss latency | 100 |
| `--pipeline-stages <n>` | Fixed pipeline depth | 5 |
| `--issue-width <n>` | Issue width, 1–8 | 1 |
| `--bp-predictor <kind>` | `probabilistic`, `static`, `bimodal`, or `gshare` | probabilistic |
| `--bp-accuracy <0-1>` | Target accuracy for the probabilistic model | 0.95 |
| `--bp-penalty <cycles>` | Abstract penalty or Fetch recovery delay | 15 |
| `--front-end-flush` | Squash and replay after a branch misprediction | off |
| `--workload <kind>` | `matmul`, `conv1d`, or `branch` | matmul |
| `--matmul-n <n>` | Matrix dimension, 1–8192 | 64 |
| `--conv1d-len <n>` | Input length, 1–67108864 | 1000 |
| `--conv1d-kernel <n>` | Kernel size, 1 through input length | 3 |
| `--branch-count <n>` | Branches in branch workload | 1000 |
| `--branch-pattern <pattern>` | `loop`, `alternating`, `correlated`, or `random` | loop |
| `--max-instructions <n>` | Admission budget, followed by pipeline drain | unlimited |
| `--max-pipeline-cycles <n>` | Maximum pipeline steps before the run fails | unlimited |
| `--json` | Emit a JSON result | off |
| `--progress` | Report progress on stderr | off |
| `--progress-interval <n>` | Retired instruction count between progress reports | 1000000 |
| `--config <file>` | Load a flat JSON configuration file | none |

The parser accepts flat JSON objects up to 1 MiB and rejects malformed JSON, duplicate keys, and unknown fields. It accepts keys such as `cache_size` and aliases such as `l1_cache_size`. Put CLI overrides after `--config` to apply them after the file. The branch options use `bp_predictor`, `branch_pattern`, and the boolean `front_end_flush`. [Example configuration](src/config/tests/conv1d_config.json)

In JSON results, `branch_accuracy` is the measured correct fraction, or `null` for a trace with zero branches. `ipc_model` is `effective_with_abstract_branch_penalty` by default and `with_front_end_flush` when recovery runs in the pipeline. An instruction-limited run reports its admitted prefix with `truncated` set to `true` if more work remains. Exceeding the pipeline-step budget exits with an error before emitting results.

## Verification and reproduction

The C++ tests assert seven hand-computed cache traces and four hand-derived pipeline schedules. The Python differential test compares every access and the final counters against an ordered-list LRU using 36 seeded traces across 1-, 2-, 4-, and 8-way caches. Each trace starts by filling every way. Predictor tests cover saturating counters, the gshare lookup index, and exact replay timing.

### Reproduce the results

```bash
python -m pip install -r tools/requirements.txt
python tools/validate_sensitivity.py --exe build/Release/cpu-sim.exe
python tools/compare_predictors.py build/Release/cpu-sim.exe
python tools/compare_predictors.py build/Release/cpu-sim.exe --front-end-flush
```

The cache sweep writes `results/cache_sensitivity.csv` and `results/sensitivity_curve.png`. Use `--no-plot` to generate the CSV without Matplotlib. On Linux or macOS, use `build/cpu-sim` in the commands above.

### Fuzz the configuration parser

The CLI, JSON parser, and config fixtures live under `src/config/`. The hand-written parser rejects duplicate keys and preserves exact integer tokens for validation. The libFuzzer harness calls the production parser and field mapping in memory. Copy the checked-in fixtures into a writable corpus so libFuzzer can save generated inputs there.

With Clang on Linux or macOS, use a toolchain with the libFuzzer runtime.

```bash
cmake -S . -B build/fuzz -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF -DBUILD_FUZZER=ON
cmake --build build/fuzz --target config_fuzzer
mkdir -p build/fuzz/corpus
cp src/config/tests/*.json build/fuzz/corpus/
./build/fuzz/config_fuzzer -runs=10000 -max_len=4096 -seed=2026 build/fuzz/corpus
```

With Visual Studio 2022 and the C++ AddressSanitizer component, run these commands from Developer PowerShell.

```powershell
cmake -S . -B build/fuzz-msvc -G "Visual Studio 17 2022" -DBUILD_TESTS=OFF -DBUILD_FUZZER=ON
cmake --build build/fuzz-msvc --config Release --target config_fuzzer
New-Item -ItemType Directory -Force build/fuzz-msvc/corpus
Copy-Item src/config/tests/*.json build/fuzz-msvc/corpus/
./build/fuzz-msvc/Release/config_fuzzer.exe -runs=10000 -max_len=4096 -seed=2026 build/fuzz-msvc/corpus
```

[LLVM libFuzzer documentation](https://llvm.org/docs/LibFuzzer.html) · [MSVC sanitizer options](https://learn.microsoft.com/en-us/cpp/build/reference/fsanitize?view=msvc-170)

## Reusing the simulator in C++

`Simulator::run()` starts with an empty pipeline and returns fresh statistics. Cache contents and predictor state persist across runs. Reset the workload to replay it. After a pipeline budget exception, call `Pipeline::flush()` to discard in-flight work and reset the workload before retrying.
