#include "ui_pages.h"
// Modified by OpenCode: World Clock feature
#include <Arduino.h>
#include <WiFi.h>
#include <stdio.h>
#include "../app_state.h"
#include "../config.h"
#include "../hal/font_render.h"
#include "../hal/lcd_driver.h"
#include "../i18n.h"
#include "../world_clock.h"
#include "../utils.h"
#include "ui_common.h"

void drawViewOverview() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tOverview, UI_CYAN, VIEW_OVERVIEW);
    drawPanel(8,   22, 149, 34, UI_PANEL, UI_BORDER);
    drawPanel(163, 22, 149, 34, UI_PANEL, UI_BORDER);
    drawPanel(8,   60, 149, 34, UI_PANEL, UI_BORDER);
    drawPanel(163, 60, 149, 34, UI_PANEL, UI_BORDER);
    drawText(14,  26, "CPU",      UI_CYAN,   UI_PANEL);
    drawText(169, 26, s->lblTemp, UI_AMBER,  UI_PANEL);
    drawText(14,  64, s->lblHeap, UI_PURPLE, UI_PANEL);
    drawText(169, 64, s->lblBat,  UI_GREEN,  UI_PANEL);
    drawPanel(8, 99, 304, 50, UI_PANEL, UI_BORDER);
    drawText(14, 103, s->lblCpuTrace, UI_TEXT_DIM, UI_PANEL);
    lcdFillRect(14, 143, 292, 1, UI_BORDER);
    drawCurrentFooter();
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tOverview, UI_CYAN, VIEW_OVERVIEW);
  }

  char buf[64];
  uint8_t cpuPct = (uint8_t)constrain(cpuLoad, 0.0f, 100.0f);
  snprintf(buf, sizeof(buf), "%d%%", cpuPct);
  drawAsciiRightPadded(151, 28, buf, 5, UI_TEXT, UI_PANEL);
  drawBar(14, 44, 137, 5, cpuPct, UI_TRACK, loadColor(cpuLoad));

  snprintf(buf, sizeof(buf), "%.1fC", temperature);
  drawAsciiRightPadded(306, 28, buf, 6, UI_TEXT, UI_PANEL);
  uint8_t tempPct = (uint8_t)constrain((temperature - 10.0f) / 70.0f * 100.0f, 0.0f, 100.0f);
  drawBar(169, 44, 137, 5, tempPct, UI_TRACK, UI_AMBER);

  uint8_t heapUsedPct = totalHeap > 0 ? (uint8_t)((1.0f - (float)freeHeap / totalHeap) * 100.0f) : 0;
  snprintf(buf, sizeof(buf), "%lu/%luK", (unsigned long)(freeHeap / 1024UL), (unsigned long)(totalHeap / 1024UL));
  drawAsciiRightPadded(151, 66, buf, 10, UI_TEXT, UI_PANEL);
  drawBar(14, 82, 137, 5, heapUsedPct, UI_TRACK, UI_PURPLE);

  snprintf(buf, sizeof(buf), "%.2fV %d%%", batteryVoltage, batteryPercent);
  drawAsciiRightPadded(306, 66, buf, 10, UI_TEXT, UI_PANEL);
  drawBar(169, 82, 137, 5, (uint8_t)batteryPercent, UI_TRACK, batteryColor(batteryPercent));

  char upBuf[16]; formatUptime(upBuf, sizeof(upBuf));
  unsigned blPct = (unsigned)((uint32_t)backlightLevel * 100U / 255U);
  snprintf(buf, sizeof(buf), s->overviewTraceRightFmt, upBuf, blPct);
  drawTextRightWidth(306, 103, buf, 180, UI_TEXT_DIM, UI_PANEL);

  uint16_t plotH = 24;
  for (uint8_t i = 0; i < CPU_HIST_LEN; i++) {
    uint16_t bx = 14 + i * 6;
    uint8_t val = 0;
    if (i < cpuHistCount) {
      int idx = (int)cpuHistIdx - cpuHistCount + i;
      while (idx < 0) idx += CPU_HIST_LEN;
      val = cpuHist[idx % CPU_HIST_LEN];
    }
    uint16_t bh = (val > 0) ? (uint16_t)((uint32_t)val * plotH / 100U) : 0;
    if (bh == 0 && i < cpuHistCount) bh = 1;
    if (bh > plotH) bh = plotH;
    if (bh < plotH) lcdFillRect(bx, 118, 4, plotH - bh, UI_PANEL);
    if (bh > 0) lcdFillRect(bx, 118 + (plotH - bh), 4, bh, (i < cpuHistCount) ? loadColor(val) : UI_BORDER);
  }
}

