#pragma once

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <vector>

namespace ultralob {

struct LatencyStats {
    std::size_t count = 0;
    std::uint64_t min_ns = 0;
    std::uint64_t p50_ns = 0;
    std::uint64_t p95_ns = 0;
    std::uint64_t p99_ns = 0;
    std::uint64_t p999_ns = 0;
    std::uint64_t max_ns = 0;
    double mean_ns = 0.0;
};

// Lightweight offline latency recorder suitable for benchmarking without distorting hot paths.
// Pre-reserve capacity before the benchmark loop to avoid vector reallocations.
class LatencyRecorder {
public:
    explicit LatencyRecorder(std::size_t reserve_count = 0) {
        if (reserve_count > 0) {
            samples_ns_.reserve(reserve_count);
        }
    }

    void record(std::uint64_t latency_ns) { samples_ns_.push_back(latency_ns); }

    void clear() noexcept { samples_ns_.clear(); }

    [[nodiscard]] std::size_t size() const noexcept { return samples_ns_.size(); }

    [[nodiscard]] LatencyStats summarize() {
        LatencyStats stats{};
        if (samples_ns_.empty()) {
            return stats;
        }
        std::sort(samples_ns_.begin(), samples_ns_.end());
        const std::size_t n = samples_ns_.size();
        const auto percentile = [&](double p) -> std::uint64_t {
            const double idx_d = (p / 100.0) * static_cast<double>(n - 1);
            const auto idx = static_cast<std::size_t>(idx_d);
            return samples_ns_[std::min(idx, n - 1)];
        };

        stats.count = n;
        stats.min_ns = samples_ns_.front();
        stats.p50_ns = percentile(50.0);
        stats.p95_ns = percentile(95.0);
        stats.p99_ns = percentile(99.0);
        stats.p999_ns = percentile(99.9);
        stats.max_ns = samples_ns_.back();

        const double total = std::accumulate(
            samples_ns_.begin(), samples_ns_.end(), 0.0,
            [](double acc, std::uint64_t v) { return acc + static_cast<double>(v); });
        stats.mean_ns = total / static_cast<double>(n);
        return stats;
    }

private:
    std::vector<std::uint64_t> samples_ns_;
};

}  // namespace ultralob
