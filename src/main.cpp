/**
 * LILYGO T-Display-S3: Real-Time Tracker (Menu Page Default, Fast 8080, Bilingual)
 *
 * 硬體：LILYGO T-Display-S3 (ESP32-S3, ST7789V 1.9" 320x170 橫向螢幕)
 * 語言：English（主語言）/ 繁體中文（需先執行 python tools/gen_font.py）
 * 預設頁面：Menu 頁（VIEW_MENU，開機與離開 Wi-Fi 門戶後皆固定返回）
 *
 * 按鍵（低電位觸發 active-LOW）：
 *   Menu 頁：A = 下移選項 | B = 進入該頁／切換語言（第 06 項）
 *   任一子頁：A = 下一頁   | B = 直接返回 Menu 頁
 *   A + B 長按 2 秒：開啟 Wi-Fi 設定門戶 (T-Display-S3-Setup)
 */

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include "soc/soc.h"
#include "soc/gpio_reg.h"

#if __has_include("cjk_font12.h")
  #include "cjk_font12.h"
  #define HAS_CJK_FONT 1
#else
  #define HAS_CJK_FONT 0
#endif

// ========================= 硬體腳位 =========================
#define BUTTON_A GPIO_NUM_14   // BUTTON_2
#define BUTTON_B GPIO_NUM_0    // BUTTON_1

#define LCD_BL    GPIO_NUM_38  // 背光 PWM
#define LCD_POWER GPIO_NUM_15  // 螢幕電源致能
#define LCD_CS    GPIO_NUM_6   // OUT bank (0-31)
#define LCD_DC    GPIO_NUM_7   // OUT bank (0-31)
#define LCD_WR    GPIO_NUM_8   // OUT bank (0-31)
#define LCD_RD    GPIO_NUM_9
#define LCD_RES   GPIO_NUM_5

#define LCD_D0 GPIO_NUM_39     // OUT1 bank (32+)
#define LCD_D1 GPIO_NUM_40
#define LCD_D2 GPIO_NUM_41
#define LCD_D3 GPIO_NUM_42
#define LCD_D4 GPIO_NUM_45
#define LCD_D5 GPIO_NUM_46
#define LCD_D6 GPIO_NUM_47
#define LCD_D7 GPIO_NUM_48

// 電池 ADC（保留你原本的 GPIO1 / 1.0f；若使用板載分壓電路請改為 GPIO_NUM_4 / 2.0f）
#define BAT_ADC_PIN         GPIO_NUM_1
#define BAT_VOLTAGE_DIVIDER 1.0f
#define BAT_MIN_V           3.0f
#define BAT_MAX_V           4.2f

// ========================= 螢幕幾何 =========================
#define LCD_WIDTH     320
#define LCD_HEIGHT    170
// ST7789V 170x320 面板位於 240x320 GRAM 內，橫向 (0x60) 偏移通常為 (0, 35)。
// 若畫面整體往下偏移，請將 LCD_Y_OFFSET 改為 0。
#define LCD_X_OFFSET  0
#define LCD_Y_OFFSET  35

// ========================= 主題配色 (RGB565) =========================
#define UI_BG         0x0000  // 純黑背景
#define UI_PANEL      0x10A3  // 深石板卡片背景
#define UI_PANEL_SEL  0x1946  // 選單反白背景
#define UI_BORDER     0x29A7  // 1px 細框線
#define UI_TRACK      0x18C3  // 進度條底槽

#define UI_TEXT       0xFFFF  // 主要白字
#define UI_TEXT_DIM   0xAD55  // 次要灰字
#define UI_TEXT_MUTE  0x6B4D  // 弱化標籤字

#define UI_CYAN       0x06FF  // CPU / Overview
#define UI_BLUE       0x44BF  // Wi-Fi / Menu
#define UI_GREEN      0x2F4B  // 正常 / 已連線
#define UI_AMBER      0xFDE0  // 溫度 / 警告 / 語言徽章
#define UI_RED        0xF986  // 危急 / 離線
#define UI_PURPLE     0xB39F  // Heap / System
#define UI_ORANGE     0xFBA0  // PSRAM / Battery

// ========================= 語言定義 =========================
enum LangID : uint8_t {
  LANG_EN = 0,
  LANG_ZH_TW = 1,
  LANG_COUNT
};
LangID currentLang = LANG_EN;  // 預設主語言：English

struct LangStrings {
  // 頂欄標題 (6)
  const char* tOverview;
  const char* tMenu;
  const char* tSystem;
  const char* tTracker;
  const char* tBattery;
  const char* tWifi;

  // 底欄提示 (8)
  const char* fOverviewL;
  const char* fMenuL;
  const char* fNavL;
  const char* fWifiR;
  const char* fSysR;
  const char* fTrkR;
  const char* fBatR;
  const char* fPortalR;

  // 總覽頁標籤 (5)
  const char* lblTemp;
  const char* lblHeap;
  const char* lblBat;
  const char* lblCpuTrace;
  const char* overviewTraceRightFmt;

  // 選單項目 (13)
  const char* mOverviewTitle;  const char* mOverviewDesc;
  const char* mSysTitle;       const char* mSysDesc;
  const char* mTrkTitle;       const char* mTrkDesc;
  const char* mBatTitle;       const char* mBatDesc;
  const char* mWifiTitle;      const char* mWifiDesc;
  const char* mLangTitle;      const char* mLangDesc;
  const char* langBadge;

  // 系統頁 (1)
  const char* sysSummaryFmt;

  // 追蹤器頁 (22)
  const char* trkLinkTitle;
  const char* trkCacheTitle;
  const char* trkInputTitle;
  const char* online;
  const char* offline;
  const char* offlineFallback;
  const char* trkRssiFmt;
  const char* cacheUnmounted;
  const char* cacheSaved;
  const char* cacheLoaded;
  const char* cacheEmpty;
  const char* trkSavedFmt;
  const char* trkRestored;
  const char* trkAwaiting;
  const char* btnALow;  const char* btnAHigh;
  const char* btnBLow;  const char* btnBHigh;
  const char* trkBlFmt;
  const char* modeNight;
  const char* modeDim;
  const char* modeActive;

  // 電池頁 (11)
  const char* batPin;
  const char* batDivFmt;
  const char* batVolt;
  const char* batCharge;
  const char* batRange;
  const char* batState;
  const char* batRaw;
  const char* batHigh;
  const char* batGood;
  const char* batLow;
  const char* batCrit;

  // Wi-Fi 頁 (11)
  const char* wifiStatus;
  const char* wifiSsid;
  const char* wifiIp;
  const char* wifiRssi;
  const char* wifiPortal;
  const char* wifiConnected;
  const char* wifiDisconnected;
  const char* wifiPortalHint;
  const char* sigGood;
  const char* sigFair;
  const char* sigWeak;

  // 啟動與門戶提示框 (6)
  const char* bootTitle;
  const char* bootLine1;
  const char* bootLine2;
  const char* portalTitle;
  const char* portalLine1;
  const char* portalLine2;
};

