#pragma once

#include <Preferences.h>
#include "config.h"

namespace Storage {

constexpr const char* NVS_NS = "btcticker";

inline void loadConfig(AppConfig& cfg) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) {
    Serial.println("[NVS] No saved namespace yet, using defaults");
    return;
  }

  cfg.wifiSsid      = prefs.getString("ssid", "");
  cfg.wifiPass      = prefs.getString("pass", "");
  cfg.colorScheme   = (ColorScheme)constrain(prefs.getUChar("color", COLOR_CN_RED_UP), 0, 1);
  cfg.exchangePref  = (ExchangePref)constrain(prefs.getUChar("exch", EXCH_AUTO), 0, 2);
  cfg.viewMode      = VIEW_MINIMAL;
  cfg.klineInterval = TF_1D;
  cfg.brightness    = constrain(prefs.getUChar("bright", 100), 10, 100);
  uint8_t rot       = prefs.getUChar("rot", 3);
  cfg.rotation      = (rot == 1 || rot == 3) ? rot : 3;
  cfg.tzOffsetHours = constrain(prefs.getChar("tz", 8), -12, 14);

  prefs.end();
  Serial.printf("[NVS] Loaded ssid='%s' color=%u exch=%u view=%u tf=%u bright=%u rot=%u tz=%d\n",
                cfg.wifiSsid.c_str(), cfg.colorScheme, cfg.exchangePref,
                cfg.viewMode, cfg.klineInterval, cfg.brightness, cfg.rotation, cfg.tzOffsetHours);
}

inline void saveConfig(const AppConfig& cfg) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) {
    Serial.println("[NVS] Failed to open namespace for write");
    return;
  }

  prefs.putString("ssid", cfg.wifiSsid);
  prefs.putString("pass", cfg.wifiPass);
  prefs.putUChar("color", (uint8_t)cfg.colorScheme);
  prefs.putUChar("exch", (uint8_t)cfg.exchangePref);
  prefs.putUChar("view", (uint8_t)cfg.viewMode);
  prefs.putUChar("tf", (uint8_t)cfg.klineInterval);
  prefs.putUChar("bright", cfg.brightness);
  prefs.putUChar("rot", cfg.rotation);
  prefs.putChar("tz", cfg.tzOffsetHours);

  prefs.end();
}

inline void saveBrightness(uint8_t brightness) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) return;
  prefs.putUChar("bright", brightness);
  prefs.end();
}

inline void clearWifiConfig(AppConfig& cfg) {
  cfg.wifiSsid = "";
  cfg.wifiPass = "";
  saveConfig(cfg);
}

}  // namespace Storage
