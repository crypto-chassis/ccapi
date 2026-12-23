#ifdef CCAPI_ENABLE_SERVICE_EXECUTION_MANAGEMENT
#ifdef CCAPI_ENABLE_EXCHANGE_CRYPTOCOM
// clang-format off
#include "gtest/gtest.h"
#include "ccapi_cpp/ccapi_test_execution_management_helper.h"
#include "ccapi_cpp/service/ccapi_execution_management_service_cryptocom.h"
// clang-format on

namespace ccapi {

class ExecutionManagementServiceCryptocomTest : public ::testing::Test {
 public:
  typedef Service::ServiceContextPtr ServiceContextPtr;

  void SetUp() override {
    this->service =
        std::make_shared<ExecutionManagementServiceCryptocom>([](Event&, Queue<Event>*) {}, SessionOptions(), SessionConfigs(), &this->serviceContext);
    this->credential = {
        {CCAPI_CRYPTOCOM_API_KEY, "test-key"},
        {CCAPI_CRYPTOCOM_API_SECRET, "test-secret"},
    };
    this->now = UtilTime::makeTimePointFromMilliseconds(1499827319000LL);
  }

  void convert(const std::shared_ptr<WsConnection>& connection, Request::Operation operation, const std::map<std::string, std::string>& param,
               unsigned long wsRequestId = 1512) {
    Request request(operation, CCAPI_EXCHANGE_NAME_CRYPTOCOM, "BTC_USDT", "request-" + std::to_string(wsRequestId), this->credential);
    request.appendParam(param);
    rj::Document document;
    rj::Document::AllocatorType& allocator = document.GetAllocator();
    this->service->convertRequestForWebsocket(document, allocator, connection, request, wsRequestId, this->now, "BTC_USDT", this->credential);
  }

  Event createEvent(const std::shared_ptr<WsConnection>& connection, const Subscription& subscription, const std::string& textMessage) {
    rj::Document document;
    document.Parse<rj::kParseNumbersAsStringsFlag>(textMessage.c_str());
    return this->service->createEvent(connection, subscription, textMessage, document, this->now);
  }

  ServiceContext serviceContext;
  std::shared_ptr<ExecutionManagementServiceCryptocom> service{nullptr};
  std::map<std::string, std::string> credential;
  TimePoint now{};
};

TEST_F(ExecutionManagementServiceCryptocomTest, convertRequestForWebsocketTracksRequest) {
  auto connection = std::make_shared<WsConnection>();
  connection->id = "ws-connection";
  this->convert(connection, Request::Operation::CREATE_ORDER,
                {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_QUANTITY, "1"}, {CCAPI_EM_ORDER_LIMIT_PRICE, "20000"}});
  EXPECT_EQ(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).at(1512), "request-1512");
  EXPECT_EQ(this->service->requestOperationByWsRequestIdByConnectionIdMap.at(connection->id).at(1512), Request::Operation::CREATE_ORDER);
  this->convert(connection, Request::Operation::CANCEL_ORDER, {{CCAPI_EM_ORDER_ID, "123"}}, 1);
  EXPECT_EQ(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).at(1), "request-1");
  EXPECT_EQ(this->service->requestOperationByWsRequestIdByConnectionIdMap.at(connection->id).at(1), Request::Operation::CANCEL_ORDER);
  rj::Document unsupported;
  rj::Document::AllocatorType& unsupportedAllocator = unsupported.GetAllocator();
  Request unsupportedRequest(Request::Operation::GET_ORDER, CCAPI_EXCHANGE_NAME_CRYPTOCOM, "BTC_USDT", "request-unsupported", this->credential);
  EXPECT_THROW(
      this->service->convertRequestForWebsocket(unsupported, unsupportedAllocator, connection, unsupportedRequest, 2, this->now, "BTC_USDT", this->credential),
      std::runtime_error);
  EXPECT_EQ(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).count(2), 0);
  EXPECT_EQ(this->service->requestOperationByWsRequestIdByConnectionIdMap.at(connection->id).count(2), 0);
}

