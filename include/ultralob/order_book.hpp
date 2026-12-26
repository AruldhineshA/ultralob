#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

#include "ultralob/order_pool.hpp"
#include "ultralob/types.hpp"

namespace ultralob {

// Intrusive FIFO queue representing all resting orders at a single price level.
// push_back, pop_front, and erase(OrderNode*) are all strict O(1).
struct PriceLevel {
    OrderNode* head = nullptr;
    OrderNode* tail = nullptr;
    Quantity total_qty = 0;
    std::uint32_t order_count = 0;

    void push_back(OrderNode* node) noexcept {
        node->prev = tail;
        node->next = nullptr;
        if (tail != nullptr) {
            tail->next = node;
        } else {
            head = node;
        }
        tail = node;
        total_qty += node->remaining_qty;
        ++order_count;
    }

    void erase(OrderNode* node) noexcept {
        if (node->prev != nullptr) {
            node->prev->next = node->next;
        } else {
            head = node->next;
        }
        if (node->next != nullptr) {
            node->next->prev = node->prev;
        } else {
            tail = node->prev;
        }
        node->prev = nullptr;
        node->next = nullptr;
        total_qty -= node->remaining_qty;
        --order_count;
    }

    [[nodiscard]] bool empty() const noexcept { return head == nullptr; }
};

// Price-Time Priority (FIFO) Limit Order Book.
// - Bids are sorted descending (highest price = best bid).
// - Asks are sorted ascending  (lowest price  = best ask).
// - Order lookup & cancel are O(1) average via pre-reserved hash map + intrusive list pointers.
// - Zero dynamic OrderNode allocation on the hot path via OrderPool.
//
// Design trade-off documented for interviews:
//   std::map gives deterministic arbitrary price range with clean O(log P) level insertion.
//   For ultra-tight tick-bounded instruments, replacing std::map with a flat ring/ladder
//   array eliminates pointer chasing and improves L1 cache locality.
class OrderBook {
public:
    using BidMap = std::map<Price, PriceLevel, std::greater<Price>>;
    using AskMap = std::map<Price, PriceLevel, std::less<Price>>;

    explicit OrderBook(std::size_t max_orders = 100'000);

    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;

    // Adds a resting limit order to the back of its price level (FIFO).
    // Returns RejectReason::None on success.
    [[nodiscard]] RejectReason add_resting_order(OrderId id, Side side, Price price,
                                                 Quantity quantity, std::uint64_t user_id,
                                                 TimestampNs timestamp_ns);

    // Removes an active order in O(1) average time.
    [[nodiscard]] bool cancel_order(OrderId id) noexcept;

    // Reduces a resting order's quantity in-place WITHOUT losing time priority.
    // Returns false if order does not exist or new_remaining >= current remaining.
    [[nodiscard]] bool reduce_order_qty(OrderId id, Quantity new_remaining) noexcept;

    // Finds an active order by ID in O(1) average time.
    [[nodiscard]] OrderNode* find_order(OrderId id) const noexcept;

    // Top-of-book accessors: O(1).
    [[nodiscard]] std::optional<Price> best_bid() const noexcept;
    [[nodiscard]] std::optional<Price> best_ask() const noexcept;
    [[nodiscard]] std::optional<Price> spread() const noexcept;

    // Best resting order pointer (nullptr if side empty).
    [[nodiscard]] OrderNode* best_bid_order() noexcept;
    [[nodiscard]] OrderNode* best_ask_order() noexcept;

    // Reduces the front order at the top of the opposite book by fill_qty.
    // Removes and recycles the node automatically when remaining_qty reaches 0.
    void consume_front(Side side, Quantity fill_qty) noexcept;

    // Removes a specific node (e.g., for Self-Trade Prevention cancel-resting).
    void remove_node(OrderNode* node) noexcept;

    // L2 aggregated market depth snapshot (top N price levels per side).
    [[nodiscard]] std::vector<LevelSnapshot> bid_depth(std::size_t levels) const;
    [[nodiscard]] std::vector<LevelSnapshot> ask_depth(std::size_t levels) const;

    // Stats / invariants
    [[nodiscard]] std::size_t order_count() const noexcept { return order_index_.size(); }
    [[nodiscard]] std::size_t bid_level_count() const noexcept { return bids_.size(); }
    [[nodiscard]] std::size_t ask_level_count() const noexcept { return asks_.size(); }
    [[nodiscard]] std::size_t pool_capacity() const noexcept { return pool_.capacity(); }
    [[nodiscard]] bool has_order(OrderId id) const noexcept {
        return order_index_.find(id) != order_index_.end();
    }

    void clear();

private:
    OrderPool pool_;
    BidMap bids_;
    AskMap asks_;
    std::unordered_map<OrderId, OrderNode*> order_index_;
};

}  // namespace ultralob
