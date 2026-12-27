#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <time.h>
#include "config.h"
#include "diag.h"

extern AppConfig         g_config;
extern MarketData        g_market;
extern SemaphoreHandle_t g_marketMutex;
extern volatile bool     g_portalMode;
extern volatile bool     g_klineRefreshReq;
extern volatile bool     g_sourceSwitchReq;
extern volatile bool     g_tzRefreshReq;

namespace MarketEngine {

enum ActiveFeed : uint8_t {
  FEED_BINANCE = 0,
  FEED_OKX     = 1
};

struct CandleSeries {
  Candle   candles[MAX_CANDLES];
  uint8_t  count     = 0;
  uint32_t fetchedMs = 0;
  bool     valid     = false;
};

struct Trend24hSeries {
  double   closes[MAX_CANDLES];
  uint8_t  count     = 0;
  uint32_t fetchedMs = 0;
  bool     valid     = false;
};

constexpr uint32_t TREND_24H_TTL_MS = 300000UL;  // 5 minutes

static WebSocketsClient s_ws;
static TaskHandle_t     s_netTaskHandle             = nullptr;
static ActiveFeed       s_currentFeed               = FEED_BINANCE;
static bool             s_wsStarted                 = false;
static uint8_t          s_wsFailCount               = 0;
static uint32_t         s_lastTickRxMs              = 0;
static uint32_t         s_lastRestPollMs            = 0;
static uint32_t         s_lastAnyKlineMs            = 0;
static uint32_t         s_lastOkxPingMs             = 0;
static uint32_t         s_lastWifiAttemptMs         = 0;
static bool             s_ntpConfigured             = false;
static bool             s_wifiToastPending          = false;
static char             s_wifiIpStr[24]             = "";
static CandleSeries     s_klineCache[TF_COUNT];
static uint32_t         s_lastTfAttemptMs[TF_COUNT] = {0, 0, 0, 0};
static Trend24hSeries   s_trend24h;
static uint32_t         s_lastTrend24hAttemptMs     = 0;

inline uint32_t klineTtlMs(KlineInterval tf) {
  switch (tf) {
    case TF_1D: return 900000UL;    // 15 minutes
    case TF_1W: return 3600000UL;   // 1 hour
    case TF_1M: return 7200000UL;   // 2 hours
    case TF_1Y: return 21600000UL;  // 6 hours
    default:    return 900000UL;
  }
}

inline void copyMarketSnapshot(MarketData& out, KlineInterval desiredTf) {
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    out = g_market;
    uint8_t idx = (uint8_t)desiredTf;
    if (idx < TF_COUNT && s_klineCache[idx].valid && s_klineCache[idx].count > 0) {
      memcpy(out.candles, s_klineCache[idx].candles, sizeof(Candle) * s_klineCache[idx].count);
      out.candleCount = s_klineCache[idx].count;
      out.candleTf    = desiredTf;
    } else {
      out.candleCount = 0;
      out.candleTf    = desiredTf;
    }
    if (s_trend24h.valid && s_trend24h.count > 0) {
      memcpy(out.trend24h, s_trend24h.closes, sizeof(double) * s_trend24h.count);
      out.trend24hCount = s_trend24h.count;
    } else {
      out.trend24hCount = 0;
    }
    xSemaphoreGive(g_marketMutex);
  }
}

inline bool isKlineCached(KlineInterval tf) {
  uint8_t idx = (uint8_t)tf;
  if (idx >= TF_COUNT) return false;
  bool ok = false;
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    ok = (s_klineCache[idx].valid && s_klineCache[idx].count > 0);
    xSemaphoreGive(g_marketMutex);
  }
  return ok;
}

inline bool getLatestPrice(double& outPrice) {
  bool ok = false;
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    ok = g_market.hasData;
    outPrice = g_market.price;
    xSemaphoreGive(g_marketMutex);
  }
  return ok;
}

inline void getDiagnostics(bool& wsUp, char* srcBuf, size_t srcLen) {
  wsUp = false;
  if (srcLen > 0) srcBuf[0] = '\0';
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    wsUp = g_market.wsConnected;
    snprintf(srcBuf, srcLen, "%s", g_market.activeSource);
    xSemaphoreGive(g_marketMutex);
  }
}

