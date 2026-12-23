#ifdef CCAPI_ENABLE_SERVICE_MARKET_DATA
#include "boost/asio/io_context.hpp"
#include "ccapi_cpp/ccapi_test_market_data_helper.h"
#include "ccapi_cpp/service/ccapi_market_data_service.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
using ::testing::ElementsAre;
using ::testing::Pair;

namespace ccapi {

class MarketDataServiceTest : public ::testing::Test {
 public:
  typedef Service::ServiceContextPtr ServiceContextPtr;

  void SetUp() override {
    this->service = std::make_shared<MarketDataServiceGeneric>([](Event&, Queue<Event>*) {}, SessionOptions(), SessionConfigs(), &this->serviceContext);
  }

  ServiceContext serviceContext;
  std::shared_ptr<MarketDataServiceGeneric> service{nullptr};
};

TEST_F(MarketDataServiceTest, updateOrderBookInsert) {
  std::map<Decimal, std::string> snapshot;
  Decimal p("1");
  auto pc = p;
  std::string s("2");
  auto sc = s;
  this->service->updateOrderBook(snapshot, p, s);
  EXPECT_THAT(snapshot, ElementsAre(Pair(pc, sc)));
}

TEST_F(MarketDataServiceTest, updateOrderBookUpdate) {
  std::map<Decimal, std::string> snapshot{
      {Decimal("1"), std::string("2")},
  };
  Decimal p("1");
  auto pc = p;
  std::string s("3");
  auto sc = s;
  this->service->updateOrderBook(snapshot, p, s);
  EXPECT_THAT(snapshot, ElementsAre(Pair(pc, sc)));
}

TEST_F(MarketDataServiceTest, updateOrderBookDelete) {
  std::map<Decimal, std::string> snapshot{
      {Decimal("1"), std::string("2")},
  };
  Decimal price("1");
  std::string size("0");
  this->service->updateOrderBook(snapshot, price, size);
  EXPECT_TRUE(snapshot.empty());
}

TEST_F(MarketDataServiceTest, updateOrderBookNoInsert) {
  std::map<Decimal, std::string> snapshot;
  Decimal price("1");
  std::string size("0");
  this->service->updateOrderBook(snapshot, price, size);
  EXPECT_TRUE(snapshot.empty());
}

class MarketDataServiceSnapshotTimerTest : public ::testing::Test {
 public:
  void SetUp() override { this->serviceContext = std::make_unique<ServiceContext>(&this->ioContext); }

  std::shared_ptr<MarketDataServiceGeneric> makeService() {
    return std::make_shared<MarketDataServiceGeneric>([this](Event&, Queue<Event>*) { ++this->eventCount; }, SessionOptions(), SessionConfigs(),
                                                      this->serviceContext.get());
  }

  boost::asio::io_context ioContext;
  std::unique_ptr<ServiceContext> serviceContext{nullptr};
  int eventCount{0};
};

TEST_F(MarketDataServiceSnapshotTimerTest, buildOrderBookInitialOnFailTimerCancelledByClearStates) {
  auto service = this->makeService();
  auto wsConnectionPtr = std::make_shared<WsConnection>();
  service->buildOrderBookInitialOnFail(wsConnectionPtr, "testExchangeSubscriptionId", 60);
  service->clearStates(wsConnectionPtr);
  this->ioContext.run_for(std::chrono::milliseconds(150));
  EXPECT_EQ(0, this->eventCount);
}

TEST_F(MarketDataServiceSnapshotTimerTest, buildOrderBookInitialOnFailTimerAfterServiceDestroyed) {
  auto service = this->makeService();
  auto wsConnectionPtr = std::make_shared<WsConnection>();
  service->buildOrderBookInitialOnFail(wsConnectionPtr, "testExchangeSubscriptionId", 60);
  service.reset();
  this->ioContext.run_for(std::chrono::milliseconds(150));
  EXPECT_EQ(0, this->eventCount);
}

} /* namespace ccapi */
#endif
