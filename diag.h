#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_core_dump.h>
#include <esp_app_desc.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include "config.h"

namespace Diag {

constexpr const char* NVS_NS       = "btcdiag";
constexpr uint32_t    RTC_MAGIC    = 0x42544344UL;  // "BTCD"
constexpr uint16_t    RTC_VERSION  = 1;
constexpr uint8_t     MAX_HISTORY  = 16;

enum LoopStage : uint8_t {
  LOOP_BOOT      = 0,
  LOOP_IDLE      = 1,
  LOOP_BUTTONS   = 2,
  LOOP_PORTAL    = 3,
  LOOP_UI_RENDER = 4,
  LOOP_NVS_SAVE  = 5
};

enum NetStage : uint8_t {
  NET_IDLE        = 0,
  NET_WIFI_CONN   = 1,
  NET_HTTP_TICKER = 2,
  NET_HTTP_KLINE  = 3,
  NET_HTTP_TREND  = 4,
  NET_WS_LOOP     = 5,
  NET_WS_START    = 6
};

struct RtcBreadcrumb {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved;
  uint32_t bootSeq;
  uint32_t uptimeSec;
  int64_t  lastEpoch;
  uint16_t curHeapKB;
  uint16_t minHeapKB;
  uint16_t minBlockKB;
  uint16_t loopStackMinB;
  uint16_t netStackMinB;
  uint16_t wifiDrops;
  uint16_t wsDrops;
  uint16_t httpFails;
  uint16_t failovers;
  uint8_t  activeView;
  uint8_t  loopStage;
  uint8_t  netStage;
  uint8_t  pad;
  uint32_t checksum;
};

struct BootRecord {
  uint32_t bootSeq;
  uint8_t  resetReason;
  uint8_t  hadPrevRtc;
  uint8_t  prevView;
  uint8_t  prevLoopStage;
  uint8_t  prevNetStage;
  uint8_t  hasCoreDump;
  uint16_t pad;
  uint32_t prevUptimeSec;
  int64_t  prevEpoch;
  uint16_t prevMinHeapKB;
  uint16_t prevMinBlockKB;
  uint16_t prevLoopStkB;
  uint16_t prevNetStkB;
  uint16_t prevWifiDrops;
  uint16_t prevWsDrops;
  uint16_t prevHttpFails;
  uint16_t prevFailovers;
  uint32_t cdExcCause;
  uint32_t cdPc;
  char     cdTask[16];
};

struct CoreDumpInfo {
  bool     valid;
  bool     matchesCurrentApp;
  uint32_t excCause;
  uint32_t excVaddr;
  uint32_t excPc;
  char     excTask[16];
  uint8_t  btDepth;
  uint32_t bt[8];
  char     elfSha[16];
  char     curElfSha[16];
};

struct LiveTelemetry {
  uint32_t bootSeq;
  uint32_t uptimeSec;
  uint8_t  resetReason;
  uint16_t curHeapKB;
  uint16_t minHeapKB;
  uint16_t curBlockKB;
  uint16_t minBlockKB;
  uint16_t psramFreeKB;
  uint16_t psramTotalKB;
  uint16_t loopStackMinB;
  uint16_t netStackMinB;
  uint32_t wifiDrops;
  uint32_t wsDrops;
  uint32_t httpFails;
  uint32_t failovers;
  uint8_t  loopStage;
  uint8_t  netStage;
};

static RTC_NOINIT_ATTR RtcBreadcrumb    s_rtc;
static RTC_NOINIT_ATTR volatile uint8_t s_rtcLiveLoopStage;
static RTC_NOINIT_ATTR volatile uint8_t s_rtcLiveNetStage;

static portMUX_TYPE      s_diagMux          = portMUX_INITIALIZER_UNLOCKED;
static uint32_t          s_bootSeq          = 0;
static uint8_t           s_bootResetReason  = 0;
static uint16_t          s_minBlockKB       = 0xFFFF;
static uint16_t          s_loopStackMinB    = 0;
static uint16_t          s_netStackMinB     = 0;
static volatile uint32_t s_wifiDrops        = 0;
static volatile uint32_t s_wsDrops          = 0;
static volatile uint32_t s_httpFails        = 0;
static volatile uint32_t s_failovers        = 0;
static uint32_t          s_lastDiagTickMs   = 0;
static uint32_t          s_lastHeartbeatSec = 0;

static BootRecord   s_history[MAX_HISTORY];
static uint8_t      s_historyCount = 0;
static CoreDumpInfo s_coreDump     = {};

inline const char* loopStageLabel(uint8_t s) {
  switch (s) {
    case LOOP_BOOT:      return "BOOT";
    case LOOP_IDLE:      return "IDLE";
    case LOOP_BUTTONS:   return "BTN";
    case LOOP_PORTAL:    return "PORTAL";
    case LOOP_UI_RENDER: return "RENDER";
    case LOOP_NVS_SAVE:  return "NVS";
    default:             return "?";
  }
}

inline const char* netStageLabel(uint8_t s) {
  switch (s) {
    case NET_IDLE:        return "IDLE";
    case NET_WIFI_CONN:   return "WIFI";
    case NET_HTTP_TICKER: return "TICKER";
    case NET_HTTP_KLINE:  return "KLINE";
    case NET_HTTP_TREND:  return "TREND";
    case NET_WS_LOOP:     return "WS";
    case NET_WS_START:    return "WS_INIT";
    default:              return "?";
  }
}

inline const char* excCauseLabel(uint32_t cause, char* out, size_t len) {
  switch (cause) {
    case 0x41: snprintf(out, len, "DEBUG_EXC");        break;
    case 0x42: snprintf(out, len, "DOUBLE_EXC");       break;
    case 0x43: snprintf(out, len, "KERNEL_EXC");       break;
    case 0x44: snprintf(out, len, "COPROC_EXC");       break;
    case 0x45: snprintf(out, len, "INTWDT_CPU0");      break;
    case 0x46: snprintf(out, len, "INTWDT_CPU1");      break;
    case 0x47: snprintf(out, len, "CACHEERR");         break;
    case 0:    snprintf(out, len, "ILLEGAL_INSTR");    break;
    case 3:    snprintf(out, len, "LOAD_STORE_ERR");   break;
    case 6:    snprintf(out, len, "DIV_ZERO");         break;
    case 9:    snprintf(out, len, "UNALIGNED");        break;
    case 20:   snprintf(out, len, "INSTR_PROHIBITED"); break;
    case 28:   snprintf(out, len, "LOAD_PROHIBITED");  break;
    case 29:   snprintf(out, len, "STORE_PROHIBITED"); break;
    default:   snprintf(out, len, "EXCCAUSE_0x%lX", (unsigned long)cause); break;
  }
  return out;
}

inline const char* resetReasonShort(uint8_t r) {
  switch ((esp_reset_reason_t)r) {
    case ESP_RST_POWERON:  return "POWERON";
    case ESP_RST_EXT:      return "EXT";
    case ESP_RST_SW:       return "SW";
    case ESP_RST_PANIC:    return "PANIC";
    case ESP_RST_INT_WDT:  return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT:      return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_USB:      return "USB";
    default:               return "OTHER";
  }
}

static uint32_t fnv1a32(const void* data, size_t len) {
  const uint8_t* p = static_cast<const uint8_t*>(data);
  uint32_t h = 2166136261UL;
  for (size_t i = 0; i < len; ++i) {
    h ^= p[i];
    h *= 16777619UL;
  }
  return h;
}

static bool isCrashReset(esp_reset_reason_t r) {
  return (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT);
}

static uint16_t clampU16(uint32_t v) {
  return (v > 65535UL) ? 65535U : (uint16_t)v;
}

inline void setLoopStage(LoopStage st) {
  s_rtcLiveLoopStage = (uint8_t)st;
}

inline void setNetStage(NetStage st) {
  s_rtcLiveNetStage = (uint8_t)st;
}

inline void onWifiDisconnect() {
  portENTER_CRITICAL(&s_diagMux);
  s_wifiDrops = s_wifiDrops + 1;
  portEXIT_CRITICAL(&s_diagMux);
}

inline void onWsDisconnect() {
  portENTER_CRITICAL(&s_diagMux);
  s_wsDrops = s_wsDrops + 1;
  portEXIT_CRITICAL(&s_diagMux);
}

inline void onHttpFail() {
  portENTER_CRITICAL(&s_diagMux);
  s_httpFails = s_httpFails + 1;
  portEXIT_CRITICAL(&s_diagMux);
}

inline void onFailover() {
  portENTER_CRITICAL(&s_diagMux);
  s_failovers = s_failovers + 1;
  portEXIT_CRITICAL(&s_diagMux);
}

static void inspectCoreDump() {
  memset(&s_coreDump, 0, sizeof(s_coreDump));

  const esp_app_desc_t* appDesc = esp_app_get_description();
  if (appDesc) {
    char hex[12];
    snprintf(hex, sizeof(hex), "%02x%02x%02x%02x%02x",
             appDesc->app_elf_sha256[0], appDesc->app_elf_sha256[1],
             appDesc->app_elf_sha256[2], appDesc->app_elf_sha256[3],
             appDesc->app_elf_sha256[4]);
    hex[9] = '\0';
    snprintf(s_coreDump.curElfSha, sizeof(s_coreDump.curElfSha), "%s", hex);
  }

#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH && CONFIG_ESP_COREDUMP_DATA_FORMAT_ELF
  if (esp_core_dump_image_check() != ESP_OK) {
    return;
  }
  esp_core_dump_summary_t* sum = static_cast<esp_core_dump_summary_t*>(calloc(1, sizeof(esp_core_dump_summary_t)));
  if (!sum) {
    return;
  }
  if (esp_core_dump_get_summary(sum) == ESP_OK) {
    s_coreDump.valid    = true;
    s_coreDump.excCause = sum->ex_info.exc_cause;
    s_coreDump.excVaddr = sum->ex_info.exc_vaddr;
    s_coreDump.excPc    = sum->exc_pc;
    snprintf(s_coreDump.excTask, sizeof(s_coreDump.excTask), "%s", sum->exc_task);
    s_coreDump.excTask[sizeof(s_coreDump.excTask) - 1] = '\0';

    uint8_t d = (sum->exc_bt_info.depth > 8) ? 8 : (uint8_t)sum->exc_bt_info.depth;
    s_coreDump.btDepth = d;
    for (uint8_t i = 0; i < d; ++i) {
      s_coreDump.bt[i] = sum->exc_bt_info.bt[i];
    }

    char shaBuf[APP_ELF_SHA256_SZ + 1];
    size_t copyLen = sizeof(sum->app_elf_sha256);
    if (copyLen >= sizeof(shaBuf)) copyLen = sizeof(shaBuf) - 1;
    memcpy(shaBuf, sum->app_elf_sha256, copyLen);
    shaBuf[copyLen] = '\0';
    snprintf(s_coreDump.elfSha, sizeof(s_coreDump.elfSha), "%.9s", shaBuf);

    s_coreDump.matchesCurrentApp =
        (s_coreDump.elfSha[0] != '\0' && s_coreDump.curElfSha[0] != '\0' &&
         strncmp(s_coreDump.elfSha, s_coreDump.curElfSha, 9) == 0);
  }
  free(sum);
#endif
}

static void saveAndLoadHistoryLocked(const BootRecord& rec) {
  Preferences prefs;
  if (prefs.begin(NVS_NS, false)) {
    uint32_t seq  = prefs.getUInt("seq", 0) + 1;
    uint8_t  head = prefs.getUChar("head", 0) % MAX_HISTORY;
    uint8_t  cnt  = prefs.getUChar("cnt", 0);
    if (cnt > MAX_HISTORY) cnt = MAX_HISTORY;

    BootRecord toWrite = rec;
    toWrite.bootSeq = seq;
    s_bootSeq = seq;

    char key[8];
    snprintf(key, sizeof(key), "r%u", head);
    prefs.putBytes(key, &toWrite, sizeof(BootRecord));

    uint8_t nextHead = (head + 1) % MAX_HISTORY;
    uint8_t nextCnt  = (cnt < MAX_HISTORY) ? (cnt + 1) : MAX_HISTORY;
    prefs.putUInt("seq", seq);
    prefs.putUChar("head", nextHead);
    prefs.putUChar("cnt", nextCnt);

    // Load ring buffer newest-first into RAM cache
    s_historyCount = nextCnt;
    for (uint8_t i = 0; i < nextCnt; ++i) {
      uint8_t slot = (uint8_t)((head + MAX_HISTORY - i) % MAX_HISTORY);
      snprintf(key, sizeof(key), "r%u", slot);
      memset(&s_history[i], 0, sizeof(BootRecord));
      size_t got = prefs.getBytes(key, &s_history[i], sizeof(BootRecord));
      if (got != sizeof(BootRecord)) {
        s_history[i].bootSeq = 0;
      }
    }
    prefs.end();
  } else {
    s_bootSeq = 1;
    s_history[0] = rec;
    s_history[0].bootSeq = 1;
    s_historyCount = 1;
  }
}

static void updateRtcSnapshot(ViewMode activeView) {
  s_rtc.magic         = RTC_MAGIC;
  s_rtc.version       = RTC_VERSION;
  s_rtc.reserved      = 0;
  s_rtc.bootSeq       = s_bootSeq;
  s_rtc.uptimeSec     = (uint32_t)(esp_timer_get_time() / 1000000ULL);
  time_t nowSec       = time(nullptr);
  s_rtc.lastEpoch     = (nowSec > 1700000000) ? (int64_t)nowSec : 0;
  s_rtc.curHeapKB     = clampU16(ESP.getFreeHeap() / 1024);
  s_rtc.minHeapKB     = clampU16(ESP.getMinFreeHeap() / 1024);
  s_rtc.minBlockKB    = s_minBlockKB;
  s_rtc.loopStackMinB = s_loopStackMinB;
  s_rtc.netStackMinB  = s_netStackMinB;
  s_rtc.wifiDrops     = clampU16(s_wifiDrops);
  s_rtc.wsDrops       = clampU16(s_wsDrops);
  s_rtc.httpFails     = clampU16(s_httpFails);
  s_rtc.failovers     = clampU16(s_failovers);
  s_rtc.activeView    = (uint8_t)activeView;
  s_rtc.loopStage     = s_rtcLiveLoopStage;
  s_rtc.netStage      = s_rtcLiveNetStage;
  s_rtc.pad           = 0;
  s_rtc.checksum      = fnv1a32(&s_rtc, offsetof(RtcBreadcrumb, checksum));
}

inline void onBoot() {
  esp_reset_reason_t reason = esp_reset_reason();
  s_bootResetReason = (uint8_t)reason;

  // Snapshot previous RTC breadcrumb before overwriting
  bool prevValid = false;
  RtcBreadcrumb prev = {};
  uint8_t prevLiveLoop = s_rtcLiveLoopStage;
  uint8_t prevLiveNet  = s_rtcLiveNetStage;
  if (s_rtc.magic == RTC_MAGIC && s_rtc.version == RTC_VERSION) {
    uint32_t calc = fnv1a32(&s_rtc, offsetof(RtcBreadcrumb, checksum));
    if (calc == s_rtc.checksum) {
      prevValid = true;
      prev = s_rtc;
    }
  }

  inspectCoreDump();

  BootRecord rec = {};
  rec.resetReason = (uint8_t)reason;
  rec.hadPrevRtc  = prevValid ? 1 : 0;
  if (prevValid) {
    rec.prevView       = prev.activeView;
    rec.prevLoopStage  = (prevLiveLoop <= LOOP_NVS_SAVE) ? prevLiveLoop : prev.loopStage;
    rec.prevNetStage   = (prevLiveNet <= NET_WS_START) ? prevLiveNet : prev.netStage;
    rec.prevUptimeSec  = prev.uptimeSec;
    rec.prevEpoch      = prev.lastEpoch;
    rec.prevMinHeapKB  = prev.minHeapKB;
    rec.prevMinBlockKB = prev.minBlockKB;
    rec.prevLoopStkB   = prev.loopStackMinB;
    rec.prevNetStkB    = prev.netStackMinB;
    rec.prevWifiDrops  = prev.wifiDrops;
    rec.prevWsDrops    = prev.wsDrops;
    rec.prevHttpFails  = prev.httpFails;
    rec.prevFailovers  = prev.failovers;
  }
  if (isCrashReset(reason) && s_coreDump.valid) {
    rec.hasCoreDump = 1;
    rec.cdExcCause  = s_coreDump.excCause;
    rec.cdPc        = s_coreDump.excPc;
    snprintf(rec.cdTask, sizeof(rec.cdTask), "%s", s_coreDump.excTask);
  }

  saveAndLoadHistoryLocked(rec);

  // Initialize current session telemetry & RTC breadcrumb
  uint32_t curBlkKB = (uint32_t)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024);
  s_minBlockKB = clampU16(curBlkKB);
  s_wifiDrops  = 0;
  s_wsDrops    = 0;
  s_httpFails  = 0;
  s_failovers  = 0;
  s_rtcLiveLoopStage = LOOP_BOOT;
  s_rtcLiveNetStage  = NET_IDLE;
  updateRtcSnapshot(VIEW_MINIMAL);
  s_lastDiagTickMs   = millis();
  s_lastHeartbeatSec = 0;

