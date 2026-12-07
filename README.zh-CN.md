# LILYGO T-Display-S3 BTC 实时行情桌面摆件

[English](README.md) | 简体中文

运行在 **LILYGO T-Display-S3**（ESP32-S3 + 1.9 英寸 170×320 ST7789 8-bit 并口 IPS 彩屏）上的比特币（`BTC/USDT`）实时行情桌面摆件应用。

## 硬件要求

- **开发板**：LILYGO T-Display-S3（ESP32-S3，1.9" 170×320 ST7789 8-bit 并口屏，双实体按键 `GPIO 0` / `GPIO 14`）
- **供电**：USB-C 供电或锂电池（内置电源与电压检测图标切换）

## 核心特性

- **毫秒级实时行情与双源容灾**：通过 SSL WebSocket 实时订阅 `Binance Vision`（主用）与 `OKX`（自动容灾备选），并结合 HTTPS REST 兜底轮询，保证断线自动重连且显示不冻结。
- **三种桌面视图**（短按左键按序切换）：
  1. **极简大字桌面时钟（开机默认）**：日期、秒级 NTP 时钟、超大号居中 BTC 实时价格、24h 涨跌徽章与 24h 价格区间位置条。
  2. **精致行情仪表盘**：大字实时价格（含逐笔跳动闪烁提示）+ 24h 涨跌幅徽章 + 固定近 24 小时分时面积走势曲线（`30m × 48`）+ 24h 最高 / 最低 / 成交额。
  3. **专业 K 线蜡烛图**：OHLC 蜡烛图 + MA7 均线 + 底部成交量柱 + 右侧价格坐标与当前价虚线，默认 `1D`，支持 **`1D / 1W / 1M / 1Y`**（日K / 周K / 月K / 年K，其中年K由历史月线按自然年聚合）周期切换。
- **4 周期内存缓存与后台预热**：联网后优先启动实时 WebSocket，并在后台错峰预热 `1D / 1W / 1M / 1Y` 全部 K 线数据且随成交价同步刷新最后一根蜡烛，切换周期零网络等待。
- **涨跌配色可调**：默认采用 **红涨绿跌**（中式习惯），可在网页后台一键切换为 **绿涨红跌**（国际习惯）。
- **免改代码热点配网 + 局域网设置页**：首次开机（或长按 `IO0`）开启开放热点 `BTC-Ticker-Setup`（访问 `http://192.168.4.1`），支持扫描周边 Wi-Fi 并将配置持久化保存到 Flash NVS；联网后访问设备局域网 IP 即可随时修改所有显示与网络参数。

## 实体按键说明

| 按键 | 短按 | 长按（约 1.4 秒） |
| :--- | :--- | :--- |
| **左键 (`GPIO 0` / `BOOT`)** | 切换视图（极简大字时钟 → 仪表盘 → 专业 K 线） | 进入 / 退出热点配网模式 |
| **右键 (`GPIO 14` / `KEY`)** | 极简/仪表盘视图：调节背光亮度（100% / 70% / 40% / 15%）<br>专业 K 线视图：切换周期（`1D` → `1W` → `1M` → `1Y`） | 屏幕旋转 180°（USB 口朝左 / 朝右） |

## 依赖库与开发环境

- Arduino ESP32 Core (`esp32:esp32`, Board FQBN: `esp32:esp32:lilygo_t_display_s3`)
- `LovyanGFX`
- `ArduinoJson`
- `WebSockets` (Links2004)

通过 `arduino-cli` 安装依赖库：

```bash
arduino-cli core install esp32:esp32
arduino-cli lib install "LovyanGFX" "ArduinoJson" "WebSockets"
```

## 编译与烧录

```bash
git clone https://github.com/cmathser/BtcTickerS3.git
cd BtcTickerS3

# 编译
make compile

# 烧录（如串口名不同，请替换为实际串口；若板子原固件运行 TinyUSB CDC，首次可附加 :UploadMode=cdc）
make upload PORT=/dev/cu.usbmodem114101

# 查看串口日志
make monitor PORT=/dev/cu.usbmodem114101
```

## 开源协议

本项目基于 [MIT License](LICENSE) 开源。
