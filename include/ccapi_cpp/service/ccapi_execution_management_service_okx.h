#pragma once

#ifdef CCAPI_ENABLE_SERVICE_EXECUTION_MANAGEMENT
#ifdef CCAPI_ENABLE_EXCHANGE_OKX
#include "ccapi_cpp/service/ccapi_execution_management_service.h"

namespace ccapi {

class ExecutionManagementServiceOkx : public ExecutionManagementService {
 public:
  ExecutionManagementServiceOkx(std::function<void(Event&, Queue<Event>*)> eventHandler, SessionOptions sessionOptions, SessionConfigs sessionConfigs,
                                ServiceContextPtr serviceContextPtr)
      : ExecutionManagementService(eventHandler, sessionOptions, sessionConfigs, serviceContextPtr) {
    this->exchangeName = CCAPI_EXCHANGE_NAME_OKX;
    this->baseUrlWs = sessionConfigs.getUrlWebsocketBase().at(this->exchangeName) + CCAPI_OKX_PRIVATE_WS_PATH;
    this->baseUrlWsOrderEntry = sessionConfigs.getUrlWebsocketOrderEntryBase().at(this->exchangeName) + CCAPI_OKX_PRIVATE_WS_PATH;
    this->baseUrlRest = sessionConfigs.getUrlRestBase().at(this->exchangeName);
    this->setHostRestFromUrlRest(this->baseUrlRest);
    // this->setHostWsFromUrlWs(this->baseUrlWs);
    // this->setHostWsFromUrlWsOrderEntry(this->baseUrlWsOrderEntry);
    this->apiKeyName = CCAPI_OKX_API_KEY;
    this->apiSecretName = CCAPI_OKX_API_SECRET;
    this->apiPassphraseName = CCAPI_OKX_API_PASSPHRASE;
    this->apiXSimulatedTradingName = CCAPI_OKX_API_X_SIMULATED_TRADING;
    this->setupCredential({this->apiKeyName, this->apiSecretName, this->apiPassphraseName, this->apiXSimulatedTradingName});
    this->createOrderTarget = "/api/v5/trade/order";
    this->amendOrderTarget = "/api/v5/trade/amend-order";
    this->cancelOrderTarget = "/api/v5/trade/cancel-order";
    this->getOrderTarget = "/api/v5/trade/order";
    this->getOpenOrdersTarget = "/api/v5/trade/orders-pending";
    this->getAccountBalancesTarget = "/api/v5/account/balance";
    this->getAccountPositionsTarget = "/api/v5/account/positions";
  }

  virtual ~ExecutionManagementServiceOkx() {}
#ifndef CCAPI_EXPOSE_INTERNAL

 private:
#endif

  void pingOnApplicationLevel(std::shared_ptr<WsConnection> wsConnectionPtr, ErrorCode& ec) override { this->send(wsConnectionPtr, "ping", ec); }

  bool doesHttpBodyContainError(boost::beast::string_view bodyView) override {
    return !std::regex_search(bodyView.begin(), bodyView.end(), std::regex("\"code\":\\s*\"0\""));
  }

  void signReqeustForRestGenericPrivateRequest(http::request<http::string_body>& req, const Request& request, std::string& methodString,
                                               std::string& headerString, std::string& path, std::string& queryString, std::string& body, const TimePoint& now,
                                               const std::map<std::string, std::string>& credential) override {
    auto apiSecret = mapGetWithDefault(credential, this->apiSecretName);
    auto preSignedText = std::string(req.base().at("OK-ACCESS-TIMESTAMP"));
    preSignedText += methodString;
    auto target = path;
    if (!queryString.empty()) {
      target += "?" + queryString;
    }
    preSignedText += target;
    preSignedText += body;
    auto signature = UtilAlgorithm::base64Encode(Hmac::hmac(Hmac::ShaVersion::SHA256, apiSecret, preSignedText));
    if (!headerString.empty()) {
      headerString += "\r\n";
    }
    headerString += "OK-ACCESS-SIGN:" + signature;
  }

  void signRequest(http::request<http::string_body>& req, const std::string& body, const std::map<std::string, std::string>& credential) {
    auto apiSecret = mapGetWithDefault(credential, this->apiSecretName);
    auto preSignedText = std::string(req.base().at("OK-ACCESS-TIMESTAMP"));
    preSignedText += std::string(req.method_string());
    preSignedText += std::string(req.target());
    preSignedText += body;
    auto signature = UtilAlgorithm::base64Encode(Hmac::hmac(Hmac::ShaVersion::SHA256, apiSecret, preSignedText));
    req.set("OK-ACCESS-SIGN", signature);
    req.body() = body;
    req.prepare_payload();
  }

