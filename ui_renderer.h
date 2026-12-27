#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <math.h>
#include "config.h"
#include "display_driver.h"

namespace UiRenderer {

static char     s_toastText[40] = "";
static uint32_t s_toastUntilMs  = 0;

inline void showToast(const char* msg, uint32_t durationMs = 1600) {
  snprintf(s_toastText, sizeof(s_toastText), "%s", msg);
  s_toastUntilMs = millis() + durationMs;
}

inline bool isToastActive() {
  return s_toastText[0] != '\0' && (int32_t)(millis() - s_toastUntilMs) < 0;
}

inline int getCachedRssi() {
  static int      s_rssi     = -100;
  static uint32_t s_lastRead = 0;
  uint32_t now = millis();
  if (s_lastRead == 0 || (now - s_lastRead) >= 2000) {
    s_lastRead = now;
    s_rssi = (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : -100;
  }
  return s_rssi;
}

inline uint32_t getCachedBatMv() {
  static uint32_t s_mv       = 0;
  static uint32_t s_lastRead = 0;
  uint32_t now = millis();
  if (s_lastRead == 0 || (now - s_lastRead) >= 2000) {
    s_lastRead = now;
    s_mv = analogReadMilliVolts(PIN_BAT_VOLT) * 2;
  }
  return s_mv;
}

inline void formatWithCommas(long long whole, char* out, size_t len) {
  char raw[32];
  bool neg = (whole < 0);
  unsigned long long absVal = neg ? (unsigned long long)(-whole) : (unsigned long long)whole;
  snprintf(raw, sizeof(raw), "%llu", absVal);

  size_t slen = strlen(raw);
  char tmp[40];
  size_t pos = 0;
  if (neg) tmp[pos++] = '-';
  for (size_t i = 0; i < slen; ++i) {
    if (i > 0 && ((slen - i) % 3 == 0)) {
      tmp[pos++] = ',';
    }
    tmp[pos++] = raw[i];
  }
  tmp[pos] = '\0';
  snprintf(out, len, "%s", tmp);
}

inline void formatPriceParts(double price, char* intPart, size_t intLen, char* decPart, size_t decLen) {
  if (price < 0.0) price = 0.0;
  long long cents = llround(price * 100.0);
  long long whole = cents / 100;
  int frac        = (int)(cents % 100);
  char commaBuf[32];
  formatWithCommas(whole, commaBuf, sizeof(commaBuf));
  snprintf(intPart, intLen, "$%s", commaBuf);
  snprintf(decPart, decLen, ".%02d", frac);
}

inline void formatSignedDollars(double val, char* out, size_t len) {
  long long whole = llround(val);
  char commaBuf[32];
  if (whole >= 0) {
    formatWithCommas(whole, commaBuf, sizeof(commaBuf));
    snprintf(out, len, "+$%s", commaBuf);
  } else {
    formatWithCommas(-whole, commaBuf, sizeof(commaBuf));
    snprintf(out, len, "-$%s", commaBuf);
  }
}

inline void formatCompactUsd(double val, char* out, size_t len) {
  if (val >= 1e9) {
    snprintf(out, len, "$%.2fB", val / 1e9);
  } else if (val >= 1e6) {
    snprintf(out, len, "$%.1fM", val / 1e6);
  } else if (val >= 1e3) {
    snprintf(out, len, "$%.1fK", val / 1e3);
  } else {
    snprintf(out, len, "$%.0f", val);
  }
}

inline bool readClock(char* hmBuf, size_t hmLen, char* hmsBuf, size_t hmsLen, char* dateBuf, size_t dateLen) {
  struct tm tmNow;
  if (!getLocalTime(&tmNow, 0) || tmNow.tm_year < 120) {
    snprintf(hmBuf, hmLen, "--:--");
    snprintf(hmsBuf, hmsLen, "--:--:--");
    snprintf(dateBuf, dateLen, "SYNCING");
    return false;
  }
  snprintf(hmBuf, hmLen, "%02d:%02d", tmNow.tm_hour, tmNow.tm_min);
  snprintf(hmsBuf, hmsLen, "%02d:%02d:%02d", tmNow.tm_hour, tmNow.tm_min, tmNow.tm_sec);
  static const char* kMonths[] = {"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
  snprintf(dateBuf, dateLen, "%s %02d", kMonths[tmNow.tm_mon % 12], tmNow.tm_mday);
  return true;
}

inline void drawBtcBadge(int cx, int cy, int r) {
  canvas.fillCircle(cx, cy, r, COL_BTC_ORANGE);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(COL_BG, COL_BTC_ORANGE);
  canvas.setFont(&fonts::Font2);
  canvas.drawString("B", cx, cy + 1);
  // Subtle Bitcoin vertical strokes
  canvas.drawFastVLine(cx - 1, cy - r + 2, 2, COL_BG);
  canvas.drawFastVLine(cx + 1, cy - r + 2, 2, COL_BG);
  canvas.drawFastVLine(cx - 1, cy + r - 3, 2, COL_BG);
  canvas.drawFastVLine(cx + 1, cy + r - 3, 2, COL_BG);
}

inline void drawWifiBars(int x, int y, int rssi, bool connected) {
  int bars = 0;
  if (connected) {
    if (rssi > -58) bars = 4;
    else if (rssi > -68) bars = 3;
    else if (rssi > -78) bars = 2;
    else bars = 1;
  }
  for (int i = 0; i < 4; ++i) {
    int bh = 3 + i * 2;
    uint16_t col = (i < bars) ? COL_SUBTEXT : COL_BORDER;
    canvas.fillRect(x + i * 4, y + (9 - bh), 2, bh, col);
  }
}

inline void drawBatteryOrUsb(int x, int y) {
  uint32_t mv = getCachedBatMv();
  bool onUsb = (mv > 4320 || mv < 2200);
  if (onUsb) {
    canvas.drawRoundRect(x, y + 1, 18, 9, 2, COL_MUTED);
    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(MC_DATUM);
    canvas.setTextColor(COL_BTC_ORANGE, COL_BG);
    canvas.drawString("USB", x + 9, y + 6);
  } else {
    int pct = constrain((int)(((mv - 3300) * 100) / (4200 - 3300)), 0, 100);
    canvas.drawRoundRect(x, y + 1, 16, 9, 2, COL_MUTED);
    canvas.fillRect(x + 16, y + 3, 2, 5, COL_MUTED);
    int fw = max(1, (12 * pct) / 100);
    uint16_t col = (pct <= 20) ? COL_RED : COL_GREEN;
    canvas.fillRect(x + 2, y + 3, fw, 5, col);
  }
}

inline void drawTopBar(const MarketData& snap, const AppConfig& cfg, bool showViewTag = false) {
  drawBtcBadge(14, 13, 9);

  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(ML_DATUM);
  canvas.setTextColor(COL_TEXT, COL_BG);
  canvas.drawString("BTC/USDT", 28, 13);

  // Active source badge
  int srcX = 96;
  canvas.fillRoundRect(srcX, 5, 34, 16, 4, COL_CARD);
  canvas.drawRoundRect(srcX, 5, 34, 16, 4, COL_BORDER);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(COL_SUBTEXT, COL_CARD);
  canvas.drawString(snap.activeSource[0] ? snap.activeSource : "---", srcX + 17, 13);

  // Live WebSocket breathing status dot
  uint32_t now = millis();
  bool pulseOn = ((now / 700) % 2) == 0;
  uint16_t dotCol = COL_WARN;
  if (snap.wsConnected) {
    dotCol = pulseOn ? COL_GREEN : rgb565(10, 130, 82);
  } else if (snap.hasData) {
    dotCol = COL_WARN;
  } else {
    dotCol = COL_MUTED;
  }
  canvas.fillCircle(138, 13, 3, dotCol);

  if (showViewTag) {
    canvas.fillRoundRect(148, 5, 36, 16, 4, rgb565(36, 26, 14));
    canvas.drawRoundRect(148, 5, 36, 16, 4, COL_BTC_ORANGE);
    canvas.setTextColor(COL_BTC_ORANGE, rgb565(36, 26, 14));
    canvas.drawString(intervalLabel(cfg.klineInterval), 166, 13);
  }

  // Clock + Wi-Fi + USB/Bat
  char hm[8], hms[12], dt[12];
  readClock(hm, sizeof(hm), hms, sizeof(hms), dt, sizeof(dt));
  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(MR_DATUM);
  canvas.setTextColor(COL_SUBTEXT, COL_BG);
  canvas.drawString(hm, 271, 13);

  drawWifiBars(277, 8, getCachedRssi(), WiFi.status() == WL_CONNECTED);
  drawBatteryOrUsb(297, 8);
}

inline void drawToastOverlay() {
  if (s_toastText[0] == '\0' || (int32_t)(millis() - s_toastUntilMs) >= 0) {
    return;
  }
  canvas.setFont(&fonts::Font2);
  int tw = canvas.textWidth(s_toastText);
  int pw = constrain(tw + 28, 120, 290);
  int ph = 28;
  int px = (SCREEN_W - pw) / 2;
  int py = (SCREEN_H - ph) / 2;

  canvas.fillRoundRect(px, py, pw, ph, 10, rgb565(24, 29, 38));
  canvas.drawRoundRect(px, py, pw, ph, 10, COL_BTC_ORANGE);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(COL_TEXT, rgb565(24, 29, 38));
  canvas.drawString(s_toastText, SCREEN_W / 2, SCREEN_H / 2 + 1);
}

inline void renderBootSplash(uint8_t step) {
  canvas.fillScreen(COL_BG);
  drawBtcBadge(SCREEN_W / 2, 54, 22);

  canvas.setTextDatum(MC_DATUM);
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextColor(COL_TEXT, COL_BG);
  canvas.drawString("BTC DESK TICKER", SCREEN_W / 2, 100);

  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("LILYGO T-Display-S3", SCREEN_W / 2, 124);

  for (int i = 0; i < 4; ++i) {
    uint16_t c = (i == (step % 4)) ? COL_BTC_ORANGE : COL_BORDER;
    canvas.fillCircle(SCREEN_W / 2 - 18 + i * 12, 146, 3, c);
  }
  canvas.pushSprite(0, 0);
}

inline void renderWifiConnecting(const String& ssid) {
  canvas.fillScreen(COL_BG);
  drawBtcBadge(SCREEN_W / 2, 36, 16);

  canvas.setTextDatum(MC_DATUM);
  canvas.setFont(&fonts::Font4);
  canvas.setTextColor(COL_TEXT, COL_BG);
  canvas.drawString("Connecting Wi-Fi", SCREEN_W / 2, 74);

  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_BTC_ORANGE, COL_BG);
  String shown = ssid;
  if (shown.length() > 26) shown = shown.substring(0, 23) + "...";
  canvas.drawString(shown.c_str(), SCREEN_W / 2, 100);

  uint8_t frame = (millis() / 300) % 4;
  for (int i = 0; i < 4; ++i) {
    canvas.fillCircle(SCREEN_W / 2 - 18 + i * 12, 124, 3, (i == frame) ? COL_BTC_ORANGE : COL_BORDER);
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("Hold IO0 (Left) 1.5s for AP Setup", SCREEN_W / 2, 152);
  drawToastOverlay();
  canvas.pushSprite(0, 0);
}

inline void renderPortalScreen(bool hasSavedWifi) {
  canvas.fillScreen(COL_BG);

  // Header strip
  canvas.fillRoundRect(10, 8, SCREEN_W - 20, 28, 8, rgb565(40, 26, 12));
  canvas.drawRoundRect(10, 8, SCREEN_W - 20, 28, 8, COL_BTC_ORANGE);
  canvas.setTextDatum(MC_DATUM);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_BTC_ORANGE, rgb565(40, 26, 12));
  canvas.drawString("WIFI SETUP PORTAL", SCREEN_W / 2, 22);

  // Main card
  canvas.fillRoundRect(10, 42, SCREEN_W - 20, 98, 10, COL_CARD);
  canvas.drawRoundRect(10, 42, SCREEN_W - 20, 98, 10, COL_BORDER);

  canvas.setTextDatum(TL_DATUM);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_MUTED, COL_CARD);
  canvas.drawString("1. Connect phone Wi-Fi to:", 22, 50);

  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextColor(COL_TEXT, COL_CARD);
  canvas.drawString("BTC-Ticker-Setup", 22, 69);

  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_MUTED, COL_CARD);
  canvas.drawString("2. Open browser if not auto-opened:", 22, 98);

