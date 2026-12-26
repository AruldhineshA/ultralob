#include "ultralob/matching_engine.hpp"

#include <algorithm>

namespace ultralob {

MatchingEngine::MatchingEngine(MatchingEngineConfig config)
    : config_(config), book_(config.max_orders) {
    if (config_.record_trades) {
        trades_.reserve(config_.max_orders);
    }
}

ExecutionReport MatchingEngine::process(const OrderCommand& cmd) {
    switch (cmd.type) {
        case CommandType::NewOrder:
            return submit_order(cmd.order_id, cmd.side, cmd.order_type, cmd.price, cmd.quantity,
                                cmd.user_id, cmd.ingress_ts_ns);
        case CommandType::CancelOrder:
            return cancel_order(cmd.order_id);
        case CommandType::ModifyOrder:
            return modify_order(cmd.order_id, cmd.price, cmd.quantity, cmd.ingress_ts_ns);
    }
    ExecutionReport reject{};
    reject.order_id = cmd.order_id;
    reject.status = ExecStatus::Rejected;
    reject.reject_reason = RejectReason::InvalidOrderId;
    return reject;
}

ExecutionReport MatchingEngine::submit_order(OrderId id, Side side, OrderType type, Price price,
                                             Quantity quantity, std::uint64_t user_id,
                                             TimestampNs timestamp_ns) {
    ++total_commands_;

    ExecutionReport report{};
    report.order_id = id;
    report.remaining_qty = quantity;

    if (id == kInvalidOrderId) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::InvalidOrderId;
        return report;
    }
    if (quantity == 0) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::InvalidQuantity;
        return report;
    }
    if (type == OrderType::Limit && price <= 0) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::InvalidPrice;
        return report;
    }
    if (book_.has_order(id)) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::DuplicateOrderId;
        return report;
    }

    return match_incoming(id, side, type, price, quantity, user_id, timestamp_ns);
}

ExecutionReport MatchingEngine::match_incoming(OrderId id, Side side, OrderType type, Price price,
                                               Quantity quantity, std::uint64_t user_id,
                                               TimestampNs timestamp_ns) {
    ExecutionReport report{};
    report.order_id = id;

    Quantity remaining = quantity;
    const Side opposite_side = (side == Side::Buy) ? Side::Sell : Side::Buy;

    while (remaining > 0) {
        OrderNode* resting =
            (side == Side::Buy) ? book_.best_ask_order() : book_.best_bid_order();
        if (resting == nullptr) {
            break;
        }

        // Price check for limit orders (market orders match any resting price).
        if (type == OrderType::Limit) {
            const bool crosses =
                (side == Side::Buy) ? (price >= resting->price) : (price <= resting->price);
            if (!crosses) {
                break;
            }
        }

        // Optional Self-Trade Prevention (STP): cancel resting order if same participant.
        if (config_.stp_policy == StpPolicy::CancelResting && user_id != 0 &&
            resting->user_id == user_id) {
            book_.remove_node(resting);
            continue;
        }

        const Quantity exec_qty = std::min(remaining, resting->remaining_qty);
        const Price exec_price = resting->price;  // Maker price wins
        const OrderId maker_id = resting->id;

        book_.consume_front(opposite_side, exec_qty);
        remaining -= exec_qty;

        report.filled_qty += exec_qty;
        report.last_price = exec_price;
        ++report.trade_count;

        emit_trade(maker_id, id, exec_price, exec_qty, side, timestamp_ns);
    }

    report.remaining_qty = remaining;

    if (remaining == 0) {
        report.status = ExecStatus::Filled;
        return report;
    }

    if (type == OrderType::Market) {
        // Unfilled portion of a Market order is canceled (IOC behavior; never rests).
        if (report.filled_qty == 0) {
            report.status = ExecStatus::Rejected;
            report.reject_reason = RejectReason::NoLiquidity;
        } else {
            report.status = ExecStatus::Canceled;
        }
        return report;
    }

    // Rest unfilled Limit order remainder in the book at its limit price.
    const RejectReason reason =
        book_.add_resting_order(id, side, price, remaining, user_id, timestamp_ns);
    if (reason != RejectReason::None) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = reason;
        return report;
    }

    report.status =
        (report.filled_qty > 0) ? ExecStatus::PartiallyFilled : ExecStatus::Accepted;
    return report;
}

ExecutionReport MatchingEngine::cancel_order(OrderId id) {
    ++total_commands_;

    ExecutionReport report{};
    report.order_id = id;

    if (!book_.cancel_order(id)) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::OrderNotFound;
        return report;
    }

    report.status = ExecStatus::Canceled;
    return report;
}

ExecutionReport MatchingEngine::modify_order(OrderId id, Price new_price, Quantity new_quantity,
                                             TimestampNs timestamp_ns) {
    ++total_commands_;

    ExecutionReport report{};
    report.order_id = id;

    if (new_quantity == 0) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::InvalidQuantity;
        return report;
    }
    if (new_price <= 0) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::InvalidPrice;
        return report;
    }

    OrderNode* existing = book_.find_order(id);
    if (existing == nullptr) {
        report.status = ExecStatus::Rejected;
        report.reject_reason = RejectReason::OrderNotFound;
        return report;
    }

    // Same price & size reduction: preserve FIFO time priority in-place.
    if (new_price == existing->price && new_quantity < existing->remaining_qty) {
        if (book_.reduce_order_qty(id, new_quantity)) {
            report.status = ExecStatus::Modified;
            report.remaining_qty = new_quantity;
            report.last_price = new_price;
            return report;
        }
    }

    // No-op modify at same price & quantity keeps order unchanged.
    if (new_price == existing->price && new_quantity == existing->remaining_qty) {
        report.status = ExecStatus::Modified;
        report.remaining_qty = new_quantity;
        report.last_price = new_price;
        return report;
    }

    // Price change or size increase: cancel & re-submit (loses time priority per exchange rules).
    const Side side = existing->side;
    const std::uint64_t user_id = existing->user_id;
    book_.remove_node(existing);

    return match_incoming(id, side, OrderType::Limit, new_price, new_quantity, user_id,
                          timestamp_ns);
}

void MatchingEngine::emit_trade(OrderId maker_id, OrderId taker_id, Price exec_price,
                                Quantity exec_qty, Side taker_side, TimestampNs timestamp_ns) {
    Trade trade{};
    trade.trade_id = next_trade_id_++;
    trade.maker_order_id = maker_id;
    trade.taker_order_id = taker_id;
    trade.price = exec_price;
    trade.quantity = exec_qty;
    trade.taker_side = taker_side;
    trade.timestamp_ns = timestamp_ns;

    ++total_trades_;
    total_volume_ += exec_qty;

    if (config_.record_trades) {
        trades_.push_back(trade);
    }
    if (trade_callback_) {
        trade_callback_(trade);
    }
}

void MatchingEngine::reset() {
    book_.clear();
    trades_.clear();
    next_trade_id_ = 1;
    total_trades_ = 0;
    total_volume_ = 0;
    total_commands_ = 0;
}

}  // namespace ultralob
