#ifdef CCAPI_ENABLE_SERVICE_EXECUTION_MANAGEMENT
#ifdef CCAPI_ENABLE_EXCHANGE_BYBIT
// clang-format off
#include "gtest/gtest.h"
#include "ccapi_cpp/ccapi_test_execution_management_helper.h"
#include "ccapi_cpp/service/ccapi_execution_management_service_bybit.h"
// clang-format on

namespace ccapi {

class ExecutionManagementServiceBybitTest : public ::testing::Test {
 public:
  void SetUp() override {
    this->service = std::make_shared<ExecutionManagementServiceBybit>([](Event&, Queue<Event>*) {}, SessionOptions(), SessionConfigs(), &this->serviceContext);
    this->credential = {{CCAPI_BYBIT_API_KEY, "test-key"}, {CCAPI_BYBIT_API_SECRET, "test-secret"}};
    this->now = UtilTime::makeTimePointFromMilliseconds(1499827319000LL);
  }

  std::shared_ptr<WsConnection> createOrderEntryConnection() {
    auto connection = std::make_shared<WsConnection>();
    connection->id = "ws-connection";
    connection->path = CCAPI_BYBIT_WS_ORDER_ENTRY_PATH;
    return connection;
  }

  void convert(const std::shared_ptr<WsConnection>& connection, Request::Operation operation, const std::map<std::string, std::string>& param,
               unsigned long wsRequestId = 1) {
    Request request(operation, CCAPI_EXCHANGE_NAME_BYBIT, "BTCUSDT", "request-" + std::to_string(wsRequestId), this->credential);
    request.appendParam(param);
    rj::Document document;
    rj::Document::AllocatorType& allocator = document.GetAllocator();
    this->service->convertRequestForWebsocket(document, allocator, connection, request, wsRequestId, this->now, "BTCUSDT", this->credential);
  }

  std::string convertRequest(const std::shared_ptr<WsConnection>& connection, Request::Operation operation, const std::map<std::string, std::string>& param,
                             unsigned long wsRequestId = 1) {
    Request request(operation, CCAPI_EXCHANGE_NAME_BYBIT, "BTCUSDT", "request-" + std::to_string(wsRequestId), this->credential);
    request.appendParam(param);
    rj::Document document;
    rj::Document::AllocatorType& allocator = document.GetAllocator();
    this->service->convertRequestForWebsocket(document, allocator, connection, request, wsRequestId, this->now, "BTCUSDT", this->credential);
    rj::StringBuffer stringBuffer;
    rj::Writer<rj::StringBuffer> writer(stringBuffer);
    document.Accept(writer);
    return stringBuffer.GetString();
  }

  Event createEvent(const std::shared_ptr<WsConnection>& connection, const std::string& textMessage) {
    rj::Document document;
    document.Parse<rj::kParseNumbersAsStringsFlag>(textMessage.c_str());
    return this->service->createEvent(connection, this->subscription, textMessage, document, this->now);
  }

  ServiceContext serviceContext;
  std::shared_ptr<ExecutionManagementServiceBybit> service{nullptr};
  std::map<std::string, std::string> credential;
  TimePoint now{};
  Subscription subscription{CCAPI_EXCHANGE_NAME_BYBIT, "BTCUSDT", "ORDER_UPDATE", "", "any"};
};

TEST_F(ExecutionManagementServiceBybitTest, convertRequestForWebsocketRecordsRequest) {
  auto connection = this->createOrderEntryConnection();
  this->convert(connection, Request::Operation::CREATE_ORDER,
                {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_QUANTITY, "0.02"}, {CCAPI_EM_ORDER_LIMIT_PRICE, "25000"}});
  EXPECT_EQ(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).at(1), "request-1");
}

TEST_F(ExecutionManagementServiceBybitTest, convertRequestForWebsocketAmendOrder) {
  auto connection = this->createOrderEntryConnection();
  const auto sendString = this->convertRequest(connection, Request::Operation::AMEND_ORDER,
                                               {{CCAPI_EM_ORDER_ID, "123"}, {CCAPI_EM_ORDER_QUANTITY, "0.03"}, {CCAPI_EM_ORDER_LIMIT_PRICE, "26000"}});
  rj::Document document;
  document.Parse<rj::kParseNumbersAsStringsFlag>(sendString.c_str());
  ASSERT_TRUE(document.IsObject());
  EXPECT_EQ(std::string(document["op"].GetString()), "order.amend");
  EXPECT_EQ(std::string(document["reqId"].GetString()), "1");
  ASSERT_TRUE(document["args"].IsArray());
  ASSERT_EQ(document["args"].Size(), 1);
  const auto& arg = document["args"][0];
  EXPECT_EQ(std::string(arg["category"].GetString()), "spot");
  EXPECT_EQ(std::string(arg["symbol"].GetString()), "BTCUSDT");
  EXPECT_EQ(std::string(arg["orderId"].GetString()), "123");
  EXPECT_EQ(std::string(arg["qty"].GetString()), "0.03");
  EXPECT_EQ(std::string(arg["price"].GetString()), "26000");
  EXPECT_EQ(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).at(1), "request-1");
}