  canvas.setFont(&fonts::Font4);
  canvas.setTextColor(COL_BTC_ORANGE, COL_CARD);
  canvas.drawString("http://192.168.4.1", 22, 114);

  // Footer
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(BL_DATUM);
  canvas.setTextColor(COL_MUTED, COL_BG);
  char cl[32];
  snprintf(cl, sizeof(cl), "Clients: %u", WiFi.softAPgetStationNum());
  canvas.drawString(cl, 14, 162);

  canvas.setTextDatum(BR_DATUM);
  canvas.drawString(hasSavedWifi ? "Hold IO0 to Cancel" : "Open Network (No Password)", SCREEN_W - 14, 162);

  drawToastOverlay();
  canvas.pushSprite(0, 0);
}

static void renderDashboard(const MarketData& snap, const AppConfig& cfg) {
  canvas.fillScreen(COL_BG);
  drawTopBar(snap, cfg, false);

  if (!snap.hasData) {
    canvas.setTextDatum(MC_DATUM);
    canvas.setFont(&fonts::Font4);
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("Fetching BTC Price...", SCREEN_W / 2, 86);
    drawToastOverlay();
    canvas.pushSprite(0, 0);
    return;
  }

  bool isUp = (snap.changePct24h >= 0.0);
  uint16_t trendCol  = isUp ? getUpColor(cfg.colorScheme) : getDownColor(cfg.colorScheme);
  uint16_t trendTint = isUp ? getUpTint(cfg.colorScheme)  : getDownTint(cfg.colorScheme);
  uint16_t trendArea = isUp ? getUpArea(cfg.colorScheme)  : getDownArea(cfg.colorScheme);

  // Hero Price (with brief tick flash)
  uint16_t priceCol = COL_TEXT;
  if (snap.lastTickDir != 0 && (millis() - snap.lastTickMs) < 480) {
    priceCol = (snap.lastTickDir > 0) ? getUpColor(cfg.colorScheme) : getDownColor(cfg.colorScheme);
  }

  char intBuf[24], decBuf[8];
  formatPriceParts(snap.price, intBuf, sizeof(intBuf), decBuf, sizeof(decBuf));

  canvas.setFont(&fonts::FreeSansBold24pt7b);
  int intW = canvas.textWidth(intBuf);
  if (intW > 176) {
    canvas.setFont(&fonts::FreeSansBold18pt7b);
    intW = canvas.textWidth(intBuf);
  }
  canvas.setTextDatum(BL_DATUM);
  canvas.setTextColor(priceCol, COL_BG);
  canvas.drawString(intBuf, 8, 69);

  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextColor(COL_SUBTEXT, COL_BG);
  canvas.drawString(decBuf, 10 + intW, 67);

  // 24h Change Badge on right
  int bx = 224, by = 29, bw = 88, bh = 43;
  canvas.fillRoundRect(bx, by, bw, bh, 8, trendTint);
  canvas.drawRoundRect(bx, by, bw, bh, 8, trendCol);

  char pctBuf[16], chgBuf[20];
  snprintf(pctBuf, sizeof(pctBuf), "%s%.2f%%", isUp ? "+" : "", snap.changePct24h);
  formatSignedDollars(snap.change24h, chgBuf, sizeof(chgBuf));

  canvas.setTextDatum(MC_DATUM);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(trendCol, trendTint);
  canvas.drawString(pctBuf, bx + bw / 2, by + 14);

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(COL_TEXT, trendTint);
  canvas.drawString(chgBuf, bx + bw / 2, by + 31);

  // Sparkline Card
  const int cx = 8, cy = 77, cw = 304, ch = 58;
  canvas.fillRoundRect(cx, cy, cw, ch, 8, COL_CARD);
  canvas.drawRoundRect(cx, cy, cw, ch, 8, COL_BORDER);

  if (snap.trend24hCount >= 2) {
    double refPrice = (snap.open24h > 0.0) ? snap.open24h : snap.trend24h[0];
    double minP = refPrice;
    double maxP = refPrice;
    for (uint8_t i = 0; i < snap.trend24hCount; ++i) {
      if (snap.trend24h[i] < minP) minP = snap.trend24h[i];
      if (snap.trend24h[i] > maxP) maxP = snap.trend24h[i];
    }
    double span = maxP - minP;
    if (span < 1.0) span = 1.0;
    minP -= span * 0.12;
    maxP += span * 0.12;
    span = maxP - minP;

    const int gx = cx + 6;
    const int gw = cw - 12;
    const int gy = cy + 6;
    const int gh = ch - 12;
    const int baseLineY = gy + gh;

    // Dashed 24h open reference line
    int refY = gy + gh - (int)(((refPrice - minP) / span) * gh);
    refY = constrain(refY, gy, baseLineY);
    for (int dx = gx; dx < gx + gw; dx += 6) {
      canvas.drawFastHLine(dx, refY, 3, COL_BORDER);
    }

    int prevX = gx;
    int prevY = gy + gh - (int)(((snap.trend24h[0] - minP) / span) * gh);
    prevY = constrain(prevY, gy, baseLineY);
    for (uint8_t i = 1; i < snap.trend24hCount; ++i) {
      int px = gx + (i * gw) / (snap.trend24hCount - 1);
      int py = gy + gh - (int)(((snap.trend24h[i] - minP) / span) * gh);
      py = constrain(py, gy, baseLineY);

      // Subtle filled area under sparkline segment
      int steps = max(1, px - prevX);
      for (int s = 0; s <= steps; ++s) {
        int ix = prevX + s;
        int iy = prevY + ((py - prevY) * s) / steps;
        if (baseLineY > iy) {
          canvas.drawFastVLine(ix, iy + 1, baseLineY - iy, trendArea);
        }
      }
      canvas.drawLine(prevX, prevY, px, py, trendCol);
      canvas.drawLine(prevX, prevY + 1, px, py + 1, trendCol);
      prevX = px;
      prevY = py;
    }

    // Live endpoint dot
    canvas.fillCircle(prevX, prevY, 3, COL_TEXT);
    canvas.drawCircle(prevX, prevY, 4, trendCol);

    // Fixed 24H intraday trend tag
    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(TL_DATUM);
    canvas.setTextColor(COL_MUTED, COL_CARD);
    canvas.drawString("24H TREND", cx + 6, cy + 4);
  } else {
    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(MC_DATUM);
    canvas.setTextColor(COL_MUTED, COL_CARD);
    canvas.drawString("Loading 24H...", cx + cw / 2, cy + ch / 2);
  }

  // Bottom 24h Metrics (High / Low / Vol)
  char hiBuf[20], loBuf[20], volBuf[20];
  char hiInt[20], loInt[20];
  formatWithCommas(llround(snap.high24h), hiInt, sizeof(hiInt));
  formatWithCommas(llround(snap.low24h), loInt, sizeof(loInt));
  snprintf(hiBuf, sizeof(hiBuf), "$%s", hiInt);
  snprintf(loBuf, sizeof(loBuf), "$%s", loInt);
  formatCompactUsd(snap.quoteVolume24h, volBuf, sizeof(volBuf));

  const int my = 141;
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(TL_DATUM);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString("24H HIGH", 10, my);
  canvas.drawString("24H LOW", 116, my);
  canvas.drawString("24H VOL", 224, my);

  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_TEXT, COL_BG);
  canvas.drawString(hiBuf, 10, my + 10);
  canvas.drawString(loBuf, 116, my + 10);
  canvas.setTextColor(COL_BTC_ORANGE, COL_BG);
  canvas.drawString(volBuf, 224, my + 10);

  drawToastOverlay();
  canvas.pushSprite(0, 0);
}

