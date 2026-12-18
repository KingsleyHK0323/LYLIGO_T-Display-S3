#include "ui_common.h"
// Modified by OpenCode: World Clock feature
#include <WiFi.h>
#include <stdio.h>
#include <time.h>
#include "../config.h"
#include "../hal/font_render.h"
#include "../hal/lcd_driver.h"
#include "../utils.h"
#include "ui_menu.h"
#include "ui_pages.h"

// Private Top Bar dirty-tracking state
static bool lastTopBarWifi = false;
static int lastTopBarBatPct = -1;
static int lastTopBarClockSec = -2;
static int lastTopBarMenuSel = -1;

// ========================= UI Primitives =========================
void drawRectOutline(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (w == 0 || h == 0) return;
  lcdFillRect(x, y, w, 1, color);
  lcdFillRect(x, y + h - 1, w, 1, color);
  lcdFillRect(x, y, 1, h, color);
  lcdFillRect(x + w - 1, y, 1, h, color);
}

void drawPanel(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t bg, uint16_t border, uint16_t accent) {
  lcdFillRect(x, y, w, h, bg);
  drawRectOutline(x, y, w, h, border);
  if (accent != 0 && w > 2) lcdFillRect(x + 1, y, w - 2, 2, accent);
}

void drawBar(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t pct, uint16_t track, uint16_t fill) {
  if (pct > 100) pct = 100;
  uint16_t fillW = (uint16_t)((uint32_t)w * pct / 100U);
  if (fillW > 0) lcdFillRect(x, y, fillW, h, fill);
  if (fillW < w) lcdFillRect(x + fillW, y, w - fillW, h, track);
}

void drawSignalBars(uint16_t x, uint16_t y, int rssi, bool connected) {
  int bars = 0;
  if (connected) {
    if (rssi >= -55) bars = 4;
    else if (rssi >= -67) bars = 3;
    else if (rssi >= -78) bars = 2;
    else bars = 1;
  }
  for (int i = 0; i < 4; i++) {
    uint16_t bh = 3 + i * 2;
    lcdFillRect(x + i * 5, y + (9 - bh), 3, bh, (i < bars) ? UI_GREEN : UI_BORDER);
  }
}

uint16_t batteryColor(int pct) { return (pct < 20) ? UI_RED : ((pct < 45) ? UI_AMBER : UI_GREEN); }
uint16_t loadColor(float pct)  { return (pct >= 80.0f) ? UI_RED : ((pct >= 50.0f) ? UI_AMBER : UI_CYAN); }

uint16_t menuAccent(uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return UI_CYAN;
    case MENU_IDX_BATTERY:  return UI_ORANGE;
    case MENU_IDX_WIFI:     return UI_BLUE;
    case MENU_IDX_SYSTEM:   return UI_PURPLE;
    case MENU_IDX_TRACKER:  return UI_GREEN;
    case MENU_IDX_REMOTE:   return UI_TEAL;
    case MENU_IDX_WORLD_CLOCK: return UI_ROSE;
    case MENU_IDX_SETTING:       return UI_PURPLE;
    default:                return UI_AMBER;
  }
}

const char* menuTitle(const LangStrings* s, uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return s->mOverviewTitle;
    case MENU_IDX_BATTERY:  return s->mBatTitle;
    case MENU_IDX_WIFI:     return s->mWifiTitle;
    case MENU_IDX_SYSTEM:   return s->mSysTitle;
    case MENU_IDX_TRACKER:  return s->mTrkTitle;
    case MENU_IDX_REMOTE:   return s->mRemoteTitle;
    case MENU_IDX_WORLD_CLOCK: return s->mWcTitle;
    case MENU_IDX_SETTING:       return s->mSettingTitle;
    default:                return s->mLangTitle;
  }
}

const char* menuDesc(const LangStrings* s, uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return s->mOverviewDesc;
    case MENU_IDX_BATTERY:  return s->mBatDesc;
    case MENU_IDX_WIFI:     return s->mWifiDesc;
    case MENU_IDX_SYSTEM:   return s->mSysDesc;
    case MENU_IDX_TRACKER:  return s->mTrkDesc;
    case MENU_IDX_REMOTE:   return s->mRemoteDesc;
    case MENU_IDX_WORLD_CLOCK: return s->mWcDesc;
    case MENU_IDX_SETTING:       return s->mSettingDesc;
    default:                return s->mLangDesc;
  }
}