const LangStrings STR[LANG_COUNT] = {
  // -------- English（主語言） --------
  {
    // 頂欄標題
    "OVERVIEW", "MENU", "SYSTEM", "TRACKER", "BATTERY", "WI-FI",
    // 底欄提示
    "A:NEXT B:MENU", "A:NEXT B:OK", "A:NEXT B:MENU",
    "A+B:WIFI", "1s TICK", "CACHE 30s", "ADC LIVE", "A+B:PORTAL",
    // 總覽頁標籤
    "TEMP", "HEAP", "BAT", "CPU TRACE", "UP %s  WIFI:%s",
    // 選單項目
    "OVERVIEW", "CPU trace & live stats",
    "SYSTEM",   "CPU, temp, heap & PSRAM",
    "TRACKER",  "Link, cache & IO monitor",
    "BATTERY",  "Voltage, ADC & charge",
    "WI-FI",    "SSID, IP, RSSI & portal",
    "LANG",     "English / 繁體中文", "EN",
    // 系統頁
    "UP %s  BAT %.2fV (%d%%)  BL:%u",
    // 追蹤器頁
    "LINK STATUS", "LITTLEFS CACHE", "INPUTS & DISPLAY",
    "ONLINE", "OFFLINE", "Offline fallback", "RSSI: %d dBm",
    "UNMOUNTED", "SAVED", "LOADED", "EMPTY",
    "Saved %lus ago", "Restored on boot", "Awaiting write",
    "A (IO14): LOW", "A (IO14): HIGH",
    "B (IO0):  LOW", "B (IO0):  HIGH",
    "BL: %u/255  MODE: %s", "NIGHT", "DIM", "ACTIVE",
    // 電池頁
    "PIN: GPIO1", "DIV: %.2fx",
    "VOLTAGE", "CHARGE", "RANGE", "STATE", "RAW ADC",
    "USB/HIGH", "GOOD", "LOW", "CRITICAL",
    // Wi-Fi 頁
    "STATUS", "SSID", "IP", "RSSI", "PORTAL",
    "CONNECTED", "DISCONNECTED",
    "Hold A+B (2s) -> Setup AP",
    "GOOD", "FAIR", "WEAK",
    // 提示框
    "STARTING", "Connecting to saved Wi-Fi...", "AP fallback: T-Display-S3-Setup",
    "WI-FI PORTAL", "AP: T-Display-S3-Setup", "IP: 192.168.4.1 (120s)"
  },
  // -------- 繁體中文（第二語言） --------
  {
    // 頂欄標題
    "總覽", "選單", "系統監控", "追蹤器", "電池監控", "Wi-Fi 設定",
    // 底欄提示
    "A:下頁 B:選單", "A:下項 B:選取", "A:下頁 B:選單",
    "A+B:Wi-Fi", "1秒更新", "快取30s", "ADC即時", "A+B:門戶",
    // 總覽頁標籤
    "溫度", "記憶體", "電池", "CPU 曲線", "運行 %s Wi-Fi:%s",
    // 選單項目
    "總覽",  "即時監控與 CPU 曲線",
    "系統",  "CPU 溫度 記憶體 PSRAM",
    "追蹤",  "連線 離線快取 按鍵監控",
    "電池",  "電壓 ADC 原始值 電量",
    "Wi-Fi", "SSID IP 訊號 設定門戶",
    "語言",  "繁體中文 / English", "繁中",
    // 系統頁
    "運行 %s 電池 %.2fV %d%% 亮度:%u",
    // 追蹤器頁
    "連線狀態", "離線快取", "按鍵與背光",
    "已連線", "離線", "離線快取備援", "訊號: %d dBm",
    "未掛載", "已儲存", "已載入", "空白",
    "%lu 秒前已存", "開機已還原", "等待寫入",
    "A鍵(14): 按下", "A鍵(14): 放開",
    "B鍵(0):  按下", "B鍵(0):  放開",
    "背光: %u/255  模式: %s", "夜間", "調暗", "正常",
    // 電池頁
    "腳位: GPIO1", "分壓: %.2fx",
    "電壓", "電量", "範圍", "狀態", "原始值",
    "USB/偏高", "良好", "偏低", "危急",
    // Wi-Fi 頁
    "狀態", "網路", "IP", "訊號", "門戶",
    "已連線", "未連線",
    "長按 A+B 2秒開啟設定熱點",
    "良好", "普通", "偏弱",
    // 提示框
    "啟動中", "正在連線至已儲存 Wi-Fi...", "備用熱點: T-Display-S3-Setup",
    "Wi-Fi 門戶", "熱點: T-Display-S3-Setup", "IP: 192.168.4.1 (120秒)"
  }
};

// ========================= 頁面與選單 =========================
enum ViewID : uint8_t {
  VIEW_MENU = 0,     // 預設 Menu 頁 (1/6)
  VIEW_OVERVIEW,     // 總覽與 CPU 曲線 (2/6)
  VIEW_SYSTEM,       // 系統監控 (3/6)
  VIEW_TRACKER,      // 追蹤與 IO 監控 (4/6)
  VIEW_BATTERY,      // 電池監控 (5/6)
  VIEW_WIFI,         // Wi-Fi 設定 (6/6)
  VIEW_COUNT
};
ViewID currentView = VIEW_MENU;

enum MenuIndex : uint8_t {
  MENU_IDX_OVERVIEW = 0,
  MENU_IDX_SYSTEM,
  MENU_IDX_TRACKER,
  MENU_IDX_BATTERY,
  MENU_IDX_WIFI,
  MENU_IDX_LANG,
  MENU_ITEM_COUNT
};
uint8_t menuSelected = 0;
uint8_t prevMenuSelected = 0;

uint16_t menuAccent(uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return UI_CYAN;
    case MENU_IDX_SYSTEM:   return UI_PURPLE;
    case MENU_IDX_TRACKER:  return UI_GREEN;
    case MENU_IDX_BATTERY:  return UI_ORANGE;
    case MENU_IDX_WIFI:     return UI_BLUE;
    default:                return UI_AMBER;
  }
}

const char* menuTitle(const LangStrings* s, uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return s->mOverviewTitle;
    case MENU_IDX_SYSTEM:   return s->mSysTitle;
    case MENU_IDX_TRACKER:  return s->mTrkTitle;
    case MENU_IDX_BATTERY:  return s->mBatTitle;
    case MENU_IDX_WIFI:     return s->mWifiTitle;
    default:                return s->mLangTitle;
  }
}

const char* menuDesc(const LangStrings* s, uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return s->mOverviewDesc;
    case MENU_IDX_SYSTEM:   return s->mSysDesc;
    case MENU_IDX_TRACKER:  return s->mTrkDesc;
    case MENU_IDX_BATTERY:  return s->mBatDesc;
    case MENU_IDX_WIFI:     return s->mWifiDesc;
    default:                return s->mLangDesc;
  }
}

ViewID menuTarget(uint8_t i) {
  switch (i) {
    case MENU_IDX_OVERVIEW: return VIEW_OVERVIEW;
    case MENU_IDX_SYSTEM:   return VIEW_SYSTEM;
    case MENU_IDX_TRACKER:  return VIEW_TRACKER;
    case MENU_IDX_BATTERY:  return VIEW_BATTERY;
    case MENU_IDX_WIFI:     return VIEW_WIFI;
    default:                return VIEW_MENU;
  }
}

// ========================= 狀態變數 =========================
bool rawLastA = HIGH, rawLastB = HIGH;
bool btnStateA = HIGH, btnStateB = HIGH;
uint32_t lastDebounceA = 0, lastDebounceB = 0;
const uint32_t DEBOUNCE_MS = 10;
bool abComboActive = false;
bool abComboTriggered = false;
bool ignoreReleaseA = false, ignoreReleaseB = false;
uint32_t abComboStart = 0;

