#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "boost/asio/ssl/host_name_verification.hpp"
#include "ccapi_cpp/ccapi_session.h"
#include "rapidjson/document.h"

// This example subscribes to BTCUSDT quotes and prints the daily mentions and the daily sentiment of BTC from the AssetFeed API next to them.
// Set the environment variable ASSETFEED_API_KEY to get the AssetFeed numbers. The quotes work without it.
// The daily data is published with a delay and the current UTC day is not complete, so the last full day is used.

namespace ccapi {

Logger* Logger::logger = nullptr;  // This line is needed.

struct ChartPoint {
  std::string date;  // YYYY-MM-DD in UTC.
  bool hasValue;     // false when the API returns null.
  double value;
};

struct ChartResult {
  bool ok = false;
  std::string error;  // Set when ok is false.
  std::vector<ChartPoint> series;
};

// Reads {"success":false,"error":{"code":"...","message":"..."}} and returns the message, or an empty string.
std::string parseErrorMessage(const std::string& body) {
  rapidjson::Document document;
  document.Parse<rapidjson::kParseNumbersAsStringsFlag>(body.c_str());
  if (document.HasParseError() || !document.IsObject() || !document.HasMember("error") || !document["error"].IsObject()) {
    return "";
  }
  const auto& error = document["error"];
  return error.HasMember("message") && error["message"].IsString() ? error["message"].GetString() : "";
}

std::string describeHttpError(unsigned int status, const std::string& serverMessage, const std::string& retryAfter) {
  std::string detail = serverMessage.empty() ? "" : " Server message: " + serverMessage;
  switch (status) {
    case 401:
      return "AssetFeed rejected the API key (HTTP 401). Check the value of ASSETFEED_API_KEY." + detail;
    case 403:
      return "The API key does not allow this history depth (HTTP 403)." + detail;
    case 422:
      return "AssetFeed does not know this asset (HTTP 422)." + detail;
    case 429:
      return "The AssetFeed rate limit is reached (HTTP 429). Try again later." + (retryAfter.empty() ? "" : " Retry after " + retryAfter + " seconds.") +
             detail;
    default:
      return "AssetFeed returned an unexpected HTTP status " + std::to_string(status) + "." + detail;
  }
}

// Sends one HTTPS GET request with Boost.Beast, which ccapi already uses. The certificate and the host name are verified.
ChartResult fetchChartData(const std::string& apiKey, const std::string& assetClass, const std::string& identifier, const std::string& kind, int days) {
  ChartResult result;
  const std::string host = "api.assetfeed.com";
  const std::string target = "/api/v2/get_chart_data?class=" + assetClass + "&identifier=" + identifier + "&kind=" + kind + "&days=" + std::to_string(days);
  std::string body;
  unsigned int status = 0;
  std::string retryAfter;
  try {
    boost::asio::io_context ioContext;
    boost::asio::ssl::context sslContext(boost::asio::ssl::context::tls_client);
    sslContext.set_default_verify_paths();
    sslContext.set_verify_mode(boost::asio::ssl::verify_peer);
    boost::asio::ip::tcp::resolver resolver(ioContext);
    boost::beast::ssl_stream<boost::beast::tcp_stream> stream(ioContext, sslContext);
    if (!SSL_set_tlsext_host_name(stream.native_handle(), host.c_str())) {
      throw boost::system::system_error(static_cast<int>(::ERR_get_error()), boost::asio::error::get_ssl_category());
    }
    stream.set_verify_callback(boost::asio::ssl::host_name_verification(host));
    boost::beast::get_lowest_layer(stream).expires_after(std::chrono::seconds(15));
    boost::beast::get_lowest_layer(stream).connect(resolver.resolve(host, "443"));
    stream.handshake(boost::asio::ssl::stream_base::client);
    boost::beast::http::request<boost::beast::http::empty_body> request(boost::beast::http::verb::get, target, 11);
    request.set(boost::beast::http::field::host, host);
    request.set(boost::beast::http::field::user_agent, "ccapi-example");
    request.set(boost::beast::http::field::accept, "application/json");
    request.set("X-Api-Token", apiKey);
    boost::beast::http::write(stream, request);
    boost::beast::flat_buffer buffer;
    boost::beast::http::response<boost::beast::http::string_body> response;
    boost::beast::http::read(stream, buffer, response);
    status = response.result_int();
    body = response.body();
    retryAfter = std::string(response.base()["Retry-After"]);
    boost::beast::error_code ec;
    stream.shutdown(ec);  // Errors on close do not matter here.
  } catch (const std::exception& e) {
    result.error = std::string("Could not reach AssetFeed (network error): ") + e.what();
    return result;
  }
  if (status != 200) {
    result.error = describeHttpError(status, parseErrorMessage(body), retryAfter);
    return result;
  }
  rapidjson::Document document;
  document.Parse(body.c_str());
  if (document.HasParseError() || !document.IsObject() || !document.HasMember("data") || !document["data"].IsObject() ||
      !document["data"].HasMember("series") || !document["data"]["series"].IsArray()) {
    result.error = "AssetFeed returned a response in an unexpected format.";
    return result;
  }
  for (const auto& item : document["data"]["series"].GetArray()) {
    if (!item.IsObject() || !item.HasMember("date") || !item["date"].IsString() || !item.HasMember("value")) {
      result.error = "AssetFeed returned a series point in an unexpected format.";
      return result;
    }
    ChartPoint point{item["date"].GetString(), false, 0};
    if (item["value"].IsNumber()) {
      point.hasValue = true;
      point.value = item["value"].GetDouble();
    } else if (!item["value"].IsNull()) {
      result.error = "AssetFeed returned a series value in an unexpected format.";
      return result;
    }
    result.series.push_back(point);
  }
  result.ok = true;
  return result;
}

// Returns the point with the latest date that is before today (UTC), or nullptr. The rows are compared by date, not by position.
const ChartPoint* findLastFullDay(const std::vector<ChartPoint>& series, const std::string& todayUtc) {
  const ChartPoint* last = nullptr;
  for (const auto& point : series) {
    if (point.date < todayUtc && (last == nullptr || point.date > last->date)) {
      last = &point;
    }
  }
  return last;
}

void printAssetFeedNumbers(const std::string& apiKey) {
  const std::string todayUtc = UtilTime::getISOTimestamp(UtilTime::now()).substr(0, 10);
  ChartResult mentions = fetchChartData(apiKey, "crypto", "BTC", "mentions", 7);
  ChartResult index = fetchChartData(apiKey, "crypto", "BTC", "index", 7);
  if (!mentions.ok) {
    std::cout << "AssetFeed mentions: " << mentions.error << std::endl;
  } else if (const ChartPoint* point = findLastFullDay(mentions.series, todayUtc)) {
    std::cout << "AssetFeed BTC mentions on " << point->date
              << " (UTC): " << (point->hasValue ? std::to_string(static_cast<long long>(point->value)) : "no data") << std::endl;
  } else {
    std::cout << "AssetFeed mentions: no full day is available yet." << std::endl;
  }
  if (!index.ok) {
    std::cout << "AssetFeed sentiment: " << index.error << std::endl;
  } else if (const ChartPoint* point = findLastFullDay(index.series, todayUtc)) {
    std::cout << "AssetFeed BTC sentiment on " << point->date << " (UTC): ";
    if (point->hasValue) {
      std::cout << point->value << " (0 = very bearish, 100 = very bullish)" << std::endl;
    } else {
      std::cout << "not enough posts" << std::endl;  // null means too few posts, it is not zero.
    }
  } else {
    std::cout << "AssetFeed sentiment: no full day is available yet." << std::endl;
  }
}

class MyEventHandler : public EventHandler {
 public:
  void processEvent(const Event& event, Session* sessionPtr) override {
    if (event.getType() == Event::Type::SUBSCRIPTION_STATUS) {
      std::cout << "Received an event of type SUBSCRIPTION_STATUS:\n" + event.toPrettyString(2, 2) << std::endl;
    } else if (event.getType() == Event::Type::SUBSCRIPTION_DATA) {
      for (const auto& message : event.getMessageList()) {
        std::cout << std::string("Best bid and ask at ") + UtilTime::getISOTimestamp(message.getTime()) + " are:" << std::endl;
        for (const auto& element : message.getElementList()) {
          // They key std::string_view is created from a string literal and therefore is safe, because string
          // literals have static storage duration, meaning they live for the entire duration of the program.
          const std::map<std::string_view, std::string>& elementNameValueMap = element.getNameValueMap();
          std::cout << "  " + toString(elementNameValueMap) << std::endl;
        }
      }
    }
  }
};

} /* namespace ccapi */

using ::ccapi::MyEventHandler;
using ::ccapi::Session;
using ::ccapi::SessionConfigs;
using ::ccapi::SessionOptions;
using ::ccapi::Subscription;
using ::ccapi::toString;

int main(int argc, char** argv) {
  const char* apiKeyEnv = std::getenv("ASSETFEED_API_KEY");
  const std::string apiKey = apiKeyEnv == nullptr ? "" : apiKeyEnv;
  if (apiKey.empty()) {
    std::cout << "ASSETFEED_API_KEY is not set, so the AssetFeed mentions and sentiment are skipped. Set it to your AssetFeed API key to see them."
              << std::endl;
  } else {
    ::ccapi::printAssetFeedNumbers(apiKey);
  }
  SessionOptions sessionOptions;
  SessionConfigs sessionConfigs;
  MyEventHandler eventHandler;
  Session session(sessionOptions, sessionConfigs, &eventHandler);
  Subscription subscription("bybit", "BTCUSDT", "MARKET_DEPTH");
  session.subscribe(subscription);
  std::this_thread::sleep_for(std::chrono::seconds(10));
  session.stop();
  std::cout << "Bye" << std::endl;
  return EXIT_SUCCESS;
}
