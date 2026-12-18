#pragma once
// Modified by OpenCode: World Clock feature
#include <Arduino.h>
#include <time.h>
#include "config.h"

enum LangID : uint8_t {
  LANG_EN = 0,
  LANG_ZH_TW = 1,
  LANG_COUNT
};

enum ViewID : uint8_t {
  VIEW_OVERVIEW = 0,               // Quick Cycle 1/3 (Dashboard)
  VIEW_BATTERY,                    // Quick Cycle 2/3
  VIEW_WIFI,                       // Quick Cycle 3/3
  VIEW_CYCLE_COUNT,                // = 3, A-key infinite cycle limit
  VIEW_MENU = VIEW_CYCLE_COUNT,    // Default Menu hub (cursor shows 1/8..8/8)
  VIEW_SYSTEM,                     // Menu-only (1/1)
  VIEW_TRACKER,                    // Menu-only (1/1)
  VIEW_REMOTE,                     // Menu-only (2 tabs: 1/2 <-> 2/2)
  VIEW_WORLD_CLOCK,                // World Clock (1/1)
  VIEW_SETTING                     // Setting Page (1/1)
};

enum MenuIndex : uint8_t {
  // Quick-Cycle pages grouped at the top
  MENU_IDX_OVERVIEW = 0,
  MENU_IDX_BATTERY,
  MENU_IDX_WIFI,
  // Menu-only pages below divider
  MENU_IDX_SYSTEM,
  MENU_IDX_TRACKER,
  MENU_IDX_REMOTE,
  MENU_IDX_WORLD_CLOCK,
  MENU_IDX_SETTING,       // Setting Page
  // Global toggle
  MENU_IDX_LANG,
  MENU_ITEM_COUNT         // = 9
};

enum SleepMode : uint8_t {
  SLEEP_NIGHT = 0,   // Backlight off, MCU & Wi-Fi remain active
  SLEEP_LIGHT = 1,   // Light Sleep, resumes execution on wake
  SLEEP_DEEP  = 2    // Deep Sleep, reboots setup() & restores LittleFS cache
};

struct AppConfig {
  uint8_t  blActivePreset;    // 0..3
  uint8_t  blPresets[4];      // 15..255
  uint8_t  blDim;             // 0..255
  uint16_t dimSec;            // 0 = auto-dim disabled
  uint16_t sleepSec;          // 0 = auto-sleep disabled (default for USB desk use)
  uint8_t  sleepMode;         // 0=NIGHT, 1=LIGHT, 2=DEEP
  int16_t  tzOffsetMin;       // -720..840 (default 480 = UTC+8)
  uint16_t cacheIntervalSec;  // 30..600 (default 60s)
};

constexpr uint8_t  MENU_VISIBLE_ROWS = 6;
constexpr uint8_t  CPU_HIST_LEN      = 48;
constexpr uint8_t  WC_CATALOG_COUNT  = 16;
constexpr uint32_t DEBOUNCE_MS       = 10;
constexpr uint32_t LONG_A_MS         = 700;
constexpr uint32_t LONG_B_SLEEP_MS   = 1000;

extern LangID currentLang;
extern ViewID currentView;
extern uint8_t menuSelected;
extern uint8_t menuScrollTop;
extern uint8_t remoteTab;
extern AppConfig cfg;

extern uint8_t backlightLevel;
extern bool nightOff;
extern uint32_t lastActivityTime;

extern float cpuLoad;
extern float temperature;
extern uint32_t freeHeap, totalHeap;
extern uint32_t freePsram, totalPsram;
extern float batteryVoltage;
extern int batteryPercent;
extern uint16_t batteryAdcRaw;

extern uint8_t cpuHist[CPU_HIST_LEN];
extern uint8_t cpuHistIdx;
extern uint8_t cpuHistCount;

extern uint32_t activeMicrosAccum;
extern uint32_t loadWindowStart;

extern bool fsMounted;
extern bool cacheLoaded;
extern bool cacheSaved;
extern uint32_t lastCacheSaveMs;
extern uint32_t cacheSaveCount;
extern time_t cacheSaveEpoch;

extern bool prevWifiConnected;
extern bool ntpRequested;
extern bool ntpSynced;
extern time_t lastNtpSyncEpoch;
extern bool webServerRunning;

extern bool wifiPortalRequested;
extern bool wifiReconnectRequested;
extern bool sleepRequested;
extern uint32_t deferredActionMs;

extern bool needsFullRedraw;

extern char toastBuf[48];
extern uint16_t toastColor;
extern uint32_t toastUntilMs;
extern bool toastActive;
extern bool toastDirty;

// Setting Page: selected setting row (0..4)
extern uint8_t settingSel;

// Set toast state and mark dirty; loop() flushes via flushToast()
void requestToast(const char* msg, uint16_t color = UI_GREEN, uint32_t durMs = 1600);
