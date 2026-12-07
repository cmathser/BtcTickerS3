# LILYGO T-Display-S3 BTC Desk Ticker

English | [简体中文](README.zh-CN.md)

A real-time Bitcoin (`BTC/USDT`) desktop ticker gadget running on the **LILYGO T-Display-S3** (ESP32-S3 + 1.9" 170×320 ST7789 8-bit parallel IPS LCD).

## Hardware Requirements

- **Board**: LILYGO T-Display-S3 (ESP32-S3, 1.9" 170×320 ST7789 8-bit parallel display, dual tactile buttons on `GPIO 0` and `GPIO 14`)
- **Power**: USB-C or LiPo battery (automatic USB / battery voltage indicator in the status bar)

## Features

- **Low-Latency Real-Time Feed with Auto Failover**: Subscribes to live SSL WebSocket streams from `Binance Vision` (primary) and `OKX` (automatic failover), backed by HTTPS REST fallback polling so the display stays live and never freezes.
- **Three Desktop Views** (short-press left button to cycle):
  1. **Minimalist Desk Clock (Boot Default)**: Date, second-accurate NTP clock, ultra-large centered BTC price, 24h change badge, and 24h range slider bar.
  2. **Refined Market Dashboard**: Hero live price (with tick-flash highlight), 24h change badge, fixed 24-hour intraday area sparkline (`30m × 48`), and 24h High / Low / Volume metrics.
  3. **Pro K-Line Candlestick Chart**: OHLC candlesticks, MA7 moving average, bottom volume histogram, right-axis price ticks, and dashed live price line. Starts on `1D` and cycles **`1D / 1W / 1M / 1Y`** (daily / weekly / monthly / yearly, where `1Y` aggregates historical monthly candles by calendar year).
- **4-Timeframe RAM Cache & Background Prefetch**: Connects the live WebSocket immediately after Wi-Fi joins, silently prefetches all four timeframes (`1D`, `1W`, `1M`, `1Y`) in the background, and live-patches the latest candle across all cached timeframes on every tick for instant, zero-latency switching.
- **Configurable Color Convention**: Defaults to **Red-Up / Green-Down** (Chinese market style) and can be switched to **Green-Up / Red-Down** (international style) in the Web UI.
- **Zero-Code Captive Portal & LAN Web Config**: Automatically launches open hotspot `BTC-Ticker-Setup` (`http://192.168.4.1`) on first boot or when holding `IO0`, with Wi-Fi scanning and persistent NVS storage. Once connected, visit the device's LAN IP to adjust display or network settings anytime.

## Button Controls

| Button | Short Press | Long Press (~1.4s) |
| :--- | :--- | :--- |
| **Left (`GPIO 0` / `BOOT`)** | Cycle views (Minimalist Clock → Dashboard → Pro K-Line) | Enter / exit Wi-Fi setup portal |
| **Right (`GPIO 14` / `KEY`)** | Minimal / Dashboard: Cycle brightness (`100%` / `70%` / `40%` / `15%`)<br>Pro K-Line: Cycle interval (`1D` → `1W` → `1M` → `1Y`) | Rotate screen 180° (USB left / USB right) |

## Dependencies & Environment

- Arduino ESP32 Core (`esp32:esp32`, Board FQBN: `esp32:esp32:lilygo_t_display_s3`)
- `LovyanGFX`
- `ArduinoJson`
- `WebSockets` (Links2004)

Install via `arduino-cli`:

```bash
arduino-cli core install esp32:esp32
arduino-cli lib install "LovyanGFX" "ArduinoJson" "WebSockets"
```

## Build & Flash

```bash
git clone https://github.com/cmathser/BtcTickerS3.git
cd BtcTickerS3

# Compile
make compile

# Upload (replace PORT with your serial port; if the board currently runs TinyUSB CDC, append :UploadMode=cdc on first flash)
make upload PORT=/dev/cu.usbmodem114101

# Serial monitor
make monitor PORT=/dev/cu.usbmodem114101
```

## License

Released under the [MIT License](LICENSE).
