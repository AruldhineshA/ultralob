# UltraLOB Architecture Deep Dive

This document explains *why* each component in UltraLOB is built the way it is, so you can trace every concept directly in code and explain trade-offs clearly in interviews.

## 1. Fixed-Point Pricing (`types.hpp`)
- **Choice:** `using Price = std::int64_t;` scaled by `kPriceScale = 10000` (`$100.2500` → `1002500`).
- **Why not `double`?** Binary floating-point cannot represent decimal prices like `0.10` or `100.05` exactly, causing equality comparison failures inside order-book price maps and rounding bugs in P&L.
- **Interview trade-off:** Fixed-point integer arithmetic is exact, deterministic, and faster on integer ALU pipelines than floating point.

## 2. Zero Hot-Path Heap Allocation (`order_pool.hpp`)
- **Choice:** Pre-allocated contiguous `std::vector<OrderNode>` with an intrusive index-based free-list (`free_head_`).
- **Why?** `malloc()`/`new()` acquires allocator locks, fragments memory, and causes unpredictable `p99.9` tail-latency spikes.
- **Complexity:** `acquire()` and `release()` are both strict **O(1)** pointer/index swaps.
- **Bonus:** Contiguous storage improves CPU spatial locality vs. scattered heap nodes.

## 3. Price-Time Priority Limit Order Book (`order_book.hpp`)
- **Bids:** `std::map<Price, PriceLevel, std::greater<Price>>` (highest bid at `begin()`).
- **Asks:** `std::map<Price, PriceLevel, std::less<Price>>` (lowest ask at `begin()`).
- **Within each `PriceLevel`:** Intrusive doubly linked list (`head`, `tail`, `total_qty`, `order_count`).
  - `push_back()` → **O(1)**
  - `pop_front()` / `erase(OrderNode*)` → **O(1)**
- **Cancel lookup:** Pre-reserved `std::unordered_map<OrderId, OrderNode*>` → **O(1) average**.
- **Trade-off to mention in interviews:**
  - `std::map` is a red-black tree with pointer chasing (**O(log P)** level insert). It handles arbitrary price ranges cleanly.
  - For tick-bounded instruments (e.g., equities within ±20% of yesterday's close), a **flat direct-indexed price array** or sorted contiguous vector eliminates tree node allocations and improves L1 cache hit rate.
  - Similarly, `std::unordered_map` uses bucket chaining; replacing it with an **open-addressing flat hash map** (or direct array indexed by monotonic order ID) further cuts cache misses.

## 4. Matching Engine Semantics (`matching_engine.cpp`)
- **Maker-price execution:** Incoming Buy Limit @ `100.50` crossing resting Ask @ `100.25` executes at `100.25` (the resting maker's price — price improvement for the taker).
- **Market orders:** Sweep resting liquidity immediately; any unfilled remainder is canceled (IOC behavior) because market orders never rest in the book.
- **Modify/Replace rules (standard exchange semantics):**
  - Same price + strictly smaller quantity → **in-place reduction**, **preserves FIFO time priority**.
  - Price change OR quantity increase → **cancel and re-insert**, **loses FIFO time priority** (and matches immediately if the new price crosses the spread).
- **Self-Trade Prevention (`StpPolicy::CancelResting`):** Prevents wash trades when `maker.user_id == taker.user_id` by canceling the resting order.

## 5. Lock-Free SPSC Ring Buffer (`spsc_ring_buffer.hpp`)
- **Why single-threaded matching core + SPSC queue instead of mutexes around the OrderBook?**
  - Locking the order book on every order causes contention, cache-line bouncing, OS context switches, and non-deterministic replay.
  - Separating **ingestion/parsing** (Producer thread) from **matching** (Consumer thread) via a bounded lock-free queue keeps the matching engine deterministic and lock-free.
- **False sharing prevention:** `head_` + `cached_tail_` sit on one 64-byte cache line; `tail_` + `cached_head_` sit on a separate 64-byte cache line (`alignas(64)`).
- **Memory ordering:**
  - Owner loads its own index with `memory_order_relaxed` (only it writes that index).
  - Cross-thread reads use `memory_order_acquire`; cross-thread publishes use `memory_order_release`.
  - Guarantees the `OrderCommand` slot write happens-before `head_` becomes visible to the consumer, without expensive `seq_cst` full fences.
- **Power-of-two capacity:** `(head + 1) & (Capacity - 1)` compiles to a single bitwise AND instead of integer division.

## 6. Pure C11 ABI (`c_api.h` / `c_api.cpp`)
- Uses an **opaque pointer** (`typedef struct ultralob_engine ultralob_engine_t;`) and `extern "C"` linkage.
- **Why?** Allows pure C applications (`tests/test_c_api.c`), legacy trading infrastructure, or Python (`ctypes`/`cffi` — great for Phase 4!) to embed the C++20 engine with zero C++ name-mangling or exception leakage across the ABI boundary.
