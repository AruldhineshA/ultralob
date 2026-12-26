# UltraLOB — Low-Latency Limit Order Book & Order Matching Engine

A production-structured **C++20 / C11 / Linux** financial trading engine implementing a **Price-Time Priority (FIFO) Limit Order Book**, **Order Matching Engine**, **zero-allocation Order Pool**, **lock-free SPSC multithreaded pipeline**, **C11 ABI wrapper**, automated **GoogleTest** suite, and **nanosecond latency benchmarks**.

> Built as a hands-on systems engineering project targeting low-latency financial infrastructure and backend roles.

## Current Status

- [x] **Phase 1 — Core Engine:** Fixed-point pricing (`int64_t`), `OrderPool` (zero hot-path heap allocation), Price-Time Priority `OrderBook` (O(1) cancel via hash map + intrusive doubly linked list), `MatchingEngine` (Limit, Market, Cancel, Modify, optional Self-Trade Prevention), pure C11 ABI (`c_api.h`), GoogleTest unit suite, and C11 integration test.
- [x] **Phase 2 — Concurrency & Performance:** Cache-line aligned (`alignas(64)`) lock-free `SpscRingBuffer` (acquire/release atomics), multithreaded `TradingPipeline` (Producer -> SPSC -> Matching Engine), synthetic random-walk order flow & CSV market data loader, `LatencyRecorder` (`p50`/`p95`/`p99`/`p99.9`), CLI demo, and benchmark harness.
- [ ] **Phase 3 (Planned):** Linux TCP order-entry server (`epoll` / `TCP_NODELAY`), minimal **FIX 4.4** parser/serializer (`35=D/F/8`, checksum & SeqNum), packet inspection via `tcpdump` / **Wireshark**.
- [ ] **Phase 4 (Planned):** CI pipeline (GitHub Actions / Jenkinsfile), Python FastAPI + WebSocket bridge, and live React/TypeScript order-book depth visualizer.

## Architecture

```text
[CSV Feed / Synthetic Generator / Producer Thread]
                       │
                       ▼  (OrderCommand — trivially copyable)
        ┌──────────────────────────────────────┐
        │   SpscRingBuffer<OrderCommand, 64K>  │  lock-free, alignas(64),
        │    head_ (producer) │ tail_ (cons.)  │  acquire/release atomics
        └──────────────────────────────────────┘
                       │
                       ▼
        ┌──────────────────────────────────────┐
        │  MatchingEngine (Single-Threaded)    │  deterministic, zero locks,
        │  Limit | Market | Cancel | Modify    │  maker-price execution, STP
        ├──────────────────────────────────────┤
        │  OrderBook                           │  Bids (desc) / Asks (asc)
        │   • Intrusive doubly linked FIFO     │  O(1) cancel/modify
        │   • OrderPool (pre-allocated)        │  O(1) acquire/release
        └──────────────────────────────────────┘
                       │
                       ├──► Trade Callback / ExecutionReport
                       ├──► L2 Depth Snapshot / CLI Visualizer
                       └──► C11 ABI (include/ultralob/c_api.h)
```

## Project Layout

```text
ultralob/
├── CMakeLists.txt
├── CMakePresets.json
├── .clang-format
├── include/ultralob/
│   ├── types.hpp              # Fixed-point Price, OrderNode, Trade, ExecutionReport
│   ├── order_pool.hpp         # Pre-allocated O(1) free-list pool
│   ├── order_book.hpp         # Price-Time Priority LOB + intrusive FIFO lists
│   ├── matching_engine.hpp    # Matching rules, modify semantics, STP
│   ├── spsc_ring_buffer.hpp   # Lock-free SPSC ring buffer (cache-line isolated)
│   ├── market_data.hpp        # Synthetic order flow & CSV replay loader
│   ├── latency_histogram.hpp  # p50/p95/p99/p99.9 recorder
│   ├── pipeline.hpp           # Multithreaded Producer → SPSC → Matching Engine
│   └── c_api.h                # Pure C11 ABI wrapper
├── src/                       # Implementations + CLI demo (main.cpp)
├── tests/                     # GoogleTest C++20 suite + pure C11 test (test_c_api.c)
├── benchmarks/                # Single-threaded vs. multithreaded benchmarks
├── scripts/run_linux_checks.sh
└── docs/
    ├── ARCHITECTURE.md        # Deep dive into data structures & memory ordering
    └── INTERVIEW_GUIDE.md     # Trade-offs and interview Q&A mapped to code
```