  Serial.printf("[DIAG] Boot #%lu | Reason: %s (%u) | AppELF: %s\n",
                (unsigned long)s_bootSeq, resetReasonLabel(reason), (unsigned)reason,
                s_coreDump.curElfSha[0] ? s_coreDump.curElfSha : "?");
  if (prevValid) {
    Serial.printf("[DIAG] Prev session: up=%lus view=%s stage=%s/%s minHeap=%uKB minBlk=%uKB stk=%u/%uB drops=W%u/S%u/H%u/F%u\n",
                  (unsigned long)rec.prevUptimeSec, viewLabel((ViewMode)rec.prevView),
                  loopStageLabel(rec.prevLoopStage), netStageLabel(rec.prevNetStage),
                  rec.prevMinHeapKB, rec.prevMinBlockKB, rec.prevLoopStkB, rec.prevNetStkB,
                  rec.prevWifiDrops, rec.prevWsDrops, rec.prevHttpFails, rec.prevFailovers);
  }
  if (s_coreDump.valid) {
    char causeBuf[24];
    Serial.printf("[DIAG] Flash CoreDump: task=%s pc=0x%08lX cause=%s(0x%lX) vaddr=0x%08lX elf=%s (%s)\n",
                  s_coreDump.excTask, (unsigned long)s_coreDump.excPc,
                  excCauseLabel(s_coreDump.excCause, causeBuf, sizeof(causeBuf)),
                  (unsigned long)s_coreDump.excCause, (unsigned long)s_coreDump.excVaddr,
                  s_coreDump.elfSha, s_coreDump.matchesCurrentApp ? "current" : "old-fw");
  } else {
    Serial.println("[DIAG] Flash CoreDump: none");
  }
}