uint8_t backlightLevel = 255;
uint32_t lastActivityTime = 0;
const uint32_t DIM_DELAY_MS = 10000;
const uint32_t OFF_DELAY_MS = 30000;

float cpuLoad = 0.0f;
float temperature = 0.0f;
uint32_t freeHeap = 0, totalHeap = 0;
uint32_t freePsram = 0, totalPsram = 0;
float batteryVoltage = 0.0f;
int batteryPercent = 0;
uint16_t batteryAdcRaw = 0;

const uint8_t CPU_HIST_LEN = 48;
uint8_t cpuHist[CPU_HIST_LEN] = {0};
uint8_t cpuHistIdx = 0;
uint8_t cpuHistCount = 0;

uint32_t activeMicrosAccum = 0;
uint32_t loadWindowStart = 0;

bool fsMounted = false;
bool cacheLoaded = false;
bool cacheSaved = false;
uint32_t lastCacheSaveMs = 0;
const uint32_t CACHE_SAVE_INTERVAL_MS = 30000;

WiFiManager wifiManager;
bool wifiPortalRequested = false;
bool needsFullRedraw = true;

// 頂欄快取（避免每秒與切選單時重複重繪沒變的狀態）
bool lastTopBarWifi = false;
int lastTopBarBatPct = -1;

