#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <future>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "boost/asio/bind_executor.hpp"
#include "boost/asio/ssl/host_name_verification.hpp"
#include "boost/asio/use_future.hpp"
#include "ccapi_cpp/ccapi_session.h"
#include "rapidjson/document.h"

namespace ccapi {

Logger* Logger::logger = nullptr;

struct Quote {
  TimePoint received;
  std::string bid;
  std::string ask;
};

struct News {
  TimePoint received;
  std::string uid;
};

void replay(std::vector<Quote> quotes, std::vector<News> news) {
  const auto earlier = [](const auto& a, const auto& b) { return a.received < b.received; };
  std::stable_sort(quotes.begin(), quotes.end(), earlier);
  std::stable_sort(news.begin(), news.end(), earlier);
  std::set<std::string> seen;
  auto next = news.begin();
  for (const auto& quote : quotes) {
    std::cout << UtilTime::getISOTimestamp(quote.received) << " bid=" << quote.bid << " ask=" << quote.ask;
    // With equal timestamps we can't prove the client had the news yet.
    while (next != news.end() && next->received < quote.received) {
      if (seen.insert(next->uid).second) {
        std::cout << " news=" << next->uid << " first_seen=" << UtilTime::getISOTimestamp(next->received);
      }
      ++next;
    }
    std::cout << '\n';
  }
}

std::vector<std::string> parseUids(const std::string& body) {
  rapidjson::Document page;
  page.Parse<rapidjson::kParseIterativeFlag>(body.data(), body.size());
  if (body.find('\0') != std::string::npos || page.HasParseError() || !page.IsObject() || !page.HasMember("results") || !page["results"].IsArray()) {
    throw std::invalid_argument("Invalid news page");
  }
  std::vector<std::string> uids;
  for (const auto& item : page["results"].GetArray()) {
    if (!item.IsObject() || !item.HasMember("original") || !item["original"].IsObject() || !item["original"].HasMember("uid")) {
      throw std::invalid_argument("Missing article uid");
    }
    const auto& value = item["original"]["uid"];
    if (!value.IsString() || value.GetStringLength() != 16 || std::string(value.GetString(), 16).find_first_not_of("0123456789abcdef") != std::string::npos) {
      throw std::invalid_argument("Invalid article uid");
    }
    uids.emplace_back(value.GetString(), 16);
  }
  return uids;
}

void offline() {
  const auto page = R"({"results":[{"original":{"uid":"0123456789abcdef","time_published":"2026-12-21T09:18:00Z","created_at":"2026-12-21T10:36:00Z"}}],
                        "next_cursor":"opaque"})";
  const auto uid = parseUids(page).at(0);
  const auto first = UtilTime::parse("2026-12-21T10:37:00.123456789Z");
  const auto tick = std::chrono::nanoseconds(1);
  // Both recordings are deliberately out of order. The second poll repeats the article.
  replay({{first + tick, "103", "104"},
          {UtilTime::parse("2026-12-21T10:00:00Z"), "100", "101"},
          {first - tick, "101", "102"},
          {first, "102", "103"},
          {first + std::chrono::minutes(2), "104", "105"}},
         {{first + std::chrono::minutes(1), uid}, {first, uid}});
}

