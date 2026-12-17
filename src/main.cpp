/**
 * LILYGO T-Display-S3: Real-Time Tracker (v2 — Modular PlatformIO Architecture)
 * Features: Menu hub default (VIEW_MENU, 1/7..7/7 cursor),
 *           3-page Quick Cycle (VIEW_OVERVIEW 1/3 -> VIEW_BATTERY 2/3 -> VIEW_WIFI 3/3),
 *           Menu-only pages (VIEW_SYSTEM 1/1, VIEW_TRACKER 1/1, VIEW_REMOTE 1/2 <-> 2/2),
 *           Fast 8080 parallel ST7789V driver, Bilingual (EN / ZH-TW via cjk_font12.h),
 *           Fixed 5x7 ASCII font, NTP time sync, 4-preset brightness & 3 sleep modes,
 *           LittleFS config/cache (2038-safe unsigned JSON parsing), Serial debug commands,
 *           and hardened LAN Web Status & Control Panel (Port 80, zero CDN).
 *
 * Hardware: LILYGO T-Display-S3 (ESP32-S3, ST7789V 1.9" 320x170 landscape)
 * Deep/Light sleep wake pin: BUTTON_A (GPIO14 / RTC_GPIO14) — avoids GPIO0 strapping pin
 */

#include <Arduino.h>
#include <WiFi.h>
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_sleep.h"

#include "app_state.h"
#include "config.h"
#include "hal/lcd_driver.h"
#include "hal/power.h"
#include "input.h"
#include "net/web_panel.h"
#include "net/wifi_ntp.h"
#include "serial_debug.h"
#include "storage/storage.h"
#include "ui/ui_common.h"
#include "utils.h"

void setup() {
  Serial.begin(115200);
  delay(120);

  esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
  bool wokeFromDeepSleep = (wakeCause == ESP_SLEEP_WAKEUP_EXT0);

  gpio_deep_sleep_hold_dis();
  gpio_hold_dis(LCD_POWER);
  if (wokeFromDeepSleep) rtc_gpio_deinit(BUTTON_A);

  initInput();

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  initStorage();

  backlightLevel = currentActiveBrightness();
  lcdInit();
  readBattery();
  initWiFi(wokeFromDeepSleep);

  temperature = temperatureRead();
  freeHeap = ESP.getFreeHeap();
  totalHeap = ESP.getHeapSize();
  freePsram = ESP.getFreePsram();
  totalPsram = ESP.getPsramSize();

  if (fsMounted && !cacheLoaded) saveCache();

  if (WiFi.status() == WL_CONNECTED) {
    prevWifiConnected = true;
    startNtpSync();
    startWebServer();
  }

  loadWindowStart = millis();
  lastActivityTime = millis();
  currentView = VIEW_MENU;
  menuSelected = 0;
  menuScrollTop = 0;
  needsFullRedraw = true;
  lcdDrawCurrentView();
  Serial.println("[BOOT] Ready (send 'h' for debug commands)");
}

void loop() {
  uint32_t iterStart = micros();
  uint32_t now = millis();

  handleSerialCommands();

  // ---- Wi-Fi edge detection (auto start/stop NTP & WebServer) ----
  bool wifiOn = (WiFi.status() == WL_CONNECTED);
  if (wifiOn && !prevWifiConnected) {
    startNtpSync();
    startWebServer();
    if (currentView == VIEW_WIFI || currentView == VIEW_REMOTE) needsFullRedraw = true;
  } else if (!wifiOn && prevWifiConnected) {
    stopWebServer();
    if (currentView == VIEW_WIFI || currentView == VIEW_REMOTE) needsFullRedraw = true;
  }
  prevWifiConnected = wifiOn;

  pollWebServer();
  pollNtpSync();
  pollButtons(now);
  flushToast(now);

  // ---- Deferred network / sleep actions ----
  if (wifiReconnectRequested && (deferredActionMs == 0 || (int32_t)(now - deferredActionMs) >= 0)) {
    wifiReconnectRequested = false;
    reconnectWifiAndNtp();
    flushToast(now);
  }

  if (wifiPortalRequested && (deferredActionMs == 0 || (int32_t)(now - deferredActionMs) >= 0)) {
    wifiPortalRequested = false;
    openWifiPortal();
    saveCache();
    currentView = VIEW_MENU;
    needsFullRedraw = true;
    lcdDrawCurrentView();
    lastActivityTime = millis();
    loadWindowStart = millis();
    activeMicrosAccum = 0;
    iterStart = micros();
  }

  if (sleepRequested && (deferredActionMs == 0 || (int32_t)(now - deferredActionMs) >= 0)) {
    sleepRequested = false;
    enterSleep();
    lastActivityTime = millis();
    loadWindowStart = millis();
    activeMicrosAccum = 0;
    iterStart = micros();
  }

  // ---- 1-second telemetry tick ----
  uint32_t iterEnd = micros();
  activeMicrosAccum += (iterEnd - iterStart);

  uint32_t windowMs = now - loadWindowStart;
  if (windowMs >= 1000UL) {
    cpuLoad = (float)activeMicrosAccum / ((float)windowMs * 10.0f);
    if (cpuLoad > 100.0f) cpuLoad = 100.0f;
    activeMicrosAccum = 0;
    loadWindowStart = now;

    cpuHist[cpuHistIdx] = (uint8_t)constrain(cpuLoad, 0.0f, 100.0f);
    cpuHistIdx = (cpuHistIdx + 1) % CPU_HIST_LEN;
    if (cpuHistCount < CPU_HIST_LEN) cpuHistCount++;

    temperature = temperatureRead();
    freeHeap = ESP.getFreeHeap();
    totalHeap = ESP.getHeapSize();
    freePsram = ESP.getFreePsram();
    totalPsram = ESP.getPsramSize();
    readBattery();

    if (now - lastCacheSaveMs >= (uint32_t)cfg.cacheIntervalSec * 1000UL) {
      saveCache();
    }

    lcdDrawCurrentView();
  }

  updateBacklight(now);
  delay(2);
}