inline void getCacheDiagnostics(uint8_t& trendPts, uint8_t klineCounts[TF_COUNT]) {
  trendPts = 0;
  for (uint8_t i = 0; i < TF_COUNT; ++i) klineCounts[i] = 0;
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
    trendPts = s_trend24h.valid ? s_trend24h.count : 0;
    for (uint8_t i = 0; i < TF_COUNT; ++i) {
      klineCounts[i] = s_klineCache[i].valid ? s_klineCache[i].count : 0;
    }
    xSemaphoreGive(g_marketMutex);
  }
}

inline TaskHandle_t getNetworkTaskHandle() {
  return s_netTaskHandle;
}

inline uint32_t getLastUpdateMs() {
  uint32_t ms = 0;
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
    ms = g_market.lastUpdateMs;
    xSemaphoreGive(g_marketMutex);
  }
  return ms;
}

inline bool consumeWifiConnectedToast(char* outIp, size_t len) {
  if (!s_wifiToastPending) return false;
  s_wifiToastPending = false;
  snprintf(outIp, len, "%s", s_wifiIpStr);
  return true;
}

inline void configureNtp(int8_t tzHours) {
  long gmtOffsetSec = (long)tzHours * 3600L;
  configTime(gmtOffsetSec, 0, "ntp.aliyun.com", "cn.pool.ntp.org", "pool.ntp.org");
  s_ntpConfigured = true;
}

static void updateTickerLocked(double price, double open24, double high24, double low24,
                               double vol24, double quoteVol24, const char* src, bool fromWs) {
  if (price <= 0.0) return;

  uint32_t now = millis();
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    if (g_market.hasData && g_market.price > 0.0) {
      if (price > g_market.price + 0.005) {
        g_market.lastTickDir = 1;
        g_market.lastTickMs  = now;
      } else if (price < g_market.price - 0.005) {
        g_market.lastTickDir = -1;
        g_market.lastTickMs  = now;
      }
    }

    g_market.price          = price;
    if (open24 > 0.0) {
      g_market.open24h      = open24;
      g_market.change24h    = price - open24;
      g_market.changePct24h = ((price - open24) / open24) * 100.0;
    }
    if (high24 > 0.0)     g_market.high24h        = high24;
    if (low24 > 0.0)      g_market.low24h         = low24;
    if (vol24 > 0.0)      g_market.volume24h      = vol24;
    if (quoteVol24 > 0.0) g_market.quoteVolume24h = quoteVol24;

    g_market.hasData      = true;
    g_market.lastUpdateMs = now;
    if (fromWs) g_market.wsConnected = true;
    snprintf(g_market.activeSource, sizeof(g_market.activeSource), "%s", src);

    // Live-update rightmost candle across all cached timeframes
    for (uint8_t tf = 0; tf < TF_COUNT; ++tf) {
      if (s_klineCache[tf].valid && s_klineCache[tf].count > 0) {
        Candle& last = s_klineCache[tf].candles[s_klineCache[tf].count - 1];
        last.close = price;
        if (price > last.high) last.high = price;
        if (price < last.low)  last.low  = price;
      }
    }
    if (s_trend24h.valid && s_trend24h.count > 0) {
      s_trend24h.closes[s_trend24h.count - 1] = price;
    }

    xSemaphoreGive(g_marketMutex);
  }
  s_lastTickRxMs = now;
}

static bool httpsGetJson(const char* url, JsonDocument& doc, const JsonDocument* filter = nullptr) {
  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(6000);

  HTTPClient http;
  http.setReuse(false);
  http.setConnectTimeout(4500);
  http.setTimeout(6000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(client, url)) {
    Diag::onHttpFail();
    return false;
  }

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[HTTP] GET %s -> %d\n", url, code);
    Diag::onHttpFail();
    http.end();
    client.stop();
    return false;
  }

  String payload = http.getString();
  http.end();
  client.stop();
  if (payload.isEmpty()) {
    Serial.printf("[HTTP] Empty body (%s) heap=%u\n", url, ESP.getFreeHeap());
    Diag::onHttpFail();
    return false;
  }

  DeserializationError err = filter
      ? deserializeJson(doc, payload, DeserializationOption::Filter(*filter))
      : deserializeJson(doc, payload);
  if (err) {
    Serial.printf("[JSON] Parse error (%s, len=%u, heap=%u): %s\n",
                  url, payload.length(), ESP.getFreeHeap(), err.c_str());
    Diag::onHttpFail();
    return false;
  }
  return true;
}

