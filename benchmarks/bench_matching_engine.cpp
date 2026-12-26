#include <iomanip>
#include <iostream>

#include "ultralob/latency_histogram.hpp"
#include "ultralob/market_data.hpp"
#include "ultralob/matching_engine.hpp"
#include "ultralob/pipeline.hpp"

namespace {

void print_stats(const char* label, double ops_per_sec, std::uint64_t trades,
                 std::uint64_t volume, const ultralob::LatencyStats& lat) {
    std::cout << "\n[" << label << "]\n"
              << std::fixed << std::setprecision(0)
              << "  Orders / Commands : " << lat.count << '\n'
              << "  Trades Executed   : " << trades << '\n'
              << "  Total Volume      : " << volume << '\n'
              << "  Throughput        : " << ops_per_sec << " ops/sec\n"
              << "  Latency min       : " << lat.min_ns << " ns\n"
              << "  Latency p50       : " << lat.p50_ns << " ns\n"
              << "  Latency p95       : " << lat.p95_ns << " ns\n"
              << "  Latency p99       : " << lat.p99_ns << " ns\n"
              << "  Latency p99.9     : " << lat.p999_ns << " ns\n"
              << "  Latency max       : " << lat.max_ns << " ns\n"
              << std::setprecision(1)
              << "  Latency mean      : " << lat.mean_ns << " ns\n";
}

}  // namespace

int main() {
    constexpr std::size_t kNumCommands = 250'000;
    ultralob::GeneratorConfig gen_cfg{};
    gen_cfg.num_commands = kNumCommands;
    gen_cfg.seed = 2026;
    const auto commands = ultralob::generate_synthetic_orders(gen_cfg);

    // 1. Single-threaded matching core benchmark (measures pure order book + matching latency)
    {
        ultralob::MatchingEngine engine({kNumCommands + 1000, ultralob::StpPolicy::CancelResting, false});
        ultralob::LatencyRecorder recorder(kNumCommands);

        const auto t_start = ultralob::now_ns();
        for (const auto& cmd : commands) {
            const auto t0 = ultralob::now_ns();
            (void)engine.process(cmd);
            recorder.record(ultralob::now_ns() - t0);
        }
        const auto elapsed = ultralob::now_ns() - t_start;
        const double ops = static_cast<double>(kNumCommands) * 1e9 / static_cast<double>(elapsed);
        print_stats("Single-Threaded Matching Core", ops, engine.total_trades(),
                    engine.total_volume(), recorder.summarize());
    }

    // 2. Multithreaded SPSC lock-free pipeline benchmark (measures producer -> queue -> match)
    {
        ultralob::TradingPipeline pipeline({kNumCommands + 1000, ultralob::StpPolicy::CancelResting, false});
        const auto res = pipeline.run_batch(commands, true);
        print_stats("Multithreaded SPSC Pipeline (Ingress -> Match)",
                    res.throughput_ops_per_sec, res.trades_executed, res.total_volume, res.latency);
    }

    return 0;
}
