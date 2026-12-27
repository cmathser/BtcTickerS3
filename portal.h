#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_timer.h>
#include <time.h>
#include "config.h"
#include "diag.h"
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

static String jsonEscape(const char* s) {
  String out;
  if (!s) return out;
  out.reserve(strlen(s) + 4);
  for (size_t i = 0; s[i] != '\0'; ++i) {
    char c = s[i];
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if ((uint8_t)c >= 0x20) out += c;
  }
  return out;
}

static void formatUptime(uint32_t sec, char* out, size_t len) {
  uint32_t d = sec / 86400UL;
  uint32_t h = (sec % 86400UL) / 3600UL;
  uint32_t m = (sec % 3600UL) / 60UL;
  uint32_t s = sec % 60UL;
  if (d > 0) {
    snprintf(out, len, "%lud %02lu:%02lu:%02lu", (unsigned long)d, (unsigned long)h, (unsigned long)m, (unsigned long)s);
  } else {
    snprintf(out, len, "%02lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
  }
}

static void formatEpochShort(int64_t epoch, int8_t tzHours, char* out, size_t len) {
  if (epoch <= 1700000000LL) {
    snprintf(out, len, "--");
    return;
  }
  time_t shifted = (time_t)(epoch + (int64_t)tzHours * 3600LL);
  struct tm t;
  gmtime_r(&shifted, &t);
  snprintf(out, len, "%02d-%02d %02d:%02d", t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min);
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
  page.reserve(10500);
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
    ".cd-box{background:#0B0E11;border:1px solid #2B3139;border-radius:10px;padding:10px;font-size:12px;line-height:1.6;margin-bottom:10px}"
    ".cd-warn{border-color:#F6465D}.cd-ok{color:#0ECB81}.cd-err{color:#F6465D}.mono{font-family:ui-monospace,Menlo,monospace;font-size:11px;word-break:break-all}"
    ".tbl-wrap{overflow-x:auto;margin-bottom:10px}"
    "table.hist{width:100%;border-collapse:collapse;font-size:11px;white-space:nowrap}"
    "table.hist th,table.hist td{padding:5px 6px;border-bottom:1px solid #2B3139;text-align:left}"
    "table.hist th{color:#848E9C;font-weight:600}"
    ".diag-actions{display:flex;gap:8px;align-items:center;flex-wrap:wrap}"
    ".diag-link{font-size:12px;color:#F7931A;text-decoration:none;padding:6px 10px;border:1px solid #2B3139;border-radius:8px;background:#0B0E11}"
    ".btn-clear{font-size:12px;color:#F6465D;background:transparent;border:1px solid #F6465D;border-radius:8px;padding:6px 10px;cursor:pointer}"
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

  Diag::LiveTelemetry live;
  Diag::getLiveTelemetry(live);
  char upBuf[32];
  formatUptime(live.uptimeSec, upBuf, sizeof(upBuf));

  bool wsUp = false;
  char srcBuf[8] = "---";
  MarketEngine::getDiagnostics(wsUp, srcBuf, sizeof(srcBuf));
  String feedStatus = wsUp ? ("WebSocket (" + String(srcBuf) + ")") : ("REST (" + String(srcBuf) + ")");
  String wifiDiag = (WiFi.status() == WL_CONNECTED)
      ? (String(WiFi.RSSI()) + " dBm / 断 " + String((unsigned long)live.wifiDrops))
      : ("未连接 / 断 " + String((unsigned long)live.wifiDrops));

  page += F("</div></div></div><div class='card'><div class='diag-title'>系统运行状态</div><div class='diag-grid'>");
  page += "<div><span class='diag-k'>已运行时长</span><span class='diag-v'>" + String(upBuf) + "</span></div>";
  page += "<div><span class='diag-k'>累计启动次数</span><span class='diag-v'>#" + String((unsigned long)live.bootSeq) + "</span></div>";
  page += "<div><span class='diag-k'>上次重启原因</span><span class='diag-v'>" + htmlEscape(resetReasonLabel((esp_reset_reason_t)live.resetReason)) + "</span></div>";
  page += "<div><span class='diag-k'>内部堆 (可用/最低/最大块)</span><span class='diag-v'>" + String(live.curHeapKB) + " / " + String(live.minHeapKB) + " / " + String(live.curBlockKB) + " KB</span></div>";
  page += "<div><span class='diag-k'>PSRAM (可用/总计)</span><span class='diag-v'>" + String(live.psramFreeKB) + " / " + String(live.psramTotalKB) + " KB</span></div>";
  page += "<div><span class='diag-k'>任务栈最小余量 (loop/net)</span><span class='diag-v'>" + String(live.loopStackMinB) + " / " + String(live.netStackMinB) + " B</span></div>";
  page += "<div><span class='diag-k'>Wi-Fi 信号 / 断连</span><span class='diag-v'>" + htmlEscape(wifiDiag) + "</span></div>";
  page += "<div><span class='diag-k'>行情通道 / 异常</span><span class='diag-v'>" + htmlEscape(feedStatus) + " · S" + String((unsigned long)live.wsDrops) + "/H" + String((unsigned long)live.httpFails) + "</span></div>";
  page += F("</div></div>");

  // CoreDump & Reboot History Card
  const Diag::CoreDumpInfo& cd = Diag::getCoreDumpInfo();
  page += F("<div class='card'><div class='diag-title'>崩溃转储与重启历史</div>");
  if (cd.valid) {
    char causeBuf[24];
    char hexBuf[16];
    page += F("<div class='cd-box cd-warn'><div class='cd-err' style='font-weight:700;margin-bottom:4px'>检测到 Flash CoreDump</div>");
    page += "<div>任务: <b>" + htmlEscape(cd.excTask) + "</b> · 原因: <b>" +
            htmlEscape(Diag::excCauseLabel(cd.excCause, causeBuf, sizeof(causeBuf))) +
            "</b> (0x" + String(cd.excCause, HEX) + ")</div>";
    snprintf(hexBuf, sizeof(hexBuf), "0x%08lX", (unsigned long)cd.excPc);
    page += "<div class='mono'>PC: " + String(hexBuf);
    snprintf(hexBuf, sizeof(hexBuf), "0x%08lX", (unsigned long)cd.excVaddr);
    page += " · VAddr: " + String(hexBuf) + "</div>";
    if (cd.btDepth > 0) {
      page += F("<div class='mono'>BT:");
      for (uint8_t i = 0; i < cd.btDepth; ++i) {
        snprintf(hexBuf, sizeof(hexBuf), " 0x%08lX", (unsigned long)cd.bt[i]);
        page += String(hexBuf);
      }
      page += F("</div>");
    }
    page += "<div class='mono'>ELF: " + htmlEscape(cd.elfSha) + " (" +
            (cd.matchesCurrentApp ? "当前固件" : "旧版本固件") + ") · 当前: " +
            htmlEscape(cd.curElfSha) + "</div></div>";
  } else {
    page += F("<div class='cd-box'><span class='cd-ok'>无崩溃转储</span></div>");
  }

  uint8_t hCnt = Diag::getHistoryCount();
  if (hCnt > 0) {
    page += F("<div class='tbl-wrap'><table class='hist'><thead><tr>"
              "<th>#</th><th>原因</th><th>上次运行时长</th><th>上次时间</th><th>最低堆/块</th><th>W/S/H</th>"
              "</tr></thead><tbody>");
    for (uint8_t i = 0; i < hCnt; ++i) {
      const Diag::BootRecord* r = Diag::getHistory(i);
      if (!r || r->bootSeq == 0) continue;
      char rUp[24], rTime[20];
      if (r->hadPrevRtc) {
        formatUptime(r->prevUptimeSec, rUp, sizeof(rUp));
        formatEpochShort(r->prevEpoch, g_config.tzOffsetHours, rTime, sizeof(rTime));
      } else {
        snprintf(rUp, sizeof(rUp), "--");
        snprintf(rTime, sizeof(rTime), "--");
      }
      page += "<tr><td>" + String((unsigned long)r->bootSeq) + "</td>";
      page += "<td>" + htmlEscape(Diag::resetReasonShort(r->resetReason)) + (r->hasCoreDump ? "*" : "") + "</td>";
      page += "<td>" + String(rUp) + "</td>";
      page += "<td>" + String(rTime) + "</td>";
      if (r->hadPrevRtc) {
        page += "<td>" + String(r->prevMinHeapKB) + "/" + String(r->prevMinBlockKB) + "K</td>";
        page += "<td>" + String(r->prevWifiDrops) + "/" + String(r->prevWsDrops) + "/" + String(r->prevHttpFails) + "</td>";
      } else {
        page += "<td>--</td><td>--</td>";
      }
      page += "</tr>";
    }
    page += F("</tbody></table></div>");
  }

  page += F(
    "<div class='diag-actions'>"
    "<a class='diag-link' href='/diag.json'>查看完整 JSON 诊断</a>"
    "<form method='POST' action='/clear-diag' style='margin:0' onsubmit='return confirm(\"清除重启历史与 Flash CoreDump？\")'>"
    "<button type='submit' class='btn-clear'>清除重启历史与旧 CoreDump</button></form>"
    "</div></div>"
    "<form method='POST' action='/save'>"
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

static void handleDiagJson() {
  Diag::LiveTelemetry live;
  Diag::getLiveTelemetry(live);
  bool wsUp = false;
  char srcBuf[8] = "---";
  MarketEngine::getDiagnostics(wsUp, srcBuf, sizeof(srcBuf));
  uint8_t trendPts = 0;
  uint8_t klineCounts[TF_COUNT] = {0, 0, 0, 0};
  MarketEngine::getCacheDiagnostics(trendPts, klineCounts);
  const Diag::CoreDumpInfo& cd = Diag::getCoreDumpInfo();

  String out;
  out.reserve(3072);
  char hexBuf[16];
  char causeBuf[24];

  out += "{\"live\":{";
  out += "\"bootSeq\":" + String((unsigned long)live.bootSeq);
  out += ",\"uptimeSec\":" + String((unsigned long)live.uptimeSec);
  out += ",\"resetReason\":\"" + jsonEscape(Diag::resetReasonShort(live.resetReason)) + "\"";
  out += ",\"resetReasonCode\":" + String(live.resetReason);
  out += ",\"curHeapKB\":" + String(live.curHeapKB);
  out += ",\"minHeapKB\":" + String(live.minHeapKB);
  out += ",\"curBlockKB\":" + String(live.curBlockKB);
  out += ",\"minBlockKB\":" + String(live.minBlockKB);
  out += ",\"psramFreeKB\":" + String(live.psramFreeKB);
  out += ",\"psramTotalKB\":" + String(live.psramTotalKB);
  out += ",\"loopStackMinB\":" + String(live.loopStackMinB);
  out += ",\"netStackMinB\":" + String(live.netStackMinB);
  out += ",\"wifiConnected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false");
  out += ",\"rssi\":" + String(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -100);
  out += ",\"wsConnected\":" + String(wsUp ? "true" : "false");
  out += ",\"activeSource\":\"" + jsonEscape(srcBuf) + "\"";
  out += ",\"wifiDrops\":" + String((unsigned long)live.wifiDrops);
  out += ",\"wsDrops\":" + String((unsigned long)live.wsDrops);
  out += ",\"httpFails\":" + String((unsigned long)live.httpFails);
  out += ",\"failovers\":" + String((unsigned long)live.failovers);
  out += ",\"loopStage\":\"" + jsonEscape(Diag::loopStageLabel(live.loopStage)) + "\"";
  out += ",\"netStage\":\"" + jsonEscape(Diag::netStageLabel(live.netStage)) + "\"";
  out += "},\"cache\":{";
  out += "\"trend24h\":" + String(trendPts);
  out += ",\"k1d\":" + String(klineCounts[TF_1D]);
  out += ",\"k1w\":" + String(klineCounts[TF_1W]);
  out += ",\"k1m\":" + String(klineCounts[TF_1M]);
  out += ",\"k1y\":" + String(klineCounts[TF_1Y]);
  out += "},\"coredump\":{";
  out += "\"valid\":" + String(cd.valid ? "true" : "false");
  out += ",\"matchesCurrentApp\":" + String(cd.matchesCurrentApp ? "true" : "false");
  out += ",\"curElfSha\":\"" + jsonEscape(cd.curElfSha) + "\"";
  if (cd.valid) {
    out += ",\"excTask\":\"" + jsonEscape(cd.excTask) + "\"";
    out += ",\"excCause\":\"" + jsonEscape(Diag::excCauseLabel(cd.excCause, causeBuf, sizeof(causeBuf))) + "\"";
    snprintf(hexBuf, sizeof(hexBuf), "0x%lX", (unsigned long)cd.excCause);
    out += ",\"excCauseHex\":\"" + String(hexBuf) + "\"";
    snprintf(hexBuf, sizeof(hexBuf), "0x%08lX", (unsigned long)cd.excPc);
    out += ",\"excPc\":\"" + String(hexBuf) + "\"";
    snprintf(hexBuf, sizeof(hexBuf), "0x%08lX", (unsigned long)cd.excVaddr);
    out += ",\"excVaddr\":\"" + String(hexBuf) + "\"";
    out += ",\"elfSha\":\"" + jsonEscape(cd.elfSha) + "\"";
    out += ",\"bt\":[";
    for (uint8_t i = 0; i < cd.btDepth; ++i) {
      if (i > 0) out += ",";
      snprintf(hexBuf, sizeof(hexBuf), "0x%08lX", (unsigned long)cd.bt[i]);
      out += "\"" + String(hexBuf) + "\"";
    }
    out += "]";
  }
  out += "},\"history\":[";
  uint8_t hCnt = Diag::getHistoryCount();
  bool first = true;
  for (uint8_t i = 0; i < hCnt; ++i) {
    const Diag::BootRecord* r = Diag::getHistory(i);
    if (!r || r->bootSeq == 0) continue;
    if (!first) out += ",";
    first = false;
    out += "{\"bootSeq\":" + String((unsigned long)r->bootSeq);
    out += ",\"resetReason\":\"" + jsonEscape(Diag::resetReasonShort(r->resetReason)) + "\"";
    out += ",\"hadPrevRtc\":" + String(r->hadPrevRtc ? "true" : "false");
    if (r->hadPrevRtc) {
      out += ",\"prevView\":\"" + jsonEscape(viewLabel((ViewMode)r->prevView)) + "\"";
      out += ",\"prevLoopStage\":\"" + jsonEscape(Diag::loopStageLabel(r->prevLoopStage)) + "\"";
      out += ",\"prevNetStage\":\"" + jsonEscape(Diag::netStageLabel(r->prevNetStage)) + "\"";
      out += ",\"prevUptimeSec\":" + String((unsigned long)r->prevUptimeSec);
      out += ",\"prevEpoch\":" + String((long long)r->prevEpoch);
      out += ",\"prevMinHeapKB\":" + String(r->prevMinHeapKB);
      out += ",\"prevMinBlockKB\":" + String(r->prevMinBlockKB);
      out += ",\"prevLoopStkB\":" + String(r->prevLoopStkB);
      out += ",\"prevNetStkB\":" + String(r->prevNetStkB);
      out += ",\"prevWifiDrops\":" + String(r->prevWifiDrops);
      out += ",\"prevWsDrops\":" + String(r->prevWsDrops);
      out += ",\"prevHttpFails\":" + String(r->prevHttpFails);
      out += ",\"prevFailovers\":" + String(r->prevFailovers);
    }
    out += ",\"hasCoreDump\":" + String(r->hasCoreDump ? "true" : "false");
    if (r->hasCoreDump) {
      out += ",\"cdExcCause\":\"" + jsonEscape(Diag::excCauseLabel(r->cdExcCause, causeBuf, sizeof(causeBuf))) + "\"";
      snprintf(hexBuf, sizeof(hexBuf), "0x%08lX", (unsigned long)r->cdPc);
      out += ",\"cdPc\":\"" + String(hexBuf) + "\"";
      out += ",\"cdTask\":\"" + jsonEscape(r->cdTask) + "\"";
    }
    out += "}";
  }
  out += "]}";

  s_server.sendHeader("Cache-Control", "no-store");
  s_server.send(200, "application/json; charset=utf-8", out);
}

static void handleClearDiag() {
  Diag::clearHistoryAndCoreDump();
  s_toastFromPortal = "DIAG CLEARED";
  s_server.send(200, "text/html; charset=utf-8",
                "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='UTF-8'>"
                "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                "<style>body{background:#0B0E11;color:#EAECEF;font-family:sans-serif;text-align:center;padding:40px 20px}"
                ".box{max-width:360px;margin:0 auto;background:#161A21;border:1px solid #2B3139;border-radius:14px;padding:24px}"
                "h2{color:#0ECB81;margin-top:0}a{display:inline-block;margin-top:16px;color:#F7931A;text-decoration:none}</style></head>"
                "<body><div class='box'><h2>已清除诊断记录</h2>"
                "<p>重启历史与 Flash CoreDump 已清空。</p><a href='/'>返回设置页</a></div></body></html>");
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
  s_server.on("/diag.json", HTTP_GET, handleDiagJson);
  s_server.on("/clear-diag", HTTP_POST, handleClearDiag);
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