static void renderKline(const MarketData& snap, const AppConfig& cfg) {
  canvas.fillScreen(COL_BG);
  drawTopBar(snap, cfg, true);

  if (!snap.hasData || snap.candleCount < 2) {
    char msg[24];
    snprintf(msg, sizeof(msg), "Loading %s...", intervalLabel(cfg.klineInterval));
    canvas.setTextDatum(MC_DATUM);
    canvas.setFont(&fonts::Font4);
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString(msg, SCREEN_W / 2, 90);
    drawToastOverlay();
    canvas.pushSprite(0, 0);
    return;
  }

  // Sub-header price strip inside top of chart
  const int chartX = 6, chartY = 26, chartW = 250, chartH = 116;
  const int volY = 146, volH = 20;

  canvas.fillRoundRect(chartX, chartY, chartW, chartH, 6, COL_CARD_DARK);
  canvas.drawRoundRect(chartX, chartY, chartW, chartH, 6, COL_BORDER);

  // Use up to 40 most recent candles for crisp spacing (6px pitch)
  int visible = min((int)snap.candleCount, 40);
  int startIdx = snap.candleCount - visible;

  double minP = snap.candles[startIdx].low;
  double maxP = snap.candles[startIdx].high;
  double maxVol = snap.candles[startIdx].volume;
  for (int i = startIdx; i < snap.candleCount; ++i) {
    if (snap.candles[i].low < minP) minP = snap.candles[i].low;
    if (snap.candles[i].high > maxP) maxP = snap.candles[i].high;
    if (snap.candles[i].volume > maxVol) maxVol = snap.candles[i].volume;
  }
  double span = maxP - minP;
  if (span < 1.0) span = 1.0;
  minP -= span * 0.06;
  maxP += span * 0.06;
  span = maxP - minP;
  if (maxVol <= 0.0) maxVol = 1.0;

  // Grid lines & right-axis labels
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(ML_DATUM);
  for (int g = 0; g <= 2; ++g) {
    int gy = chartY + 8 + ((chartH - 16) * g) / 2;
    for (int dx = chartX + 4; dx < chartX + chartW - 4; dx += 5) {
      canvas.drawFastHLine(dx, gy, 2, COL_GRID);
    }
    double val = maxP - ((maxP - minP) * g) / 2.0;
    char lbl[16];
    formatWithCommas(llround(val), lbl, sizeof(lbl));
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString(lbl, chartX + chartW + 5, gy);
  }

  // Draw candles + volume bars
  int step = (chartW - 10) / visible;
  if (step < 4) step = 4;
  int bodyW = constrain(step - 2, 2, 14);
  int totalSpanW = visible * step;
  int originX = chartX + (chartW - totalSpanW) / 2;

  int prevMaX = -1, prevMaY = -1;
  for (int k = 0; k < visible; ++k) {
    int idx = startIdx + k;
    const Candle& c = snap.candles[idx];
    bool up = (c.close >= c.open);
    uint16_t col = up ? getUpColor(cfg.colorScheme) : getDownColor(cfg.colorScheme);

    int cx = originX + k * step + step / 2;
    int yH = chartY + 6 + (int)(((maxP - c.high) / span) * (chartH - 12));
    int yL = chartY + 6 + (int)(((maxP - c.low) / span) * (chartH - 12));
    int yO = chartY + 6 + (int)(((maxP - c.open) / span) * (chartH - 12));
    int yC = chartY + 6 + (int)(((maxP - c.close) / span) * (chartH - 12));

    canvas.drawFastVLine(cx, yH, max(1, yL - yH + 1), col);
    int bTop = min(yO, yC);
    int bH   = max(2, abs(yC - yO));
    canvas.fillRect(cx - bodyW / 2, bTop, bodyW, bH, col);

    // MA7 line
    if (idx >= 6) {
      double sum = 0.0;
      for (int m = 0; m < 7; ++m) sum += snap.candles[idx - m].close;
      double ma = sum / 7.0;
      int maY = chartY + 6 + (int)(((maxP - ma) / span) * (chartH - 12));
      maY = constrain(maY, chartY + 4, chartY + chartH - 4);
      if (prevMaX >= 0) {
        canvas.drawLine(prevMaX, prevMaY, cx, maY, COL_BTC_ORANGE);
      }
      prevMaX = cx;
      prevMaY = maY;
    }

    // Volume bar
    int vh = max(1, (int)((c.volume / maxVol) * (volH - 2)));
    canvas.fillRect(cx - bodyW / 2, volY + volH - vh, bodyW, vh, col);
  }

  // Live price dashed line + right-axis highlighted tag
  int liveY = chartY + 6 + (int)(((maxP - snap.price) / span) * (chartH - 12));
  liveY = constrain(liveY, chartY + 6, chartY + chartH - 6);
  bool dayUp = (snap.changePct24h >= 0.0);
  uint16_t liveCol = dayUp ? getUpColor(cfg.colorScheme) : getDownColor(cfg.colorScheme);
  for (int dx = chartX + 4; dx < chartX + chartW - 2; dx += 6) {
    canvas.drawFastHLine(dx, liveY, 3, COL_SUBTEXT);
  }

  int tagY = constrain(liveY - 7, chartY, chartY + chartH - 14);
  canvas.fillRoundRect(chartX + chartW + 3, tagY, 57, 14, 3, liveCol);
  char pTag[16];
  formatWithCommas(llround(snap.price), pTag, sizeof(pTag));
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(COL_BG, liveCol);
  canvas.drawString(pTag, chartX + chartW + 31, tagY + 7);

  // Subtle MA7 & Change overlay at top-left of chart
  char miniInfo[36];
  snprintf(miniInfo, sizeof(miniInfo), "MA7  %s%.2f%%", dayUp ? "+" : "", snap.changePct24h);
  canvas.setTextDatum(TL_DATUM);
  canvas.setTextColor(COL_BTC_ORANGE, COL_CARD_DARK);
  canvas.drawString(miniInfo, chartX + 6, chartY + 4);

  drawToastOverlay();
  canvas.pushSprite(0, 0);
}

