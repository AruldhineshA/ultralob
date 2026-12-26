#pragma once

#include <cstdint>
#include <string_view>

namespace ultralob {

// Fixed-point price representation (e.g., 1002500 == 100.2500 with PRICE_SCALE = 10000).
// Trading systems NEVER use float/double for prices due to IEEE-754 rounding errors.
using Price = std::int64_t;
using Quantity = std::uint32_t;
using OrderId = std::uint64_t;
using TradeId = std::uint64_t;
using TimestampNs = std::uint64_t;
using SymbolId = std::uint32_t;

inline constexpr Price kPriceScale = 10000;
inline constexpr Price kInvalidPrice = 0;
inline constexpr OrderId kInvalidOrderId = 0;

[[nodiscard]] constexpr Price to_fixed_price(std::int64_t whole, std::int64_t frac_4dp) noexcept {
    return (whole >= 0) ? (whole * kPriceScale + frac_4dp) : (whole * kPriceScale - frac_4dp);
}

enum class Side : std::uint8_t {
    Buy = 0,
    Sell = 1,
};

[[nodiscard]] constexpr std::string_view to_string(Side s) noexcept {
    return (s == Side::Buy) ? "BUY" : "SELL";
}

enum class OrderType : std::uint8_t {
    Limit = 0,
    Market = 1,
};

[[nodiscard]] constexpr std::string_view to_string(OrderType t) noexcept {
    return (t == OrderType::Limit) ? "LIMIT" : "MARKET";
}

enum class CommandType : std::uint8_t {
    NewOrder = 0,
    CancelOrder = 1,
    ModifyOrder = 2,
};

enum class ExecStatus : std::uint8_t {
    Accepted = 0,
    PartiallyFilled = 1,
    Filled = 2,
    Canceled = 3,
    Modified = 4,
    Rejected = 5,
};

[[nodiscard]] constexpr std::string_view to_string(ExecStatus st) noexcept {
    switch (st) {
        case ExecStatus::Accepted:        return "ACCEPTED";
        case ExecStatus::PartiallyFilled: return "PARTIALLY_FILLED";
        case ExecStatus::Filled:          return "FILLED";
        case ExecStatus::Canceled:        return "CANCELED";
        case ExecStatus::Modified:        return "MODIFIED";
        case ExecStatus::Rejected:        return "REJECTED";
    }
    return "UNKNOWN";
}

enum class RejectReason : std::uint8_t {
    None = 0,
    InvalidOrderId = 1,
    InvalidQuantity = 2,
    InvalidPrice = 3,
    DuplicateOrderId = 4,
    OrderNotFound = 5,
    PoolExhausted = 6,
    NoLiquidity = 7,
    SelfTradePrevented = 8,
};

// Command sent from ingestion threads into the matching engine via SPSC ring buffer.
// Kept trivially copyable and compact for cache efficiency.
struct OrderCommand {
    CommandType type = CommandType::NewOrder;
    Side side = Side::Buy;
    OrderType order_type = OrderType::Limit;
    std::uint8_t reserved = 0;
    OrderId order_id = kInvalidOrderId;
    Price price = kInvalidPrice;
    Quantity quantity = 0;
    std::uint64_t user_id = 0;        // Used for optional Self-Trade Prevention (STP)
    TimestampNs ingress_ts_ns = 0;    // Timestamp captured at ingestion for latency measurement
};

struct Trade {
    TradeId trade_id = 0;
    OrderId maker_order_id = kInvalidOrderId;
    OrderId taker_order_id = kInvalidOrderId;
    Price price = kInvalidPrice;      // Execution price is always the resting (maker) price
    Quantity quantity = 0;
    Side taker_side = Side::Buy;
    TimestampNs timestamp_ns = 0;
};

struct ExecutionReport {
    OrderId order_id = kInvalidOrderId;
    ExecStatus status = ExecStatus::Accepted;
    RejectReason reject_reason = RejectReason::None;
    Quantity filled_qty = 0;
    Quantity remaining_qty = 0;
    Price last_price = kInvalidPrice;
    std::uint32_t trade_count = 0;
};

// Intrusive doubly-linked list node stored inside OrderPool.
// Zero per-order heap allocation on the hot path.
struct OrderNode {
    OrderId id = kInvalidOrderId;
    Price price = kInvalidPrice;
    Quantity quantity = 0;
    Quantity remaining_qty = 0;
    std::uint64_t user_id = 0;
    TimestampNs timestamp_ns = 0;
    Side side = Side::Buy;
    bool active = false;

    // Intrusive list links for the enclosing PriceLevel
    OrderNode* prev = nullptr;
    OrderNode* next = nullptr;

    // Intrusive free-list link when node is unused inside OrderPool
    std::uint32_t next_free = 0;
};

struct LevelSnapshot {
    Price price = kInvalidPrice;
    Quantity total_qty = 0;
    std::uint32_t order_count = 0;
};

}  // namespace ultralob