static bool fetchRestTicker(ActiveFeed feed) {
  JsonDocument doc;
  if (feed == FEED_BINANCE) {
    if (!httpsGetJson("https://data-api.binance.vision/api/v3/ticker/24hr?symbol=BTCUSDT", doc)) {
      return false;
    }
    double price = atof(doc["lastPrice"] | "0");
    double open  = atof(doc["openPrice"] | "0");
    double high  = atof(doc["highPrice"] | "0");
    double low   = atof(doc["lowPrice"] | "0");
    double vol   = atof(doc["volume"] | "0");
    double qvol  = atof(doc["quoteVolume"] | "0");
    if (price <= 0.0) return false;
    updateTickerLocked(price, open, high, low, vol, qvol, "BN", false);
    return true;
  } else {
    if (!httpsGetJson("https://www.okx.com/api/v5/market/ticker?instId=BTC-USDT", doc)) {
      return false;
    }
    JsonArray arr = doc["data"].as<JsonArray>();
    if (arr.isNull() || arr.size() == 0) return false;
    JsonObject t = arr[0];
    double price = atof(t["last"] | "0");
    double open  = atof(t["open24h"] | "0");
    double high  = atof(t["high24h"] | "0");
    double low   = atof(t["low24h"] | "0");
    double vol   = atof(t["vol24h"] | "0");
    double qvol  = atof(t["volCcy24h"] | "0");
    if (price <= 0.0) return false;
    updateTickerLocked(price, open, high, low, vol, qvol, "OKX", false);
    return true;
  }
}

static void appendMonthlyToYearly(Candle* out, uint8_t& count, int& curYear,
                                  long long tsMs, double o, double h, double l, double c, double v) {
  if (c <= 0.0 || tsMs <= 0) return;
  time_t sec = (time_t)(tsMs / 1000LL);
  struct tm utcTm;
  gmtime_r(&sec, &utcTm);
  int yr = utcTm.tm_year + 1900;

  if (count == 0 || yr != curYear) {
    if (count >= MAX_CANDLES) return;
    out[count].open   = o;
    out[count].high   = h;
    out[count].low    = l;
    out[count].close  = c;
    out[count].volume = v;
    curYear = yr;
    count++;
  } else {
    Candle& yrC = out[count - 1];
    if (h > yrC.high) yrC.high = h;
    if (l < yrC.low)  yrC.low  = l;
    yrC.close   = c;
    yrC.volume += v;
  }
}