  void appendParam(Request::Operation operation, rj::Value& rjValue, rj::Document::AllocatorType& allocator, const std::map<std::string, std::string>& param,
                   const std::map<std::string, std::string> standardizationMap = {
                       {CCAPI_EM_ORDER_SIDE, "side"},
                       {CCAPI_EM_ORDER_QUANTITY, "sz"},
                       {CCAPI_EM_ORDER_LIMIT_PRICE, "px"},
                       {CCAPI_EM_CLIENT_ORDER_ID, "clOrdId"},
                       {CCAPI_SYMBOL_ID, "instId"},
                       {CCAPI_EM_ORDER_ID, "ordId"},
                   }) {
    for (const auto& kv : param) {
      auto key = standardizationMap.find(kv.first) != standardizationMap.end() ? standardizationMap.at(kv.first) : kv.first;
      auto value = kv.second;
      if (key == "side") {
        value = (value == CCAPI_EM_ORDER_SIDE_BUY || value == "buy") ? "buy" : "sell";
      }
      if (operation == Request::Operation::AMEND_ORDER && key == "cxlOnFail") {
        rjValue.AddMember(rj::Value(key.c_str(), allocator).Move(), rj::Value(value == "true").Move(), allocator);
      } else {
        rjValue.AddMember(rj::Value(key.c_str(), allocator).Move(), rj::Value(value.c_str(), allocator).Move(), allocator);
      }
    }
    if (operation == Request::Operation::CREATE_ORDER && param.find("tag") == param.end()) {
      rjValue.AddMember("tag", CCAPI_OKX_API_BROKER_CODE, allocator);
    }
  }

  void appendParam(std::string& queryString, const std::map<std::string, std::string>& param,
                   const std::map<std::string, std::string> standardizationMap = {}) {
    for (const auto& kv : param) {
      queryString += standardizationMap.find(kv.first) != standardizationMap.end() ? standardizationMap.at(kv.first) : kv.first;
      queryString += "=";
      queryString += Url::urlEncode(kv.second);
      queryString += "&";
    }
  }

  void appendSymbolId(rj::Value& rjValue, rj::Document::AllocatorType& allocator, const std::string& symbolId) {
    rjValue.AddMember("instId", rj::Value(symbolId.c_str(), allocator).Move(), allocator);
  }

  void appendSymbolId(std::string& queryString, const std::string& symbolId) {
    queryString += "instId=";
    queryString += Url::urlEncode(symbolId);
    queryString += "&";
  }

  void convertRequestForRest(http::request<http::string_body>& req, const Request& request, const TimePoint& now, const std::string& symbolId,
                             const std::map<std::string, std::string>& credential) override {
    req.set(beast::http::field::content_type, "application/json");
    auto apiKey = mapGetWithDefault(credential, this->apiKeyName);
    req.set("OK-ACCESS-KEY", apiKey);
    std::string timeStr = UtilTime::getISOTimestamp<std::chrono::milliseconds>(now);
    req.set("OK-ACCESS-TIMESTAMP", timeStr);
    auto apiPassphrase = mapGetWithDefault(credential, this->apiPassphraseName);
    req.set("OK-ACCESS-PASSPHRASE", apiPassphrase);
    auto apiXSimulatedTrading = mapGetWithDefault(credential, this->apiXSimulatedTradingName);
    if (apiXSimulatedTrading == "1") {
      req.set("x-simulated-trading", "1");
    }
    Request::Operation operation = request.getOperation();
    switch (operation) {
      case Request::Operation::GENERIC_PRIVATE_REQUEST: {
        ExecutionManagementService::convertRequestForRestGenericPrivateRequest(req, request, now, symbolId, credential);
      } break;
      case Request::Operation::CREATE_ORDER: {
        req.method(http::verb::post);
        req.target(this->createOrderTarget);
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        rj::Document document;
        document.SetObject();
        rj::Document::AllocatorType& allocator = document.GetAllocator();
        this->appendParam(operation, document, allocator, param);
        if (param.find("tdMode") == param.end()) {
          document.AddMember("tdMode", rj::Value("cash").Move(), allocator);
        }
        if (param.find("ordType") == param.end()) {
          document.AddMember("ordType", rj::Value("limit").Move(), allocator);
        }
        if (!symbolId.empty()) {
          this->appendSymbolId(document, allocator, symbolId);
        }
        rj::StringBuffer stringBuffer;
        rj::Writer<rj::StringBuffer> writer(stringBuffer);
        document.Accept(writer);
        auto body = stringBuffer.GetString();
        this->signRequest(req, body, credential);
      } break;
      case Request::Operation::AMEND_ORDER: {
        req.method(http::verb::post);
        req.target(this->amendOrderTarget);
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        rj::Document document;
        document.SetObject();
        rj::Document::AllocatorType& allocator = document.GetAllocator();
        this->appendParam(operation, document, allocator, param,
                          {
                              {CCAPI_EM_ORDER_QUANTITY, "newSz"},
                              {CCAPI_EM_ORDER_LIMIT_PRICE, "newPx"},
                              {CCAPI_EM_CLIENT_ORDER_ID, "clOrdId"},
                              {CCAPI_SYMBOL_ID, "instId"},
                              {CCAPI_EM_ORDER_ID, "ordId"},
                          });
        if (!symbolId.empty()) {
          this->appendSymbolId(document, allocator, symbolId);
        }
        rj::StringBuffer stringBuffer;
        rj::Writer<rj::StringBuffer> writer(stringBuffer);
        document.Accept(writer);
        auto body = stringBuffer.GetString();
        this->signRequest(req, body, credential);
      } break;
      case Request::Operation::CANCEL_ORDER: {
        req.method(http::verb::post);
        req.target(this->cancelOrderTarget);
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        rj::Document document;
        document.SetObject();
        rj::Document::AllocatorType& allocator = document.GetAllocator();
        this->appendParam(operation, document, allocator, param);
        if (!symbolId.empty()) {
          this->appendSymbolId(document, allocator, symbolId);
        }
        rj::StringBuffer stringBuffer;
        rj::Writer<rj::StringBuffer> writer(stringBuffer);
        document.Accept(writer);
        auto body = stringBuffer.GetString();
        this->signRequest(req, body, credential);
      } break;
      case Request::Operation::GET_ORDER: {
        req.method(http::verb::get);
        std::string queryString;
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        this->appendParam(queryString, param,
                          {
                              {CCAPI_EM_ORDER_ID, "ordId"},
                              {CCAPI_EM_CLIENT_ORDER_ID, "clOrdId"},
                              {CCAPI_SYMBOL_ID, "instId"},
                          });
        if (!symbolId.empty()) {
          this->appendSymbolId(queryString, symbolId);
        }
        if (!queryString.empty() && queryString.back() == '&') {
          queryString.pop_back();
        }
        req.target(queryString.empty() ? this->getOrderTarget : this->getOrderTarget + "?" + queryString);
        this->signRequest(req, "", credential);
      } break;
      case Request::Operation::GET_OPEN_ORDERS: {
        req.method(http::verb::get);
        std::string queryString;
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        this->appendParam(queryString, param,
                          {
                              {CCAPI_EM_ORDER_TYPE, "ordType"},
                              {CCAPI_SYMBOL_ID, "instId"},
                          });
        if (!symbolId.empty()) {
          this->appendSymbolId(queryString, symbolId);
        }
        if (!queryString.empty() && queryString.back() == '&') {
          queryString.pop_back();
        }
        req.target(queryString.empty() ? this->getOpenOrdersTarget : this->getOpenOrdersTarget + "?" + queryString);
        this->signRequest(req, "", credential);
      } break;
      case Request::Operation::GET_ACCOUNT_BALANCES: {
        req.method(http::verb::get);
        req.target(this->getAccountBalancesTarget);
        this->signRequest(req, "", credential);
      } break;
      case Request::Operation::GET_ACCOUNT_POSITIONS: {
        req.method(http::verb::get);
        std::string queryString;
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        this->appendParam(queryString, param);
        req.target(queryString.empty() ? this->getAccountPositionsTarget : this->getAccountPositionsTarget + "?" + queryString);
        this->signRequest(req, "", credential);
      } break;
      default:
        this->convertRequestForRestCustom(req, request, now, symbolId, credential);
    }
  }

