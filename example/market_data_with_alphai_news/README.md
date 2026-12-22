# Replay Bybit quotes with AlphAI news

Could you have seen a 09:18 UTC article at 10:00? In this synthetic example, AlphAI picked it up at 10:36. The client first saw it at 10:37:00.123456789 UTC.

## Try it offline

You'll need CMake, a C++17 compiler and OpenSSL development files. The first build downloads Boost and RapidJSON. The demo itself needs no network or key. Run these commands from the repository root.

```sh
cmake -S example -B build
cmake --build build --target market_data_with_alphai_news
./build/market_data_with_alphai_news/market_data_with_alphai_news
```

### Expected output (UTC)

```text
2026-12-21T10:00:00.000000000Z bid=100 ask=101
2026-12-21T10:37:00.123456788Z bid=101 ask=102
2026-12-21T10:37:00.123456789Z bid=102 ask=103
2026-12-21T10:37:00.123456790Z bid=103 ask=104 news=0123456789abcdef first_seen=2026-12-21T10:37:00.123456789Z
2026-12-21T10:39:00.123456789Z bid=104 ask=105
```

Both inputs start out of order. Replay sorts them by local receipt time, keeping input order within ties. Each `original.uid` appears once, on the first quote whose `Message::getTimeReceived()` is **strictly later** than the first observation. At equal timestamps we can't tell which arrived first. Here the next quote is one nanosecond later. News with no later quote stays out of the replay.

## Capture a short sample

```sh
./build/market_data_with_alphai_news/market_data_with_alphai_news --live
```

ccapi queues about 10 seconds of public Bybit BTCUSDT spot quotes in memory before printing the replay. No exchange credentials or orders are involved.

For news, set `ALPHAI_API_KEY` in your environment to your own [AlphAI API key](https://alphai.io/developers). Without it you get quotes only. Two seconds into capture the main thread makes one request for `BTC-USD` with `sort=ingested&page_size=5`. It timestamps the whole page after parsing it. Both inputs use the same system clock. Its resolution may be coarser than a nanosecond, and a clock adjustment can distort the order.

The sample can be partial or empty and counts against your plan's quota. The example ignores the cursor. The news request has a five-second deadline, though system DNS cleanup can take longer. The client skips redirects and never retries. If the request fails, you still see any quotes. The program exits with a nonzero status if the request fails or no quotes arrive.