bool fetchNews(const std::string& key, std::vector<News>& news) {
  if (key.find_first_of("\r\n") != std::string::npos) {
    throw std::invalid_argument("Invalid API key");
  }
  const std::string host = "api.alphai.io";
  net::io_context io;
  ssl::context tls(ssl::context::tls_client);
  tls.set_default_verify_paths();
  tls.set_verify_mode(ssl::verify_peer);
  tcp::resolver resolver(io);
  ssl::stream<tcp::socket> stream(io, tls);
  stream.set_verify_callback(ssl::host_name_verification(host));
  if (!SSL_set_tlsext_host_name(stream.native_handle(), host.c_str())) {
    throw std::runtime_error("SNI failed");
  }
  http::request<http::empty_body> request(http::verb::get, "/api/news/?symbol=BTC-USD&sort=ingested&page_size=5", 11);
  request.set(http::field::host, host);
  request.set(http::field::authorization, "Bearer " + key);
  request.keep_alive(false);
  beast::flat_buffer buffer;
  http::response_parser<http::string_body> parser;
  parser.body_limit(1024 * 1024);

  // Drive the news connection on the main thread with one deadline for all operations.
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  auto wait = [&](auto result) {
    io.restart();
    io.run_until(deadline);
    if (result.wait_until(deadline) != std::future_status::ready) {
      throw std::runtime_error("News request timed out");
    }
    return result.get();
  };
  auto token = net::bind_executor(io.get_executor(), net::use_future);
  auto endpoints = wait(resolver.async_resolve(host, "443", token));
  wait(net::async_connect(stream.next_layer(), endpoints, token));
  wait(stream.async_handshake(ssl::stream_base::client, token));
  wait(http::async_write(stream, request, token));
  wait(http::async_read(stream, buffer, parser, token));
  const auto& response = parser.get();
  if (response.result_int() != 200) {
    std::cerr << "AlphAI HTTP " << response.result_int() << ". Skipping news.\n";
    return false;
  }
  const auto uids = parseUids(response.body());
  const auto observed = UtilTime::now();
  for (const auto& uid : uids) {
    news.push_back({observed, uid});
  }
  if (uids.empty()) {
    std::cerr << "Empty news page.\n";
  }
  return true;
}

bool live() {
  const char* key = std::getenv("ALPHAI_API_KEY");
  ServiceContext context;
  context.sslContextPtr->set_default_verify_paths();
  context.sslContextPtr->set_verify_mode(ssl::verify_peer);
  context.sslContextPtr->set_verify_callback(ssl::host_name_verification("stream.bybit.com"));
  // In batching mode ccapi queues events on its own thread while we fetch news.
  Session session(SessionOptions(), SessionConfigs(), nullptr, nullptr, &context);
  Subscription subscription("bybit", "BTCUSDT", "MARKET_DEPTH");
  subscription.setInstrumentType("spot");
  session.subscribe(subscription);
  std::vector<News> news;
  bool ok = true;
  context.start();
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  if (!key || !*key) {
    std::cerr << "ALPHAI_API_KEY unset. Quotes only.\n";
  } else {
    std::this_thread::sleep_for(std::chrono::seconds(2));
    try {
      ok = fetchNews(key, news);
    } catch (const std::exception&) {
      std::cerr << "News request failed or invalid response. Skipping news.\n";
      ok = false;
    }
  }
  std::this_thread::sleep_until(end);
  session.stop();
  context.stop();

  std::vector<Quote> quotes;
  for (const auto& event : session.getEventQueue().purge()) {
    if (event.getType() != Event::Type::SUBSCRIPTION_DATA) {
      continue;
    }
    for (const auto& message : event.getMessageList()) {
      Quote quote{message.getTimeReceived(), "", ""};
      for (const auto& element : message.getElementList()) {
        quote.bid = element.getValue(CCAPI_BEST_BID_N_PRICE, quote.bid);
        quote.ask = element.getValue(CCAPI_BEST_ASK_N_PRICE, quote.ask);
      }
      if (!quote.bid.empty() && !quote.ask.empty()) {
        quotes.push_back(quote);
      }
    }
  }
  if (quotes.empty()) {
    std::cerr << "No Bybit quotes received.\n";
    return false;
  }
  replay(std::move(quotes), std::move(news));
  return ok;
}

} /* namespace ccapi */

int main(int argc, char** argv) {
  if (argc == 1) {
    ccapi::offline();
    return EXIT_SUCCESS;
  }
  if (argc == 2 && std::string(argv[1]) == "--live") {
    try {
      return ccapi::live() ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception&) {
      std::cerr << "Could not run live capture.\n";
      return EXIT_FAILURE;
    }
  }
  std::cerr << "Usage: market_data_with_alphai_news [--live]\n";
  return EXIT_FAILURE;
}
