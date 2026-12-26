#include "ultralob/pipeline.hpp"

#include <chrono>

namespace ultralob {

TimestampNs now_ns() noexcept {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<TimestampNs>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

TradingPipeline::TradingPipeline(MatchingEngineConfig config) : engine_(config) {}

PipelineResult TradingPipeline::run_batch(const std::vector<OrderCommand>& commands,
                                          bool measure_latency) {
    const std::size_t total = commands.size();
    LatencyRecorder recorder(measure_latency ? total : 0);

    std::atomic<bool> producer_done{false};
    std::size_t processed = 0;

    const TimestampNs start_ts = now_ns();

    // Consumer thread: owns MatchingEngine exclusively (zero locks inside engine).
    std::thread consumer([&]() {
        OrderCommand cmd{};
        while (true) {
            if (queue_.try_pop(cmd)) {
                (void)engine_.process(cmd);
                if (measure_latency && cmd.ingress_ts_ns != 0) {
                    recorder.record(now_ns() - cmd.ingress_ts_ns);
                }
                ++processed;
            } else if (producer_done.load(std::memory_order_acquire) && queue_.empty()) {
                break;
            } else {
                // Brief spin-pause hint avoids burning excessive bus bandwidth while staying responsive.
                std::this_thread::yield();
            }
        }
    });

    // Producer thread: stamps ingress time and pushes commands into lock-free SPSC queue.
    std::thread producer([&]() {
        for (const OrderCommand& src : commands) {
            OrderCommand cmd = src;
            if (measure_latency) {
                cmd.ingress_ts_ns = now_ns();
            }
            while (!queue_.try_push(cmd)) {
                std::this_thread::yield();
            }
        }
        producer_done.store(true, std::memory_order_release);
    });

    producer.join();
    consumer.join();

    const TimestampNs end_ts = now_ns();
    const std::uint64_t elapsed_ns = end_ts - start_ts;

    PipelineResult result{};
    result.commands_processed = processed;
    result.trades_executed = engine_.total_trades();
    result.total_volume = engine_.total_volume();
    result.elapsed_ns = elapsed_ns;
    result.throughput_ops_per_sec =
        (elapsed_ns > 0)
            ? (static_cast<double>(processed) * 1e9 / static_cast<double>(elapsed_ns))
            : 0.0;
    if (measure_latency) {
        result.latency = recorder.summarize();
    }
    return result;
}

}  // namespace ultralob