void drawViewSystem() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tSystem, UI_PURPLE, VIEW_SYSTEM);
    drawPanel(8, 23, 304, 125, UI_PANEL, UI_BORDER);
    drawText(16, 30, "CPU",      UI_CYAN,   UI_PANEL);
    drawText(16, 52, s->lblTemp, UI_AMBER,  UI_PANEL);
    drawText(16, 74, s->lblHeap, UI_PURPLE, UI_PANEL);
    drawText(16, 96, "PSRAM",    UI_ORANGE, UI_PANEL);
    lcdFillRect(16, 118, 288, 1, UI_BORDER);
    drawCurrentFooter();
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tSystem, UI_PURPLE, VIEW_SYSTEM);
  }

  char buf[96];
  uint8_t cpuPct = (uint8_t)constrain(cpuLoad, 0.0f, 100.0f);
  drawBar(66, 33, 146, 6, cpuPct, UI_TRACK, loadColor(cpuLoad));
  snprintf(buf, sizeof(buf), "%.1f%%", cpuLoad);
  drawAsciiRightPadded(304, 32, buf, 7, UI_TEXT, UI_PANEL);

  uint8_t tempPct = (uint8_t)constrain((temperature - 10.0f) / 70.0f * 100.0f, 0.0f, 100.0f);
  drawBar(66, 55, 146, 6, tempPct, UI_TRACK, UI_AMBER);
  snprintf(buf, sizeof(buf), "%.1f C", temperature);
  drawAsciiRightPadded(304, 54, buf, 7, UI_TEXT, UI_PANEL);

  uint8_t heapPct = totalHeap > 0 ? (uint8_t)((1.0f - (float)freeHeap / totalHeap) * 100.0f) : 0;
  drawBar(66, 77, 146, 6, heapPct, UI_TRACK, UI_PURPLE);
  snprintf(buf, sizeof(buf), "%lu/%luK", (unsigned long)(freeHeap / 1024UL), (unsigned long)(totalHeap / 1024UL));
  drawAsciiRightPadded(304, 76, buf, 11, UI_TEXT, UI_PANEL);

  uint8_t psramPct = totalPsram > 0 ? (uint8_t)((1.0f - (float)freePsram / totalPsram) * 100.0f) : 0;
  drawBar(66, 99, 146, 6, psramPct, UI_TRACK, UI_ORANGE);
  if (totalPsram > 0) snprintf(buf, sizeof(buf), "%lu/%luK", (unsigned long)(freePsram / 1024UL), (unsigned long)(totalPsram / 1024UL));
  else snprintf(buf, sizeof(buf), "N/A");
  drawAsciiRightPadded(304, 98, buf, 11, UI_TEXT, UI_PANEL);

  char upBuf[16]; formatUptime(upBuf, sizeof(upBuf));
  snprintf(buf, sizeof(buf), s->sysSummaryFmt, upBuf, batteryVoltage, batteryPercent, backlightLevel);
  drawTextWidth(16, 126, buf, 288, UI_TEXT_DIM, UI_PANEL);
}

