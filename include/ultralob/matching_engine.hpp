#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "ultralob/order_book.hpp"
#include "ultralob/types.hpp"

namespace ultralob {

enum class StpPolicy : std::uint8_t {
    None = 0,
    CancelResting = 1,   // Cancel the resting order if maker user_id == taker user_id
};

struct MatchingEngineConfig {
    std::size_t max_orders = 100'000;
    StpPolicy stp_policy = StpPolicy::None;
    bool record_trades = true;
};

// Single-threaded deterministic Order Matching Engine enforcing Price-Time Priority (FIFO).
// Keeping the matching core single-threaded avoids locks on the hot path and guarantees
// strict reproducibility when replaying market data or order logs.
class MatchingEngine {
public:
    using TradeCallback = std::function<void(const Trade&)>;

    explicit MatchingEngine(MatchingEngineConfig config = {});

    void set_trade_callback(TradeCallback cb) { trade_callback_ = std::move(cb); }

    // Unified entry point for commands arriving from CLI, tests, or SPSC ring buffer.
    ExecutionReport process(const OrderCommand& cmd);

    ExecutionReport submit_order(OrderId id, Side side, OrderType type, Price price,
                                 Quantity quantity, std::uint64_t user_id = 0,
                                 TimestampNs timestamp_ns = 0);

    ExecutionReport cancel_order(OrderId id);

    // Exchange-standard modify semantics:
    // - Same price & strictly lower remaining quantity => preserves FIFO time priority.
    // - Price change OR quantity increase => cancel and re-insert at back of queue (loses priority).
    ExecutionReport modify_order(OrderId id, Price new_price, Quantity new_quantity,
                                 TimestampNs timestamp_ns = 0);

    [[nodiscard]] const OrderBook& book() const noexcept { return book_; }
    [[nodiscard]] OrderBook& book() noexcept { return book_; }
    [[nodiscard]] const std::vector<Trade>& trades() const noexcept { return trades_; }
    [[nodiscard]] std::uint64_t total_trades() const noexcept { return total_trades_; }
    [[nodiscard]] std::uint64_t total_volume() const noexcept { return total_volume_; }
    [[nodiscard]] std::uint64_t total_commands() const noexcept { return total_commands_; }

    void reset();

private:
    ExecutionReport match_incoming(OrderId id, Side side, OrderType type, Price price,
                                   Quantity quantity, std::uint64_t user_id,
                                   TimestampNs timestamp_ns);

    void emit_trade(OrderId maker_id, OrderId taker_id, Price exec_price,
                    Quantity exec_qty, Side taker_side, TimestampNs timestamp_ns);

    MatchingEngineConfig config_;
    OrderBook book_;
    std::vector<Trade> trades_;
    TradeCallback trade_callback_;
    TradeId next_trade_id_ = 1;
    std::uint64_t total_trades_ = 0;
    std::uint64_t total_volume_ = 0;
    std::uint64_t total_commands_ = 0;
};

}  // namespace ultralob