  void convertRequestForWebsocket(rj::Document& document, rj::Document::AllocatorType& allocator, std::shared_ptr<WsConnection> wsConnectionPtr,
                                  const Request& request, unsigned long wsRequestId, const TimePoint& now, const std::string& symbolId,
                                  const std::map<std::string, std::string>& credential) override {
    document.SetObject();
    document.AddMember("id", rj::Value(std::to_string(wsRequestId).c_str(), allocator).Move(), allocator);
    this->requestCorrelationIdByWsRequestIdByConnectionIdMap[wsConnectionPtr->id][wsRequestId] = request.getCorrelationId();
    Request::Operation operation = request.getOperation();
    this->requestOperationByWsRequestIdByConnectionIdMap[wsConnectionPtr->id][wsRequestId] = operation;
    switch (operation) {
      case Request::Operation::CREATE_ORDER: {
        document.AddMember("op", rj::Value("order").Move(), allocator);
        rj::Value args(rj::kArrayType);
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        rj::Value arg(rj::kObjectType);
        this->appendParam(operation, arg, allocator, param);
        if (param.find("tdMode") == param.end()) {
          arg.AddMember("tdMode", rj::Value("cash").Move(), allocator);
        }
        if (param.find("ordType") == param.end()) {
          arg.AddMember("ordType", rj::Value("limit").Move(), allocator);
        }
        if (!symbolId.empty()) {
          this->appendSymbolId(arg, allocator, symbolId);
        }
        args.PushBack(arg, allocator);
        document.AddMember("args", args, allocator);
      } break;
      case Request::Operation::CANCEL_ORDER: {
        document.AddMember("op", rj::Value("cancel-order").Move(), allocator);
        rj::Value args(rj::kArrayType);
        const std::map<std::string, std::string> param = request.getFirstParamWithDefault();
        rj::Value arg(rj::kObjectType);
        this->appendParam(operation, arg, allocator, param);
        if (!symbolId.empty()) {
          this->appendSymbolId(arg, allocator, symbolId);
        }
        args.PushBack(arg, allocator);
        document.AddMember("args", args, allocator);
      } break;
      default:
        this->convertRequestForWebsocketCustom(document, allocator, wsConnectionPtr, request, wsRequestId, now, symbolId, credential);
    }
  }