void drawViewTracker() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tTracker, UI_GREEN, VIEW_TRACKER);
    drawPanel(8,   23, 149, 58, UI_PANEL, UI_BORDER);
    drawPanel(163, 23, 149, 58, UI_PANEL, UI_BORDER);
    drawPanel(8,   86, 304, 62, UI_PANEL, UI_BORDER);
    drawText(16,  28, s->trkLinkTitle,  UI_TEXT_MUTE, UI_PANEL);
    drawText(171, 28, s->trkCacheTitle, UI_TEXT_MUTE, UI_PANEL);
    drawText(16,  90, s->trkInputTitle, UI_TEXT_MUTE, UI_PANEL);
    lcdFillRect(16, 104, 288, 1, UI_BORDER);
    drawCurrentFooter();
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tTracker, UI_GREEN, VIEW_TRACKER);
  }

  char buf[64];
  bool online = (WiFi.status() == WL_CONNECTED);

  lcdFillRect(16, 48, 6, 6, online ? UI_GREEN : UI_RED);
  drawTextWidth(26, 45, online ? s->online : s->offline, 118, online ? UI_GREEN : UI_RED, UI_PANEL);
  if (online) snprintf(buf, sizeof(buf), s->trkRssiFmt, WiFi.RSSI());
  else snprintf(buf, sizeof(buf), "%s", s->offlineFallback);
  drawTextWidth(16, 63, buf, 134, UI_TEXT_DIM, UI_PANEL);

  uint16_t cacheCol = fsMounted ? (cacheSaved || cacheLoaded ? UI_GREEN : UI_AMBER) : UI_RED;
  const char* cacheState = !fsMounted ? s->cacheUnmounted : (cacheSaved ? s->cacheSaved : (cacheLoaded ? s->cacheLoaded : s->cacheEmpty));
  lcdFillRect(171, 48, 6, 6, cacheCol);
  drawTextWidth(181, 45, cacheState, 118, cacheCol, UI_PANEL);

  if (cacheSaveEpoch >= VALID_EPOCH_MIN) {
    char tBuf[12]; formatEpochHms(cacheSaveEpoch, tBuf, sizeof(tBuf));
    snprintf(buf, sizeof(buf), "%s #%lu", tBuf, (unsigned long)cacheSaveCount);
  } else if (cacheSaved) {
    snprintf(buf, sizeof(buf), s->trkSavedFmt, (unsigned long)((millis() - lastCacheSaveMs) / 1000UL), (unsigned long)cacheSaveCount);
  } else {
    snprintf(buf, sizeof(buf), "%s", cacheLoaded ? s->trkRestored : s->trkAwaiting);
  }
  drawTextWidth(171, 63, buf, 134, UI_TEXT_DIM, UI_PANEL);

  bool btnA = (digitalRead(BUTTON_A) == LOW);
  bool btnB = (digitalRead(BUTTON_B) == LOW);

  lcdFillRect(16, 109, 138, 18, btnA ? UI_PANEL_SEL : UI_BG);
  drawRectOutline(16, 109, 138, 18, btnA ? UI_CYAN : UI_BORDER);
  lcdFillRect(22, 116, 5, 5, btnA ? UI_CYAN : UI_TEXT_MUTE);
  drawTextWidth(32, 112, btnA ? s->btnALow : s->btnAHigh, 118, btnA ? UI_TEXT : UI_TEXT_DIM, btnA ? UI_PANEL_SEL : UI_BG);

  lcdFillRect(166, 109, 138, 18, btnB ? UI_PANEL_SEL : UI_BG);
  drawRectOutline(166, 109, 138, 18, btnB ? UI_GREEN : UI_BORDER);
  lcdFillRect(172, 116, 5, 5, btnB ? UI_GREEN : UI_TEXT_MUTE);
  drawTextWidth(182, 112, btnB ? s->btnBLow : s->btnBHigh, 118, btnB ? UI_TEXT : UI_TEXT_DIM, btnB ? UI_PANEL_SEL : UI_BG);

  const char* mode = nightOff ? s->modeNight : (isBacklightDimmed(millis()) ? s->modeDim : s->modeActive);
  snprintf(buf, sizeof(buf), s->trkBlFmt, backlightLevel, (unsigned)(cfg.blActivePreset + 1), mode);
  drawTextWidth(16, 131, buf, 288, UI_TEXT_DIM, UI_PANEL);
}

