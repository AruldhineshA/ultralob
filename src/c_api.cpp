#include "ultralob/c_api.h"

#include <algorithm>
#include <new>

#include "ultralob/matching_engine.hpp"

struct ultralob_engine {
    explicit ultralob_engine(std::size_t max_orders)
        : impl(ultralob::MatchingEngineConfig{max_orders, ultralob::StpPolicy::None, false}) {}
    ultralob::MatchingEngine impl;
};

namespace {

void copy_report(const ultralob::ExecutionReport& src, ultralob_exec_report_t* dst) {
    if (dst == nullptr) {
        return;
    }
    dst->order_id = src.order_id;
    dst->status = static_cast<std::uint8_t>(src.status);
    dst->reject_reason = static_cast<std::uint8_t>(src.reject_reason);
    dst->filled_qty = src.filled_qty;
    dst->remaining_qty = src.remaining_qty;
    dst->last_price = src.last_price;
    dst->trade_count = src.trade_count;
}

}  // namespace

extern "C" {

ultralob_engine_t* ultralob_create(size_t max_orders) {
    try {
        return new ultralob_engine(max_orders);
    } catch (...) {
        return nullptr;
    }
}

void ultralob_destroy(ultralob_engine_t* engine) {
    delete engine;
}

int ultralob_submit_order(ultralob_engine_t* engine,
                          uint64_t order_id,
                          ultralob_side_t side,
                          ultralob_order_type_t order_type,
                          int64_t price,
                          uint32_t quantity,
                          ultralob_exec_report_t* out_report) {
    if (engine == nullptr) {
        return -1;
    }
    const auto cpp_side = (side == ULTRALOB_SIDE_BUY)
        ? ultralob::Side::Buy
        : ultralob::Side::Sell;
    const auto cpp_type = (order_type == ULTRALOB_TYPE_LIMIT)
        ? ultralob::OrderType::Limit
        : ultralob::OrderType::Market;

    const auto report = engine->impl.submit_order(order_id, cpp_side, cpp_type, price, quantity);
    copy_report(report, out_report);
    return (report.status == ultralob::ExecStatus::Rejected) ? 1 : 0;
}

int ultralob_cancel_order(ultralob_engine_t* engine,
                          uint64_t order_id,
                          ultralob_exec_report_t* out_report) {
    if (engine == nullptr) {
        return -1;
    }
    const auto report = engine->impl.cancel_order(order_id);
    copy_report(report, out_report);
    return (report.status == ultralob::ExecStatus::Rejected) ? 1 : 0;
}

int ultralob_modify_order(ultralob_engine_t* engine,
                          uint64_t order_id,
                          int64_t new_price,
                          uint32_t new_quantity,
                          ultralob_exec_report_t* out_report) {
    if (engine == nullptr) {
        return -1;
    }
    const auto report = engine->impl.modify_order(order_id, new_price, new_quantity);
    copy_report(report, out_report);
    return (report.status == ultralob::ExecStatus::Rejected) ? 1 : 0;
}

int ultralob_best_bid(const ultralob_engine_t* engine, int64_t* out_price) {
    if (engine == nullptr || out_price == nullptr) {
        return -1;
    }
    const auto bid = engine->impl.book().best_bid();
    if (!bid.has_value()) {
        return 0;
    }
    *out_price = *bid;
    return 1;
}

int ultralob_best_ask(const ultralob_engine_t* engine, int64_t* out_price) {
    if (engine == nullptr || out_price == nullptr) {
        return -1;
    }
    const auto ask = engine->impl.book().best_ask();
    if (!ask.has_value()) {
        return 0;
    }
    *out_price = *ask;
    return 1;
}

size_t ultralob_order_count(const ultralob_engine_t* engine) {
    return (engine == nullptr) ? 0 : engine->impl.book().order_count();
}

uint64_t ultralob_total_trades(const ultralob_engine_t* engine) {
    return (engine == nullptr) ? 0 : engine->impl.total_trades();
}

uint64_t ultralob_total_volume(const ultralob_engine_t* engine) {
    return (engine == nullptr) ? 0 : engine->impl.total_volume();
}

size_t ultralob_get_depth(const ultralob_engine_t* engine,
                          ultralob_side_t side,
                          ultralob_level_t* out_levels,
                          size_t max_levels) {
    if (engine == nullptr || out_levels == nullptr || max_levels == 0) {
        return 0;
    }
    const auto depth = (side == ULTRALOB_SIDE_BUY)
        ? engine->impl.book().bid_depth(max_levels)
        : engine->impl.book().ask_depth(max_levels);

    const std::size_t count = std::min(depth.size(), max_levels);
    for (std::size_t i = 0; i < count; ++i) {
        out_levels[i].price = depth[i].price;
        out_levels[i].total_qty = depth[i].total_qty;
        out_levels[i].order_count = depth[i].order_count;
    }
    return count;
}

}  // extern "C"
