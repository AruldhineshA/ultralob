#include <iomanip>
#include <iostream>

#include "ultralob/market_data.hpp"
#include "ultralob/matching_engine.hpp"
#include "ultralob/pipeline.hpp"

namespace {

void print_book(const ultralob::OrderBook& book, std::size_t levels = 5) {
    const auto asks = book.ask_depth(levels);
    const auto bids = book.bid_depth(levels);

    std::cout << "\n================ L2 ORDER BOOK ================\n";
    std::cout << "  SIDE      PRICE      QTY   ORDERS\n";
    std::cout << "-----------------------------------------------\n";
    for (auto it = asks.rbegin(); it != asks.rend(); ++it) {
        std::cout << "  ASK  " << std::setw(10) << ultralob::format_price(it->price)
                  << std::setw(9) << it->total_qty
                  << std::setw(9) << it->order_count << '\n';
    }
    std::cout << "------------------- ";
    if (const auto sp = book.spread(); sp.has_value()) {
        std::cout << "SPREAD " << ultralob::format_price(*sp);
    } else {
        std::cout << "NO SPREAD";
    }
    std::cout << " -------------------\n";
    for (const auto& lvl : bids) {
        std::cout << "  BID  " << std::setw(10) << ultralob::format_price(lvl.price)
                  << std::setw(9) << lvl.total_qty
                  << std::setw(9) << lvl.order_count << '\n';
    }
    std::cout << "===============================================\n";
}

}  // namespace

int main() {
    std::cout << "UltraLOB v0.2.0 - Low-Latency Limit Order Book & Matching Engine\n";

    // Part 1: Walk through deterministic price-time priority execution.
    ultralob::MatchingEngine engine({100'000, ultralob::StpPolicy::CancelResting, true});
    engine.set_trade_callback([](const ultralob::Trade& t) {
        std::cout << "  [TRADE #" << t.trade_id << "] "
                  << t.quantity << " @ " << ultralob::format_price(t.price)
                  << " (maker=" << t.maker_order_id << ", taker=" << t.taker_order_id << ")\n";
    });

    std::cout << "\n--- Phase 1 Demo: Price-Time Priority Matching ---\n";
    (void)engine.submit_order(1, ultralob::Side::Sell, ultralob::OrderType::Limit,
                              ultralob::to_fixed_price(100, 5000), 100, 1);
    (void)engine.submit_order(2, ultralob::Side::Sell, ultralob::OrderType::Limit,
                              ultralob::to_fixed_price(100, 2500), 40, 2);
    (void)engine.submit_order(3, ultralob::Side::Sell, ultralob::OrderType::Limit,
                              ultralob::to_fixed_price(100, 2500), 60, 3);
    (void)engine.submit_order(4, ultralob::Side::Buy, ultralob::OrderType::Limit,
                              ultralob::to_fixed_price(100, 0), 80, 4);

    std::cout << "Incoming BUY LIMIT 70 @ 100.2500 (sweeps maker #2 FIFO before #3):\n";
    const auto r = engine.submit_order(5, ultralob::Side::Buy, ultralob::OrderType::Limit,
                                       ultralob::to_fixed_price(100, 2500), 70, 5);
    std::cout << "  -> Status: " << ultralob::to_string(r.status)
              << " | filled=" << r.filled_qty << " | remaining=" << r.remaining_qty << '\n';

    print_book(engine.book(), 5);

    // Part 2: Multithreaded lock-free SPSC pipeline demo.
    std::cout << "\n--- Phase 2 Demo: Multithreaded SPSC Pipeline (100,000 synthetic orders) ---\n";
    ultralob::GeneratorConfig gen_cfg{};
    gen_cfg.num_commands = 100'000;
    const auto orders = ultralob::generate_synthetic_orders(gen_cfg);

    ultralob::TradingPipeline pipeline({200'000, ultralob::StpPolicy::CancelResting, false});
    const auto res = pipeline.run_batch(orders, true);

    std::cout << std::fixed << std::setprecision(0);
    std::cout << "  Commands processed : " << res.commands_processed << '\n'
              << "  Trades executed    : " << res.trades_executed << '\n'
              << "  Total volume       : " << res.total_volume << '\n'
              << "  Throughput         : " << res.throughput_ops_per_sec << " ops/sec\n"
              << "  Latency p50        : " << res.latency.p50_ns << " ns\n"
              << "  Latency p95        : " << res.latency.p95_ns << " ns\n"
              << "  Latency p99        : " << res.latency.p99_ns << " ns\n"
              << "  Latency p99.9      : " << res.latency.p999_ns << " ns\n"
              << "  Latency max        : " << res.latency.max_ns << " ns\n";

    print_book(pipeline.engine().book(), 5);
    return 0;
}
