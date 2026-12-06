#pragma once

#include <LovyanGFX.hpp>
#include "config.h"

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789  _panel_instance;
  lgfx::Bus_Parallel8 _bus_instance;
  lgfx::Light_PWM     _light_instance;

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

    {
      auto cfg = _light_instance.config();
      cfg.pin_bl      = PIN_LCD_BL;
      cfg.invert      = false;
      cfg.freq        = 44100;
      cfg.pwm_channel = 7;
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }

    setPanel(&_panel_instance);
  }
};

inline LGFX tft;
inline LGFX_Sprite canvas(&tft);

inline void applyBrightness(uint8_t pct) {
  uint8_t clamped = constrain(pct, 10, 100);
  uint8_t pwm = map(clamped, 10, 100, 26, 255);
  tft.setBrightness(pwm);
}

inline bool initDisplay(uint8_t rotation, uint8_t brightnessPct) {
  // Enable LCD power rail on T-Display-S3 before initializing ST7789
  pinMode(PIN_LCD_POWER_ON, OUTPUT);
  digitalWrite(PIN_LCD_POWER_ON, HIGH);
  delay(20);

  if (!tft.init()) {
    Serial.println("[DISP] tft.init() failed!");
    return false;
  }

  tft.setRotation(rotation);
  tft.fillScreen(COL_BG);
  applyBrightness(brightnessPct);

  canvas.setColorDepth(16);
  canvas.setPsram(true);
  bool ok = canvas.createSprite(SCREEN_W, SCREEN_H);
  if (!ok) {
    Serial.println("[DISP] PSRAM sprite alloc failed, trying internal RAM...");
    canvas.setPsram(false);
    ok = canvas.createSprite(SCREEN_W, SCREEN_H);
  }

  Serial.printf("[DISP] Ready %dx%d rot=%u sprite=%s\n",
                tft.width(), tft.height(), rotation, ok ? "OK" : "FAIL");
  return ok;
}