static bool fetchKlines(ActiveFeed feed, KlineInterval tf) {
  JsonDocument doc;
  static Candle temp[MAX_CANDLES];
  uint8_t count = 0;
  int curYear = -1;

  if (feed == FEED_BINANCE) {
    char url[128];
    uint16_t lim = (tf == TF_1Y) ? 150 : MAX_CANDLES;
    snprintf(url, sizeof(url),
             "https://data-api.binance.vision/api/v3/klines?symbol=BTCUSDT&interval=%s&limit=%u",
             binanceIntervalParam(tf), lim);
    if (!httpsGetJson(url, doc)) return false;

    JsonArray rows = doc.as<JsonArray>();
    if (rows.isNull() || rows.size() == 0) return false;
    for (JsonArray row : rows) {
      double o = atof(row[1] | "0");
      double h = atof(row[2] | "0");
      double l = atof(row[3] | "0");
      double c = atof(row[4] | "0");
      double v = atof(row[5] | "0");
      if (tf == TF_1Y) {
        long long tsMs = row[0].is<const char*>() ? atoll(row[0] | "0") : row[0].as<long long>();
        appendMonthlyToYearly(temp, count, curYear, tsMs, o, h, l, c, v);
      } else {
        if (count >= MAX_CANDLES) break;
        temp[count].open   = o;
        temp[count].high   = h;
        temp[count].low    = l;
        temp[count].close  = c;
        temp[count].volume = v;
        if (temp[count].close > 0.0) count++;
      }
    }
  } else {
    char url[128];
    uint16_t lim = (tf == TF_1Y) ? 100 : MAX_CANDLES;
    snprintf(url, sizeof(url),
             "https://www.okx.com/api/v5/market/candles?instId=BTC-USDT&bar=%s&limit=%u",
             okxBarLabel(tf), lim);
    if (!httpsGetJson(url, doc)) return false;

    JsonArray rows = doc["data"].as<JsonArray>();
    if (rows.isNull() || rows.size() == 0) return false;
    int total = (tf == TF_1Y) ? (int)rows.size() : min((int)rows.size(), (int)MAX_CANDLES);
    // OKX returns newest candle at index 0 -> reverse so index 0 is oldest
    for (int i = total - 1; i >= 0; --i) {
      JsonArray row = rows[i];
      double o = atof(row[1] | "0");
      double h = atof(row[2] | "0");
      double l = atof(row[3] | "0");
      double c = atof(row[4] | "0");
      double v = atof(row[5] | "0");
      if (tf == TF_1Y) {
        long long tsMs = row[0].is<const char*>() ? atoll(row[0] | "0") : row[0].as<long long>();
        appendMonthlyToYearly(temp, count, curYear, tsMs, o, h, l, c, v);
      } else {
        if (count >= MAX_CANDLES) break;
        temp[count].open   = o;
        temp[count].high   = h;
        temp[count].low    = l;
        temp[count].close  = c;
        temp[count].volume = v;
        if (temp[count].close > 0.0) count++;
      }
    }
  }

  if (count == 0) return false;
  uint8_t tfIdx = (uint8_t)tf;
  if (tfIdx < TF_COUNT && xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    CandleSeries& slot = s_klineCache[tfIdx];
    memcpy(slot.candles, temp, sizeof(Candle) * count);
    slot.count     = count;
    slot.fetchedMs = millis();
    slot.valid     = true;
    if (g_market.hasData && g_market.price > 0.0) {
      Candle& last = slot.candles[count - 1];
      last.close = g_market.price;
      if (g_market.price > last.high) last.high = g_market.price;
      if (g_market.price < last.low)  last.low  = g_market.price;
    }
    xSemaphoreGive(g_marketMutex);
  }
  Serial.printf("[KLINE] Cached %u candles (%s, %s) heap=%u\n",
                count, intervalLabel(tf), feed == FEED_BINANCE ? "BN" : "OKX", ESP.getFreeHeap());
  return true;
}

static bool fetchKlinesWithFallback(ActiveFeed primary, KlineInterval tf) {
  if (fetchKlines(primary, tf)) return true;
  if (g_config.exchangePref == EXCH_AUTO) {
    ActiveFeed alt = (primary == FEED_BINANCE) ? FEED_OKX : FEED_BINANCE;
    return fetchKlines(alt, tf);
  }
  return false;
}

static bool fetchTrend24h(ActiveFeed feed) {
  JsonDocument doc;
  double temp[MAX_CANDLES];
  uint8_t count = 0;

  if (feed == FEED_BINANCE) {
    char url[128];
    snprintf(url, sizeof(url),
             "https://data-api.binance.vision/api/v3/klines?symbol=BTCUSDT&interval=30m&limit=%u",
             MAX_CANDLES);
    if (!httpsGetJson(url, doc)) return false;

    JsonArray rows = doc.as<JsonArray>();
    if (rows.isNull() || rows.size() == 0) return false;
    for (JsonArray row : rows) {
      if (count >= MAX_CANDLES) break;
      double c = atof(row[4] | "0");
      if (c > 0.0) temp[count++] = c;
    }
  } else {
    char url[128];
    snprintf(url, sizeof(url),
             "https://www.okx.com/api/v5/market/candles?instId=BTC-USDT&bar=30m&limit=%u",
             MAX_CANDLES);
    if (!httpsGetJson(url, doc)) return false;

    JsonArray rows = doc["data"].as<JsonArray>();
    if (rows.isNull() || rows.size() == 0) return false;
    int total = min((int)rows.size(), (int)MAX_CANDLES);
    for (int i = total - 1; i >= 0; --i) {
      JsonArray row = rows[i];
      double c = atof(row[4] | "0");
      if (c > 0.0) temp[count++] = c;
    }
  }

  if (count < 2) return false;
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    memcpy(s_trend24h.closes, temp, sizeof(double) * count);
    s_trend24h.count     = count;
    s_trend24h.fetchedMs = millis();
    s_trend24h.valid     = true;
    if (g_market.hasData && g_market.price > 0.0) {
      s_trend24h.closes[count - 1] = g_market.price;
    }
    xSemaphoreGive(g_marketMutex);
  }
  Serial.printf("[TREND] Cached %u pts (24H, %s) heap=%u\n",
                count, feed == FEED_BINANCE ? "BN" : "OKX", ESP.getFreeHeap());
  return true;
}