void drawViewBattery() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tBattery, UI_ORANGE, VIEW_BATTERY);
    drawPanel(8, 23, 304, 125, UI_PANEL, UI_BORDER);
    drawRectOutline(20, 38, 76, 36, UI_TEXT_DIM);
    lcdFillRect(96, 49, 4, 14, UI_TEXT_DIM);
    drawText(20, 84, s->batPin, UI_TEXT_MUTE, UI_PANEL);
    drawAscii(20, 101, "ADC1_CH0", UI_TEXT_MUTE, UI_PANEL);
    char divBuf[32]; snprintf(divBuf, sizeof(divBuf), s->batDivFmt, BAT_VOLTAGE_DIVIDER);
    drawText(20, 114, divBuf, UI_TEXT_MUTE, UI_PANEL);
    lcdFillRect(114, 32, 1, 108, UI_BORDER);
    drawText(126, 32,  s->batVolt,   UI_TEXT_DIM, UI_PANEL);
    drawText(126, 50,  s->batCharge, UI_TEXT_DIM, UI_PANEL);
    drawText(126, 78,  s->batRange,  UI_TEXT_DIM, UI_PANEL);
    drawText(126, 97,  s->batState,  UI_TEXT_DIM, UI_PANEL);
    drawText(126, 116, s->batRaw,    UI_TEXT_DIM, UI_PANEL);
    char rngBuf[24]; snprintf(rngBuf, sizeof(rngBuf), "%.2f-%.2fV", BAT_MIN_V, BAT_MAX_V);
    drawAsciiRightPadded(300, 80, rngBuf, 12, UI_TEXT_DIM, UI_PANEL);
    drawCurrentFooter();
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tBattery, UI_ORANGE, VIEW_BATTERY);
  }

  uint16_t bCol = batteryColor(batteryPercent);
  uint8_t activeSegs = (uint8_t)((batteryPercent + 10) / 20);
  if (batteryPercent > 0 && activeSegs == 0) activeSegs = 1;
  if (activeSegs > 5) activeSegs = 5;
  for (uint8_t i = 0; i < 5; i++) lcdFillRect(24 + i * 14, 42, 12, 28, (i < activeSegs) ? bCol : UI_TRACK);

  char buf[32];
  snprintf(buf, sizeof(buf), "%.2f V", batteryVoltage);
  drawAsciiRightPadded(300, 34, buf, 9, UI_TEXT, UI_PANEL);
  snprintf(buf, sizeof(buf), "%d%%", batteryPercent);
  drawAsciiRightPadded(300, 52, buf, 5, bCol, UI_PANEL);
  drawBar(126, 66, 174, 5, (uint8_t)batteryPercent, UI_TRACK, bCol);

  const char* stateStr = (batteryVoltage > 4.25f) ? s->batHigh :
                         (batteryPercent >= 45)   ? s->batGood :
                         (batteryPercent >= 20)   ? s->batLow  : s->batCrit;
  drawTextRightWidth(300, 97, stateStr, 80, (batteryVoltage > 4.25f) ? UI_CYAN : bCol, UI_PANEL);
  snprintf(buf, sizeof(buf), "%u / 4095", batteryAdcRaw);
  drawAsciiRightPadded(300, 118, buf, 12, UI_TEXT_DIM, UI_PANEL);
}

void drawViewWifi() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tWifi, UI_BLUE, VIEW_WIFI);
    drawPanel(8, 23, 304, 125, UI_PANEL, UI_BORDER);
    drawText(16, 29,  s->wifiStatus, UI_TEXT_MUTE, UI_PANEL);
    drawText(16, 51,  s->wifiSsid,   UI_TEXT_MUTE, UI_PANEL);
    drawText(16, 73,  s->wifiIp,     UI_TEXT_MUTE, UI_PANEL);
    drawText(16, 95,  s->wifiRssi,   UI_TEXT_MUTE, UI_PANEL);
    drawText(16, 118, s->wifiWeb,    UI_TEXT_MUTE, UI_PANEL);
    lcdFillRect(16, 46,  288, 1, UI_BORDER);
    lcdFillRect(16, 68,  288, 1, UI_BORDER);
    lcdFillRect(16, 90,  288, 1, UI_BORDER);
    lcdFillRect(16, 112, 288, 1, UI_BORDER);
    drawCurrentFooter();
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tWifi, UI_BLUE, VIEW_WIFI);
  }

  bool connected = (WiFi.status() == WL_CONNECTED);
  int rssi = connected ? WiFi.RSSI() : 0;

  lcdFillRect(82, 33, 5, 5, connected ? UI_GREEN : UI_RED);
  drawTextWidth(92, 29, connected ? s->wifiConnected : s->wifiDisconnected, 140, connected ? UI_GREEN : UI_RED, UI_PANEL);
  drawTextWidth(82, 51, connected ? WiFi.SSID().c_str() : "-", 218, UI_TEXT, UI_PANEL);
  drawTextWidth(82, 73, connected ? WiFi.localIP().toString().c_str() : "0.0.0.0", 140, UI_TEXT, UI_PANEL);

  char rssiBuf[48];
  if (connected) {
    const char* q = (rssi >= -60) ? s->sigGood : (rssi >= -75 ? s->sigFair : s->sigWeak);
    snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm (%s)", rssi, q);
  } else {
    snprintf(rssiBuf, sizeof(rssiBuf), "--");
  }
  drawTextWidth(82, 95, rssiBuf, 190, connected ? UI_TEXT_DIM : UI_TEXT_MUTE, UI_PANEL);
  drawSignalBars(280, 96, rssi, connected);

  if (connected && webServerRunning) {
    char urlBuf[40];
    snprintf(urlBuf, sizeof(urlBuf), "http://%s", WiFi.localIP().toString().c_str());
    drawTextWidth(82, 118, urlBuf, 220, UI_CYAN, UI_PANEL);
  } else {
    drawTextWidth(82, 118, s->wifiPortalHint, 220, UI_TEXT_DIM, UI_PANEL);
  }
}