static void renderMinimal(const MarketData& snap, const AppConfig& cfg) {
  canvas.fillScreen(COL_BG);

  // Clean top strip: Date + HH:MM:SS on left, Wi-Fi + USB/BAT on right
  char hm[8], hms[12], dt[12];
  readClock(hm, sizeof(hm), hms, sizeof(hms), dt, sizeof(dt));

  drawBtcBadge(14, 13, 8);
  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(ML_DATUM);
  canvas.setTextColor(COL_MUTED, COL_BG);
  char hdr[28];
  snprintf(hdr, sizeof(hdr), "%s  %s", dt, hms);
  canvas.drawString(hdr, 28, 13);

  canvas.fillRoundRect(160, 5, 32, 16, 4, COL_CARD);
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(COL_SUBTEXT, COL_CARD);
  canvas.drawString(snap.activeSource[0] ? snap.activeSource : "---", 176, 13);

  drawWifiBars(277, 8, getCachedRssi(), WiFi.status() == WL_CONNECTED);
  drawBatteryOrUsb(297, 8);

  if (!snap.hasData) {
    canvas.setTextDatum(MC_DATUM);
    canvas.setFont(&fonts::Font4);
    canvas.setTextColor(COL_MUTED, COL_BG);
    canvas.drawString("Fetching BTC...", SCREEN_W / 2, 86);
    drawToastOverlay();
    canvas.pushSprite(0, 0);
    return;
  }

  bool isUp = (snap.changePct24h >= 0.0);
  uint16_t trendCol  = isUp ? getUpColor(cfg.colorScheme) : getDownColor(cfg.colorScheme);
  uint16_t trendTint = isUp ? getUpTint(cfg.colorScheme)  : getDownTint(cfg.colorScheme);

  uint16_t priceCol = COL_TEXT;
  if (snap.lastTickDir != 0 && (millis() - snap.lastTickMs) < 480) {
    priceCol = (snap.lastTickDir > 0) ? getUpColor(cfg.colorScheme) : getDownColor(cfg.colorScheme);
  }

  // Centered ultra-large price
  char intBuf[24], decBuf[8];
  formatPriceParts(snap.price, intBuf, sizeof(intBuf), decBuf, sizeof(decBuf));
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  int intW = canvas.textWidth(intBuf);
  if (intW > 240) {
    canvas.setFont(&fonts::FreeSansBold18pt7b);
    intW = canvas.textWidth(intBuf);
  }
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  int decW = canvas.textWidth(decBuf);
  int totalW = intW + decW + 2;
  int startX = (SCREEN_W - totalW) / 2;

  canvas.setFont(intW > 240 ? &fonts::FreeSansBold18pt7b : &fonts::FreeSansBold24pt7b);
  if (totalW > 296) canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextDatum(BL_DATUM);
  canvas.setTextColor(priceCol, COL_BG);
  canvas.drawString(intBuf, startX, 86);

  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextColor(COL_SUBTEXT, COL_BG);
  canvas.drawString(decBuf, startX + intW + 2, 84);

  // Centered 24h status pill
  char pill[40], chgBuf[20];
  formatSignedDollars(snap.change24h, chgBuf, sizeof(chgBuf));
  snprintf(pill, sizeof(pill), "BTC/USDT   %s%.2f%%   %s", isUp ? "+" : "", snap.changePct24h, chgBuf);
  canvas.fillRoundRect(24, 102, SCREEN_W - 48, 26, 8, trendTint);
  canvas.drawRoundRect(24, 102, SCREEN_W - 48, 26, 8, trendCol);
  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(MC_DATUM);
  canvas.setTextColor(trendCol, trendTint);
  canvas.drawString(pill, SCREEN_W / 2, 115);

  // 24h Range Bar
  double lo = snap.low24h;
  double hi = snap.high24h;
  double ratio = (hi > lo) ? ((snap.price - lo) / (hi - lo)) : 0.5;
  ratio = constrain(ratio, 0.0, 1.0);

  char loLbl[16], hiLbl[16];
  formatWithCommas(llround(lo), loLbl, sizeof(loLbl));
  formatWithCommas(llround(hi), hiLbl, sizeof(hiLbl));
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(ML_DATUM);
  canvas.setTextColor(COL_MUTED, COL_BG);
  canvas.drawString(loLbl, 14, 152);
  canvas.setTextDatum(MR_DATUM);
  canvas.drawString(hiLbl, SCREEN_W - 14, 152);

  const int bx = 66, bw = SCREEN_W - 132, by = 150;
  canvas.fillRoundRect(bx, by, bw, 4, 2, COL_BORDER);
  int markerX = bx + (int)(ratio * bw);
  canvas.fillRoundRect(bx, by, max(2, markerX - bx), 4, 2, trendCol);
  canvas.fillCircle(markerX, by + 2, 4, COL_TEXT);

  drawToastOverlay();
  canvas.pushSprite(0, 0);
}

inline void renderActiveView(const MarketData& snap, const AppConfig& cfg, bool portalActive) {
  if (portalActive) {
    renderPortalScreen(!cfg.wifiSsid.isEmpty());
    return;
  }
  if (WiFi.status() != WL_CONNECTED && !snap.hasData) {
    renderWifiConnecting(cfg.wifiSsid);
    return;
  }

  switch (cfg.viewMode) {
    case VIEW_KLINE:
      renderKline(snap, cfg);
      break;
    case VIEW_MINIMAL:
      renderMinimal(snap, cfg);
      break;
    case VIEW_DASHBOARD:
    default:
      renderDashboard(snap, cfg);
      break;
  }
}

}  // namespace UiRenderer
