#include <gtest/gtest.h>

#include "ultralob/order_book.hpp"

namespace ultralob {
namespace {

TEST(OrderBookTest, EmptyBookReturnsNullopt) {
    OrderBook book(100);
    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_FALSE(book.spread().has_value());
    EXPECT_EQ(book.order_count(), 0U);
}

TEST(OrderBookTest, TracksBestBidAskAndSpread) {
    OrderBook book(100);
    EXPECT_EQ(book.add_resting_order(1, Side::Buy, to_fixed_price(100, 0), 10, 1, 1),
              RejectReason::None);
    EXPECT_EQ(book.add_resting_order(2, Side::Buy, to_fixed_price(100, 5000), 20, 1, 2),
              RejectReason::None);
    EXPECT_EQ(book.add_resting_order(3, Side::Sell, to_fixed_price(101, 2500), 15, 2, 3),
              RejectReason::None);
    EXPECT_EQ(book.add_resting_order(4, Side::Sell, to_fixed_price(101, 0), 25, 2, 4),
              RejectReason::None);

    ASSERT_TRUE(book.best_bid().has_value());
    ASSERT_TRUE(book.best_ask().has_value());
    ASSERT_TRUE(book.spread().has_value());
    EXPECT_EQ(*book.best_bid(), to_fixed_price(100, 5000));
    EXPECT_EQ(*book.best_ask(), to_fixed_price(101, 0));
    EXPECT_EQ(*book.spread(), to_fixed_price(0, 5000));
    EXPECT_EQ(book.order_count(), 4U);
}

TEST(OrderBookTest, PreservesFifoOrderingAtSamePrice) {
    OrderBook book(100);
    const Price p = to_fixed_price(50, 0);
    ASSERT_EQ(book.add_resting_order(10, Side::Buy, p, 100, 1, 1), RejectReason::None);
    ASSERT_EQ(book.add_resting_order(20, Side::Buy, p, 200, 2, 2), RejectReason::None);
    ASSERT_EQ(book.add_resting_order(30, Side::Buy, p, 300, 3, 3), RejectReason::None);

    ASSERT_NE(book.best_bid_order(), nullptr);
    EXPECT_EQ(book.best_bid_order()->id, 10U);

    // Cancel middle node; head stays 10, tail stays 30.
    EXPECT_TRUE(book.cancel_order(20));
    EXPECT_EQ(book.order_count(), 2U);
    auto depth = book.bid_depth(5);
    ASSERT_EQ(depth.size(), 1U);
    EXPECT_EQ(depth[0].total_qty, 400U);
    EXPECT_EQ(depth[0].order_count, 2U);

    // Cancel head; next in FIFO must be 30.
    EXPECT_TRUE(book.cancel_order(10));
    ASSERT_NE(book.best_bid_order(), nullptr);
    EXPECT_EQ(book.best_bid_order()->id, 30U);
}

TEST(OrderBookTest, RejectsDuplicateIdAndInvalidInputs) {
    OrderBook book(2);
    EXPECT_EQ(book.add_resting_order(0, Side::Buy, to_fixed_price(10, 0), 5, 1, 1),
              RejectReason::InvalidOrderId);
    EXPECT_EQ(book.add_resting_order(1, Side::Buy, to_fixed_price(10, 0), 0, 1, 1),
              RejectReason::InvalidQuantity);
    EXPECT_EQ(book.add_resting_order(1, Side::Buy, 0, 5, 1, 1),
              RejectReason::InvalidPrice);

    EXPECT_EQ(book.add_resting_order(1, Side::Buy, to_fixed_price(10, 0), 5, 1, 1),
              RejectReason::None);
    EXPECT_EQ(book.add_resting_order(1, Side::Sell, to_fixed_price(11, 0), 5, 1, 2),
              RejectReason::DuplicateOrderId);
    EXPECT_EQ(book.add_resting_order(2, Side::Sell, to_fixed_price(11, 0), 5, 1, 3),
              RejectReason::None);
    EXPECT_EQ(book.add_resting_order(3, Side::Sell, to_fixed_price(12, 0), 5, 1, 4),
              RejectReason::PoolExhausted);
}

TEST(OrderBookTest, ReduceQuantityKeepsPriceLevelTotalsAccurate) {
    OrderBook book(10);
    const Price p = to_fixed_price(25, 0);
    ASSERT_EQ(book.add_resting_order(1, Side::Sell, p, 100, 1, 1), RejectReason::None);
    ASSERT_EQ(book.add_resting_order(2, Side::Sell, p, 50, 2, 2), RejectReason::None);

    EXPECT_TRUE(book.reduce_order_qty(1, 40));
    EXPECT_FALSE(book.reduce_order_qty(1, 60));  // Cannot increase via reduce
    EXPECT_EQ(book.best_ask_order()->id, 1U);
    EXPECT_EQ(book.best_ask_order()->remaining_qty, 40U);

    auto depth = book.ask_depth(1);
    ASSERT_EQ(depth.size(), 1U);
    EXPECT_EQ(depth[0].total_qty, 90U);
    EXPECT_EQ(depth[0].order_count, 2U);
}

}  // namespace
}  // namespace ultralob
