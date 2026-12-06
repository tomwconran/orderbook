#include <cstdint>
#include <gtest/gtest.h>
#include <orderbook/book.hpp>
#include <stdexcept>
#include <vector>

using namespace orderbook;

TEST(PriceTest, ZeroThrows) { EXPECT_THROW(Price{0}, std::invalid_argument); }

class BookTest : public ::testing::Test {
protected:
  Book book;

  std::vector<Trade> limit(std::int64_t id, Side side, int price,
                           int quantity) {
    return book.limitOrder(Order{id, side, Price{price}, Quantity{quantity}});
  }

  std::vector<Trade> market(std::int64_t id, Side side, int quantity) {
    return book.marketOrder(id, side, Quantity{quantity});
  }
};

TEST_F(BookTest, BuyRestsOnEmptyBook) {
  auto trades = limit(1, Side::buy, 100, 10);

  EXPECT_TRUE(trades.empty());
  EXPECT_EQ(book.bestBid(), Price{100});
  EXPECT_EQ(book.totalQuantity(Side::buy, Price{100}), Quantity{10});
  EXPECT_TRUE(book.hasId(1));
}

TEST_F(BookTest, FullFillOnEmptyBook) {
  limit(1, Side::sell, 101, 10);
  auto trades = limit(2, Side::buy, 101, 10);
  ASSERT_EQ(trades.size(), 1u);
  EXPECT_EQ(trades[0].buyId, 2);
  EXPECT_EQ(trades[0].sellId, 1);
  EXPECT_EQ(trades[0].price.value(), 101);
  EXPECT_EQ(trades[0].quantity.value(), 10);
  EXPECT_FALSE(book.bestBid().has_value());
  EXPECT_FALSE(book.bestAsk().has_value());
  EXPECT_FALSE(book.hasId(1));
  EXPECT_FALSE(book.hasId(2));
}

TEST_F(BookTest, TradeAtRestingPrice) {
  limit(1, Side::sell, 100, 10);
  auto trades = limit(2, Side::buy, 105, 10);
  ASSERT_EQ(trades.size(), 1u);
  EXPECT_EQ(trades[0].price.value(), 100);
}

TEST_F(BookTest, PartialFill) {
  limit(1, Side::sell, 100, 10);
  auto trades = limit(2, Side::buy, 100, 15);
  ASSERT_EQ(trades.size(), 1u);
  EXPECT_EQ(book.totalQuantity(Side::buy, Price{100}).value(), 5);
}

TEST_F(BookTest, SweepingBuy) {
  limit(1, Side::sell, 100, 5);
  limit(2, Side::sell, 101, 5);
  limit(3, Side::sell, 102, 5);
  auto trades = limit(4, Side::buy, 101, 12);
  ASSERT_EQ(trades.size(), 2u);
  EXPECT_EQ(trades[0].buyId, 4);
  EXPECT_EQ(trades[0].sellId, 1);
  EXPECT_EQ(trades[0].price.value(), 100);
  EXPECT_EQ(trades[0].quantity.value(), 5);
  EXPECT_EQ(trades[1].sellId, 2);
  EXPECT_EQ(trades[1].price.value(), 101);
  EXPECT_EQ(trades[1].quantity.value(), 5);
  EXPECT_EQ(book.bestBid(), Price{101});
  EXPECT_EQ(book.totalQuantity(Side::buy, Price{101}).value(), 2);
  EXPECT_EQ(book.bestAsk(), Price{102});
}

TEST_F(BookTest, SweepingSell) {
  limit(1, Side::buy, 102, 5);
  limit(2, Side::buy, 101, 5);
  limit(3, Side::buy, 100, 5);
  auto trades = limit(4, Side::sell, 101, 12);
  ASSERT_EQ(trades.size(), 2u);
  EXPECT_EQ(trades[0].sellId, 4);
  EXPECT_EQ(trades[0].buyId, 1);
  EXPECT_EQ(trades[0].price.value(), 102);
  EXPECT_EQ(trades[0].quantity.value(), 5);
  EXPECT_EQ(trades[1].buyId, 2);
  EXPECT_EQ(trades[1].price.value(), 101);
  EXPECT_EQ(trades[1].quantity.value(), 5);
  EXPECT_EQ(book.bestBid(), Price{100});
  EXPECT_EQ(book.totalQuantity(Side::sell, Price{101}).value(), 2);
  EXPECT_EQ(book.bestAsk(), Price{101});
}