  void extractOrderInfoFromRequest(std::vector<Element>& elementList, const Request& request, const Request::Operation operation,
                                   const rj::Document& document) override {
    this->extractOrderInfoFromRequest(elementList, document);
  }

  void extractOrderInfoFromRequest(std::vector<Element>& elementList, const rj::Document& document) {
    const std::map<std::string_view, std::pair<std::string_view, JsonDataType>>& extractionFieldNameMap = {
        {CCAPI_EM_ORDER_ID, std::make_pair("ordId", JsonDataType::STRING)},
        {CCAPI_EM_CLIENT_ORDER_ID, std::make_pair("clOrdId", JsonDataType::STRING)},
        {CCAPI_EM_ORDER_SIDE, std::make_pair("side", JsonDataType::STRING)},
        {CCAPI_EM_ORDER_QUANTITY, std::make_pair("sz", JsonDataType::STRING)},
        {CCAPI_EM_ORDER_LIMIT_PRICE, std::make_pair("px", JsonDataType::STRING)},
        {CCAPI_EM_ORDER_CUMULATIVE_FILLED_QUANTITY, std::make_pair("accFillSz", JsonDataType::STRING)},
        {CCAPI_EM_ORDER_AVERAGE_FILLED_PRICE, std::make_pair("avgPx", JsonDataType::STRING)},
        {CCAPI_EM_ORDER_STATUS, std::make_pair("state", JsonDataType::STRING)},
        {CCAPI_EM_ORDER_INSTRUMENT, std::make_pair("instId", JsonDataType::STRING)}};
    const rj::Value& data = document["data"];
    if (data.IsObject()) {
      Element element;
      this->extractOrderInfo(element, data, extractionFieldNameMap);
      elementList.emplace_back(std::move(element));
    } else {
      for (const auto& x : data.GetArray()) {
        Element element;
        this->extractOrderInfo(element, x, extractionFieldNameMap);
        elementList.emplace_back(std::move(element));
      }
    }
  }

  void extractAccountInfoFromRequest(std::vector<Element>& elementList, const Request& request, const Request::Operation operation,
                                     const rj::Document& document) override {
    switch (request.getOperation()) {
      case Request::Operation::GET_ACCOUNT_BALANCES: {
        for (const auto& x : document["data"][0]["details"].GetArray()) {
          Element element;
          element.insert(CCAPI_EM_ASSET, x["ccy"].GetString());
          std::string availEq = x["availEq"].GetString();
          element.insert(CCAPI_EM_QUANTITY_AVAILABLE_FOR_TRADING, availEq.empty() ? x["availBal"].GetString() : availEq);
          element.insert(CCAPI_EM_QUANTITY_TOTAL, x["cashBal"].GetString());
          elementList.emplace_back(std::move(element));
        }
      } break;
      case Request::Operation::GET_ACCOUNT_POSITIONS: {
        for (const auto& x : document["data"].GetArray()) {
          Element element;
          element.insert(CCAPI_INSTRUMENT, x["instId"].GetString());
          element.insert(CCAPI_EM_POSITION_SIDE, x["posSide"].GetString());
          std::string positionQuantity = x["pos"].GetString();
          element.insert(CCAPI_EM_POSITION_QUANTITY, positionQuantity);
          element.insert(CCAPI_EM_POSITION_ASSET, x["posCcy"].GetString());
          element.insert(CCAPI_EM_POSITION_MARGIN_TYPE,
                         std::string_view(x["mgnMode"].GetString()) == "cross" ? CCAPI_EM_MARGIN_TYPE_CROSS_MARGIN : CCAPI_EM_MARGIN_TYPE_ISOLATED_MARGIN);
          element.insert(CCAPI_MARGIN_ASSET, x["ccy"].GetString());
          element.insert(CCAPI_EM_POSITION_ENTRY_PRICE, x["avgPx"].GetString());
          element.insert(CCAPI_EM_POSITION_LEVERAGE, x["lever"].GetString());
          elementList.emplace_back(std::move(element));
        }
      } break;
      default:
        CCAPI_LOGGER_FATAL(CCAPI_UNSUPPORTED_VALUE);
    }
  }

  void extractOrderInfo(Element& element, const rj::Value& x,
                        const std::map<std::string_view, std::pair<std::string_view, JsonDataType>>& extractionFieldNameMap,
                        const std::map<std::string_view, std::function<std::string(const std::string&)>> conversionMap = {}) override {
    ExecutionManagementService::extractOrderInfo(element, x, extractionFieldNameMap);
    // {
    //   auto it1 = x.FindMember("accFillSz");
    //   auto it2 = x.FindMember("avgPx");
    //   if (it1 != x.MemberEnd() && it2 != x.MemberEnd()) {
    //     auto it1Str = std::string(it1->value.GetString());
    //     auto it2Str = std::string(it2->value.GetString());
    //     if (!it1Str.empty() && !it2Str.empty()) {
    //       element.insert(CCAPI_EM_ORDER_CUMULATIVE_FILLED_QUOTE_QUANTITY,
    //                      ConvertDecimalToString(Decimal(UtilString::printDoubleScientific(std::stod(it1Str) * std::stod(it2Str)))));
    //     }
    //   }
    // }
  }

