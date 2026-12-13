#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <esp_system.h>
#include <esp_heap_caps.h>

// ============================================================================
// LILYGO T-Display-S3 Hardware Pin Definitions (1.9" 170x320 ST7789 8-bit)
// ============================================================================
constexpr int8_t PIN_LCD_POWER_ON = 15;
constexpr int8_t PIN_LCD_BL       = 38;
constexpr int8_t PIN_LCD_CS       = 6;
constexpr int8_t PIN_LCD_DC       = 7;
constexpr int8_t PIN_LCD_RST      = 5;
constexpr int8_t PIN_LCD_WR       = 8;
constexpr int8_t PIN_LCD_RD       = 9;

constexpr int8_t PIN_LCD_D0       = 39;
constexpr int8_t PIN_LCD_D1       = 40;
constexpr int8_t PIN_LCD_D2       = 41;
constexpr int8_t PIN_LCD_D3       = 42;
constexpr int8_t PIN_LCD_D4       = 45;
constexpr int8_t PIN_LCD_D5       = 46;
constexpr int8_t PIN_LCD_D6       = 47;
constexpr int8_t PIN_LCD_D7       = 48;

constexpr uint8_t PIN_BTN_LEFT    = 0;   // BOOT / IO0
constexpr uint8_t PIN_BTN_RIGHT   = 14;  // KEY  / IO14
constexpr uint8_t PIN_BAT_VOLT    = 4;   // Battery ADC (voltage divider 1:2)

constexpr uint16_t SCREEN_W       = 320;
constexpr uint16_t SCREEN_H       = 170;
constexpr uint8_t  MAX_CANDLES    = 48;

// ============================================================================
// App Enums & Persistent Config
// ============================================================================
enum ColorScheme : uint8_t {
  COLOR_CN_RED_UP     = 0,  // 红涨绿跌 (默认)
  COLOR_INTL_GREEN_UP = 1   // 绿涨红跌
};

enum ExchangePref : uint8_t {
  EXCH_AUTO    = 0,
  EXCH_BINANCE = 1,
  EXCH_OKX     = 2
};

enum ViewMode : uint8_t {
  VIEW_MINIMAL   = 0,  // 极简大字时钟 (开机默认)
  VIEW_DASHBOARD = 1,  // 精致行情仪表盘
  VIEW_KLINE     = 2,  // 专业 K 线
  VIEW_COUNT     = 3
};

enum KlineInterval : uint8_t {
  TF_1D    = 0,  // 日K
  TF_1W    = 1,  // 周K
  TF_1M    = 2,  // 月K
  TF_1Y    = 3,  // 年K
  TF_COUNT = 4
};

inline const char* intervalLabel(KlineInterval tf) {
  switch (tf) {
    case TF_1D: return "1D";
    case TF_1W: return "1W";
    case TF_1M: return "1M";
    case TF_1Y: return "1Y";
    default:    return "1D";
  }
}

inline const char* binanceIntervalParam(KlineInterval tf) {
  switch (tf) {
    case TF_1D: return "1d";
    case TF_1W: return "1w";
    case TF_1M: return "1M";
    case TF_1Y: return "1M";  // Fetch monthly candles and aggregate by year
    default:    return "1d";
  }
}

inline const char* okxBarLabel(KlineInterval tf) {
  switch (tf) {
    case TF_1D: return "1D";
    case TF_1W: return "1W";
    case TF_1M: return "1M";
    case TF_1Y: return "1M";  // Fetch monthly candles and aggregate by year
    default:    return "1D";
  }
}

inline const char* viewLabel(ViewMode v) {
  switch (v) {
    case VIEW_MINIMAL:   return "MINIMAL";
    case VIEW_DASHBOARD: return "DASHBOARD";
    case VIEW_KLINE:     return "K-LINE";
    default:             return "MINIMAL";
  }
}

struct AppConfig {
  String        wifiSsid      = "";
  String        wifiPass      = "";
  ColorScheme   colorScheme   = COLOR_CN_RED_UP;
  ExchangePref  exchangePref  = EXCH_AUTO;
  ViewMode      viewMode      = VIEW_MINIMAL;
  KlineInterval klineInterval = TF_1D;
  uint8_t       brightness    = 100;  // 10..100 %
  uint8_t       rotation      = 3;    // 3 = USB right, 1 = USB left
  int8_t        tzOffsetHours = 8;    // UTC+8
};

struct Candle {
  double open   = 0.0;
  double high   = 0.0;
  double low    = 0.0;
  double close  = 0.0;
  double volume = 0.0;
};

