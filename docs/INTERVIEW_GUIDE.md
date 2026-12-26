# UltraLOB Interview Defense Guide

Practice answering each question aloud **while looking at the matching source file**.

### 1. *Why did you use `int64_t` instead of `double` for prices?*
> Floating point (IEEE 754) cannot represent base-10 decimals like `0.10` or `100.05` accurately, which breaks price-level equality checks and causes rounding errors. In `types.hpp`, `Price` is a fixed-point `int64_t` scaled by `10,000` (4 decimal places), giving exact comparisons and integer-ALU speed.

### 2. *What is the time complexity of Add, Cancel, Modify, and Match?*
- **Top-of-book read (`best_bid` / `best_ask`):** O(1) (`begin()` of `std::map` is cached in libstdc++).
- **Add resting limit order:** O(log P) where *P* is active price levels (usually tiny, tens to hundreds) + O(1) intrusive list append + O(1) avg hash map insert + O(1) pool acquire.
- **Cancel order:** O(1) average (`unordered_map` lookup + intrusive doubly linked list unlink + pool release). O(log P) only if removing the last order at a price level.
- **Modify down (same price):** O(1) in-place, keeps FIFO time priority.
- **Modify price / size up:** Cancel + re-insert (loses FIFO time priority).

### 3. *Why use an intrusive doubly linked list instead of `std::list`?*
> `std::list` performs a separate heap allocation for every node wrapper (`prev`, `next`, `T`). An intrusive list embeds `prev`/`next` directly inside `OrderNode`, which lives inside the contiguous `OrderPool`. That eliminates heap fragmentation, keeps pointers inside the same cache line as order metadata, and makes erasing from the middle of a price level strict O(1) given the `OrderNode*`.

### 4. *How does your lock-free SPSC queue prevent data races and false sharing?*
- **Data race freedom:** Only the producer writes `buffer_[head]` and `head_`; only the consumer reads `buffer_[tail]` and writes `tail_`. Publishing `head_` with `memory_order_release` and reading it with `memory_order_acquire` establishes a happens-before edge, verified under **ThreadSanitizer (`--preset tsan`)**.
- **False sharing:** If `head_` and `tail_` shared a 64-byte cache line, every write on Core A would invalidate Core B's copy (cache-line ping-pong). `alignas(64)` places producer-owned fields and consumer-owned fields on separate cache lines.
- **Shadow indices (`cached_head_`, `cached_tail_`):** Avoid unnecessary cross-core atomic loads until the queue appears full or empty.

### 5. *Why measure `p99` / `p99.9` instead of average latency?*
> In trading systems, averages hide catastrophic outliers caused by GC pauses, OS scheduling, allocator locks, or page faults. If 99% of orders take 200 ns and 1% take 200 µs, the average still looks fine while you lose every competitive fill during market spikes. That's why `latency_histogram.hpp` tracks `p50`, `p95`, `p99`, `p99.9`, and `max`.

### 6. *What would you optimize next to cut latency further?*
1. Replace `std::map` with a flat direct-indexed price ladder for tick-bounded instruments (removes pointer chasing).
2. Replace `std::unordered_map` with an open-addressing flat hash map (or direct vector indexed by sequential `OrderId`).
3. Pin producer and consumer threads to isolated CPU cores (`pthread_setaffinity_np`) with busy-spinning instead of `std::this_thread::yield()` to avoid kernel scheduler jitter.
4. Use `rdtsc` / calibrated `CLOCK_MONOTONIC_RAW` instead of `steady_clock` for lower measurement overhead.
5. Pre-touch memory pages (`mlockall`) to avoid minor page faults on the hot path.
6. Replace CSV ingestion with Phase 3 TCP (`epoll` + `TCP_NODELAY`) and minimal FIX 4.4 parsing.

### 7. *Why provide a C11 wrapper (`c_api.h`) around a C++20 engine?*
> Real financial infrastructures mix C, C++, Java, and Python. An opaque-handle `extern "C"` ABI hides C++ name mangling, templates, and exceptions so pure C systems (`tests/test_c_api.c`) or Python `ctypes`/`cffi` analytics tools can safely embed the matching engine.
