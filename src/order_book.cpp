#include "ultralob/order_book.hpp"

#include <algorithm>

namespace ultralob {

OrderBook::OrderBook(std::size_t max_orders) : pool_(max_orders) {
    // Pre-reserve buckets so the hash map never rehashes during active trading.
    order_index_.reserve(max_orders);
}

RejectReason OrderBook::add_resting_order(OrderId id, Side side, Price price, Quantity quantity,
                                          std::uint64_t user_id, TimestampNs timestamp_ns) {
    if (id == kInvalidOrderId) {
        return RejectReason::InvalidOrderId;
    }
    if (quantity == 0) {
        return RejectReason::InvalidQuantity;
    }
    if (price <= 0) {
        return RejectReason::InvalidPrice;
    }
    if (has_order(id)) {
        return RejectReason::DuplicateOrderId;
    }

    OrderNode* node = pool_.acquire();
    if (node == nullptr) {
        return RejectReason::PoolExhausted;
    }

    node->id = id;
    node->side = side;
    node->price = price;
    node->quantity = quantity;
    node->remaining_qty = quantity;
    node->user_id = user_id;
    node->timestamp_ns = timestamp_ns;

    if (side == Side::Buy) {
        bids_[price].push_back(node);
    } else {
        asks_[price].push_back(node);
    }

    order_index_.emplace(id, node);
    return RejectReason::None;
}

bool OrderBook::cancel_order(OrderId id) noexcept {
    const auto it = order_index_.find(id);
    if (it == order_index_.end()) {
        return false;
    }
    OrderNode* node = it->second;
    remove_node(node);
    return true;
}

bool OrderBook::reduce_order_qty(OrderId id, Quantity new_remaining) noexcept {
    const auto it = order_index_.find(id);
    if (it == order_index_.end()) {
        return false;
    }
    OrderNode* node = it->second;
    if (new_remaining == 0 || new_remaining >= node->remaining_qty) {
        return false;
    }

    const Quantity delta = node->remaining_qty - new_remaining;
    node->remaining_qty = new_remaining;
    node->quantity = new_remaining;

    if (node->side == Side::Buy) {
        auto level_it = bids_.find(node->price);
        if (level_it != bids_.end()) {
            level_it->second.total_qty -= delta;
        }
    } else {
        auto level_it = asks_.find(node->price);
        if (level_it != asks_.end()) {
            level_it->second.total_qty -= delta;
        }
    }
    return true;
}

OrderNode* OrderBook::find_order(OrderId id) const noexcept {
    const auto it = order_index_.find(id);
    return (it == order_index_.end()) ? nullptr : it->second;
}

std::optional<Price> OrderBook::best_bid() const noexcept {
    if (bids_.empty()) {
        return std::nullopt;
    }
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::best_ask() const noexcept {
    if (asks_.empty()) {
        return std::nullopt;
    }
    return asks_.begin()->first;
}

std::optional<Price> OrderBook::spread() const noexcept {
    if (bids_.empty() || asks_.empty()) {
        return std::nullopt;
    }
    return asks_.begin()->first - bids_.begin()->first;
}

OrderNode* OrderBook::best_bid_order() noexcept {
    if (bids_.empty()) {
        return nullptr;
    }
    return bids_.begin()->second.head;
}

OrderNode* OrderBook::best_ask_order() noexcept {
    if (asks_.empty()) {
        return nullptr;
    }
    return asks_.begin()->second.head;
}

void OrderBook::consume_front(Side side, Quantity fill_qty) noexcept {
    if (side == Side::Buy) {
        if (bids_.empty()) {
            return;
        }
        auto level_it = bids_.begin();
        OrderNode* front = level_it->second.head;
        if (front == nullptr) {
            return;
        }
        const Quantity actual = std::min(fill_qty, front->remaining_qty);
        front->remaining_qty -= actual;
        level_it->second.total_qty -= actual;

        if (front->remaining_qty == 0) {
            level_it->second.erase(front);
            if (level_it->second.empty()) {
                bids_.erase(level_it);
            }
            order_index_.erase(front->id);
            pool_.release(front);
        }
    } else {
        if (asks_.empty()) {
            return;
        }
        auto level_it = asks_.begin();
        OrderNode* front = level_it->second.head;
        if (front == nullptr) {
            return;
        }
        const Quantity actual = std::min(fill_qty, front->remaining_qty);
        front->remaining_qty -= actual;
        level_it->second.total_qty -= actual;

        if (front->remaining_qty == 0) {
            level_it->second.erase(front);
            if (level_it->second.empty()) {
                asks_.erase(level_it);
            }
            order_index_.erase(front->id);
            pool_.release(front);
        }
    }
}

void OrderBook::remove_node(OrderNode* node) noexcept {
    if (node == nullptr) {
        return;
    }
    const OrderId id = node->id;
    order_index_.erase(id);

    if (node->side == Side::Buy) {
        auto level_it = bids_.find(node->price);
        if (level_it != bids_.end()) {
            level_it->second.erase(node);
            if (level_it->second.empty()) {
                bids_.erase(level_it);
            }
        }
    } else {
        auto level_it = asks_.find(node->price);
        if (level_it != asks_.end()) {
            level_it->second.erase(node);
            if (level_it->second.empty()) {
                asks_.erase(level_it);
            }
        }
    }
    pool_.release(node);
}

std::vector<LevelSnapshot> OrderBook::bid_depth(std::size_t levels) const {
    std::vector<LevelSnapshot> snapshot;
    snapshot.reserve(std::min(levels, bids_.size()));
    std::size_t count = 0;
    for (const auto& [price, level] : bids_) {
        if (count++ >= levels) {
            break;
        }
        snapshot.push_back(LevelSnapshot{price, level.total_qty, level.order_count});
    }
    return snapshot;
}

std::vector<LevelSnapshot> OrderBook::ask_depth(std::size_t levels) const {
    std::vector<LevelSnapshot> snapshot;
    snapshot.reserve(std::min(levels, asks_.size()));
    std::size_t count = 0;
    for (const auto& [price, level] : asks_) {
        if (count++ >= levels) {
            break;
        }
        snapshot.push_back(LevelSnapshot{price, level.total_qty, level.order_count});
    }
    return snapshot;
}

void OrderBook::clear() {
    for (auto& [id, node] : order_index_) {
        (void)id;
        pool_.release(node);
    }
    order_index_.clear();
    bids_.clear();
    asks_.clear();
}

}  // namespace ultralob
