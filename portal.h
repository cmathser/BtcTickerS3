#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_timer.h>
#include "config.h"
#include "storage.h"
#include "display_driver.h"
#include "market_data.h"

extern AppConfig     g_config;
extern volatile bool g_portalMode;
extern volatile bool g_klineRefreshReq;
extern volatile bool g_sourceSwitchReq;
extern volatile bool g_tzRefreshReq;

namespace Portal {

constexpr const char* AP_SSID = "BTC-Ticker-Setup";

static WebServer s_server(80);
static DNSServer s_dns;
static bool      s_apRunning       = false;
static bool      s_lanRunning      = false;
static uint32_t  s_restartAtMs     = 0;
static String    s_toastFromPortal = "";

static String htmlEscape(const String& s) {
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); ++i) {
    char c = s[i];
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

static String buildConfigPage() {
  double curPrice = 0.0;
  bool hasPrice = MarketEngine::getLatestPrice(curPrice);

  String statusLine;
  if (s_apRunning) {
    statusLine = "配网热点模式 · IP 192.168.4.1";
  } else if (WiFi.status() == WL_CONNECTED) {
    statusLine = "已联网 · " + WiFi.localIP().toString();
    if (hasPrice) {
      statusLine += " · BTC $" + String(curPrice, 2);
    }
  } else {
    statusLine = "正在连接 Wi-Fi...";
  }

  String page;
  page.reserve(6200);
  page += F(
    "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='UTF-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1,maximum-scale=1'>"
    "<title>BTC 桌面摆件设置</title><style>"
    "*{box-sizing:border-box}body{margin:0;padding:16px;background:#0B0E11;color:#EAECEF;"
    "font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;}"
    ".wrap{max-width:440px;margin:0 auto}.hdr{display:flex;align-items:center;gap:10px;margin-bottom:14px}"
    ".logo{width:34px;height:34px;border-radius:50%;background:#F7931A;color:#0B0E11;"
    "font-weight:800;font-size:18px;display:flex;align-items:center;justify-content:center}"
    "h1{margin:0;font-size:18px}.sub{font-size:12px;color:#848E9C;margin-top:2px}"
    ".card{background:#161A21;border:1px solid #2B3139;border-radius:14px;padding:16px;margin-bottom:14px}"
    ".diag-title{font-size:12px;color:#848E9C;margin-bottom:10px;font-weight:600;letter-spacing:.3px}"
    ".diag-grid{display:grid;grid-template-columns:1fr 1fr;gap:8px 12px;font-size:12px}"
    ".diag-k{color:#848E9C;display:block;font-size:11px}.diag-v{color:#EAECEF;font-weight:600}"
    "label{display:block;font-size:13px;color:#B7BDC6;margin:12px 0 6px}"
    "label:first-child{margin-top:0}"
    "input[type=text],input[type=password],select{width:100%;padding:11px 12px;border-radius:10px;"
    "border:1px solid #2B3139;background:#0B0E11;color:#EAECEF;font-size:15px;outline:none}"
    "input:focus,select:focus{border-color:#F7931A}"
    ".row{display:flex;gap:8px;align-items:center}"
    ".btn-sm{padding:10px 12px;border-radius:10px;border:1px solid #2B3139;background:#222832;"
    "color:#EAECEF;font-size:13px;white-space:nowrap;cursor:pointer}"
    ".btn-primary{width:100%;padding:13px;border:none;border-radius:12px;background:#F7931A;"
    "color:#0B0E11;font-weight:700;font-size:16px;cursor:pointer;margin-top:8px}"
    ".btn-danger{width:100%;padding:11px;border:1px solid #F6465D;border-radius:12px;"
    "background:transparent;color:#F6465D;font-size:14px;cursor:pointer}"
    ".nets{margin-top:8px;display:flex;flex-wrap:wrap;gap:6px}"
    ".net-chip{padding:6px 10px;border-radius:8px;background:#0B0E11;border:1px solid #2B3139;"
    "color:#EAECEF;font-size:12px;cursor:pointer}"
    ".range-wrap{display:flex;align-items:center;gap:10px}"
    "input[type=range]{flex:1;accent-color:#F7931A}"
    ".val{min-width:42px;text-align:right;font-size:14px;color:#F7931A;font-weight:600}"
    ".tip{font-size:12px;color:#848E9C;margin-top:6px;line-height:1.5}"
    "</style></head><body><div class='wrap'>"
    "<div class='hdr'><div class='logo'>B</div><div><h1>BTC 行情桌面摆件</h1>"
    "<div class='sub'>"
  );
  page += htmlEscape(statusLine);
  uint64_t upSec = (uint64_t)(esp_timer_get_time() / 1000000ULL);
  uint32_t upDays = (uint32_t)(upSec / 86400ULL);
  uint32_t upH = (uint32_t)((upSec % 86400ULL) / 3600ULL);
  uint32_t upM = (uint32_t)((upSec % 3600ULL) / 60ULL);
  uint32_t upS = (uint32_t)(upSec % 60ULL);
  char upBuf[32];
  if (upDays > 0) {
    snprintf(upBuf, sizeof(upBuf), "%ud %02u:%02u:%02u", upDays, upH, upM, upS);
  } else {
    snprintf(upBuf, sizeof(upBuf), "%02u:%02u:%02u", upH, upM, upS);
  }
  bool wsUp = false;
  char srcBuf[8] = "---";
  MarketEngine::getDiagnostics(wsUp, srcBuf, sizeof(srcBuf));
  String feedStatus = wsUp ? ("WebSocket 实时 (" + String(srcBuf) + ")") : ("REST 轮询 (" + String(srcBuf) + ")");
  String wifiDiag = (WiFi.status() == WL_CONNECTED) ? (String(WiFi.RSSI()) + " dBm") : "未连接";

  page += F("</div></div></div><div class='card'><div class='diag-title'>系统运行状态</div><div class='diag-grid'>");
  page += "<div><span class='diag-k'>已运行时长</span><span class='diag-v'>" + String(upBuf) + "</span></div>";
  page += "<div><span class='diag-k'>上次重启原因</span><span class='diag-v'>" + htmlEscape(resetReasonLabel(esp_reset_reason())) + "</span></div>";
  page += "<div><span class='diag-k'>内部堆内存 (可用/最低)</span><span class='diag-v'>" + String(ESP.getFreeHeap() / 1024) + " / " + String(ESP.getMinFreeHeap() / 1024) + " KB</span></div>";
  page += "<div><span class='diag-k'>PSRAM (可用/总计)</span><span class='diag-v'>" + String((unsigned)(getPsramFreeBytes() / 1024)) + " / " + String((unsigned)(getPsramTotalBytes() / 1024)) + " KB</span></div>";
  page += "<div><span class='diag-k'>Wi-Fi 信号</span><span class='diag-v'>" + htmlEscape(wifiDiag) + "</span></div>";
  page += "<div><span class='diag-k'>行情通道</span><span class='diag-v'>" + htmlEscape(feedStatus) + "</span></div>";
  page += F(
    "</div></div><form method='POST' action='/save'>"
    "<div class='card'><label>Wi-Fi 名称 (SSID)</label>"
    "<div class='row'><input type='text' id='ssid' name='ssid' placeholder='输入或扫描 Wi-Fi' value='"
  );
  page += htmlEscape(g_config.wifiSsid);
  page += F(
    "'><button type='button' class='btn-sm' onclick='scanWifi()'>扫描网络</button></div>"
    "<div id='nets' class='nets'></div>"
    "<label>Wi-Fi 密码（仅修改显示参数可留空）</label>"
    "<input type='password' name='pass' placeholder='若不修改 Wi-Fi 请留空'></div>"

    "<div class='card'><label>涨跌配色习惯</label><select name='color'>"
  );
  page += String("<option value='0'") + (g_config.colorScheme == COLOR_CN_RED_UP ? " selected" : "") + ">红涨绿跌（中式习惯）</option>";
  page += String("<option value='1'") + (g_config.colorScheme == COLOR_INTL_GREEN_UP ? " selected" : "") + ">绿涨红跌（国际习惯）</option>";
  page += F("</select><label>行情数据源</label><select name='exch'>");
  page += String("<option value='0'") + (g_config.exchangePref == EXCH_AUTO ? " selected" : "") + ">自动（Binance Vision 主用 / OKX 自动切换）</option>";
  page += String("<option value='1'") + (g_config.exchangePref == EXCH_BINANCE ? " selected" : "") + ">仅 Binance Vision</option>";
  page += String("<option value='2'") + (g_config.exchangePref == EXCH_OKX ? " selected" : "") + ">仅 OKX</option>";
  page += F("</select><label>当前显示视图</label><select name='view'>");
  page += String("<option value='0'") + (g_config.viewMode == VIEW_MINIMAL ? " selected" : "") + ">极简大字桌面时钟</option>";
  page += String("<option value='1'") + (g_config.viewMode == VIEW_DASHBOARD ? " selected" : "") + ">精致行情仪表盘</option>";
  page += String("<option value='2'") + (g_config.viewMode == VIEW_KLINE ? " selected" : "") + ">专业 K 线蜡烛图</option>";
  page += F("</select><label>当前 K 线周期</label><select name='tf'>");
  page += String("<option value='0'") + (g_config.klineInterval == TF_1D ? " selected" : "") + ">日 K (1D)</option>";
  page += String("<option value='1'") + (g_config.klineInterval == TF_1W ? " selected" : "") + ">周 K (1W)</option>";
  page += String("<option value='2'") + (g_config.klineInterval == TF_1M ? " selected" : "") + ">月 K (1M)</option>";
  page += String("<option value='3'") + (g_config.klineInterval == TF_1Y ? " selected" : "") + ">年 K (1Y)</option>";
  page += F("</select><label>屏幕背光亮度</label><div class='range-wrap'>"
            "<input type='range' name='bright' min='10' max='100' step='5' value='");
  page += String(g_config.brightness);
  page += F("' oninput='bval.textContent=this.value+\"%\"'><span class='val' id='bval'>");
  page += String(g_config.brightness) + "%";
  page += F("</span></div><label>屏幕方向</label><select name='rot'>");
  page += String("<option value='3'") + (g_config.rotation == 3 ? " selected" : "") + ">标准方向（USB 在左侧）</option>";
  page += String("<option value='1'") + (g_config.rotation == 1 ? " selected" : "") + ">旋转 180°（USB 在右侧）</option>";
  page += F("</select><label>时区 (UTC 偏移)</label><select name='tz'>");
  for (int tz = -12; tz <= 14; ++tz) {
    String lbl = (tz >= 0) ? ("UTC+" + String(tz)) : ("UTC" + String(tz));
    if (tz == 8) lbl += " (北京时间)";
    page += "<option value='" + String(tz) + "'" + (g_config.tzOffsetHours == tz ? " selected" : "") + ">" + lbl + "</option>";
  }
  page += F(
    "</select><button type='submit' class='btn-primary'>保存并应用</button>"
    "<div class='tip'>实体按键：左键(IO0)短按切换视图 / 长按进入配网；"
    "右键(IO14)短按调节亮度或K线周期 / 长按旋转180°。</div></div></form>"
    "<div class='card'><form method='POST' action='/reset-wifi' onsubmit='return confirm(\"清除 Wi-Fi 并重启进入热点配网？\")'>"
    "<button type='submit' class='btn-danger'>清除 Wi-Fi 凭证并重新配网</button></form></div>"
    "<script>function scanWifi(){const el=document.getElementById('nets');el.innerHTML='正在扫描...';"
    "fetch('/scan').then(r=>r.json()).then(list=>{el.innerHTML='';if(!list.length){el.textContent='未发现周边 Wi-Fi';return;}"
    "list.forEach(n=>{const b=document.createElement('button');b.type='button';b.className='net-chip';"
    "b.textContent=n.ssid+' ('+n.rssi+'dBm)';b.onclick=()=>{document.getElementById('ssid').value=n.ssid;};"
    "el.appendChild(b);});}).catch(()=>{el.textContent='扫描失败';});}</script>"
    "</div></body></html>"
  );
  return page;
}

static void handleRoot() {
  s_server.sendHeader("Cache-Control", "no-store");
  s_server.send(200, "text/html; charset=utf-8", buildConfigPage());
}

static void handleScan() {
  int n = WiFi.scanNetworks(false, false);
  String json = "[";
  bool first = true;
  for (int i = 0; i < n; ++i) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    // Deduplicate stronger RSSI entries
    bool dup = false;
    for (int j = 0; j < i; ++j) {
      if (WiFi.SSID(j) == ssid) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    if (!first) json += ",";
    first = false;
    ssid.replace("\\", "\\\\");
    ssid.replace("\"", "\\\"");
    json += "{\"ssid\":\"" + ssid + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
  }
  json += "]";
  WiFi.scanDelete();
  s_server.send(200, "application/json", json);
}

static void handleSave() {
  String newSsid = s_server.hasArg("ssid") ? s_server.arg("ssid") : "";
  newSsid.trim();
  String newPass = s_server.hasArg("pass") ? s_server.arg("pass") : "";

  bool wifiChanged = false;
  if (!newSsid.isEmpty() && newSsid != g_config.wifiSsid) {
    g_config.wifiSsid = newSsid;
    wifiChanged = true;
  }
  if (!newPass.isEmpty()) {
    g_config.wifiPass = newPass;
    wifiChanged = true;
  }

  if (s_server.hasArg("color")) {
    g_config.colorScheme = (ColorScheme)constrain(s_server.arg("color").toInt(), 0, 1);
  }
  if (s_server.hasArg("exch")) {
    ExchangePref nextExch = (ExchangePref)constrain(s_server.arg("exch").toInt(), 0, 2);
    if (nextExch != g_config.exchangePref) {
      g_config.exchangePref = nextExch;
      g_sourceSwitchReq = true;
    }
  }
  if (s_server.hasArg("view")) {
    g_config.viewMode = (ViewMode)constrain(s_server.arg("view").toInt(), 0, VIEW_COUNT - 1);
  }
  if (s_server.hasArg("tf")) {
    KlineInterval nextTf = (KlineInterval)constrain(s_server.arg("tf").toInt(), 0, TF_COUNT - 1);
    if (nextTf != g_config.klineInterval) {
      g_config.klineInterval = nextTf;
      if (!MarketEngine::isKlineCached(nextTf)) {
        g_klineRefreshReq = true;
      }
    }
  }
  if (s_server.hasArg("bright")) {
    g_config.brightness = constrain(s_server.arg("bright").toInt(), 10, 100);
    applyBrightness(g_config.brightness);
  }
  if (s_server.hasArg("rot")) {
    uint8_t rot = (uint8_t)s_server.arg("rot").toInt();
    if ((rot == 1 || rot == 3) && rot != g_config.rotation) {
      g_config.rotation = rot;
      tft.setRotation(rot);
    }
  }
  if (s_server.hasArg("tz")) {
    int8_t tz = (int8_t)constrain(s_server.arg("tz").toInt(), -12, 14);
    if (tz != g_config.tzOffsetHours) {
      g_config.tzOffsetHours = tz;
      g_tzRefreshReq = true;
    }
  }

  Storage::saveConfig(g_config);

  bool needsRestart = (s_apRunning && !g_config.wifiSsid.isEmpty()) || (wifiChanged && !g_config.wifiSsid.isEmpty());
  String resp = F(
    "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='UTF-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<style>body{background:#0B0E11;color:#EAECEF;font-family:sans-serif;text-align:center;padding:40px 20px}"
    ".box{max-width:360px;margin:0 auto;background:#161A21;border:1px solid #2B3139;border-radius:14px;padding:24px}"
    "h2{color:#0ECB81;margin-top:0}a{display:inline-block;margin-top:16px;color:#F7931A;text-decoration:none}</style></head><body><div class='box'>"
  );
  if (needsRestart) {
    resp += F("<h2>保存成功</h2><p>设备正在重启并连接 Wi-Fi，屏幕将自动显示实时行情。</p></div></body></html>");
    s_server.send(200, "text/html; charset=utf-8", resp);
    s_restartAtMs = millis() + 900;
  } else {
    s_toastFromPortal = "WEB CONFIG SAVED";
    resp += F("<h2>设置已生效</h2><p>屏幕参数已即时更新。</p><a href='/'>返回设置页</a></div></body></html>");
    s_server.send(200, "text/html; charset=utf-8", resp);
  }
}

static void handleResetWifi() {
  Storage::clearWifiConfig(g_config);
  s_server.send(200, "text/html; charset=utf-8",
                "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='UTF-8'></head>"
                "<body style='background:#0B0E11;color:#EAECEF;font-family:sans-serif;text-align:center;padding:40px'>"
                "<h2>已清除 Wi-Fi</h2><p>设备即将重启进入热点配网模式 (BTC-Ticker-Setup)。</p></body></html>");
  s_restartAtMs = millis() + 900;
}

static void registerRoutes() {
  s_server.on("/", HTTP_GET, handleRoot);
  s_server.on("/scan", HTTP_GET, handleScan);
  s_server.on("/save", HTTP_POST, handleSave);
  s_server.on("/reset-wifi", HTTP_POST, handleResetWifi);

  // Captive portal probe endpoints for iOS, Android, Windows
  auto redirectRoot = []() {
    s_server.sendHeader("Location", "http://192.168.4.1/", true);
    s_server.send(302, "text/plain", "");
  };
  s_server.on("/generate_204", HTTP_GET, redirectRoot);
  s_server.on("/gen_204", HTTP_GET, redirectRoot);
  s_server.on("/hotspot-detect.html", HTTP_GET, handleRoot);
  s_server.on("/canonical.html", HTTP_GET, handleRoot);
  s_server.on("/ncsi.txt", HTTP_GET, redirectRoot);
  s_server.on("/fwlink", HTTP_GET, redirectRoot);
  s_server.onNotFound([redirectRoot]() {
    if (s_apRunning) {
      redirectRoot();
    } else {
      s_server.send(404, "text/plain", "Not found");
    }
  });
}

inline void startApPortal() {
  if (s_apRunning) return;
  g_portalMode = true;
  s_lanRunning = false;

  WiFi.disconnect(true, false);
  delay(80);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID);

  s_dns.setErrorReplyCode(DNSReplyCode::NoError);
  s_dns.start(53, "*", WiFi.softAPIP());

  s_server.stop();
  registerRoutes();
  s_server.begin();
  s_apRunning = true;
  Serial.printf("[PORTAL] AP '%s' started at http://%s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
}

inline void stopApPortalAndResumeSta() {
  if (!s_apRunning) return;
  s_dns.stop();
  s_server.stop();
  WiFi.softAPdisconnect(true);
  s_apRunning = false;
  g_portalMode = false;
  WiFi.mode(WIFI_STA);
  Serial.println("[PORTAL] Stopped AP, resuming STA mode");
}

inline void ensureLanServerStarted() {
  if (s_apRunning || s_lanRunning) return;
  if (WiFi.status() != WL_CONNECTED) return;

  registerRoutes();
  s_server.begin();
  s_lanRunning = true;
  Serial.printf("[WEB] LAN config UI ready at http://%s/\n", WiFi.localIP().toString().c_str());
}

inline bool isApRunning() {
  return s_apRunning;
}

inline String consumeToast() {
  String t = s_toastFromPortal;
  s_toastFromPortal = "";
  return t;
}

inline void tick() {
  if (s_apRunning) {
    s_dns.processNextRequest();
    s_server.handleClient();
  } else if (s_lanRunning) {
    s_server.handleClient();
  }

  if (s_restartAtMs != 0 && (int32_t)(millis() - s_restartAtMs) >= 0) {
    s_restartAtMs = 0;
    ESP.restart();
  }
}

}  // namespace Portal