void drawViewRemote() {
  const LangStrings* s = &STR[currentLang];
  if (!needsFullRedraw) {
    drawTopBar(s->tRemote, UI_TEAL, VIEW_REMOTE);
    return;
  }

  lcdFillScreen(UI_BG);
  drawTopBar(s->tRemote, UI_TEAL, VIEW_REMOTE);
  drawPanel(8, 23, 304, 125, UI_PANEL, UI_BORDER);

  bool connected = (WiFi.status() == WL_CONNECTED);

  if (remoteTab == 0) {
    // ---- Tab 1 (1/2): How to connect & live URL ----
    drawText(16, 29, s->rmtTab1Title, UI_TEAL, UI_PANEL);

    const char* linkTxt = (connected && webServerRunning) ? s->rmtLinkOn : s->rmtLinkOff;
    uint16_t linkCol = (connected && webServerRunning) ? UI_GREEN : UI_AMBER;
    uint16_t tw = measureTextPx(linkTxt);
    if (tw > 125) tw = 125;
    lcdFillRect(304 - tw - 10, 33, 5, 5, linkCol);
    drawTextRightWidth(304, 29, linkTxt, 125, linkCol, UI_PANEL);

    lcdFillRect(16, 44, 288, 1, UI_BORDER);

    // Highlighted URL / AP box
    drawPanel(16, 49, 288, 22, UI_PANEL_SEL, UI_BORDER, (connected && webServerRunning) ? UI_TEAL : UI_AMBER);
    char lblBuf[24];
    char valBuf[48];
    if (connected && webServerRunning) {
      snprintf(lblBuf, sizeof(lblBuf), "%s:", s->rmtUrlLabel);
      snprintf(valBuf, sizeof(valBuf), "http://%s", WiFi.localIP().toString().c_str());
      drawText(22, 54, lblBuf, UI_TEXT_DIM, UI_PANEL_SEL);
      drawTextWidth(58, 54, valBuf, 240, UI_CYAN, UI_PANEL_SEL);
    } else {
      snprintf(lblBuf, sizeof(lblBuf), "%s:", s->rmtApLabel);
      snprintf(valBuf, sizeof(valBuf), "T-Display-S3-Setup / 192.168.4.1");
      drawText(22, 54, lblBuf, UI_TEXT_DIM, UI_PANEL_SEL);
      drawTextWidth(58, 54, valBuf, 240, UI_AMBER, UI_PANEL_SEL);
    }

    char lineBuf[72];
    if (connected && webServerRunning) {
      snprintf(lineBuf, sizeof(lineBuf), s->rmtStep1On, WiFi.SSID().c_str());
      drawTextWidth(16, 76, lineBuf, 288, UI_TEXT, UI_PANEL);
      snprintf(lineBuf, sizeof(lineBuf), s->rmtStep2On, WiFi.localIP().toString().c_str());
      drawTextWidth(16, 94, lineBuf, 288, UI_TEXT, UI_PANEL);
      drawTextWidth(16, 112, s->rmtStep3On, 288, UI_TEXT_DIM, UI_PANEL);
    } else {
      drawTextWidth(16, 76, s->rmtStep1Off, 288, UI_TEXT, UI_PANEL);
      drawTextWidth(16, 94, s->rmtStep2Off, 288, UI_TEXT, UI_PANEL);
      drawTextWidth(16, 112, s->rmtStep3Off, 288, UI_TEXT_DIM, UI_PANEL);
    }

    lcdFillRect(16, 128, 288, 1, UI_BORDER);
    drawTextWidth(16, 132, s->rmtNote1, 288, UI_TEAL, UI_PANEL);
  } else {
    // ---- Tab 2 (2/2): How to use & sleep limitations ----
    drawText(16, 29, s->rmtTab2Title, UI_TEAL, UI_PANEL);
    drawTextRightWidth(304, 29, s->rmtTab2Badge, 80, UI_AMBER, UI_PANEL);
    lcdFillRect(16, 44, 288, 1, UI_BORDER);

    drawTextWidth(16, 49, s->rmtUse1, 288, UI_TEXT, UI_PANEL);
    drawTextWidth(16, 65, s->rmtUse2, 288, UI_TEXT, UI_PANEL);
    drawTextWidth(16, 81, s->rmtUse3, 288, UI_TEXT, UI_PANEL);
    drawTextWidth(16, 97, s->rmtUse4, 288, UI_TEXT, UI_PANEL);

    lcdFillRect(16, 113, 288, 1, UI_BORDER);
    drawTextWidth(16, 117, s->rmtUse5, 288, UI_CYAN, UI_PANEL);
    drawTextWidth(16, 132, s->rmtUse6, 288, UI_TEXT_DIM, UI_PANEL);
  }

  drawCurrentFooter();
  needsFullRedraw = false;
}

