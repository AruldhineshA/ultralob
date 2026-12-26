#pragma once

#include <atomic>
#include <cstddef>
#include <new>
#include <type_traits>
#include <vector>

namespace ultralob {

// 64-byte cache-line size used on x86-64/ARM64 servers to prevent false sharing.
// Fixed constant avoids GCC's ABI-dependent -Winterference-size warning under -Werror.
inline constexpr std::size_t kCacheLineSize = 64;

// Lock-free Single-Producer Single-Consumer (SPSC) bounded ring buffer.
//
// Why this is fast:
// 1. No mutexes, no condition variables, no kernel syscalls on the hot path.
// 2. head_ and tail_ sit on separate cache lines (alignas(64)) to prevent false sharing.
// 3. Each thread caches the opposite index locally, avoiding cross-core atomic reads
//    except when the queue appears full or empty.
// 4. Strict acquire/release ordering guarantees payload visibility between producer
//    and consumer without the cost of sequentially consistent (seq_cst) barriers.
//
// Capacity must be a power of two so modulo wraps compile to a single bitwise AND.
template <typename T, std::size_t Capacity>
class SpscRingBuffer {
    static_assert(Capacity >= 2, "SpscRingBuffer capacity must be >= 2");
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "SpscRingBuffer capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>,
                  "SpscRingBuffer element type must be trivially copyable");

public:
    SpscRingBuffer() : buffer_(Capacity) {}

    SpscRingBuffer(const SpscRingBuffer&) = delete;
    SpscRingBuffer& operator=(const SpscRingBuffer&) = delete;

    // Called ONLY by the producer thread. Returns false if full.
    [[nodiscard]] bool try_push(const T& item) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t next_head = (head + 1) & kMask;

        if (next_head == cached_tail_) {
            // Refresh consumer progress with acquire to observe freed slot.
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (next_head == cached_tail_) {
                return false;  // Queue is genuinely full
            }
        }

        buffer_[head] = item;
        // Release ensures the slot write is visible BEFORE head_ advances.
        head_.store(next_head, std::memory_order_release);
        return true;
    }

    // Called ONLY by the consumer thread. Returns false if empty.
    [[nodiscard]] bool try_pop(T& out) noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);

        if (tail == cached_head_) {
            // Refresh producer progress with acquire to observe newly written item.
            cached_head_ = head_.load(std::memory_order_acquire);
            if (tail == cached_head_) {
                return false;  // Queue is genuinely empty
            }
        }

        out = buffer_[tail];
        // Release ensures slot read completes BEFORE tail_ advances for producer reuse.
        tail_.store((tail + 1) & kMask, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool empty() const noexcept {
        return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
    }

    [[nodiscard]] static constexpr std::size_t usable_capacity() noexcept {
        return Capacity - 1;  // One sentinel slot differentiates full from empty
    }

    [[nodiscard]] std::size_t size_approx() const noexcept {
        const std::size_t h = head_.load(std::memory_order_acquire);
        const std::size_t t = tail_.load(std::memory_order_acquire);
        return (h - t) & kMask;
    }

private:
    static constexpr std::size_t kMask = Capacity - 1;

    std::vector<T> buffer_;

    // Producer-owned cache line
    alignas(kCacheLineSize) std::atomic<std::size_t> head_{0};
    std::size_t cached_tail_ = 0;

    // Consumer-owned cache line
    alignas(kCacheLineSize) std::atomic<std::size_t> tail_{0};
    std::size_t cached_head_ = 0;
};

}  // namespace ultralob
