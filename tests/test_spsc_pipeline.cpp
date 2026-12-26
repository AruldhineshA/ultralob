#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <thread>

#include "ultralob/market_data.hpp"
#include "ultralob/pipeline.hpp"
#include "ultralob/spsc_ring_buffer.hpp"

namespace ultralob {
namespace {

TEST(SpscRingBufferTest, RespectsFullEmptyAndWrapAround) {
    SpscRingBuffer<int, 4> rb;
    EXPECT_TRUE(rb.empty());
    EXPECT_EQ(rb.usable_capacity(), 3U);

    EXPECT_TRUE(rb.try_push(1));
    EXPECT_TRUE(rb.try_push(2));
    EXPECT_TRUE(rb.try_push(3));
    EXPECT_FALSE(rb.try_push(4));  // Full

    int v = 0;
    EXPECT_TRUE(rb.try_pop(v));
    EXPECT_EQ(v, 1);
    EXPECT_TRUE(rb.try_push(4));  // Wrap around

    EXPECT_TRUE(rb.try_pop(v));
    EXPECT_EQ(v, 2);
    EXPECT_TRUE(rb.try_pop(v));
    EXPECT_EQ(v, 3);
    EXPECT_TRUE(rb.try_pop(v));
    EXPECT_EQ(v, 4);
    EXPECT_FALSE(rb.try_pop(v));  // Empty
    EXPECT_TRUE(rb.empty());
}

TEST(SpscRingBufferTest, ConcurrentIntegrityUnderStress) {
    constexpr std::uint64_t kCount = 200'000;
    SpscRingBuffer<std::uint64_t, 1024> rb;

    std::thread producer([&]() {
        for (std::uint64_t i = 1; i <= kCount; ++i) {
            while (!rb.try_push(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::uint64_t expected = 1;
    std::thread consumer([&]() {
        std::uint64_t value = 0;
        while (expected <= kCount) {
            if (rb.try_pop(value)) {
                ASSERT_EQ(value, expected);
                ++expected;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();
    EXPECT_EQ(expected, kCount + 1);
    EXPECT_TRUE(rb.empty());
}

TEST(TradingPipelineTest, MultithreadedMatchesSingleThreadedDeterministically) {
    GeneratorConfig cfg{};
    cfg.num_commands = 50'000;
    cfg.seed = 12345;
    const auto orders = generate_synthetic_orders(cfg);

    // Single-threaded reference run
    MatchingEngine ref({100'000, StpPolicy::CancelResting, false});
    for (const auto& cmd : orders) {
        (void)ref.process(cmd);
    }

    // Multithreaded SPSC pipeline run
    TradingPipeline pipeline({100'000, StpPolicy::CancelResting, false});
    const auto res = pipeline.run_batch(orders, true);

    EXPECT_EQ(res.commands_processed, orders.size());
    EXPECT_EQ(res.trades_executed, ref.total_trades());
    EXPECT_EQ(res.total_volume, ref.total_volume());
    EXPECT_EQ(pipeline.engine().book().best_bid(), ref.book().best_bid());
    EXPECT_EQ(pipeline.engine().book().best_ask(), ref.book().best_ask());
    EXPECT_EQ(pipeline.engine().book().order_count(), ref.book().order_count());
    EXPECT_GT(res.throughput_ops_per_sec, 0.0);
    EXPECT_EQ(res.latency.count, orders.size());
}

}  // namespace
}  // namespace ultralob