// ========================= World Clock Page =========================
static uint8_t wcSelected = 0;
static int     wcLastSec  = -1;

void drawViewWorldClock() {
  const LangStrings* s = &STR[currentLang];
  time_t nowSec = time(nullptr);
  bool   ntpOk  = (nowSec >= VALID_EPOCH_MIN);

  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tWorldClock, UI_ROSE, VIEW_WORLD_CLOCK);
    drawCurrentFooter();
    wcLastSec = -1;
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tWorldClock, UI_ROSE, VIEW_WORLD_CLOCK);
  }

  // Only redraw content when the second changes (or on full redraw)
  int clkKey = ntpOk ? (int)((nowSec % 86400)) : -1;
  if (clkKey == wcLastSec && !needsFullRedraw) return;
  wcLastSec = clkKey;

  // Header row
  drawText(16, 29, s->wcHdrCity,   UI_TEXT_MUTE, UI_BG);
  drawText(70, 29, s->mWcTitle,    UI_TEXT_MUTE, UI_BG);
  drawTextRightWidth(210, 29, s->wcHdrTime, 80, UI_TEXT_MUTE, UI_BG);
  drawTextRightWidth(294, 29, s->wcHdrOffset, 20, UI_TEXT_MUTE, UI_BG);
  lcdFillRect(16, 44, 288, 1, UI_BORDER);

  const uint8_t rowCount = 5;
  const uint16_t rowY0   = 52;
  const uint16_t rowH    = 17;

  for (uint8_t i = 0; i < rowCount; i++) {
    uint8_t cityId = (wcSelected + i) % WC_CATALOG_COUNT;
    uint16_t y     = rowY0 + i * (rowH + 2);
    bool sel       = (i == 0);

    WorldCityTime wt;
    computeWorldCityTime(nowSec, cityId, &wt);

    uint16_t bg = sel ? UI_PANEL_SEL : UI_BG;
    uint16_t fg = sel ? UI_TEXT : UI_TEXT_DIM;
    uint16_t acc = sel ? UI_ROSE : UI_TEXT_MUTE;

    lcdFillRect(16, y, 288, rowH, bg);
    if (sel) drawRectOutline(16, y, 288, rowH, UI_ROSE);

    // City code
    drawText(22, y + 3, wt.code, acc, bg);
    // City name
    drawTextWidth(70, y + 3, wt.name, 120, fg, bg);
    // Local time (HH:MM)
    char hmBuf[8];
    const char* amPm = "";
    formatWorldClockHm(&wt, false, hmBuf, sizeof(hmBuf), &amPm);
    drawTextRightWidth(210, y + 3, hmBuf, 80, fg, bg);
    // UTC offset
    char offBuf[16];
    formatUtcOffset(wt.offsetMin, offBuf, sizeof(offBuf));
    drawTextRightWidth(294, y + 3, offBuf, 20, UI_TEXT_MUTE, bg);
    // Day/night indicator dot
    uint16_t dotCol = wt.isDay ? UI_GREEN : UI_PURPLE;
    lcdFillRect(300, y + rowH/2 - 2, 4, 4, dotCol);
  }

  if (!ntpOk) {
    drawText(16, 120, "Waiting for NTP sync...", UI_TEXT_MUTE, UI_BG);
  }
}