## Build & Run on Linux (or WSL2 Ubuntu)

### Prerequisites (Ubuntu / Debian / WSL)
```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build git gdb valgrind libgtest-dev
```

### Quick Start
```bash
# Run everything: Debug, Release, Tests, Benchmarks, ASan, TSan, Valgrind
chmod +x scripts/run_linux_checks.sh
./scripts/run_linux_checks.sh
```

### Manual Preset Commands
```bash
# Debug build + tests (with symbols for gdb / valgrind)
cmake --preset debug
cmake --build --preset debug -j
ctest --preset debug

# Run CLI demo
./build/debug/ultralob_cli

# Release build + benchmark
cmake --preset release
cmake --build --preset release -j
./build/release/benchmarks/ultralob_bench
```

## Debugging & Profiling Commands (Linux)

```bash
# gdb walkthrough
gdb ./build/debug/ultralob_cli
(gdb) break ultralob::MatchingEngine::match_incoming
(gdb) run
(gdb) print price
(gdb) backtrace

# Valgrind memory leak check
valgrind --leak-check=full --show-leak-kinds=all ./build/debug/ultralob_cli

# Valgrind Cachegrind (L1/LL cache miss analysis)
valgrind --tool=cachegrind ./build/release/benchmarks/ultralob_bench

# Linux perf stats (IPC, cache misses, branch misses)
perf stat -e cycles,instructions,cache-references,cache-misses,branches,branch-misses \
    ./build/release/benchmarks/ultralob_bench
```

## Measured Benchmark & Verification Results

Measured in **Ubuntu WSL2** (`GCC 13.3.0`, `Valgrind 3.22.0`, Release build, 250,000 synthetic commands / 183,578 trades / 4,732,705 volume):

| Check | Result |
| :--- | :--- |
| Debug Build (`-Werror`) + CTest | **15/15 passed** (0.59s) |
| Release Build (`-O3 -Werror`) + CTest | **15/15 passed** (0.79s) |
| AddressSanitizer + UBSan | **15/15 passed**, 0 errors |
| ThreadSanitizer (SPSC concurrency) | **15/15 passed**, 0 data races |
| Valgrind Memcheck (`test_c_api`) | **0 bytes leaked** (8 allocs / 8 frees, 0 errors) |
| Valgrind Memcheck (`ultralob_cli`) | **0 bytes leaked** (59,794 allocs / 59,794 frees, 0 errors) |

```text
Single-Threaded Matching Core (pure service latency, 250,000 commands):
  Throughput  : 7,714,800 ops/sec
  Latency min : 27 ns | p50 : 93 ns | p95 : 207 ns | p99 : 316 ns | p99.9 : 579 ns | max : 44,692 ns
  Mean        : 105.6 ns

Multithreaded SPSC Pipeline (saturated backpressure, 65,536-slot ring buffer):
  Throughput  : 7,336,195 ops/sec (identical 183,578 trades / 4,732,705 volume — deterministic)
  Sojourn p50 : 8.53 ms | p99 : 9.68 ms (reflects full 64K-slot queue wait time: 65,536 / 7.34M ≈ 8.9 ms)
```

> **Note on Queue Saturation:** Under an unpaced producer flooding the 65,536-slot ring buffer, end-to-end sojourn time measures queue depth wait (~8.5 ms), *not* engine service time (~93 ns median). An open-loop/paced latency benchmark can be added to measure unloaded inter-thread hop latency.

## Key Design Decisions & Trade-Offs

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/INTERVIEW_GUIDE.md](docs/INTERVIEW_GUIDE.md).