static bool fetchTrend24hWithFallback(ActiveFeed primary) {
  if (fetchTrend24h(primary)) return true;
  if (g_config.exchangePref == EXCH_AUTO) {
    ActiveFeed alt = (primary == FEED_BINANCE) ? FEED_OKX : FEED_BINANCE;
    return fetchTrend24h(alt);
  }
  return false;
}

static void onWsEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      s_wsFailCount++;
      Diag::onWsDisconnect();
      if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        g_market.wsConnected = false;
        xSemaphoreGive(g_marketMutex);
      }
      Serial.printf("[WS] Disconnected (fails=%u)\n", s_wsFailCount);
      break;

    case WStype_CONNECTED:
      s_wsFailCount = 0;
      s_lastOkxPingMs = millis();
      if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        g_market.wsConnected = true;
        xSemaphoreGive(g_marketMutex);
      }
      Serial.printf("[WS] Connected (%s)\n", s_currentFeed == FEED_BINANCE ? "BN" : "OKX");
      if (s_currentFeed == FEED_OKX) {
        s_ws.sendTXT("{\"op\":\"subscribe\",\"args\":[{\"channel\":\"tickers\",\"instId\":\"BTC-USDT\"}]}");
      }
      break;

    case WStype_TEXT: {
      if (length == 4 && strncmp((const char*)payload, "pong", 4) == 0) {
        break;
      }
      JsonDocument doc;
      if (deserializeJson(doc, payload, length)) break;

      if (s_currentFeed == FEED_BINANCE) {
        double price = atof(doc["c"] | "0");
        if (price > 0.0) {
          double open  = atof(doc["o"] | "0");
          double high  = atof(doc["h"] | "0");
          double low   = atof(doc["l"] | "0");
          double vol   = atof(doc["v"] | "0");
          double qvol  = atof(doc["q"] | "0");
          updateTickerLocked(price, open, high, low, vol, qvol, "BN", true);
        }
      } else {
        JsonArray arr = doc["data"].as<JsonArray>();
        if (!arr.isNull() && arr.size() > 0) {
          JsonObject t = arr[0];
          double price = atof(t["last"] | "0");
          if (price > 0.0) {
            double open  = atof(t["open24h"] | "0");
            double high  = atof(t["high24h"] | "0");
            double low   = atof(t["low24h"] | "0");
            double vol   = atof(t["vol24h"] | "0");
            double qvol  = atof(t["volCcy24h"] | "0");
            updateTickerLocked(price, open, high, low, vol, qvol, "OKX", true);
          }
        }
      }
      break;
    }

    case WStype_ERROR:
      s_wsFailCount++;
      break;

    default:
      break;
  }
}

static ActiveFeed resolvePreferredFeed() {
  if (g_config.exchangePref == EXCH_OKX) return FEED_OKX;
  return FEED_BINANCE;
}

static void startWebSocket(ActiveFeed feed) {
  Diag::setNetStage(Diag::NET_WS_START);
  if (s_wsStarted) {
    s_ws.disconnect();
    vTaskDelay(pdMS_TO_TICKS(80));
  }
  s_currentFeed = feed;
  s_wsFailCount = 0;

  if (feed == FEED_BINANCE) {
    s_ws.beginSSL("data-stream.binance.vision", 443, "/ws/btcusdt@miniTicker", "", "");
    s_ws.enableHeartbeat(20000, 5000, 2);
  } else {
    s_ws.enableHeartbeat(0, 0, 0);
    s_ws.beginSSL("ws.okx.com", 8443, "/ws/v5/public", "", "");
  }
  s_ws.onEvent(onWsEvent);
  s_ws.setReconnectInterval(4000);
  s_wsStarted = true;
  Serial.printf("[WS] Starting SSL stream (%s)\n", feed == FEED_BINANCE ? "BN" : "OKX");
}