struct MarketData {
  double        price         = 0.0;
  double        open24h       = 0.0;
  double        high24h       = 0.0;
  double        low24h        = 0.0;
  double        change24h     = 0.0;
  double        changePct24h  = 0.0;
  double        volume24h     = 0.0;
  double        quoteVolume24h= 0.0;
  int8_t        lastTickDir   = 0;    // +1 up, -1 down, 0 flat
  uint32_t      lastTickMs    = 0;
  uint32_t      lastUpdateMs  = 0;
  bool          hasData       = false;
  bool          wsConnected   = false;
  char          activeSource[8] = "---";
  Candle        candles[MAX_CANDLES];
  uint8_t       candleCount   = 0;
  KlineInterval candleTf      = TF_1D;
  double        trend24h[MAX_CANDLES];
  uint8_t       trend24hCount = 0;
};

// ============================================================================
// Obsidian Crypto Theme Palette (16-bit RGB565)
// ============================================================================
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
}

constexpr uint16_t COL_BG         = rgb565(11, 14, 17);    // #0B0E11
constexpr uint16_t COL_CARD       = rgb565(22, 26, 33);    // #161A21
constexpr uint16_t COL_CARD_DARK  = rgb565(16, 19, 25);    // #101319
constexpr uint16_t COL_BORDER     = rgb565(43, 49, 57);    // #2B3139
constexpr uint16_t COL_GRID       = rgb565(30, 35, 43);    // #1E232B
constexpr uint16_t COL_BTC_ORANGE = rgb565(247, 147, 26);  // #F7931A
constexpr uint16_t COL_TEXT       = rgb565(234, 236, 239); // #EAECEF
constexpr uint16_t COL_SUBTEXT    = rgb565(183, 189, 198); // #B7BDC6
constexpr uint16_t COL_MUTED      = rgb565(132, 142, 156); // #848E9C
constexpr uint16_t COL_WARN       = rgb565(240, 185, 11);  // #F0B90B
constexpr uint16_t COL_CYAN       = rgb565(56, 189, 248);  // #38BDF8

constexpr uint16_t COL_RED        = rgb565(246, 70, 93);   // #F6465D
constexpr uint16_t COL_RED_TINT   = rgb565(64, 22, 30);
constexpr uint16_t COL_RED_AREA   = rgb565(45, 18, 24);
constexpr uint16_t COL_GREEN      = rgb565(14, 203, 129);  // #0ECB81
constexpr uint16_t COL_GREEN_TINT = rgb565(16, 54, 40);
constexpr uint16_t COL_GREEN_AREA = rgb565(12, 39, 30);

inline size_t getPsramTotalBytes() { return heap_caps_get_total_size(MALLOC_CAP_SPIRAM); }
inline size_t getPsramFreeBytes()  { return heap_caps_get_free_size(MALLOC_CAP_SPIRAM); }

inline const char* resetReasonLabel(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "上电启动 (POWERON)";
    case ESP_RST_EXT:      return "外部按键复位 (EXT)";
    case ESP_RST_SW:       return "软件重启 (SW)";
    case ESP_RST_PANIC:    return "异常崩溃 (PANIC)";
    case ESP_RST_INT_WDT:  return "中断看门狗 (INT_WDT)";
    case ESP_RST_TASK_WDT: return "任务看门狗 (TASK_WDT)";
    case ESP_RST_WDT:      return "其他看门狗 (WDT)";
    case ESP_RST_BROWNOUT: return "供电欠压 (BROWNOUT)";
    case ESP_RST_USB:      return "USB 触发复位 (USB)";
    default:               return "其他复位";
  }
}

inline uint16_t getUpColor(ColorScheme scheme) {
  return (scheme == COLOR_CN_RED_UP) ? COL_RED : COL_GREEN;
}

inline uint16_t getDownColor(ColorScheme scheme) {
  return (scheme == COLOR_CN_RED_UP) ? COL_GREEN : COL_RED;
}

inline uint16_t getUpTint(ColorScheme scheme) {
  return (scheme == COLOR_CN_RED_UP) ? COL_RED_TINT : COL_GREEN_TINT;
}

inline uint16_t getDownTint(ColorScheme scheme) {
  return (scheme == COLOR_CN_RED_UP) ? COL_GREEN_TINT : COL_RED_TINT;
}

inline uint16_t getUpArea(ColorScheme scheme) {
  return (scheme == COLOR_CN_RED_UP) ? COL_RED_AREA : COL_GREEN_AREA;
}

inline uint16_t getDownArea(ColorScheme scheme) {
  return (scheme == COLOR_CN_RED_UP) ? COL_GREEN_AREA : COL_RED_AREA;
}