  std::vector<std::string> createSendStringListFromSubscription(std::shared_ptr<WsConnection> wsConnectionPtr, const Subscription& subscription,
                                                                const TimePoint& now, const std::map<std::string, std::string>& credential) override {
    std::vector<std::string> sendStringList;
    rj::Document document;
    document.SetObject();
    auto& allocator = document.GetAllocator();
    document.AddMember("op", rj::Value("login").Move(), allocator);
    rj::Value arg(rj::kObjectType);
    auto apiKey = mapGetWithDefault(credential, this->apiKeyName);
    auto apiSecret = mapGetWithDefault(credential, this->apiSecretName);
    auto apiPassphrase = mapGetWithDefault(credential, this->apiPassphraseName);
    std::string ts = std::to_string(std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count());
    arg.AddMember("apiKey", rj::Value(apiKey.c_str(), allocator).Move(), allocator);
    arg.AddMember("passphrase", rj::Value(apiPassphrase.c_str(), allocator).Move(), allocator);
    arg.AddMember("timestamp", rj::Value(ts.c_str(), allocator).Move(), allocator);
    std::string signData = ts + "GET" + "/users/self/verify";
    std::string sign = UtilAlgorithm::base64Encode(Hmac::hmac(Hmac::ShaVersion::SHA256, apiSecret, signData));
    arg.AddMember("sign", rj::Value(sign.c_str(), allocator).Move(), allocator);
    rj::Value args(rj::kArrayType);
    args.PushBack(arg, allocator);
    document.AddMember("args", args, allocator);
    rj::StringBuffer stringBuffer;
    rj::Writer<rj::StringBuffer> writer(stringBuffer);
    document.Accept(writer);
    std::string sendString = stringBuffer.GetString();
    sendStringList.push_back(sendString);
    return sendStringList;
  }

  void onTextMessage(std::shared_ptr<WsConnection> wsConnectionPtr, const Subscription& subscription, boost::beast::string_view textMessageView,
                     const TimePoint& timeReceived) override {
    if (textMessageView != "pong") {
      this->jsonDocumentAllocator.Clear();
      rj::Document document(&this->jsonDocumentAllocator);
      document.Parse<rj::kParseNumbersAsStringsFlag>(textMessageView.data(), textMessageView.size());
      auto it = document.FindMember("event");
      std::string eventStr = it != document.MemberEnd() ? it->value.GetString() : "";
      if (eventStr == "login") {
        Event event;
        event.setType(Event::Type::AUTHORIZATION_STATUS);
        Message message;
        message.setType(Message::Type::AUTHORIZATION_SUCCESS);
        Element element;
        element.insert(CCAPI_CONNECTION_ID, wsConnectionPtr->id);
        element.insert(CCAPI_CONNECTION_URL, wsConnectionPtr->url);
        element.insert(CCAPI_INFO_MESSAGE, textMessageView);
        message.setElementList({element});
        std::vector<Message> messageList;
        messageList.emplace_back(std::move(message));
        event.setMessageList(messageList);
        this->eventHandler(event, nullptr);

        rj::Document document;
        document.SetObject();
        auto& allocator = document.GetAllocator();
        document.AddMember("op", rj::Value("subscribe").Move(), allocator);
        rj::Value args(rj::kArrayType);
        const auto& fieldSet = subscription.getFieldSet();
        const auto& instrumentSet = subscription.getInstrumentSet();
        if (instrumentSet.empty()) {
          if (fieldSet.find(CCAPI_EM_ORDER_UPDATE) != fieldSet.end() || fieldSet.find(CCAPI_EM_PRIVATE_TRADE) != fieldSet.end()) {
            rj::Value arg(rj::kObjectType);
            arg.AddMember("channel", rj::Value("orders").Move(), allocator);
            arg.AddMember("instType", rj::Value("ANY").Move(), allocator);
            args.PushBack(arg, allocator);
          }
          if (fieldSet.find(CCAPI_EM_PRIVATE_TRADE_LITE) != fieldSet.end()) {
            rj::Value arg(rj::kObjectType);
            arg.AddMember("channel", rj::Value("fills").Move(), allocator);
            args.PushBack(arg, allocator);
          }
          if (fieldSet.find(CCAPI_EM_POSITION_UPDATE) != fieldSet.end()) {
            rj::Value arg(rj::kObjectType);
            arg.AddMember("channel", rj::Value("positions").Move(), allocator);
            arg.AddMember("instType", rj::Value("ANY").Move(), allocator);
            args.PushBack(arg, allocator);
          }
        } else {
          for (const auto& instrument : instrumentSet) {
            if (fieldSet.find(CCAPI_EM_ORDER_UPDATE) != fieldSet.end() || fieldSet.find(CCAPI_EM_PRIVATE_TRADE) != fieldSet.end()) {
              rj::Value arg(rj::kObjectType);
              arg.AddMember("channel", rj::Value("orders").Move(), allocator);
              arg.AddMember("instId", rj::Value(instrument.c_str(), allocator).Move(), allocator);
              arg.AddMember("instType", rj::Value("ANY").Move(), allocator);
              args.PushBack(arg, allocator);
            }
            if (fieldSet.find(CCAPI_EM_PRIVATE_TRADE_LITE) != fieldSet.end()) {
              rj::Value arg(rj::kObjectType);
              arg.AddMember("channel", rj::Value("fills").Move(), allocator);
              arg.AddMember("instId", rj::Value(instrument.c_str(), allocator).Move(), allocator);
              args.PushBack(arg, allocator);
            }
            if (fieldSet.find(CCAPI_EM_POSITION_UPDATE) != fieldSet.end()) {
              rj::Value arg(rj::kObjectType);
              arg.AddMember("channel", rj::Value("positions").Move(), allocator);
              arg.AddMember("instId", rj::Value(instrument.c_str(), allocator).Move(), allocator);
              arg.AddMember("instType", rj::Value("ANY").Move(), allocator);
              args.PushBack(arg, allocator);
            }
          }
        }
        if (fieldSet.find(CCAPI_EM_BALANCE_UPDATE) != fieldSet.end()) {
          rj::Value arg(rj::kObjectType);
          arg.AddMember("channel", rj::Value("balance_and_position").Move(), allocator);
          args.PushBack(arg, allocator);
        }
        if (!args.Empty()) {
          document.AddMember("args", args, allocator);
          rj::StringBuffer stringBufferSubscribe;
          rj::Writer<rj::StringBuffer> writerSubscribe(stringBufferSubscribe);
          document.Accept(writerSubscribe);
          std::string sendString = stringBufferSubscribe.GetString();
          ErrorCode ec;

          this->send(wsConnectionPtr, sendString, ec);

          if (ec) {
            this->onError(Event::Type::SUBSCRIPTION_STATUS, Message::Type::SUBSCRIPTION_FAILURE, ec, "subscribe");
          }
        }
      } else {
        Event event = this->createEvent(wsConnectionPtr, subscription, textMessageView, document, eventStr, timeReceived);
        if (!event.getMessageList().empty()) {
          this->eventHandler(event, nullptr);
        }
      }
    }
  }

