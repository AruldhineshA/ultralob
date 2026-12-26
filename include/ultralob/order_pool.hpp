#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "ultralob/types.hpp"

namespace ultralob {

// Fixed-capacity pre-allocated pool of OrderNode objects.
// Eliminates malloc()/new() and free()/delete() latency spikes on the matching hot path.
// Allocation and deallocation are both O(1) using an intrusive index-based free-list.
class OrderPool {
public:
    static constexpr std::uint32_t kNullIndex = std::numeric_limits<std::uint32_t>::max();

    explicit OrderPool(std::size_t capacity)
        : nodes_(capacity),
          capacity_(capacity),
          free_head_(capacity == 0 ? kNullIndex : 0),
          in_use_(0) {
        for (std::size_t i = 0; i < capacity; ++i) {
            nodes_[i].next_free = (i + 1 < capacity)
                ? static_cast<std::uint32_t>(i + 1)
                : kNullIndex;
        }
    }

    OrderPool(const OrderPool&) = delete;
    OrderPool& operator=(const OrderPool&) = delete;
    OrderPool(OrderPool&&) noexcept = default;
    OrderPool& operator=(OrderPool&&) noexcept = default;

    [[nodiscard]] OrderNode* acquire() noexcept {
        if (free_head_ == kNullIndex) {
            return nullptr;
        }
        const std::uint32_t idx = free_head_;
        OrderNode* node = &nodes_[idx];
        free_head_ = node->next_free;
        node->prev = nullptr;
        node->next = nullptr;
        node->active = true;
        ++in_use_;
        return node;
    }

    void release(OrderNode* node) noexcept {
        if (node == nullptr) {
            return;
        }
        const std::ptrdiff_t offset = node - nodes_.data();
        const auto idx = static_cast<std::uint32_t>(offset);
        node->active = false;
        node->id = kInvalidOrderId;
        node->prev = nullptr;
        node->next = nullptr;
        node->next_free = free_head_;
        free_head_ = idx;
        --in_use_;
    }

    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] std::size_t in_use() const noexcept { return in_use_; }
    [[nodiscard]] std::size_t available() const noexcept { return capacity_ - in_use_; }

private:
    std::vector<OrderNode> nodes_;
    std::size_t capacity_;
    std::uint32_t free_head_;
    std::size_t in_use_;
};

}  // namespace ultralob
