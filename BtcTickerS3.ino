#include <Arduino.h>
#include <WiFi.h>
#include "config.h"
#include "diag.h"
#include "display_driver.h"
#include "storage.h"
#include "buttons.h"
#include "market_data.h"
#include "portal.h"
#include "ui_renderer.h"

AppConfig         g_config;
MarketData        g_market;
SemaphoreHandle_t g_marketMutex     = nullptr;
volatile bool     g_portalMode      = false;
volatile bool     g_klineRefreshReq = false;
volatile bool     g_sourceSwitchReq = false;
volatile bool     g_tzRefreshReq    = false;

static ButtonManager s_buttons;
static MarketData    s_uiSnap;
static TaskHandle_t  s_loopTaskHandle      = nullptr;
static uint32_t      s_lastFrameMs         = 0;
static uint32_t      s_lastRenderedMarketMs= 0;
static bool          s_forceRedraw         = false;
static uint32_t      s_brightSaveAtMs      = 0;

static void handleButtons() {
  ButtonEvent evt = s_buttons.poll();
  if (evt == BTN_NONE) return;
  s_forceRedraw = true;

  if (evt == BTN1_SHORT) {
    if (Portal::isApRunning()) return;
    g_config.viewMode = (ViewMode)((g_config.viewMode + 1) % VIEW_COUNT);
    if (g_config.viewMode == VIEW_KLINE) {
      g_config.klineInterval = TF_1D;
      if (!MarketEngine::isKlineCached(TF_1D)) {
        g_klineRefreshReq = true;
      }
    }
    char msg[32];
    snprintf(msg, sizeof(msg), "VIEW: %s", viewLabel(g_config.viewMode));
    UiRenderer::showToast(msg);
  } else if (evt == BTN1_LONG) {
    if (Portal::isApRunning()) {
      if (!g_config.wifiSsid.isEmpty()) {
        Portal::stopApPortalAndResumeSta();
        UiRenderer::showToast("RESUMING WI-FI");
      }
    } else {
      Portal::startApPortal();
      UiRenderer::showToast("AP SETUP MODE");
    }
  } else if (evt == BTN2_SHORT) {
    if (Portal::isApRunning()) return;
    if (g_config.viewMode == VIEW_KLINE) {
      g_config.klineInterval = (KlineInterval)((g_config.klineInterval + 1) % TF_COUNT);
      if (!MarketEngine::isKlineCached(g_config.klineInterval)) {
        g_klineRefreshReq = true;
      }
      char msg[32];
      snprintf(msg, sizeof(msg), "KLINE: %s", intervalLabel(g_config.klineInterval));
      UiRenderer::showToast(msg);
    } else {
      static const uint8_t kSteps[] = {100, 70, 40, 15};
      uint8_t nextB = kSteps[0];
      for (size_t i = 0; i < sizeof(kSteps); ++i) {
        if (g_config.brightness > kSteps[i]) {
          nextB = kSteps[i];
          break;
        }
      }
      g_config.brightness = nextB;
      char msg[32];
      snprintf(msg, sizeof(msg), "BRIGHTNESS %u%%", g_config.brightness);
      UiRenderer::showToast(msg);
      applyBrightness(g_config.brightness);
      s_brightSaveAtMs = millis() + 1000;
    }
  } else if (evt == BTN2_LONG) {
    g_config.rotation = (g_config.rotation == 3) ? 1 : 3;
    tft.setRotation(g_config.rotation);
    Storage::saveConfig(g_config);
    UiRenderer::showToast(g_config.rotation == 3 ? "USB LEFT" : "USB RIGHT (180)");
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // Prevent HWCDC 2s blocking when USB host is not reading serial
  delay(250);
  Serial.println("\n=== LILYGO T-Display-S3 BTC Ticker ===");
  Serial.printf("[SYS] Chip: %s Rev %d | Reset: %s | Heap: %u | PSRAM: %u/%u\n",
                ESP.getChipModel(), ESP.getChipRevision(),
                resetReasonLabel(esp_reset_reason()),
                ESP.getFreeHeap(), (unsigned)getPsramFreeBytes(), (unsigned)getPsramTotalBytes());

  s_loopTaskHandle = xTaskGetCurrentTaskHandle();
  Diag::onBoot();

  g_marketMutex = xSemaphoreCreateMutex();
  Storage::loadConfig(g_config);
  s_buttons.begin();

  initDisplay(g_config.rotation, g_config.brightness);
  for (uint8_t i = 0; i < 4; ++i) {
    UiRenderer::renderBootSplash(i);
    delay(160);
  }

  // Allow holding IO0 during boot splash to force Captive Portal setup
  if (digitalRead(PIN_BTN_LEFT) == LOW || g_config.wifiSsid.isEmpty()) {
    Portal::startApPortal();
  }

  MarketEngine::startNetworkTask();
}

void loop() {
  Diag::setLoopStage(Diag::LOOP_BUTTONS);
  handleButtons();

  Diag::setLoopStage(Diag::LOOP_PORTAL);
  Portal::tick();

  if (!Portal::isApRunning()) {
    Portal::ensureLanServerStarted();

    char ipBuf[24];
    if (MarketEngine::consumeWifiConnectedToast(ipBuf, sizeof(ipBuf))) {
      char msg[40];
      snprintf(msg, sizeof(msg), "WEB: %s", ipBuf);
      UiRenderer::showToast(msg, 2800);
    }
  }

  String webToast = Portal::consumeToast();
  if (!webToast.isEmpty()) {
    UiRenderer::showToast(webToast.c_str());
  }

  uint32_t now = millis();
  uint32_t mktMs = MarketEngine::getLastUpdateMs();
  bool marketChanged = (mktMs != s_lastRenderedMarketMs);
  bool fastMode = Portal::isApRunning() ||
                  UiRenderer::isToastActive() ||
                  (WiFi.status() != WL_CONNECTED) ||
                  (s_uiSnap.lastTickDir != 0 && (now - s_uiSnap.lastTickMs) < 550);
  uint32_t frameInterval = fastMode ? 50 : 250;

  if (s_forceRedraw || marketChanged || (now - s_lastFrameMs) >= frameInterval) {
    s_forceRedraw = false;
    s_lastFrameMs = now;
    s_lastRenderedMarketMs = mktMs;
    Diag::setLoopStage(Diag::LOOP_UI_RENDER);
    MarketEngine::copyMarketSnapshot(s_uiSnap, g_config.klineInterval);
    UiRenderer::renderActiveView(s_uiSnap, g_config, Portal::isApRunning());
  }

  if (s_brightSaveAtMs != 0 && (int32_t)(millis() - s_brightSaveAtMs) >= 0) {
    s_brightSaveAtMs = 0;
    Diag::setLoopStage(Diag::LOOP_NVS_SAVE);
    Storage::saveBrightness(g_config.brightness);
  }

  Diag::tick(g_config.viewMode, s_loopTaskHandle, MarketEngine::getNetworkTaskHandle());
  Diag::setLoopStage(Diag::LOOP_IDLE);
  delay(5);
}