TEST_F(ExecutionManagementServiceBybitTest, createEventWebsocketResponse) {
  auto connection = this->createOrderEntryConnection();
  for (const auto& operation : {Request::Operation::CREATE_ORDER, Request::Operation::AMEND_ORDER, Request::Operation::CANCEL_ORDER}) {
    this->convert(connection, operation, {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_ID, "123"}});
    const std::string op = operation == Request::Operation::CREATE_ORDER  ? "order.create"
                           : operation == Request::Operation::AMEND_ORDER ? "order.amend"
                                                                          : "order.cancel";
    auto event = this->createEvent(connection, R"({"retCode":0,"retMsg":"OK","op":")" + op +
                                                   R"(","reqId":"1","result":{"orderId":"1517567648038502400","orderLinkId":"client-1"},"retExtInfo":{}})");
    ASSERT_EQ(event.getType(), Event::Type::RESPONSE);
    ASSERT_EQ(event.getMessageList().size(), 1);
    const auto& message = event.getMessageList().at(0);
    EXPECT_EQ(message.getType(), this->service->requestOperationToMessageTypeMap.at(operation));
    EXPECT_EQ(message.getCorrelationIdList(), std::vector<std::string>{"request-1"});
    EXPECT_EQ(message.getTimeReceived(), this->now);
    ASSERT_EQ(message.getElementList().size(), 1);
    EXPECT_EQ(message.getElementList().at(0).getValue(CCAPI_EM_ORDER_ID), "1517567648038502400");
    EXPECT_EQ(message.getElementList().at(0).getValue(CCAPI_EM_CLIENT_ORDER_ID), "client-1");
    EXPECT_TRUE(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).empty());
  }
}

TEST_F(ExecutionManagementServiceBybitTest, createEventWebsocketResponseWithDataPayload) {
  auto connection = this->createOrderEntryConnection();
  this->convert(connection, Request::Operation::CREATE_ORDER,
                {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_QUANTITY, "0.02"}, {CCAPI_EM_ORDER_LIMIT_PRICE, "25000"}});
  auto event = this->createEvent(connection, R"({"retCode":0,"retMsg":"OK","op":"order.create","reqId":"1","data":{"orderId":"9","orderLinkId":"c"}})");
  ASSERT_EQ(event.getType(), Event::Type::RESPONSE);
  ASSERT_EQ(event.getMessageList().size(), 1);
  const auto& message = event.getMessageList().at(0);
  EXPECT_EQ(message.getType(), Message::Type::CREATE_ORDER);
  ASSERT_EQ(message.getElementList().size(), 1);
  EXPECT_EQ(message.getElementList().at(0).getValue(CCAPI_EM_ORDER_ID), "9");
  EXPECT_EQ(message.getElementList().at(0).getValue(CCAPI_EM_CLIENT_ORDER_ID), "c");
}

TEST_F(ExecutionManagementServiceBybitTest, createEventWebsocketResponseError) {
  auto connection = this->createOrderEntryConnection();
  this->convert(connection, Request::Operation::CREATE_ORDER,
                {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_QUANTITY, "0.02"}, {CCAPI_EM_ORDER_LIMIT_PRICE, "25000"}});
  auto event = this->createEvent(connection, R"({"retCode":170131,"retMsg":"Insufficient balance","op":"order.create","reqId":"1","result":{}})");
  ASSERT_EQ(event.getType(), Event::Type::RESPONSE);
  ASSERT_EQ(event.getMessageList().size(), 1);
  const auto& message = event.getMessageList().at(0);
  EXPECT_EQ(message.getType(), Message::Type::RESPONSE_ERROR);
  EXPECT_EQ(message.getCorrelationIdList(), std::vector<std::string>{"request-1"});
  EXPECT_FALSE(message.getElementList().at(0).getValue(CCAPI_ERROR_MESSAGE).empty());
  EXPECT_TRUE(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).empty());
}

TEST_F(ExecutionManagementServiceBybitTest, createEventWebsocketUnknownResponse) {
  auto connection = this->createOrderEntryConnection();
  this->convert(connection, Request::Operation::CREATE_ORDER,
                {{CCAPI_EM_ORDER_SIDE, CCAPI_EM_ORDER_SIDE_BUY}, {CCAPI_EM_ORDER_QUANTITY, "0.02"}, {CCAPI_EM_ORDER_LIMIT_PRICE, "25000"}});
  for (const auto& textMessage : {std::string(R"({"retCode":0,"retMsg":"OK","op":"order.create","reqId":"99","result":{"orderId":"1"}})"),
                                  std::string(R"({"retCode":0,"retMsg":"OK","op":"order.create","reqId":"not-a-number","result":{"orderId":"1"}})"),
                                  std::string(R"({"retCode":0,"retMsg":"OK","op":"order.create","result":{"orderId":"1"}})")}) {
    auto event = this->createEvent(connection, textMessage);
    EXPECT_EQ(event.getType(), Event::Type::UNKNOWN);
    EXPECT_TRUE(event.getMessageList().empty());
    EXPECT_EQ(this->service->requestCorrelationIdByWsRequestIdByConnectionIdMap.at(connection->id).count(1), 1);
  }
}

}  // namespace ccapi
#endif
#endif
