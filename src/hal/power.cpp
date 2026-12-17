#include "power.h"
#include <Arduino.h>
#include <WiFi.h>
#include <stdio.h>
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_sleep.h"
#include "../app_state.h"
#include "../config.h"
#include "../i18n.h"
#include "../input.h"
#include "../net/web_panel.h"
#include "../storage/storage.h"
#include "../ui/ui_common.h"
#include "../utils.h"
#include "lcd_driver.h"

// ========================= Battery Reading =========================
void readBattery() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 4; i++) sum += (uint32_t)analogRead(BAT_ADC_PIN);
  batteryAdcRaw = (uint16_t)(sum / 4U);
  batteryVoltage = (batteryAdcRaw / 4095.0f) * 3.3f * BAT_VOLTAGE_DIVIDER;
  float pct = (batteryVoltage - BAT_MIN_V) / (BAT_MAX_V - BAT_MIN_V) * 100.0f;
  batteryPercent = (int)constrain(pct, 0.0f, 100.0f);
}

// ========================= Brightness & Sleep Control =========================
void wakeBacklight(uint32_t now) {
  lastActivityTime = now;
  bool wasNight = nightOff;
  uint8_t target = currentActiveBrightness();
  if (wasNight || backlightLevel != target) {
    nightOff = false;
    if (wasNight) { toastActive = false; toastDirty = false; }  // Clear stale sleep toast
    backlightLevel = target;
    analogWrite(LCD_BL, backlightLevel);
    needsFullRedraw = true;
  }
}

void cycleBrightnessPreset() {
  cfg.blActivePreset = (cfg.blActivePreset + 1) % 4;
  nightOff = false;
  backlightLevel = currentActiveBrightness();
  analogWrite(LCD_BL, backlightLevel);
  lastActivityTime = millis();
  saveConfig();
  char tBuf[32];
  unsigned pct = (unsigned)((uint32_t)backlightLevel * 100U / 255U);
  snprintf(tBuf, sizeof(tBuf), STR[currentLang].toastBlFmt, (unsigned)(cfg.blActivePreset + 1), pct);
  requestToast(tBuf, UI_AMBER, 1600);
}

void updateBacklight(uint32_t now) {
  uint32_t idle = now - lastActivityTime;

  if (cfg.sleepSec > 0 && !nightOff && !sleepRequested && idle >= (uint32_t)cfg.sleepSec * 1000UL) {
    sleepRequested = true;
    deferredActionMs = 0;
    return;
  }

  if (nightOff) return;

  uint8_t target = isBacklightDimmed(now) ? cfg.blDim : currentActiveBrightness();
  if (target != backlightLevel) {
    backlightLevel = target;
    analogWrite(LCD_BL, backlightLevel);
  }
}

void waitButtonsReleased(uint32_t maxMs) {
  uint32_t start = millis();
  while ((digitalRead(BUTTON_A) == LOW || digitalRead(BUTTON_B) == LOW) &&
         (millis() - start < maxMs)) {
    delay(10);
  }
  delay(40);
}

void enterSleep() {
  const LangStrings* s = &STR[currentLang];
  saveCache();

  if (cfg.sleepMode == SLEEP_NIGHT) {
    nightOff = true;
    backlightLevel = 0;
    analogWrite(LCD_BL, 0);
    return;
  }

  stopWebServer();
  backlightLevel = currentActiveBrightness();
  analogWrite(LCD_BL, backlightLevel);

  if (cfg.sleepMode == SLEEP_LIGHT) {
    drawStatusOverlay(s->sleepTitle, s->sleepLineLight, s->sleepLineWake, UI_BLUE);
    delay(350);
    waitButtonsReleased(3000);

    WiFi.disconnect(false);
    WiFi.mode(WIFI_OFF);
    prevWifiConnected = false;

    lcdWriteCommand(0x28);  // Display Off
    lcdWriteCommand(0x10);  // Sleep In
    analogWrite(LCD_BL, 0);

    gpio_wakeup_enable(BUTTON_A, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_light_sleep_start();
    gpio_wakeup_disable(BUTTON_A);

    lcdWriteCommand(0x11); delay(120);
    lcdWriteCommand(0x29);
    nightOff = false;
    toastActive = false;
    toastDirty = false;
    backlightLevel = currentActiveBrightness();
    analogWrite(LCD_BL, backlightLevel);

    WiFi.mode(WIFI_STA);
    WiFi.begin();

    resetInputStateAfterWake();
    lastActivityTime = millis();
    loadWindowStart = millis();
    activeMicrosAccum = 0;
    needsFullRedraw = true;
    lcdDrawCurrentView();
    return;
  }

  // SLEEP_DEEP
  drawStatusOverlay(s->sleepTitle, s->sleepLineDeep, s->sleepLineWake, UI_PURPLE);
  delay(450);
  waitButtonsReleased(3000);

  WiFi.disconnect(false);
  WiFi.mode(WIFI_OFF);
  lcdWriteCommand(0x28);
  lcdWriteCommand(0x10);
  analogWrite(LCD_BL, 0);
  digitalWrite(LCD_POWER, LOW);
  gpio_hold_en(LCD_POWER);
  gpio_deep_sleep_hold_en();

  rtc_gpio_init(BUTTON_A);
  rtc_gpio_set_direction(BUTTON_A, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(BUTTON_A);
  rtc_gpio_pulldown_dis(BUTTON_A);
  esp_sleep_enable_ext0_wakeup(BUTTON_A, 0);
  esp_deep_sleep_start();
}