  Event createEvent(std::shared_ptr<WsConnection> wsConnectionPtr, const Subscription& subscription, const std::string& textMessageView,
                    const rj::Document& document, const std::string& eventStr, const TimePoint& timeReceived) {
    Event event;
    std::vector<Message> messageList;
    Message message;
    message.setTimeReceived(timeReceived);
    const auto& correlationId = subscription.getCorrelationId();
    const auto& fieldSet = subscription.getFieldSet();
    if (eventStr.empty()) {
      auto it = document.FindMember("op");
      std::string op = it != document.MemberEnd() ? it->value.GetString() : "";
      if (op == "order" || op == "cancel-order") {
        unsigned long wsRequestId{};
        bool hasWsRequestId = false;
        auto idIt = document.FindMember("id");
        if (idIt != document.MemberEnd()) {
          if (idIt->value.IsString()) {
            try {
              std::size_t pos{};
              const std::string requestId = idIt->value.GetString();
              wsRequestId = std::stoul(requestId, &pos);
              hasWsRequestId = pos == requestId.size();
            } catch (const std::exception&) {
              hasWsRequestId = false;
            }
          } else if (idIt->value.IsUint64()) {
            wsRequestId = idIt->value.GetUint64();
            hasWsRequestId = true;
          }
        }
        if (!hasWsRequestId) {
          CCAPI_LOGGER_ERROR("received a websocket response without a request id: " + textMessageView);
          return event;
        }
        const auto& requestInfo = this->eraseWebsocketRequestInfo(wsConnectionPtr->id, wsRequestId);
        if (requestInfo.first.empty()) {
          CCAPI_LOGGER_ERROR("received a websocket response for an unknown request id: " + textMessageView);
          return event;
        }
        event.setType(Event::Type::RESPONSE);
        const auto& requestCorrelationId = requestInfo.first;
        auto codeIt = document.FindMember("code");
        bool hasError = codeIt == document.MemberEnd() || !codeIt->value.IsString() || std::string_view(codeIt->value.GetString()) != "0";
        if (!hasError && document.HasMember("data") && document["data"].IsArray() && !document["data"].Empty() && document["data"][0].IsObject()) {
          const rj::Value& data = document["data"][0];
          auto sCodeIt = data.FindMember("sCode");
          hasError = sCodeIt != data.MemberEnd() && sCodeIt->value.IsString() && std::string_view(sCodeIt->value.GetString()) != "0";
        }
        if (hasError) {
          message.setType(Message::Type::RESPONSE_ERROR);
          Element element;
          element.insert(CCAPI_ERROR_MESSAGE, textMessageView);
          message.setElementList({element});
          message.setCorrelationIdList({requestCorrelationId});
          messageList.emplace_back(std::move(message));
        } else {
          std::vector<Element> elementList;
          Request::Operation operation = requestInfo.second;
          if (operation == Request::Operation::UNKNOWN) {
            operation = op == "order" ? Request::Operation::CREATE_ORDER : Request::Operation::CANCEL_ORDER;
          }
          auto messageTypeIt = this->requestOperationToMessageTypeMap.find(operation);
          message.setType(messageTypeIt != this->requestOperationToMessageTypeMap.end() ? messageTypeIt->second : Message::Type::RESPONSE_ERROR);
          this->extractOrderInfoFromRequest(elementList, document);
          message.setElementList(elementList);
          message.setCorrelationIdList({requestCorrelationId});
          messageList.emplace_back(std::move(message));
        }
      } else {
        message.setCorrelationIdList({correlationId});
        const rj::Value& arg = document["arg"];
        const rj::Value& data = document["data"];
        std::string channel = std::string(arg["channel"].GetString());
        event.setType(Event::Type::SUBSCRIPTION_DATA);
        if (channel == "orders") {
          if (fieldSet.find(CCAPI_EM_PRIVATE_TRADE) != fieldSet.end()) {
            for (const auto& x : data.GetArray()) {
              std::string tradeId = x["tradeId"].GetString();
              if (!tradeId.empty()) {
                Message message;
                message.setTimeReceived(timeReceived);
                message.setCorrelationIdList({subscription.getCorrelationId()});
                message.setTime(UtilTime::makeTimePointFromMilliseconds(std::stoll(std::string(x["fillTime"].GetString()))));
                message.setType(Message::Type::EXECUTION_MANAGEMENT_EVENTS_PRIVATE_TRADE);
                std::vector<Element> elementList;
                Element element;
                element.insert(CCAPI_TRADE_ID, tradeId);
                element.insert(CCAPI_EM_ORDER_LAST_EXECUTED_PRICE, x["fillPx"].GetString());
                element.insert(CCAPI_EM_ORDER_LAST_EXECUTED_SIZE, x["fillSz"].GetString());
                element.insert(CCAPI_EM_ORDER_SIDE, std::string_view(x["side"].GetString()) == "buy" ? CCAPI_EM_ORDER_SIDE_BUY : CCAPI_EM_ORDER_SIDE_SELL);
                element.insert(CCAPI_EM_POSITION_SIDE, x["posSide"].GetString());
                element.insert(CCAPI_IS_MAKER, std::string_view(x["execType"].GetString()) == "M" ? "1" : "0");
                element.insert(CCAPI_EM_ORDER_ID, x["ordId"].GetString());
                element.insert(CCAPI_EM_CLIENT_ORDER_ID, x["clOrdId"].GetString());
                element.insert(CCAPI_EM_ORDER_INSTRUMENT, x["instId"].GetString());
                element.insert(CCAPI_EM_ORDER_FEE_QUANTITY, x["fillFee"].GetString());
                element.insert(CCAPI_EM_ORDER_FEE_ASSET, x["fillFeeCcy"].GetString());
                elementList.emplace_back(std::move(element));
                message.setElementList(elementList);
                messageList.emplace_back(std::move(message));
              }
            }
          }
          if (fieldSet.find(CCAPI_EM_ORDER_UPDATE) != fieldSet.end()) {
            for (const auto& x : data.GetArray()) {
              Message message;
              message.setTimeReceived(timeReceived);
              message.setCorrelationIdList({subscription.getCorrelationId()});
              message.setTime(UtilTime::makeTimePointFromMilliseconds(std::stoll(std::string(x["uTime"].GetString()))));
              message.setType(Message::Type::EXECUTION_MANAGEMENT_EVENTS_ORDER_UPDATE);
              const std::map<std::string_view, std::pair<std::string_view, JsonDataType>>& extractionFieldNameMap = {
                  {CCAPI_EM_ORDER_ID, std::make_pair("ordId", JsonDataType::STRING)},
                  {CCAPI_EM_CLIENT_ORDER_ID, std::make_pair("clOrdId", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_SIDE, std::make_pair("side", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_LIMIT_PRICE, std::make_pair("px", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_QUANTITY, std::make_pair("sz", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_CUMULATIVE_FILLED_QUANTITY, std::make_pair("accFillSz", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_AVERAGE_FILLED_PRICE, std::make_pair("avgPx", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_STATUS, std::make_pair("state", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_CUMULATIVE_FEE_QUANTITY, std::make_pair("fee", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_FEE_ASSET, std::make_pair("feeCcy", JsonDataType::STRING)},
                  {CCAPI_EM_ORDER_INSTRUMENT, std::make_pair("instId", JsonDataType::STRING)},
                  {CCAPI_TRADE_ID, std::make_pair("tradeId", JsonDataType::STRING)},
              };
              Element info;
              this->extractOrderInfo(info, x, extractionFieldNameMap);
              std::vector<Element> elementList;
              elementList.emplace_back(std::move(info));
              message.setElementList(elementList);
              messageList.emplace_back(std::move(message));
            }
          }
        } else if (channel == "fills") {
          for (const auto& x : data.GetArray()) {
            Message message;
            message.setTimeReceived(timeReceived);
            message.setCorrelationIdList({subscription.getCorrelationId()});
            message.setTime(UtilTime::makeTimePointFromMilliseconds(std::stoll(std::string(x["ts"].GetString()))));
            message.setType(Message::Type::EXECUTION_MANAGEMENT_EVENTS_PRIVATE_TRADE_LITE);
            std::vector<Element> elementList;
            Element element;
            element.insert(CCAPI_TRADE_ID, x["tradeId"].GetString());
            element.insert(CCAPI_EM_ORDER_LAST_EXECUTED_PRICE, x["fillPx"].GetString());
            element.insert(CCAPI_EM_ORDER_LAST_EXECUTED_SIZE, x["fillSz"].GetString());
            element.insert(CCAPI_EM_ORDER_SIDE, std::string_view(x["side"].GetString()) == "buy" ? CCAPI_EM_ORDER_SIDE_BUY : CCAPI_EM_ORDER_SIDE_SELL);
            element.insert(CCAPI_IS_MAKER, std::string_view(x["execType"].GetString()) == "M" ? "1" : "0");
            element.insert(CCAPI_EM_ORDER_ID, x["ordId"].GetString());
            element.insert(CCAPI_EM_ORDER_INSTRUMENT, x["instId"].GetString());
            elementList.emplace_back(std::move(element));
            message.setElementList(elementList);
            messageList.emplace_back(std::move(message));
          }
        } else if (channel == "balance_and_position") {
          for (const auto& x : data.GetArray()) {
            Message message;
            message.setTimeReceived(timeReceived);
            message.setCorrelationIdList({subscription.getCorrelationId()});
            message.setTime(TimePoint(std::chrono::milliseconds(std::stoll(x["pTime"].GetString()))));
            message.setType(Message::Type::EXECUTION_MANAGEMENT_EVENTS_BALANCE_UPDATE);
            std::vector<Element> elementList;
            for (const auto& y : x["balData"].GetArray()) {
              Element element;
              element.insert(CCAPI_EM_ASSET, y["ccy"].GetString());
              element.insert(CCAPI_EM_QUANTITY_TOTAL, y["cashBal"].GetString());
              elementList.emplace_back(std::move(element));
            }
            message.setElementList(elementList);
            messageList.emplace_back(std::move(message));
          }
        } else if (channel == "positions") {
          for (const auto& x : data.GetArray()) {
            Message message;
            message.setTimeReceived(timeReceived);
            message.setCorrelationIdList({subscription.getCorrelationId()});
            message.setTime(TimePoint(std::chrono::milliseconds(std::stoll(x["uTime"].GetString()))));
            message.setType(Message::Type::EXECUTION_MANAGEMENT_EVENTS_POSITION_UPDATE);
            std::vector<Element> elementList;
            Element element;
            element.insert(CCAPI_INSTRUMENT, x["instId"].GetString());
            element.insert(CCAPI_EM_POSITION_SIDE, x["posSide"].GetString());
            element.insert(CCAPI_EM_POSITION_QUANTITY, x["pos"].GetString());
            element.insert(CCAPI_EM_POSITION_ASSET, x["posCcy"].GetString());
            element.insert(CCAPI_EM_POSITION_MARGIN_TYPE,
                           std::string_view(x["mgnMode"].GetString()) == "cross" ? CCAPI_EM_MARGIN_TYPE_CROSS_MARGIN : CCAPI_EM_MARGIN_TYPE_ISOLATED_MARGIN);
            element.insert(CCAPI_MARGIN_ASSET, x["ccy"].GetString());
            element.insert(CCAPI_EM_POSITION_ENTRY_PRICE, x["avgPx"].GetString());
            element.insert(CCAPI_EM_UNREALIZED_PNL, x["upl"].GetString());
            elementList.emplace_back(std::move(element));
            message.setElementList(elementList);
            messageList.emplace_back(std::move(message));
          }
        }
      }
    } else if (eventStr == "subscribe") {
      event.setType(Event::Type::SUBSCRIPTION_STATUS);
      message.setType(Message::Type::SUBSCRIPTION_STARTED);
      message.setCorrelationIdList({correlationId});
      Element element;
      element.insert(CCAPI_INFO_MESSAGE, textMessageView);
      message.setElementList({element});
      messageList.emplace_back(std::move(message));
    } else if (eventStr == "error") {
      event.setType(Event::Type::SUBSCRIPTION_STATUS);
      message.setType(Message::Type::SUBSCRIPTION_FAILURE);
      message.setCorrelationIdList({correlationId});
      Element element;
      element.insert(CCAPI_ERROR_MESSAGE, textMessageView);
      message.setElementList({element});
      messageList.emplace_back(std::move(message));
    }
    event.setMessageList(messageList);
    return event;
  }

  std::string apiXSimulatedTradingName;
};

} /* namespace ccapi */
#endif
#endif