TEST_F(ExecutionManagementServiceCryptocomTest, createEventWebsocketResponse) {
  Subscription subscription(CCAPI_EXCHANGE_NAME_CRYPTOCOM, "BTC_USDT", "ORDER_UPDATE", "", "any");
  auto connection = std::make_shared<WsConnection>();
  connection->id = "ws-connection";
  for (const auto& operation : {Request::Operation::CREATE_ORDER, Request::Operation::CANCEL_ORDER}) {
    this->convert(connection, operation, {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_ID, "123"}});
    const std::string method = operation == Request::Operation::CREATE_ORDER ? "private/create-order" : "private/cancel-order";
    auto event = this->createEvent(
        connection, subscription,
        R"({"id": 1512, "method": ")" + method +
            R"(", "code": 0, "result": {"order_id": "123", "client_oid": "t-client", "quantity": "1", "price": "20000", "instrument_name": "BTC_USDT", "status": "ACTIVE"}})");
    ASSERT_EQ(event.getType(), Event::Type::RESPONSE);
    ASSERT_EQ(event.getMessageList().size(), 1);
    auto message = event.getMessageList().at(0);
    EXPECT_EQ(message.getType(), this->service->requestOperationToMessageTypeMap.at(operation));
    EXPECT_EQ(message.getCorrelationIdList(), std::vector<std::string>{"request-1512"});
    EXPECT_EQ(message.getTimeReceived(), this->now);
    ASSERT_EQ(message.getElementList().size(), 1);
    EXPECT_EQ(message.getElementList().at(0).getValue(CCAPI_EM_ORDER_ID), "123");
    EXPECT_TRUE(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).empty());
    EXPECT_TRUE(this->service->requestOperationByWsRequestIdByConnectionIdMap.at(connection->id).empty());
  }
}

TEST_F(ExecutionManagementServiceCryptocomTest, createEventWebsocketResponseError) {
  Subscription subscription(CCAPI_EXCHANGE_NAME_CRYPTOCOM, "BTC_USDT", "ORDER_UPDATE", "", "any");
  auto connection = std::make_shared<WsConnection>();
  connection->id = "ws-connection";
  this->convert(connection, Request::Operation::CREATE_ORDER, {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_QUANTITY, "1"}});
  auto event =
      this->createEvent(connection, subscription, R"({"id": 1512, "method": "private/create-order", "code": 40013, "message": "INSUFFICIENT_BALANCE"})");
  ASSERT_EQ(event.getType(), Event::Type::RESPONSE);
  ASSERT_EQ(event.getMessageList().size(), 1);
  auto message = event.getMessageList().at(0);
  EXPECT_EQ(message.getType(), Message::Type::RESPONSE_ERROR);
  EXPECT_EQ(message.getCorrelationIdList(), std::vector<std::string>{"request-1512"});
  EXPECT_FALSE(message.getElementList().at(0).getValue(CCAPI_ERROR_MESSAGE).empty());
  EXPECT_TRUE(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).empty());
}

TEST_F(ExecutionManagementServiceCryptocomTest, createEventWebsocketUnknownResponse) {
  Subscription subscription(CCAPI_EXCHANGE_NAME_CRYPTOCOM, "BTC_USDT", "ORDER_UPDATE", "", "any");
  auto connection = std::make_shared<WsConnection>();
  connection->id = "ws-connection";
  this->convert(connection, Request::Operation::CREATE_ORDER, {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_QUANTITY, "1"}});
  for (const auto& textMessage : {std::string(R"({"id": 99, "method": "private/create-order", "code": 0, "result": {"order_id": "123"}})"),
                                  std::string(R"({"id": "not-a-number", "method": "private/create-order", "code": 0, "result": {}})"),
                                  std::string(R"({"method": "private/create-order", "code": 0, "result": {}})")}) {
    auto event = this->createEvent(connection, subscription, textMessage);
    EXPECT_EQ(event.getType(), Event::Type::UNKNOWN);
    EXPECT_TRUE(event.getMessageList().empty());
    EXPECT_EQ(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).count(1512), 1);
  }
  auto event = this->createEvent(connection, subscription, R"({"method": "public/heartbeat", "id": 7})");
  EXPECT_TRUE(event.getMessageList().empty());
}

} /* namespace ccapi */
#endif
#endif