ViewID menuTarget(uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return VIEW_OVERVIEW;
    case MENU_IDX_BATTERY:  return VIEW_BATTERY;
    case MENU_IDX_WIFI:     return VIEW_WIFI;
    case MENU_IDX_SYSTEM:   return VIEW_SYSTEM;
    case MENU_IDX_TRACKER:  return VIEW_TRACKER;
    case MENU_IDX_REMOTE:   return VIEW_REMOTE;
    case MENU_IDX_WORLD_CLOCK: return VIEW_WORLD_CLOCK;
    case MENU_IDX_SETTING:       return VIEW_SETTING;
    default:                return VIEW_MENU;
  }
}

// ========================= Top Bar & Footer =========================
void formatTopBarPageBadge(char* out, size_t size, uint8_t pageIndex) {
  if (currentView == VIEW_MENU) {
    snprintf(out, size, "%u/%u", (unsigned)(menuSelected + 1), (unsigned)MENU_ITEM_COUNT);
  } else if (currentView == VIEW_REMOTE) {
    snprintf(out, size, "%u/2", (unsigned)(remoteTab + 1));
  } else if (currentView < VIEW_CYCLE_COUNT) {
    snprintf(out, size, "%u/%u", (unsigned)(pageIndex + 1), (unsigned)VIEW_CYCLE_COUNT);
  } else {
    snprintf(out, size, "1/1");
  }
}

void drawTopBar(const char* title, uint16_t accent, uint8_t pageIndex) {
  bool wifiOn = (WiFi.status() == WL_CONNECTED);

  if (needsFullRedraw) {
    lcdFillRect(0, 0, LCD_WIDTH, 17, UI_BG);
    lcdFillRect(0, 17, LCD_WIDTH, 1, UI_BORDER);
    lcdFillRect(0, 3, 3, 11, accent);
    drawText(8, 3, title, UI_TEXT, UI_BG);
    drawRectOutline(236, 5, 16, 8, UI_TEXT_DIM);
    lcdFillRect(252, 7, 2, 4, UI_TEXT_DIM);
    lcdFillRect(289, 5, 1, 8, UI_BORDER);

    char pageBuf[8];
    formatTopBarPageBadge(pageBuf, sizeof(pageBuf), pageIndex);
    drawAsciiRightPadded(314, 5, pageBuf, 3, accent, UI_BG);

    lastTopBarMenuSel = (currentView == VIEW_MENU) ? (int)menuSelected : -1;
    lastTopBarWifi = !wifiOn;
    lastTopBarBatPct = -1;
    lastTopBarClockSec = -2;
  } else if (currentView == VIEW_MENU && lastTopBarMenuSel != (int)menuSelected) {
    char pageBuf[8];
    formatTopBarPageBadge(pageBuf, sizeof(pageBuf), pageIndex);
    drawAsciiRightPadded(314, 5, pageBuf, 3, accent, UI_BG);
    lastTopBarMenuSel = (int)menuSelected;
  }

  // NTP Clock (x=166..214)
  time_t nowSec = time(nullptr);
  int clkKey = -1;
  if (nowSec >= VALID_EPOCH_MIN) {
    struct tm ti; localtime_r(&nowSec, &ti);
    clkKey = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
  }
  if (clkKey != lastTopBarClockSec) {
    char tBuf[12];
    formatEpochHms(nowSec, tBuf, sizeof(tBuf));
    drawAscii(166, 5, tBuf, (clkKey >= 0) ? UI_TEXT_DIM : UI_TEXT_MUTE, UI_BG);
    lastTopBarClockSec = clkKey;
  }

  if (wifiOn != lastTopBarWifi) {
    lcdFillRect(226, 6, 5, 5, wifiOn ? UI_GREEN : UI_RED);
    lastTopBarWifi = wifiOn;
  }

  if (batteryPercent != lastTopBarBatPct) {
    uint16_t bFill = (uint16_t)((uint32_t)12 * batteryPercent / 100U);
    if (bFill > 0) lcdFillRect(238, 7, bFill, 4, batteryColor(batteryPercent));
    if (bFill < 12) lcdFillRect(238 + bFill, 7, 12 - bFill, 4, UI_TRACK);

    char batBuf[8];
    snprintf(batBuf, sizeof(batBuf), "%d%%", batteryPercent);
    drawAsciiRightPadded(283, 5, batBuf, 4, UI_TEXT_DIM, UI_BG);
    lastTopBarBatPct = batteryPercent;
  }
}

