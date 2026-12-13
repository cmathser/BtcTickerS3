#pragma once

#include <LovyanGFX.hpp>
#include "config.h"

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789  _panel_instance;
  lgfx::Bus_Parallel8 _bus_instance;

public:
  LGFX() {
    {
      auto cfg = _bus_instance.config();
      cfg.port       = 0;
      cfg.freq_write = 16000000;
      cfg.pin_wr     = PIN_LCD_WR;
      cfg.pin_rd     = PIN_LCD_RD;
      cfg.pin_rs     = PIN_LCD_DC;
      cfg.pin_d0     = PIN_LCD_D0;
      cfg.pin_d1     = PIN_LCD_D1;
      cfg.pin_d2     = PIN_LCD_D2;
      cfg.pin_d3     = PIN_LCD_D3;
      cfg.pin_d4     = PIN_LCD_D4;
      cfg.pin_d5     = PIN_LCD_D5;
      cfg.pin_d6     = PIN_LCD_D6;
      cfg.pin_d7     = PIN_LCD_D7;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs           = PIN_LCD_CS;
      cfg.pin_rst          = PIN_LCD_RST;
      cfg.pin_busy         = -1;
      cfg.memory_width     = 240;
      cfg.memory_height    = 320;
      cfg.panel_width      = 170;
      cfg.panel_height     = 320;
      cfg.offset_x         = 35;
      cfg.offset_y         = 0;
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 16;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = true;
      cfg.invert           = true;
      cfg.rgb_order        = false;  // ST7789 MADCTL BGR mode for correct R/B channels on T-Display-S3
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = false;
      _panel_instance.config(cfg);
    }

    setPanel(&_panel_instance);
  }
};

inline LGFX tft;
inline LGFX_Sprite canvas(&tft);

static uint8_t      s_blLevel = 0;
static portMUX_TYPE s_blMux   = portMUX_INITIALIZER_UNLOCKED;

// T-Display-S3 uses an AW9364 1-wire 16-level pulse-dimming IC on GPIO 38
inline void setBacklightLevel(uint8_t value) {
  if (value > 16) value = 16;
  if (value == 0) {
    digitalWrite(PIN_LCD_BL, LOW);
    delay(3);
    s_blLevel = 0;
    return;
  }
  if (s_blLevel == 0) {
    digitalWrite(PIN_LCD_BL, HIGH);
    delayMicroseconds(35);
    s_blLevel = 16;
  }
  int from = 16 - s_blLevel;
  int to   = 16 - value;
  int num  = (16 + to - from) % 16;
  if (num > 0) {
    portENTER_CRITICAL(&s_blMux);
    for (int i = 0; i < num; ++i) {
      digitalWrite(PIN_LCD_BL, LOW);
      delayMicroseconds(2);
      digitalWrite(PIN_LCD_BL, HIGH);
      delayMicroseconds(2);
    }
    portEXIT_CRITICAL(&s_blMux);
  }
  s_blLevel = value;
}

inline void applyBrightness(uint8_t pct) {
  uint8_t clamped = constrain(pct, 10, 100);
  uint8_t targetLevel = (uint8_t)constrain((int)(1 + ((clamped - 10) * 15 + 45) / 90), 1, 16);
  setBacklightLevel(targetLevel);
}

inline bool initDisplay(uint8_t rotation, uint8_t brightnessPct) {
  // Enable LCD power rail on T-Display-S3 before initializing ST7789
  pinMode(PIN_LCD_POWER_ON, OUTPUT);
  digitalWrite(PIN_LCD_POWER_ON, HIGH);
  delay(20);

  // Reset AW9364 backlight IC into a known off state before initializing panel
  pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_BL, LOW);
  delay(3);
  s_blLevel = 0;

  if (!tft.init()) {
    Serial.println("[DISP] tft.init() failed!");
    return false;
  }

  tft.setRotation(rotation);
  tft.fillScreen(COL_BG);

  uint32_t freePsramBefore = (uint32_t)getPsramFreeBytes();
  canvas.setColorDepth(16);
  canvas.setPsram(true);
  bool ok = canvas.createSprite(SCREEN_W, SCREEN_H);
  bool usedPsram = ok && (freePsramBefore > (uint32_t)getPsramFreeBytes() + 50000);
  if (!ok) {
    Serial.println("[DISP] PSRAM sprite alloc failed, trying internal RAM...");
    canvas.setPsram(false);
    ok = canvas.createSprite(SCREEN_W, SCREEN_H);
  }

  applyBrightness(brightnessPct);

  Serial.printf("[DISP] Ready %dx%d rot=%u sprite=%s (%s) Heap=%u PSRAM=%u\n",
                tft.width(), tft.height(), rotation, ok ? "OK" : "FAIL",
                usedPsram ? "PSRAM" : "DRAM", ESP.getFreeHeap(), (unsigned)getPsramFreeBytes());
  return ok;
}