static void stopWebSocket() {
  if (s_wsStarted) {
    s_ws.disconnect();
    s_wsStarted = false;
  }
  if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    g_market.wsConnected = false;
    xSemaphoreGive(g_marketMutex);
  }
}

static void networkTask(void* /*param*/) {
  bool wasConnected = false;

  for (;;) {
    if (g_portalMode || g_config.wifiSsid.isEmpty()) {
      Diag::setNetStage(Diag::NET_IDLE);
      stopWebSocket();
      wasConnected = false;
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }

    wl_status_t st = WiFi.status();
    if (st != WL_CONNECTED) {
      Diag::setNetStage(Diag::NET_WIFI_CONN);
      if (wasConnected) {
        wasConnected = false;
        Diag::onWifiDisconnect();
        stopWebSocket();
      }
      uint32_t now = millis();
      if (s_lastWifiAttemptMs == 0 || (now - s_lastWifiAttemptMs) > 15000) {
        WiFi.persistent(false);
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);
        WiFi.begin(g_config.wifiSsid.c_str(), g_config.wifiPass.c_str());
        s_lastWifiAttemptMs = now;
        Serial.printf("[WIFI] Connecting to '%s'...\n", g_config.wifiSsid.c_str());
      }
      vTaskDelay(pdMS_TO_TICKS(150));
      continue;
    }

    // Just connected to Wi-Fi
    if (!wasConnected) {
      wasConnected = true;
      snprintf(s_wifiIpStr, sizeof(s_wifiIpStr), "%s", WiFi.localIP().toString().c_str());
      s_wifiToastPending = true;
      Serial.printf("[WIFI] Connected! IP=%s RSSI=%d\n", s_wifiIpStr, WiFi.RSSI());

      configureNtp(g_config.tzOffsetHours);
      ActiveFeed initFeed = resolvePreferredFeed();
      Diag::setNetStage(Diag::NET_HTTP_TICKER);
      if (!fetchRestTicker(initFeed) && g_config.exchangePref == EXCH_AUTO) {
        initFeed = (initFeed == FEED_BINANCE) ? FEED_OKX : FEED_BINANCE;
        fetchRestTicker(initFeed);
      }
      startWebSocket(initFeed);
      s_lastRestPollMs = millis();
      s_lastAnyKlineMs = 0;  // Immediately start silent 1D -> 1W -> 1M -> 1Y prefetch
    }

    if (g_tzRefreshReq) {
      g_tzRefreshReq = false;
      configureNtp(g_config.tzOffsetHours);
    }

    if (g_sourceSwitchReq) {
      g_sourceSwitchReq = false;
      if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        for (uint8_t i = 0; i < TF_COUNT; ++i) {
          s_klineCache[i].fetchedMs = 0;  // Keep stale bars visible until refreshed
        }
        s_trend24h.fetchedMs = 0;
        xSemaphoreGive(g_marketMutex);
      }
      ActiveFeed nextFeed = resolvePreferredFeed();
      Diag::setNetStage(Diag::NET_HTTP_TICKER);
      fetchRestTicker(nextFeed);
      Diag::setNetStage(Diag::NET_HTTP_KLINE);
      fetchKlinesWithFallback(nextFeed, g_config.klineInterval);
      s_lastTfAttemptMs[(uint8_t)g_config.klineInterval] = millis();
      s_lastAnyKlineMs = millis();
      startWebSocket(nextFeed);
    }

    if (g_klineRefreshReq) {
      g_klineRefreshReq = false;
      KlineInterval tf = g_config.klineInterval;
      Diag::setNetStage(Diag::NET_HTTP_KLINE);
      fetchKlinesWithFallback(s_currentFeed, tf);
      s_lastTfAttemptMs[(uint8_t)tf] = millis();
      s_lastAnyKlineMs = millis();
    }

    Diag::setNetStage(Diag::NET_WS_LOOP);
    s_ws.loop();
    uint32_t now = millis();

    // OKX requires text "ping" heartbeat
    if (s_wsStarted && s_currentFeed == FEED_OKX && (now - s_lastOkxPingMs) > 20000) {
      s_ws.sendTXT("ping");
      s_lastOkxPingMs = now;
    }

    // Auto failover if primary WebSocket keeps failing or goes quiet
    if (g_config.exchangePref == EXCH_AUTO) {
      bool stale = (s_lastTickRxMs > 0) && ((now - s_lastTickRxMs) > 25000);
      if (s_wsFailCount >= 3 || stale) {
        ActiveFeed alt = (s_currentFeed == FEED_BINANCE) ? FEED_OKX : FEED_BINANCE;
        Serial.printf("[WS] Failover to %s\n", alt == FEED_BINANCE ? "BN" : "OKX");
        Diag::onFailover();
        s_lastTickRxMs = now;
        Diag::setNetStage(Diag::NET_HTTP_TICKER);
        fetchRestTicker(alt);
        startWebSocket(alt);
      }
    }

    // REST fallback polling whenever WS is disconnected or quiet > 10s
    bool wsUp = false;
    if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      wsUp = g_market.wsConnected;
      xSemaphoreGive(g_marketMutex);
    }
    if ((!wsUp || (now - s_lastTickRxMs) > 10000) && (now - s_lastRestPollMs) > 5000) {
      s_lastRestPollMs = now;
      Diag::setNetStage(Diag::NET_HTTP_TICKER);
      if (!fetchRestTicker(s_currentFeed) && g_config.exchangePref == EXCH_AUTO) {
        ActiveFeed alt = (s_currentFeed == FEED_BINANCE) ? FEED_OKX : FEED_BINANCE;
        fetchRestTicker(alt);
      }
    }

    // Paced background prefetch & TTL refresh (24H intraday trend first, then 1D/1W/1M/1Y)
    if (s_lastAnyKlineMs == 0 || (now - s_lastAnyKlineMs) > 1200) {
      bool needTrend24h = false;
      if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        needTrend24h = !s_trend24h.valid || ((now - s_trend24h.fetchedMs) > TREND_24H_TTL_MS);
        xSemaphoreGive(g_marketMutex);
      }
      if (needTrend24h && (s_lastTrend24hAttemptMs == 0 || (now - s_lastTrend24hAttemptMs) > 15000)) {
        Diag::setNetStage(Diag::NET_HTTP_TREND);
        fetchTrend24hWithFallback(s_currentFeed);
        uint32_t doneMs = millis();
        s_lastTrend24hAttemptMs = doneMs;
        s_lastAnyKlineMs = doneMs;
      } else {
        KlineInterval order[TF_COUNT] = {
          g_config.klineInterval, TF_1D, TF_1W, TF_1M
        };
        // Ensure TF_1Y is included cleanly even when active tf != TF_1Y
        KlineInterval allTfs[TF_COUNT] = {TF_1D, TF_1W, TF_1M, TF_1Y};
        int targetIdx = -1;
        // Check active timeframe first, then all remaining slots
        for (uint8_t pass = 0; pass < TF_COUNT + 1; ++pass) {
          uint8_t idx = (pass == 0) ? (uint8_t)order[0] : (uint8_t)allTfs[pass - 1];
          if (idx >= TF_COUNT) continue;
          bool need = false;
          if (xSemaphoreTake(g_marketMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            const CandleSeries& slot = s_klineCache[idx];
            need = !slot.valid || ((now - slot.fetchedMs) > klineTtlMs((KlineInterval)idx));
            xSemaphoreGive(g_marketMutex);
          }
          if (need && (s_lastTfAttemptMs[idx] == 0 || (now - s_lastTfAttemptMs[idx]) > 15000)) {
            targetIdx = idx;
            break;
          }
        }
        if (targetIdx >= 0) {
          Diag::setNetStage(Diag::NET_HTTP_KLINE);
          fetchKlinesWithFallback(s_currentFeed, (KlineInterval)targetIdx);
          uint32_t doneMs = millis();
          s_lastTfAttemptMs[targetIdx] = doneMs;
          s_lastAnyKlineMs = doneMs;
        }
      }
    }

    Diag::setNetStage(Diag::NET_IDLE);
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

inline void startNetworkTask() {
  xTaskCreatePinnedToCore(networkTask, "net_task", 12288, nullptr, 1, &s_netTaskHandle, 0);
}

}  // namespace MarketEngine
