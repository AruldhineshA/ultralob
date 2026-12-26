#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

#include "ultralob/latency_histogram.hpp"
#include "ultralob/matching_engine.hpp"
#include "ultralob/spsc_ring_buffer.hpp"
#include "ultralob/types.hpp"

namespace ultralob {

struct PipelineResult {
    std::size_t commands_processed = 0;
    std::uint64_t trades_executed = 0;
    std::uint64_t total_volume = 0;
    std::uint64_t elapsed_ns = 0;
    double throughput_ops_per_sec = 0.0;
    LatencyStats latency;
};

// Multithreaded execution pipeline:
//   [Producer / Ingestion Thread] ──► SpscRingBuffer<OrderCommand, 65536> ──► [Matching Engine Thread]
//
// Demonstrates clean separation between I/O/parsing and the deterministic single-threaded
// matching core without locks on the critical path.
class TradingPipeline {
public:
    static constexpr std::size_t kQueueCapacity = 65'536;

    explicit TradingPipeline(MatchingEngineConfig config = {});

    // Feeds a batch of commands from a dedicated producer thread to the matching thread
    // and waits until every command has been processed. Records end-to-end ingress→match latency.
    PipelineResult run_batch(const std::vector<OrderCommand>& commands,
                             bool measure_latency = true);

    [[nodiscard]] const MatchingEngine& engine() const noexcept { return engine_; }
    [[nodiscard]] MatchingEngine& engine() noexcept { return engine_; }

private:
    MatchingEngine engine_;
    SpscRingBuffer<OrderCommand, kQueueCapacity> queue_;
};

[[nodiscard]] TimestampNs now_ns() noexcept;

}  // namespace ultralob