void drawFooter(const char* leftHint, const char* rightHint, uint8_t pageIndex, uint16_t accent) {
  lcdFillRect(0, 154, LCD_WIDTH, 1, UI_BORDER);
  lcdFillRect(0, 155, LCD_WIDTH, 15, UI_BG);
  drawText(8, 157, leftHint, UI_TEXT_MUTE, UI_BG);

  if (currentView == VIEW_REMOTE) {
    // 2 centered tab dots (14px wide -> x=153)
    uint16_t dx = 153;
    for (uint8_t i = 0; i < 2; i++) {
      if (i == remoteTab) { lcdFillRect(dx, 161, 8, 3, accent); dx += 11; }
      else                { lcdFillRect(dx, 161, 3, 3, UI_BORDER); dx += 6; }
    }
  } else if (currentView < VIEW_CYCLE_COUNT) {
    // 3 centered quick-cycle dots (20px wide -> x=150)
    uint16_t dx = 150;
    for (uint8_t i = 0; i < VIEW_CYCLE_COUNT; i++) {
      if (i == pageIndex) { lcdFillRect(dx, 161, 8, 3, accent); dx += 11; }
      else                { lcdFillRect(dx, 161, 3, 3, UI_BORDER); dx += 6; }
    }
  }
  // Menu Hub & single Menu-only pages intentionally omit cycle dots.

  if (toastActive && (int32_t)(millis() - toastUntilMs) < 0) {
    drawTextRightWidth(312, 157, toastBuf, 120, toastColor, UI_BG);
  } else {
    drawTextRightWidth(312, 157, rightHint, 120, UI_TEXT_MUTE, UI_BG);
  }
}

void drawCurrentFooter() {
  const LangStrings* s = &STR[currentLang];
  switch (currentView) {
    case VIEW_MENU:     drawFooter(s->fMenuL,     s->fMenuR,   VIEW_MENU,     UI_BLUE);   break;
    case VIEW_OVERVIEW: drawFooter(s->fOverviewL, s->fOvR,     VIEW_OVERVIEW, UI_CYAN);   break;
    case VIEW_BATTERY:  drawFooter(s->fNavL,      s->fBatR,    VIEW_BATTERY,  UI_ORANGE); break;
    case VIEW_WIFI:     drawFooter(s->fNavL,      s->fWifiR,   VIEW_WIFI,     UI_BLUE);   break;
    case VIEW_SYSTEM:   drawFooter(s->fMenuOnlyL, s->fSysR,    VIEW_SYSTEM,   UI_PURPLE); break;
    case VIEW_TRACKER:  drawFooter(s->fMenuOnlyL, s->fTrkR,    VIEW_TRACKER,  UI_GREEN);  break;
    case VIEW_REMOTE:   drawFooter(s->fRemoteL,   s->fRemoteR, remoteTab,     UI_TEAL);   break;
    case VIEW_WORLD_CLOCK: drawFooter(s->fWcL,   s->fWcR,   0,               UI_ROSE);   break;
    case VIEW_SETTING:     drawFooter(s->fSettingL, s->fSettingR, 0, UI_PURPLE);   break;
    default: break;
  }
}

void flushToast(uint32_t now) {
  if (toastActive && (int32_t)(now - toastUntilMs) >= 0) {
    toastActive = false;
    toastDirty = false;
    if (!nightOff) drawCurrentFooter();
    return;
  }
  if (toastDirty) {
    toastDirty = false;
    if (!nightOff) drawCurrentFooter();
  }
}

// ========================= Status Overlay & Dispatcher =========================
void drawStatusOverlay(const char* title, const char* line1, const char* line2, uint16_t accent) {
  lcdFillScreen(UI_BG);
  drawPanel(24, 40, 272, 90, UI_PANEL, UI_BORDER, accent);
  drawText(38, 52, title, accent, UI_PANEL);
  lcdFillRect(38, 69, 244, 1, UI_BORDER);
  drawTextWidth(38, 78, line1, 244, UI_TEXT, UI_PANEL);
  drawTextWidth(38, 98, line2, 244, UI_TEXT_DIM, UI_PANEL);
}

void lcdDrawCurrentView() {
  if (nightOff) return;
  switch (currentView) {
    case VIEW_MENU:     drawViewMenu(); break;
    case VIEW_OVERVIEW: drawViewOverview(); break;
    case VIEW_SYSTEM:   drawViewSystem(); break;
    case VIEW_TRACKER:  drawViewTracker(); break;
    case VIEW_BATTERY:  drawViewBattery(); break;
    case VIEW_WIFI:     drawViewWifi(); break;
    case VIEW_REMOTE:   drawViewRemote(); break;
    case VIEW_WORLD_CLOCK: drawViewWorldClock(); break;
    case VIEW_SETTING:     drawViewSetting(); break;
    default: break;
  }
}