inline void tick(ViewMode activeView, TaskHandle_t loopHandle, TaskHandle_t netHandle) {
  uint32_t now = millis();
  if ((now - s_lastDiagTickMs) < 1000) return;
  s_lastDiagTickMs = now;

  uint16_t curBlkKB = clampU16((uint32_t)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
  if (curBlkKB < s_minBlockKB) s_minBlockKB = curBlkKB;

  if (loopHandle) {
    s_loopStackMinB = clampU16((uint32_t)uxTaskGetStackHighWaterMark(loopHandle) * sizeof(StackType_t));
  }
  if (netHandle) {
    s_netStackMinB = clampU16((uint32_t)uxTaskGetStackHighWaterMark(netHandle) * sizeof(StackType_t));
  }

  updateRtcSnapshot(activeView);

  if (s_rtc.uptimeSec >= s_lastHeartbeatSec + 300) {
    s_lastHeartbeatSec = s_rtc.uptimeSec;
    Serial.printf("[DIAG] HB up=%lus heap=%u/%uKB blk=%u/%uKB psram=%uKB stk=%u/%uB drops=W%lu/S%lu/H%lu/F%lu stage=%s/%s\n",
                  (unsigned long)s_rtc.uptimeSec, s_rtc.curHeapKB, s_rtc.minHeapKB,
                  curBlkKB, s_minBlockKB, (unsigned)(getPsramFreeBytes() / 1024),
                  s_loopStackMinB, s_netStackMinB,
                  (unsigned long)s_wifiDrops, (unsigned long)s_wsDrops,
                  (unsigned long)s_httpFails, (unsigned long)s_failovers,
                  loopStageLabel(s_rtcLiveLoopStage), netStageLabel(s_rtcLiveNetStage));
  }
}

inline void getLiveTelemetry(LiveTelemetry& out) {
  out.bootSeq       = s_bootSeq;
  out.uptimeSec     = (uint32_t)(esp_timer_get_time() / 1000000ULL);
  out.resetReason   = s_bootResetReason;
  out.curHeapKB     = clampU16(ESP.getFreeHeap() / 1024);
  out.minHeapKB     = clampU16(ESP.getMinFreeHeap() / 1024);
  out.curBlockKB    = clampU16((uint32_t)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
  out.minBlockKB    = (s_minBlockKB == 0xFFFF) ? out.curBlockKB : s_minBlockKB;
  out.psramFreeKB   = clampU16((uint32_t)(getPsramFreeBytes() / 1024));
  out.psramTotalKB  = clampU16((uint32_t)(getPsramTotalBytes() / 1024));
  out.loopStackMinB = s_loopStackMinB;
  out.netStackMinB  = s_netStackMinB;
  out.wifiDrops     = s_wifiDrops;
  out.wsDrops       = s_wsDrops;
  out.httpFails     = s_httpFails;
  out.failovers     = s_failovers;
  out.loopStage     = s_rtcLiveLoopStage;
  out.netStage      = s_rtcLiveNetStage;
}

inline const CoreDumpInfo& getCoreDumpInfo() {
  return s_coreDump;
}

inline uint8_t getHistoryCount() {
  return s_historyCount;
}

inline const BootRecord* getHistory(uint8_t idx) {
  if (idx >= s_historyCount) return nullptr;
  return &s_history[idx];
}

inline void clearHistoryAndCoreDump() {
  Preferences prefs;
  if (prefs.begin(NVS_NS, false)) {
    prefs.clear();
    prefs.end();
  }
  esp_core_dump_image_erase();

  s_historyCount = 0;
  memset(s_history, 0, sizeof(s_history));
  char curSha[16];
  snprintf(curSha, sizeof(curSha), "%s", s_coreDump.curElfSha);
  memset(&s_coreDump, 0, sizeof(s_coreDump));
  snprintf(s_coreDump.curElfSha, sizeof(s_coreDump.curElfSha), "%s", curSha);
  Serial.println("[DIAG] Cleared NVS boot history and flash CoreDump");
}

}  // namespace Diag