// ========================= 完整 5x7 ASCII 字型 (0x20-0x7E) =========================
const uint8_t font5x7[95][7] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' '
  {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, // '!'
  {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, // '"'
  {0x0A,0x1F,0x0A,0x1F,0x0A,0x1F,0x0A}, // '#'
  {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, // '$'
  {0x11,0x0B,0x16,0x0C,0x17,0x11,0x11}, // '%'
  {0x0E,0x11,0x13,0x1A,0x1C,0x11,0x0E}, // '&'
  {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, // '''
  {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, // '('
  {0x10,0x08,0x04,0x02,0x04,0x08,0x10}, // ')'
  {0x04,0x0A,0x11,0x1F,0x11,0x0A,0x04}, // '*'
  {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, // '+'
  {0x00,0x00,0x00,0x04,0x04,0x08,0x00}, // ','
  {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, // '-'
  {0x00,0x00,0x00,0x04,0x04,0x00,0x00}, // '.'
  {0x01,0x02,0x04,0x08,0x10,0x20,0x00}, // '/'
  {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // '0'
  {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // '1'
  {0x1F,0x01,0x01,0x0F,0x10,0x10,0x1F}, // '2'
  {0x1F,0x01,0x01,0x0F,0x01,0x01,0x1F}, // '3'
  {0x11,0x11,0x11,0x1F,0x01,0x01,0x01}, // '4'
  {0x1F,0x10,0x10,0x1F,0x01,0x01,0x1F}, // '5'
  {0x1F,0x10,0x10,0x1F,0x11,0x11,0x1F}, // '6'
  {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // '7'
  {0x1F,0x11,0x11,0x1F,0x11,0x11,0x1F}, // '8'
  {0x1F,0x11,0x11,0x1F,0x01,0x01,0x1F}, // '9'
  {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, // ':'
  {0x00,0x04,0x04,0x00,0x04,0x04,0x08}, // ';'
  {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, // '<'
  {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, // '='
  {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, // '>'
  {0x1F,0x01,0x02,0x04,0x08,0x00,0x08}, // '?'
  {0x0E,0x11,0x17,0x15,0x15,0x13,0x0E}, // '@'
  {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // 'A'
  {0x1F,0x11,0x11,0x1F,0x11,0x11,0x1F}, // 'B'
  {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // 'C'
  {0x1F,0x11,0x11,0x11,0x11,0x11,0x1F}, // 'D'
  {0x1F,0x10,0x10,0x1F,0x10,0x10,0x1F}, // 'E'
  {0x1F,0x10,0x10,0x1F,0x10,0x10,0x10}, // 'F'
  {0x0E,0x11,0x10,0x17,0x11,0x11,0x0E}, // 'G'
  {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // 'H'
  {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F}, // 'I'
  {0x01,0x01,0x01,0x01,0x11,0x11,0x0E}, // 'J'
  {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // 'K'
  {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // 'L'
  {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // 'M'
  {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, // 'N'
  {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // 'O'
  {0x1F,0x11,0x11,0x1F,0x10,0x10,0x10}, // 'P'
  {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // 'Q'
  {0x1F,0x11,0x11,0x1F,0x14,0x12,0x11}, // 'R'
  {0x1F,0x10,0x10,0x0F,0x01,0x01,0x1F}, // 'S'
  {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // 'T'
  {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // 'U'
  {0x11,0x11,0x11,0x11,0x0A,0x0A,0x04}, // 'V'
  {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // 'W'
  {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // 'X'
  {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // 'Y'
  {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // 'Z'
  {0x1F,0x10,0x10,0x10,0x10,0x10,0x1F}, // '['
  {0x10,0x08,0x04,0x02,0x01,0x00,0x00}, // '\'
  {0x1F,0x01,0x01,0x01,0x01,0x01,0x1F}, // ']'
  {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, // '^'
  {0x00,0x00,0x00,0x00,0x00,0x1F,0x1F}, // '_'
  {0x04,0x02,0x00,0x00,0x00,0x00,0x00}, // '`'
  {0x00,0x00,0x0E,0x11,0x1F,0x11,0x11}, // 'a'
  {0x10,0x10,0x16,0x19,0x11,0x11,0x1F}, // 'b'
  {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E}, // 'c'
  {0x01,0x01,0x0F,0x11,0x11,0x11,0x0E}, // 'd'
  {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, // 'e'
  {0x04,0x08,0x1F,0x08,0x08,0x08,0x08}, // 'f'
  {0x00,0x00,0x0E,0x11,0x1F,0x01,0x0E}, // 'g'
  {0x10,0x10,0x16,0x19,0x11,0x11,0x11}, // 'h'
  {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, // 'i'
  {0x01,0x00,0x03,0x01,0x01,0x11,0x0E}, // 'j'
  {0x10,0x10,0x12,0x14,0x18,0x14,0x11}, // 'k'
  {0x04,0x04,0x04,0x04,0x04,0x04,0x0E}, // 'l'
  {0x00,0x00,0x16,0x19,0x11,0x11,0x11}, // 'm'
  {0x00,0x00,0x16,0x19,0x11,0x11,0x11}, // 'n'
  {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, // 'o'
  {0x00,0x00,0x1F,0x11,0x11,0x1F,0x10}, // 'p'
  {0x00,0x00,0x0F,0x11,0x11,0x0F,0x01}, // 'q'
  {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, // 'r'
  {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}, // 's'
  {0x08,0x08,0x1F,0x08,0x08,0x09,0x06}, // 't'
  {0x00,0x00,0x11,0x11,0x11,0x11,0x0E}, // 'u'
  {0x00,0x00,0x11,0x11,0x0A,0x0A,0x04}, // 'v'
  {0x00,0x00,0x11,0x15,0x15,0x1B,0x11}, // 'w'
  {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, // 'x'
  {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, // 'y'
  {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, // 'z'
  {0x02,0x04,0x04,0x08,0x04,0x04,0x02}, // '{'
  {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, // '|'
  {0x08,0x04,0x04,0x02,0x04,0x04,0x08}, // '}'
  {0x00,0x0A,0x15,0x00,0x00,0x00,0x00}  // '~'
};

// ========================= 高速 LCD 8080 並列驅動（GPIO 暫存器直寫） =========================
static const uint32_t LCD_CS_MASK = (1UL << LCD_CS);
static const uint32_t LCD_DC_MASK = (1UL << LCD_DC);
static const uint32_t LCD_WR_MASK = (1UL << LCD_WR);
static const uint32_t LCD_DATA_MASK1 =
    (1UL << (LCD_D0 - 32)) | (1UL << (LCD_D1 - 32)) |
    (1UL << (LCD_D2 - 32)) | (1UL << (LCD_D3 - 32)) |
    (1UL << (LCD_D4 - 32)) | (1UL << (LCD_D5 - 32)) |
    (1UL << (LCD_D6 - 32)) | (1UL << (LCD_D7 - 32));
static uint32_t lcdDataLut[256];

void lcdInitDataLut() {
  for (int i = 0; i < 256; i++) {
    uint32_t m = 0;
    if (i & 0x01) m |= (1UL << (LCD_D0 - 32));
    if (i & 0x02) m |= (1UL << (LCD_D1 - 32));
    if (i & 0x04) m |= (1UL << (LCD_D2 - 32));
    if (i & 0x08) m |= (1UL << (LCD_D3 - 32));
    if (i & 0x10) m |= (1UL << (LCD_D4 - 32));
    if (i & 0x20) m |= (1UL << (LCD_D5 - 32));
    if (i & 0x40) m |= (1UL << (LCD_D6 - 32));
    if (i & 0x80) m |= (1UL << (LCD_D7 - 32));
    lcdDataLut[i] = m;
  }
}

inline void lcdCsLow()  { REG_WRITE(GPIO_OUT_W1TC_REG, LCD_CS_MASK); }
inline void lcdCsHigh() { REG_WRITE(GPIO_OUT_W1TS_REG, LCD_CS_MASK); }
inline void lcdDcLow()  { REG_WRITE(GPIO_OUT_W1TC_REG, LCD_DC_MASK); }
inline void lcdDcHigh() { REG_WRITE(GPIO_OUT_W1TS_REG, LCD_DC_MASK); }

inline void lcdWrStrobe() {
  REG_WRITE(GPIO_OUT_W1TC_REG, LCD_WR_MASK);
  __asm__ __volatile__("nop; nop; nop; nop;");
  REG_WRITE(GPIO_OUT_W1TS_REG, LCD_WR_MASK);
}

inline void lcdWriteByteFast(uint8_t data) {
  REG_WRITE(GPIO_OUT1_W1TC_REG, LCD_DATA_MASK1);
  REG_WRITE(GPIO_OUT1_W1TS_REG, lcdDataLut[data]);
  lcdWrStrobe();
}

inline void lcdWriteColorFast(uint16_t color) {
  lcdWriteByteFast((uint8_t)(color >> 8));
  lcdWriteByteFast((uint8_t)(color & 0xFF));
}

void lcdWriteCommand(uint8_t cmd) {
  lcdDcLow();
  lcdCsLow();
  lcdWriteByteFast(cmd);
  lcdCsHigh();
}

void lcdWriteData(uint8_t data) {
  lcdDcHigh();
  lcdCsLow();
  lcdWriteByteFast(data);
  lcdCsHigh();
}

void lcdWriteData16(uint16_t data) {
  lcdDcHigh();
  lcdCsLow();
  lcdWriteColorFast(data);
  lcdCsHigh();
}

void lcdSetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  lcdWriteCommand(0x2A);
  lcdWriteData16(x0 + LCD_X_OFFSET);
  lcdWriteData16(x1 + LCD_X_OFFSET);
  lcdWriteCommand(0x2B);
  lcdWriteData16(y0 + LCD_Y_OFFSET);
  lcdWriteData16(y1 + LCD_Y_OFFSET);
  lcdWriteCommand(0x2C);
}

void lcdReset() {
  digitalWrite(LCD_RES, HIGH);
  delay(10);
  digitalWrite(LCD_RES, LOW);
  delay(10);
  digitalWrite(LCD_RES, HIGH);
  delay(120);
}

void lcdInit() {
  lcdInitDataLut();

  pinMode(LCD_POWER, OUTPUT);
  digitalWrite(LCD_POWER, HIGH);
  delay(10);

  pinMode(LCD_BL, OUTPUT);
  analogWrite(LCD_BL, backlightLevel);

  pinMode(LCD_CS, OUTPUT);
  pinMode(LCD_DC, OUTPUT);
  pinMode(LCD_WR, OUTPUT);
  pinMode(LCD_RD, OUTPUT);
  pinMode(LCD_RES, OUTPUT);

  pinMode(LCD_D0, OUTPUT);
  pinMode(LCD_D1, OUTPUT);
  pinMode(LCD_D2, OUTPUT);
  pinMode(LCD_D3, OUTPUT);
  pinMode(LCD_D4, OUTPUT);
  pinMode(LCD_D5, OUTPUT);
  pinMode(LCD_D6, OUTPUT);
  pinMode(LCD_D7, OUTPUT);

  digitalWrite(LCD_CS, HIGH);
  digitalWrite(LCD_WR, HIGH);
  digitalWrite(LCD_RD, HIGH);

  lcdReset();

  lcdWriteCommand(0x36); lcdWriteData(0x60);  // 橫向 320x170
  lcdWriteCommand(0x3A); lcdWriteData(0x05);  // RGB565
  lcdWriteCommand(0xB2); lcdWriteData(0x0C); lcdWriteData(0x0C); lcdWriteData(0x00); lcdWriteData(0x33); lcdWriteData(0x33);
  lcdWriteCommand(0xB7); lcdWriteData(0x35);
  lcdWriteCommand(0xBB); lcdWriteData(0x19);
  lcdWriteCommand(0xC0); lcdWriteData(0x2C);
  lcdWriteCommand(0xC2); lcdWriteData(0x01); lcdWriteData(0xFF);
  lcdWriteCommand(0xC3); lcdWriteData(0x12);
  lcdWriteCommand(0xC4); lcdWriteData(0x20);
  lcdWriteCommand(0xC6); lcdWriteData(0x0F);
  lcdWriteCommand(0xD0); lcdWriteData(0xA4); lcdWriteData(0xA1);
  lcdWriteCommand(0xE0); lcdWriteData(0xD0); lcdWriteData(0x00); lcdWriteData(0x02); lcdWriteData(0x07); lcdWriteData(0x0A); lcdWriteData(0x28); lcdWriteData(0x32); lcdWriteData(0x44); lcdWriteData(0x42); lcdWriteData(0x06); lcdWriteData(0x0E); lcdWriteData(0x12); lcdWriteData(0x14); lcdWriteData(0x17);
  lcdWriteCommand(0xE1); lcdWriteData(0xD0); lcdWriteData(0x00); lcdWriteData(0x02); lcdWriteData(0x07); lcdWriteData(0x0A); lcdWriteData(0x28); lcdWriteData(0x31); lcdWriteData(0x44); lcdWriteData(0x46); lcdWriteData(0x04); lcdWriteData(0x0E); lcdWriteData(0x12); lcdWriteData(0x14); lcdWriteData(0x17);
  lcdWriteCommand(0x21);  // IPS 反相顯示開啟
  lcdWriteCommand(0x11);  // 離開睡眠
  delay(120);
  lcdWriteCommand(0x29);  // 開啟顯示
  delay(80);
}

void lcdFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (x >= LCD_WIDTH || y >= LCD_HEIGHT || w == 0 || h == 0) return;
  if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
  if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;

  lcdSetAddressWindow(x, y, x + w - 1, y + h - 1);
  lcdDcHigh();
  lcdCsLow();
  uint32_t total = (uint32_t)w * h;
  uint8_t hi = (uint8_t)(color >> 8);
  uint8_t lo = (uint8_t)(color & 0xFF);

  if (hi == lo) {
    REG_WRITE(GPIO_OUT1_W1TC_REG, LCD_DATA_MASK1);
    REG_WRITE(GPIO_OUT1_W1TS_REG, lcdDataLut[hi]);
    uint32_t writes = total * 2UL;
    for (uint32_t i = 0; i < writes; i++) {
      lcdWrStrobe();
    }
  } else {
    for (uint32_t i = 0; i < total; i++) {
      lcdWriteByteFast(hi);
      lcdWriteByteFast(lo);
    }
  }
  lcdCsHigh();
}

void lcdFillScreen(uint16_t color) {
  lcdFillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, color);
}

// ========================= UTF-8 與雙語文字繪製 =========================
uint32_t nextUtf8Codepoint(const char** p) {
  const uint8_t* s = (const uint8_t*)(*p);
  if (*s == 0) return 0;
  if (*s < 0x80) {
    (*p)++;
    return *s;
  } else if ((*s & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
    uint32_t cp = ((uint32_t)(*s & 0x1F) << 6) | (s[1] & 0x3F);
    (*p) += 2;
    return cp;
  } else if ((*s & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
    uint32_t cp = ((uint32_t)(*s & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    (*p) += 3;
    return cp;
  } else if ((*s & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
    uint32_t cp = ((uint32_t)(*s & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
                  ((uint32_t)(s[2] & 0x3F) << 6)  | (s[3] & 0x3F);
    (*p) += 4;
    return cp;
  }
  (*p)++;
  return '?';
}

#if HAS_CJK_FONT
const CjkGlyph12* findCjkGlyph(uint32_t cp) {
  int lo = 0;
  int hi = (int)cjkGlyphCount12 - 1;
  while (lo <= hi) {
    int mid = lo + (hi - lo) / 2;
    uint32_t mcp = cjkGlyphs12[mid].codepoint;
    if (mcp == cp) return &cjkGlyphs12[mid];
    if (mcp < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}
#endif

// 緊湊 6x7 ASCII（數值讀數與徽章）
void drawAsciiChar(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg) {
  if (c < 0x20 || c > 0x7E) c = '?';
  if (x + 6 > LCD_WIDTH || y + 7 > LCD_HEIGHT) return;
  const uint8_t* glyph = font5x7[c - 0x20];
  lcdSetAddressWindow(x, y, x + 5, y + 6);
  lcdDcHigh();
  lcdCsLow();
  for (uint8_t row = 0; row < 7; row++) {
    uint8_t bits = glyph[row];
    for (uint8_t col = 0; col < 5; col++) {
      lcdWriteColorFast((bits & (1 << (4 - col))) ? fg : bg);
    }
    lcdWriteColorFast(bg);
  }
  lcdCsHigh();
}

void drawAscii(uint16_t x, uint16_t y, const char* text, uint16_t fg, uint16_t bg) {
  uint16_t cx = x;
  while (*text && cx + 6 <= LCD_WIDTH) {
    drawAsciiChar(cx, y, *text, fg, bg);
    cx += 6;
    text++;
  }
}

void drawAsciiRightPadded(uint16_t xRight, uint16_t y, const char* text, uint8_t fieldChars, uint16_t fg, uint16_t bg) {
  uint16_t fieldW = fieldChars * 6;
  uint16_t fieldX = (xRight > fieldW) ? (xRight - fieldW) : 0;
  size_t len = strlen(text);
  uint8_t drawLen = (len > fieldChars) ? fieldChars : (uint8_t)len;
  uint8_t padLen = fieldChars - drawLen;

  uint16_t cx = fieldX;
  for (uint8_t i = 0; i < padLen; i++, cx += 6) drawAsciiChar(cx, y, ' ', fg, bg);
  for (uint8_t i = 0; i < drawLen; i++, cx += 6) drawAsciiChar(cx, y, text[i], fg, bg);
}

// 混排 ASCII (6x12) + 繁中 CJK (13x12)
uint16_t measureTextPx(const char* text) {
  uint16_t w = 0;
  const char* p = text;
  while (uint32_t cp = nextUtf8Codepoint(&p)) {
    w += (cp < 0x80) ? 6 : 13;
  }
  return w;
}

uint8_t drawUtf8GlyphCell(uint16_t x, uint16_t y, uint32_t cp, uint16_t fg, uint16_t bg) {
  if (cp < 0x80) {
    if (x + 6 > LCD_WIDTH || y + 12 > LCD_HEIGHT) return 6;
    char c = (cp >= 0x20 && cp <= 0x7E) ? (char)cp : '?';
    const uint8_t* glyph = font5x7[c - 0x20];
    lcdSetAddressWindow(x, y, x + 5, y + 11);
    lcdDcHigh();
    lcdCsLow();
    for (uint8_t row = 0; row < 12; row++) {
      if (row < 2 || row >= 9) {
        for (uint8_t col = 0; col < 6; col++) lcdWriteColorFast(bg);
      } else {
        uint8_t bits = glyph[row - 2];
        for (uint8_t col = 0; col < 5; col++) {
          lcdWriteColorFast((bits & (1 << (4 - col))) ? fg : bg);
        }
        lcdWriteColorFast(bg);
      }
    }
    lcdCsHigh();
    return 6;
  }

  if (x + 13 > LCD_WIDTH || y + 12 > LCD_HEIGHT) return 13;
#if HAS_CJK_FONT
  const CjkGlyph12* g = findCjkGlyph(cp);
  lcdSetAddressWindow(x, y, x + 12, y + 11);
  lcdDcHigh();
  lcdCsLow();
  for (uint8_t row = 0; row < 12; row++) {
    uint16_t bits = g ? g->rows[row] : ((row == 1 || row == 10) ? 0x7FE0 : ((row > 1 && row < 10) ? 0x4020 : 0x0000));
    for (uint8_t col = 0; col < 12; col++) {
      lcdWriteColorFast((bits & (1U << (15 - col))) ? fg : bg);
    }
    lcdWriteColorFast(bg);
  }
  lcdCsHigh();
#else
  lcdSetAddressWindow(x, y, x + 12, y + 11);
  lcdDcHigh();
  lcdCsLow();
  for (uint8_t row = 0; row < 12; row++) {
    uint16_t bits = (row == 1 || row == 10) ? 0x7FE0 : ((row > 1 && row < 10) ? 0x4020 : 0x0000);
    for (uint8_t col = 0; col < 12; col++) {
      lcdWriteColorFast((bits & (1U << (15 - col))) ? fg : bg);
    }
    lcdWriteColorFast(bg);
  }
  lcdCsHigh();
#endif
  return 13;
}

void drawText(uint16_t x, uint16_t y, const char* text, uint16_t fg, uint16_t bg) {
  uint16_t cx = x;
  const char* p = text;
  while (uint32_t cp = nextUtf8Codepoint(&p)) {
    uint8_t gw = (cp < 0x80) ? 6 : 13;
    if (cx + gw > LCD_WIDTH) break;
    drawUtf8GlyphCell(cx, y, cp, fg, bg);
    cx += gw;
  }
}

void drawTextWidth(uint16_t x, uint16_t y, const char* text, uint16_t widthPx, uint16_t fg, uint16_t bg) {
  uint16_t cx = x;
  uint16_t maxX = x + widthPx;
  if (maxX > LCD_WIDTH) maxX = LCD_WIDTH;
  const char* p = text;
  while (uint32_t cp = nextUtf8Codepoint(&p)) {
    uint8_t gw = (cp < 0x80) ? 6 : 13;
    if (cx + gw > maxX) break;
    drawUtf8GlyphCell(cx, y, cp, fg, bg);
    cx += gw;
  }
  if (cx < maxX) lcdFillRect(cx, y, maxX - cx, 12, bg);
}

void drawTextRightWidth(uint16_t xRight, uint16_t y, const char* text, uint16_t widthPx, uint16_t fg, uint16_t bg) {
  uint16_t fieldX = (xRight > widthPx) ? (xRight - widthPx) : 0;
  uint16_t tw = measureTextPx(text);
  if (tw > widthPx) {
    drawTextWidth(fieldX, y, text, widthPx, fg, bg);
    return;
  }
  uint16_t padW = widthPx - tw;
  if (padW > 0) lcdFillRect(fieldX, y, padW, 12, bg);
  drawText(fieldX + padW, y, text, fg, bg);
}

// ========================= 緊湊 UI 元件 =========================
void drawRectOutline(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (w == 0 || h == 0) return;
  lcdFillRect(x, y, w, 1, color);
  lcdFillRect(x, y + h - 1, w, 1, color);
  lcdFillRect(x, y, 1, h, color);
  lcdFillRect(x + w - 1, y, 1, h, color);
}

void drawPanel(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t bg, uint16_t border, uint16_t accent = 0) {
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
    uint16_t by = y + (9 - bh);
    lcdFillRect(x + i * 5, by, 3, bh, (i < bars) ? UI_GREEN : UI_BORDER);
  }
}

uint16_t batteryColor(int pct) {
  if (pct < 20) return UI_RED;
  if (pct < 45) return UI_AMBER;
  return UI_GREEN;
}

uint16_t loadColor(float pct) {
  if (pct >= 80.0f) return UI_RED;
  if (pct >= 50.0f) return UI_AMBER;
  return UI_CYAN;
}

void formatUptime(char* out, size_t size) {
  uint32_t s = millis() / 1000UL;
  snprintf(out, size, "%02lu:%02lu:%02lu",
           (unsigned long)(s / 3600UL),
           (unsigned long)((s % 3600UL) / 60UL),
           (unsigned long)(s % 60UL));
}

// ========================= 頂欄 (18px) 與底欄 (16px) =========================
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
    snprintf(pageBuf, sizeof(pageBuf), "%d/%d", pageIndex + 1, VIEW_COUNT);
    drawAsciiRightPadded(314, 5, pageBuf, 3, accent, UI_BG);

    lastTopBarWifi = !wifiOn;   // 強制這次繪製狀態點
    lastTopBarBatPct = -1;      // 強制這次繪製電池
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

  uint16_t dx = 141;
  for (uint8_t i = 0; i < VIEW_COUNT; i++) {
    if (i == pageIndex) {
      lcdFillRect(dx, 161, 8, 3, accent);
      dx += 11;
    } else {
      lcdFillRect(dx, 161, 3, 3, UI_BORDER);
      dx += 6;
    }
  }

  drawTextRightWidth(312, 157, rightHint, 100, UI_TEXT_MUTE, UI_BG);
}

// ========================= 6 個頁面 =========================
void drawMenuRow(uint8_t i) {
  const LangStrings* s = &STR[currentLang];
  uint16_t y = 22 + i * 21;
  bool sel = (i == menuSelected);
  uint16_t rowBg = sel ? UI_PANEL_SEL : UI_BG;

  lcdFillRect(8, y, 304, 19, rowBg);
  if (sel) {
    drawRectOutline(8, y, 304, 19, UI_BORDER);
    lcdFillRect(8, y, 3, 19, menuAccent(i));
  }

  char idxBuf[4];
  snprintf(idxBuf, sizeof(idxBuf), "%02u", (unsigned)(i + 1));
  drawAscii(15, y + 5, idxBuf, sel ? menuAccent(i) : UI_TEXT_MUTE, rowBg);
  drawText(33, y + 3, menuTitle(s, i), sel ? UI_TEXT : UI_TEXT_DIM, rowBg);

  if (i == MENU_IDX_LANG) {
    #if HAS_CJK_FONT
      drawText(92, y + 3, s->mLangDesc, sel ? UI_TEXT_DIM : UI_TEXT_MUTE, rowBg);
      drawTextRightWidth(292, y + 3, s->langBadge, 36, sel ? UI_AMBER : UI_TEXT_DIM, rowBg);
    #else
      drawAscii(92, y + 5, "Run gen_font.py for ZH-TW", sel ? UI_AMBER : UI_TEXT_MUTE, rowBg);
      drawAscii(276, y + 5, "EN", sel ? UI_AMBER : UI_TEXT_DIM, rowBg);
    #endif
  } else {
    drawText(92, y + 3, menuDesc(s, i), sel ? UI_TEXT_DIM : UI_TEXT_MUTE, rowBg);
  }

  if (sel) drawAscii(298, y + 5, ">", menuAccent(i), rowBg);
}

void drawViewMenu() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tMenu, UI_BLUE, VIEW_MENU);
    for (uint8_t i = 0; i < MENU_ITEM_COUNT; i++) {
      drawMenuRow(i);
    }
    drawFooter(s->fMenuL, s->fWifiR, VIEW_MENU, UI_BLUE);
    prevMenuSelected = menuSelected;
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tMenu, UI_BLUE, VIEW_MENU);
    if (prevMenuSelected != menuSelected) {
      drawMenuRow(prevMenuSelected);
      drawMenuRow(menuSelected);
      prevMenuSelected = menuSelected;
    }
  }
}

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

    drawFooter(s->fOverviewL, s->fWifiR, VIEW_OVERVIEW, UI_CYAN);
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

  char upBuf[16];
  formatUptime(upBuf, sizeof(upBuf));
  bool wifiOn = (WiFi.status() == WL_CONNECTED);
  snprintf(buf, sizeof(buf), s->overviewTraceRightFmt, upBuf, wifiOn ? "OK" : "--");
  drawTextRightWidth(306, 103, buf, 180, wifiOn ? UI_TEXT_DIM : UI_AMBER, UI_PANEL);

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

    drawFooter(s->fNavL, s->fSysR, VIEW_SYSTEM, UI_PURPLE);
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
  if (totalPsram > 0) {
    snprintf(buf, sizeof(buf), "%lu/%luK", (unsigned long)(freePsram / 1024UL), (unsigned long)(totalPsram / 1024UL));
  } else {
    snprintf(buf, sizeof(buf), "N/A");
  }
  drawAsciiRightPadded(304, 98, buf, 11, UI_TEXT, UI_PANEL);

  char upBuf[16];
  formatUptime(upBuf, sizeof(upBuf));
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

    drawFooter(s->fNavL, s->fTrkR, VIEW_TRACKER, UI_GREEN);
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tTracker, UI_GREEN, VIEW_TRACKER);
  }

  char buf[64];
  bool online = (WiFi.status() == WL_CONNECTED);

  lcdFillRect(16, 48, 6, 6, online ? UI_GREEN : UI_RED);
  drawTextWidth(26, 45, online ? s->online : s->offline, 118, online ? UI_GREEN : UI_RED, UI_PANEL);
  if (online) {
    snprintf(buf, sizeof(buf), s->trkRssiFmt, WiFi.RSSI());
  } else {
    snprintf(buf, sizeof(buf), "%s", s->offlineFallback);
  }
  drawTextWidth(16, 63, buf, 134, UI_TEXT_DIM, UI_PANEL);

  uint16_t cacheCol = fsMounted ? (cacheSaved || cacheLoaded ? UI_GREEN : UI_AMBER) : UI_RED;
  const char* cacheState = !fsMounted ? s->cacheUnmounted : (cacheSaved ? s->cacheSaved : (cacheLoaded ? s->cacheLoaded : s->cacheEmpty));
  lcdFillRect(171, 48, 6, 6, cacheCol);
  drawTextWidth(181, 45, cacheState, 118, cacheCol, UI_PANEL);
  if (cacheSaved) {
    snprintf(buf, sizeof(buf), s->trkSavedFmt, (unsigned long)((millis() - lastCacheSaveMs) / 1000UL));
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

  const char* mode = (backlightLevel <= 30) ? s->modeNight : ((backlightLevel < 255) ? s->modeDim : s->modeActive);
  snprintf(buf, sizeof(buf), s->trkBlFmt, backlightLevel, mode);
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
    char divBuf[32];
    snprintf(divBuf, sizeof(divBuf), s->batDivFmt, BAT_VOLTAGE_DIVIDER);
    drawText(20, 114, divBuf, UI_TEXT_MUTE, UI_PANEL);

    lcdFillRect(114, 32, 1, 108, UI_BORDER);

    drawText(126, 32,  s->batVolt,   UI_TEXT_DIM, UI_PANEL);
    drawText(126, 50,  s->batCharge, UI_TEXT_DIM, UI_PANEL);
    drawText(126, 78,  s->batRange,  UI_TEXT_DIM, UI_PANEL);
    drawText(126, 97,  s->batState,  UI_TEXT_DIM, UI_PANEL);
    drawText(126, 116, s->batRaw,    UI_TEXT_DIM, UI_PANEL);

    char rngBuf[24];
    snprintf(rngBuf, sizeof(rngBuf), "%.2f-%.2fV", BAT_MIN_V, BAT_MAX_V);
    drawAsciiRightPadded(300, 80, rngBuf, 12, UI_TEXT_DIM, UI_PANEL);

    drawFooter(s->fNavL, s->fBatR, VIEW_BATTERY, UI_ORANGE);
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tBattery, UI_ORANGE, VIEW_BATTERY);
  }

  uint16_t bCol = batteryColor(batteryPercent);
  uint8_t activeSegs = (uint8_t)((batteryPercent + 10) / 20);
  if (batteryPercent > 0 && activeSegs == 0) activeSegs = 1;
  if (activeSegs > 5) activeSegs = 5;
  for (uint8_t i = 0; i < 5; i++) {
    lcdFillRect(24 + i * 14, 42, 12, 28, (i < activeSegs) ? bCol : UI_TRACK);
  }

  char buf[32];
  snprintf(buf, sizeof(buf), "%.2f V", batteryVoltage);
  drawAsciiRightPadded(300, 34, buf, 9, UI_TEXT, UI_PANEL);

  snprintf(buf, sizeof(buf), "%d%%", batteryPercent);
  drawAsciiRightPadded(300, 52, buf, 5, bCol, UI_PANEL);

  drawBar(126, 66, 174, 5, (uint8_t)batteryPercent, UI_TRACK, bCol);

  const char* stateStr = (batteryVoltage > 4.25f) ? s->batHigh :
                         (batteryPercent >= 45)   ? s->batGood :
                         (batteryPercent >= 20)   ? s->batLow  : s->batCrit;
  uint16_t stCol = (batteryVoltage > 4.25f) ? UI_CYAN : bCol;
  drawTextRightWidth(300, 97, stateStr, 80, stCol, UI_PANEL);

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
    drawText(16, 118, s->wifiPortal, UI_TEXT_MUTE, UI_PANEL);

    lcdFillRect(16, 46,  288, 1, UI_BORDER);
    lcdFillRect(16, 68,  288, 1, UI_BORDER);
    lcdFillRect(16, 90,  288, 1, UI_BORDER);
    lcdFillRect(16, 112, 288, 1, UI_BORDER);

    drawTextWidth(82, 118, s->wifiPortalHint, 220, UI_CYAN, UI_PANEL);
    drawFooter(s->fNavL, s->fPortalR, VIEW_WIFI, UI_BLUE);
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
}

void drawStatusOverlay(const char* title, const char* line1, const char* line2, uint16_t accent) {
  lcdFillScreen(UI_BG);
  drawPanel(24, 40, 272, 90, UI_PANEL, UI_BORDER, accent);
  drawText(38, 52, title, accent, UI_PANEL);
  lcdFillRect(38, 69, 244, 1, UI_BORDER);
  drawTextWidth(38, 78, line1, 244, UI_TEXT, UI_PANEL);
  drawTextWidth(38, 98, line2, 244, UI_TEXT_DIM, UI_PANEL);
}

void lcdDrawCurrentView() {
  switch (currentView) {
    case VIEW_MENU:     drawViewMenu(); break;
    case VIEW_OVERVIEW: drawViewOverview(); break;
    case VIEW_SYSTEM:   drawViewSystem(); break;
    case VIEW_TRACKER:  drawViewTracker(); break;
    case VIEW_BATTERY:  drawViewBattery(); break;
    case VIEW_WIFI:     drawViewWifi(); break;
    default:            break;
  }
}

// ========================= 電池量測（4 次平均降噪） =========================
void readBattery() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 4; i++) {
    sum += (uint32_t)analogRead(BAT_ADC_PIN);
  }
  batteryAdcRaw = (uint16_t)(sum / 4U);
  float v = (batteryAdcRaw / 4095.0f) * 3.3f * BAT_VOLTAGE_DIVIDER;
  batteryVoltage = v;

  float pct = (v - BAT_MIN_V) / (BAT_MAX_V - BAT_MIN_V) * 100.0f;
  batteryPercent = (int)constrain(pct, 0.0f, 100.0f);
}

// ========================= LittleFS 快取與語言設定 =========================
void saveLang() {
  if (!fsMounted) return;
  File f = LittleFS.open("/lang.cfg", "w");
  if (f) {
    f.write((uint8_t)currentLang);
    f.close();
  }
}

void loadLang() {
  if (!fsMounted || !LittleFS.exists("/lang.cfg")) return;
  File f = LittleFS.open("/lang.cfg", "r");
  if (f) {
    if (f.size() >= 1) {
      uint8_t v = f.read();
      if (v < LANG_COUNT) currentLang = (LangID)v;
    }
    f.close();
  }
  #if !HAS_CJK_FONT
    currentLang = LANG_EN;
  #endif
}

void saveCache() {
  if (!fsMounted) return;
  File f = LittleFS.open("/cache.json", "w");
  if (!f) return;
  char buf[256];
  int n = snprintf(buf, sizeof(buf),
    "{\"cpu\":%.1f,\"temp\":%.1f,\"heap\":%lu,\"psram\":%lu,\"bat_v\":%.2f,\"bat_pct\":%d}",
    cpuLoad, temperature, (unsigned long)freeHeap, (unsigned long)freePsram,
    batteryVoltage, batteryPercent);
  if (n > 0) {
    f.write((const uint8_t*)buf, (size_t)min(n, (int)sizeof(buf) - 1));
    cacheSaved = true;
    lastCacheSaveMs = millis();
  }
  f.close();
}

bool loadCache() {
  if (!fsMounted || !LittleFS.exists("/cache.json")) return false;
  File f = LittleFS.open("/cache.json", "r");
  if (!f) return false;
  size_t sz = f.size();
  bool ok = false;
  if (sz > 0 && sz < 512) {
    char buf[512];
    size_t rd = f.read((uint8_t*)buf, sz);
    buf[rd] = '\0';
    int matched = sscanf(buf,
      "{\"cpu\":%f,\"temp\":%f,\"heap\":%lu,\"psram\":%lu,\"bat_v\":%f,\"bat_pct\":%d}",
      &cpuLoad, &temperature, (unsigned long*)&freeHeap, (unsigned long*)&freePsram,
      &batteryVoltage, &batteryPercent);
    ok = (matched == 6);
  }
  f.close();
  return ok;
}

// ========================= Wi-Fi =========================
void wifiConfigCallback(WiFiManager *myWiFiManager) {
  (void)myWiFiManager;
  const LangStrings* s = &STR[currentLang];
  backlightLevel = 255;
  analogWrite(LCD_BL, backlightLevel);
  drawStatusOverlay(s->portalTitle, s->portalLine1, s->portalLine2, UI_BLUE);
}

void initWiFi() {
  const LangStrings* s = &STR[currentLang];
  drawStatusOverlay(s->bootTitle, s->bootLine1, s->bootLine2, UI_CYAN);
  WiFi.mode(WIFI_STA);
  wifiManager.setAPCallback(wifiConfigCallback);
  wifiManager.setConfigPortalTimeout(120);
  // autoConnect 失敗時會自動開啟設定門戶（最長 120s），逾時後直接離線進入 Menu 頁
  wifiManager.autoConnect("T-Display-S3-Setup");
}

// ========================= 背光自動調暗 =========================
void wakeBacklight(uint32_t now) {
  lastActivityTime = now;
  if (backlightLevel != 255) {
    backlightLevel = 255;
    analogWrite(LCD_BL, backlightLevel);
  }
}

void updateBacklight(uint32_t now) {
  uint32_t idle = now - lastActivityTime;
  uint8_t target = 255;
  if (idle > OFF_DELAY_MS) target = 30;
  else if (idle > DIM_DELAY_MS) target = 100;

  if (target != backlightLevel) {
    backlightLevel = target;
    analogWrite(LCD_BL, backlightLevel);
  }
}

// ========================= Setup & Loop =========================
void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(BUTTON_A, INPUT_PULLUP);
  pinMode(BUTTON_B, INPUT_PULLUP);
  rawLastA = btnStateA = digitalRead(BUTTON_A);
  rawLastB = btnStateB = digitalRead(BUTTON_B);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  fsMounted = LittleFS.begin(false);
  if (fsMounted) {
    loadLang();
    cacheLoaded = loadCache();
  }

  lcdInit();
  readBattery();
  initWiFi();

  temperature = temperatureRead();
  freeHeap = ESP.getFreeHeap();
  totalHeap = ESP.getHeapSize();
  freePsram = ESP.getFreePsram();
  totalPsram = ESP.getPsramSize();
  saveCache();

  loadWindowStart = millis();
  lastActivityTime = millis();
  currentView = VIEW_MENU;
  needsFullRedraw = true;
  lcdDrawCurrentView();
}

void loop() {
  uint32_t iterStart = micros();
  uint32_t now = millis();

  // ---- 按鍵去彈跳 ----
  bool rA = digitalRead(BUTTON_A);
  bool rB = digitalRead(BUTTON_B);
  bool trackerDirty = false;

  if (rA != rawLastA) { rawLastA = rA; lastDebounceA = now; }
  if (rB != rawLastB) { rawLastB = rB; lastDebounceB = now; }

  bool prevA = btnStateA;
  bool prevB = btnStateB;
  if (now - lastDebounceA >= DEBOUNCE_MS) btnStateA = rA;
  if (now - lastDebounceB >= DEBOUNCE_MS) btnStateB = rB;

  if (btnStateA == LOW && prevA == HIGH) {
    wakeBacklight(now);
    if (currentView == VIEW_TRACKER) trackerDirty = true;
  }
  if (btnStateB == LOW && prevB == HIGH) {
    wakeBacklight(now);
    if (currentView == VIEW_TRACKER) trackerDirty = true;
  }

  // A + B 長按 2 秒開啟 Wi-Fi 門戶
  if (btnStateA == LOW && btnStateB == LOW) {
    if (!abComboActive) {
      abComboActive = true;
      abComboTriggered = false;
      abComboStart = now;
    } else if (!abComboTriggered && (now - abComboStart >= 2000UL)) {
      abComboTriggered = true;
      ignoreReleaseA = true;
      ignoreReleaseB = true;
      wifiPortalRequested = true;
    }
  } else {
    abComboActive = false;
  }

  // A 鍵放開：Menu 頁 -> 下移 | 子頁 -> 下一頁
  if (btnStateA == HIGH && prevA == LOW) {
    if (ignoreReleaseA) {
      ignoreReleaseA = false;
    } else {
      if (currentView == VIEW_MENU) {
        menuSelected = (menuSelected + 1) % MENU_ITEM_COUNT;
      } else {
        currentView = (ViewID)((currentView + 1) % VIEW_COUNT);
        needsFullRedraw = true;
      }
      lcdDrawCurrentView();
    }
  }

  // B 鍵放開：Menu 頁 -> 進入／切語言 | 子頁 -> 直接回 Menu 頁
  if (btnStateB == HIGH && prevB == LOW) {
    if (ignoreReleaseB) {
      ignoreReleaseB = false;
    } else {
      if (currentView == VIEW_MENU) {
        if (menuSelected == MENU_IDX_LANG) {
          #if HAS_CJK_FONT
            currentLang = (currentLang == LANG_EN) ? LANG_ZH_TW : LANG_EN;
            saveLang();
            needsFullRedraw = true;
          #else
            Serial.println("Missing src/cjk_font12.h - run: python tools/gen_font.py");
          #endif
        } else {
          currentView = menuTarget(menuSelected);
          needsFullRedraw = true;
        }
      } else {
        currentView = VIEW_MENU;
        needsFullRedraw = true;
      }
      lcdDrawCurrentView();
    }
  }

  if (trackerDirty) drawViewTracker();

  // ---- 手動開啟 Wi-Fi 門戶 ----
  if (wifiPortalRequested) {
    wifiPortalRequested = false;
    const LangStrings* s = &STR[currentLang];
    backlightLevel = 255;
    analogWrite(LCD_BL, backlightLevel);
    drawStatusOverlay(s->portalTitle, s->portalLine1, s->portalLine2, UI_BLUE);
    wifiManager.startConfigPortal("T-Display-S3-Setup");
    saveCache();
    currentView = VIEW_MENU;
    needsFullRedraw = true;
    lcdDrawCurrentView();
    lastActivityTime = millis();
    loadWindowStart = millis();
    activeMicrosAccum = 0;
    iterStart = micros();
  }

  // ---- 每秒更新遙測 ----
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

    if (now - lastCacheSaveMs >= CACHE_SAVE_INTERVAL_MS) {
      saveCache();
    }

    lcdDrawCurrentView();
  }

  updateBacklight(now);
  delay(2);
}