#include <gtest/gtest.h>

#include "ultralob/matching_engine.hpp"

namespace ultralob {
namespace {

TEST(MatchingEngineTest, PriceTimePrioritySweepsInOrder) {
    MatchingEngine engine({100, StpPolicy::None, true});

    (void)engine.submit_order(1, Side::Sell, OrderType::Limit, to_fixed_price(100, 5000), 50);
    (void)engine.submit_order(2, Side::Sell, OrderType::Limit, to_fixed_price(100, 2500), 30);
    (void)engine.submit_order(3, Side::Sell, OrderType::Limit, to_fixed_price(100, 2500), 40);

    // Incoming Buy Limit @ 100.50 for 90 shares:
    //  1) Fills #2 (30 @ 100.25)  <- best price, earliest
    //  2) Fills #3 (40 @ 100.25)  <- best price, second in FIFO
    //  3) Fills #1 (20 @ 100.50)  <- next best price
    const auto rep =
        engine.submit_order(4, Side::Buy, OrderType::Limit, to_fixed_price(100, 5000), 90);

    EXPECT_EQ(rep.status, ExecStatus::Filled);
    EXPECT_EQ(rep.filled_qty, 90U);
    EXPECT_EQ(rep.remaining_qty, 0U);
    EXPECT_EQ(rep.trade_count, 3U);

    const auto& trades = engine.trades();
    ASSERT_EQ(trades.size(), 3U);
    EXPECT_EQ(trades[0].maker_order_id, 2U);
    EXPECT_EQ(trades[0].price, to_fixed_price(100, 2500));
    EXPECT_EQ(trades[0].quantity, 30U);

    EXPECT_EQ(trades[1].maker_order_id, 3U);
    EXPECT_EQ(trades[1].price, to_fixed_price(100, 2500));
    EXPECT_EQ(trades[1].quantity, 40U);

    EXPECT_EQ(trades[2].maker_order_id, 1U);
    EXPECT_EQ(trades[2].price, to_fixed_price(100, 5000));
    EXPECT_EQ(trades[2].quantity, 20U);

    // Remainder of order #1 (30 shares) stays resting at 100.50.
    EXPECT_EQ(engine.book().order_count(), 1U);
    ASSERT_NE(engine.book().best_ask_order(), nullptr);
    EXPECT_EQ(engine.book().best_ask_order()->remaining_qty, 30U);
}

TEST(MatchingEngineTest, PartialFillRestsRemainder) {
    MatchingEngine engine({100, StpPolicy::None, true});
    (void)engine.submit_order(1, Side::Sell, OrderType::Limit, to_fixed_price(10, 0), 40);

    const auto rep = engine.submit_order(2, Side::Buy, OrderType::Limit, to_fixed_price(10, 0), 100);
    EXPECT_EQ(rep.status, ExecStatus::PartiallyFilled);
    EXPECT_EQ(rep.filled_qty, 40U);
    EXPECT_EQ(rep.remaining_qty, 60U);
    EXPECT_EQ(engine.book().best_bid(), to_fixed_price(10, 0));
    EXPECT_FALSE(engine.book().best_ask().has_value());
}

TEST(MatchingEngineTest, MarketOrderNeverRestsWhenLiquidityExhausted) {
    MatchingEngine engine({100, StpPolicy::None, true});

    // Empty book -> Rejected with NoLiquidity
    const auto r1 = engine.submit_order(1, Side::Buy, OrderType::Market, 0, 50);
    EXPECT_EQ(r1.status, ExecStatus::Rejected);
    EXPECT_EQ(r1.reject_reason, RejectReason::NoLiquidity);

    // Partial liquidity -> fills available, cancels remainder
    (void)engine.submit_order(2, Side::Sell, OrderType::Limit, to_fixed_price(20, 0), 25);
    const auto r2 = engine.submit_order(3, Side::Buy, OrderType::Market, 0, 50);
    EXPECT_EQ(r2.status, ExecStatus::Canceled);
    EXPECT_EQ(r2.filled_qty, 25U);
    EXPECT_EQ(r2.remaining_qty, 25U);
    EXPECT_EQ(engine.book().order_count(), 0U);
}

TEST(MatchingEngineTest, ModifyDownKeepsPriorityWhileModifyUpLosesPriority) {
    MatchingEngine engine({100, StpPolicy::None, true});
    const Price p = to_fixed_price(100, 0);

    (void)engine.submit_order(1, Side::Buy, OrderType::Limit, p, 100);
    (void)engine.submit_order(2, Side::Buy, OrderType::Limit, p, 100);

    // Size decrease at same price keeps #1 ahead of #2.
    const auto down = engine.modify_order(1, p, 50);
    EXPECT_EQ(down.status, ExecStatus::Modified);
    ASSERT_NE(engine.book().best_bid_order(), nullptr);
    EXPECT_EQ(engine.book().best_bid_order()->id, 1U);

    // Size increase loses priority -> #2 moves ahead of #1.
    const auto up = engine.modify_order(1, p, 150);
    EXPECT_EQ(up.status, ExecStatus::Accepted);
    ASSERT_NE(engine.book().best_bid_order(), nullptr);
    EXPECT_EQ(engine.book().best_bid_order()->id, 2U);
}

TEST(MatchingEngineTest, SelfTradePreventionCancelsRestingOrder) {
    MatchingEngine engine({100, StpPolicy::CancelResting, true});
    const Price p = to_fixed_price(50, 0);

    // Same user_id = 7 on both orders; must not execute a wash trade.
    (void)engine.submit_order(1, Side::Sell, OrderType::Limit, p, 100, /*user_id=*/7);
    const auto rep =
        engine.submit_order(2, Side::Buy, OrderType::Limit, p, 100, /*user_id=*/7);

    EXPECT_EQ(rep.status, ExecStatus::Accepted);
    EXPECT_EQ(engine.total_trades(), 0U);
    EXPECT_FALSE(engine.book().has_order(1));
    EXPECT_TRUE(engine.book().has_order(2));
}

TEST(MatchingEngineTest, CancelNonExistentOrderRejected) {
    MatchingEngine engine({10, StpPolicy::None, true});
    const auto rep = engine.cancel_order(999);
    EXPECT_EQ(rep.status, ExecStatus::Rejected);
    EXPECT_EQ(rep.reject_reason, RejectReason::OrderNotFound);
}

}  // namespace
}  // namespace ultralob