void nextWorldCity() {
  wcSelected = (wcSelected + 1) % WC_CATALOG_COUNT;
  needsFullRedraw = true;
}

static const char* settingHint(uint8_t selIdx) {
  const LangStrings* s = &STR[currentLang];
  if (selIdx == 4) return s->fSettingL;
  return "A:ADJ B:BACK";
}

// ========================= Setting Page =========================
static void formatTzOffset(int16_t offsetMin, char* out, size_t size) {
  int h = offsetMin / 60;
  int m = abs(offsetMin % 60);
  snprintf(out, size, "%s%02d:%02d", (h < 0) ? "-" : "+", abs(h), m);
}

static const uint16_t cacheIntervals[] = {30, 60, 120, 300, 600};

void drawViewSetting() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tSetting, UI_PURPLE, VIEW_SETTING);
    drawCurrentFooter();
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tSetting, UI_PURPLE, VIEW_SETTING);
  }

  // Clamp selection
  if (settingSel > 4) settingSel = 4;

  const uint16_t rowY0 = 29;
  const uint16_t rowH  = 21;
  const uint8_t  rowCount = 5;

  for (uint8_t i = 0; i < rowCount; i++) {
    uint16_t y = rowY0 + i * rowH;
    bool sel = (i == settingSel);
    uint16_t bg = sel ? UI_PANEL_SEL : UI_BG;
    uint16_t fg = sel ? UI_TEXT : UI_TEXT_DIM;
    uint16_t acc = sel ? UI_PURPLE : UI_TEXT_MUTE;

    lcdFillRect(16, y, 288, rowH, bg);
    if (sel) drawRectOutline(16, y, 288, rowH, UI_PURPLE);

    // Label
    const char* label = "";
    switch (i) {
      case 0: label = s->stBacklight; break;
      case 1: label = s->stSleepMode; break;
      case 2: label = s->stTimezone;  break;
      case 3: label = s->stCacheInterval; break;
      case 4: label = s->stSaveReturn; break;
    }
    drawText(22, y + 4, label, acc, bg);

    // Value
    char valBuf[32];
    switch (i) {
      case 0: // Backlight
        snprintf(valBuf, sizeof(valBuf), "%u (%u%%)", (unsigned)backlightLevel,
                 (unsigned)((uint32_t)backlightLevel * 100U / 255U));
        drawTextRightWidth(294, y + 4, valBuf, 24, fg, bg);
        break;
      case 1: // Sleep Mode
        switch (cfg.sleepMode) {
          case SLEEP_LIGHT: snprintf(valBuf, sizeof(valBuf), "%s", s->stSleepLight); break;
          case SLEEP_DEEP:  snprintf(valBuf, sizeof(valBuf), "%s", s->stSleepDeep);  break;
          default:          snprintf(valBuf, sizeof(valBuf), "%s", s->stSleepNight); break;
        }
        drawTextRightWidth(294, y + 4, valBuf, 24, fg, bg);
        break;
      case 2: // Timezone
        formatTzOffset(cfg.tzOffsetMin, valBuf, sizeof(valBuf));
        drawTextRightWidth(294, y + 4, valBuf, 24, fg, bg);
        break;
      case 3: // Cache Interval
        snprintf(valBuf, sizeof(valBuf), "%u s", (unsigned)cfg.cacheIntervalSec);
        drawTextRightWidth(294, y + 4, valBuf, 24, fg, bg);
        break;
      case 4: // Save & Return
        drawTextRightWidth(294, y + 4, s->stSaveReturn, 24, fg, bg);
        break;
    }
  }

  lcdFillRect(16, 134, 288, 1, UI_BORDER);
  drawText(16, 140, settingHint(settingSel), UI_TEXT_DIM, UI_BG);
}