TEST_F(BookTest, FIFOWithinLevel) {
  limit(1, Side::sell, 100, 10);
  limit(2, Side::sell, 100, 10);
  auto trades1 = limit(3, Side::buy, 100, 5);
  ASSERT_EQ(trades1.size(), 1u);
  EXPECT_EQ(trades1[0].sellId, 1);
  auto trades2 = limit(4, Side::buy, 100, 5);
  ASSERT_EQ(trades2.size(), 1u);
  EXPECT_EQ(trades2[0].sellId, 1);
  auto trades3 = limit(5, Side::buy, 100, 5);
  ASSERT_EQ(trades3.size(), 1u);
  EXPECT_EQ(trades3[0].sellId, 2);
  EXPECT_FALSE(book.hasId(1));
  EXPECT_TRUE(book.hasId(2));
}

TEST_F(BookTest, LimitOrderCross) {
  limit(1, Side::sell, 100, 10);
  limit(2, Side::sell, 102, 10);
  auto trades = limit(3, Side::buy, 101, 15);
  ASSERT_EQ(trades.size(), 1u);
  EXPECT_EQ(trades[0].price.value(), 100);
  EXPECT_EQ(book.bestBid(), Price{101});
  EXPECT_EQ(book.bestAsk(), Price{102});
}

TEST_F(BookTest, EmptyBookMarket) {
  auto trades = market(1, Side::buy, 10);
  EXPECT_EQ(trades.size(), 0u);
  EXPECT_FALSE(book.hasId(1));
  EXPECT_FALSE(book.bestBid().has_value());
}

TEST_F(BookTest, MarketSweep) {
  limit(1, Side::sell, 100, 5);
  limit(2, Side::sell, 200, 5);
  auto trades = market(3, Side::buy, 8);
  ASSERT_EQ(trades.size(), 2u);
  EXPECT_EQ(trades[0].price.value(), 100);
  EXPECT_EQ(trades[0].quantity.value(), 5);
  EXPECT_EQ(trades[1].price.value(), 200);
  EXPECT_EQ(trades[1].quantity.value(), 3);
  EXPECT_EQ(book.totalQuantity(Side::sell, Price{200}).value(), 2);
}

TEST_F(BookTest, BiggerThanBook) {
  limit(1, Side::sell, 100, 5);
  auto trades = market(2, Side::buy, 20);
  ASSERT_EQ(trades.size(), 1u);
  EXPECT_EQ(trades[0].price.value(), 100);
  EXPECT_EQ(trades[0].quantity.value(), 5);
  EXPECT_FALSE(book.bestAsk().has_value());
  EXPECT_FALSE(book.bestBid().has_value());
}

TEST_F(BookTest, ZeroMarketThrows) {
  EXPECT_THROW(market(1, Side::buy, 0), std::invalid_argument);
}

TEST_F(BookTest, CancelResting) {
  limit(1, Side::sell, 100, 10);
  EXPECT_TRUE(book.cancel(1));
  EXPECT_FALSE(book.hasId(1));
  EXPECT_FALSE(book.bestAsk().has_value());
}

TEST_F(BookTest, CancelTwice) {
  limit(1, Side::sell, 100, 10);
  EXPECT_TRUE(book.cancel(1));
  EXPECT_FALSE(book.cancel(1));
}

TEST_F(BookTest, CancelUnknown) { EXPECT_FALSE(book.cancel(999)); }

TEST_F(BookTest, CancelFilled) {
  limit(1, Side::sell, 100, 10);
  limit(2, Side::buy, 100, 10);
  EXPECT_FALSE(book.cancel(1));
}

TEST_F(BookTest, TwoAtLevel) {
  limit(1, Side::sell, 100, 10);
  limit(2, Side::sell, 100, 5);
  EXPECT_TRUE(book.cancel(1));
  EXPECT_EQ(book.bestAsk(), Price{100});
  EXPECT_EQ(book.totalQuantity(Side::sell, Price{100}).value(), 5);
}

TEST_F(BookTest, CancelBest) {
  limit(1, Side::sell, 100, 10);
  limit(2, Side::sell, 101, 10);
  EXPECT_TRUE(book.cancel(1));
  EXPECT_EQ(book.bestAsk(), Price{101});
}

TEST_F(BookTest, QueueAfterCancel) {
  limit(1, Side::sell, 100, 10);
  limit(2, Side::sell, 100, 10);
  limit(3, Side::sell, 100, 10);
  EXPECT_TRUE(book.cancel(2));
  auto trades = limit(4, Side::buy, 100, 20);
  ASSERT_EQ(trades.size(), 2u);
  EXPECT_EQ(trades[0].sellId, 1);
  EXPECT_EQ(trades[1].sellId, 3);
}

TEST_F(BookTest, DuplicateIdResting) {
  limit(1, Side::sell, 100, 10);
  EXPECT_THROW(limit(1, Side::sell, 100, 10), std::invalid_argument);
}

TEST_F(BookTest, DuplicateIdMarket) {
  limit(1, Side::sell, 100, 10);
  EXPECT_THROW(market(1, Side::sell, 10), std::invalid_argument);
}
