/**
 * LILYGO T-Display-S3: Real-Time Tracker (v2 — Remade Navigation & Polish)
 * Features: Menu hub default (VIEW_MENU, 1/7..7/7 cursor),
 *           3-page Quick Cycle (VIEW_OVERVIEW 1/3 -> VIEW_BATTERY 2/3 -> VIEW_WIFI 3/3),
 *           Menu-only pages (VIEW_SYSTEM 1/1, VIEW_TRACKER 1/1, VIEW_REMOTE 1/2 <-> 2/2),
 *           Fast 8080 parallel ST7789V driver, Bilingual (EN / ZH-TW via cjk_font12.h),
 *           Fixed 5x7 ASCII font, NTP time sync, 4-preset brightness & 3 sleep modes,
 *           LittleFS config/cache (2038-safe unsigned JSON parsing), Serial debug commands,
 *           and hardened LAN Web Status & Control Panel (Port 80, zero CDN).
 *
 * Hardware: LILYGO T-Display-S3 (ESP32-S3, ST7789V 1.9" 320x170 landscape)
 * Default view: Menu hub (VIEW_MENU)
 * Deep/Light sleep wake pin: BUTTON_A (GPIO14 / RTC_GPIO14) — avoids GPIO0 strapping pin
 *
 * Buttons (active-LOW):
 *   Menu Hub:               Short A = Next item | Short B = Open / Toggle LANG
 *                           Long A (0.7s) = Cycle brightness | Long B (1.0s) = Sleep
 *   Quick Cycle (1/3..3/3): OVERVIEW -> BATTERY -> WI-FI -> OVERVIEW
 *                           Short A = Next page (infinite wrap) | Short B = Return to Menu
 *                           Long A (0.7s): WI-FI=Reconnect+NTP | Others=Cycle brightness
 *   Menu-only (SYSTEM/TRK): Short A = No-op (prevents accidental jumps) | Short B = Return to Menu
 *                           Long A (0.7s): TRACKER=Save cache | SYSTEM=Cycle brightness
 *   Menu-only (REMOTE):     Short A = Toggle tab (1/2 <-> 2/2) | Short B = Return to Menu
 *                           Long A (0.7s) = Cycle brightness
 *   A + B hold 2s (any):    Open Wi-Fi Setup Portal (T-Display-S3-Setup)
 */

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <time.h>
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include "driver/gpio.h"
#include "soc/soc.h"
#include "soc/gpio_reg.h"

#if __has_include("cjk_font12.h")
  #include "cjk_font12.h"
  #define HAS_CJK_FONT 1
#else
  #define HAS_CJK_FONT 0
#endif

// ========================= Hardware Pins =========================
#define BUTTON_A GPIO_NUM_14   // BUTTON_2 (RTC_GPIO14, sleep wake pin)
#define BUTTON_B GPIO_NUM_0    // BUTTON_1 (strapping pin, not used for deep sleep wake)

#define LCD_BL    GPIO_NUM_38  // Backlight PWM
#define LCD_POWER GPIO_NUM_15  // LCD power enable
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

// Battery ADC (GPIO1 / 1.0f; change to GPIO_NUM_4 / 2.0f if using onboard divider)
#define BAT_ADC_PIN         GPIO_NUM_1
#define BAT_VOLTAGE_DIVIDER 1.0f
#define BAT_MIN_V           3.0f
#define BAT_MAX_V           4.2f

// NTP servers (default UTC+8 Hong Kong / Taiwan)
#define NTP_SERVER_1        "pool.ntp.org"
#define NTP_SERVER_2        "time.google.com"
#define NTP_SERVER_3        "stdtime.gov.hk"
#define VALID_EPOCH_MIN     1700000000L

// ========================= Display Geometry =========================
#define LCD_WIDTH     320
#define LCD_HEIGHT    170
#define LCD_X_OFFSET  0
#define LCD_Y_OFFSET  35

// ========================= Theme Palette (RGB565) =========================
#define UI_BG         0x0000
#define UI_PANEL      0x10A3
#define UI_PANEL_SEL  0x1946
#define UI_BORDER     0x29A7
#define UI_TRACK      0x18C3

#define UI_TEXT       0xFFFF
#define UI_TEXT_DIM   0xAD55
#define UI_TEXT_MUTE  0x6B4D

#define UI_CYAN       0x06FF
#define UI_BLUE       0x44BF
#define UI_GREEN      0x2F4B
#define UI_AMBER      0xFDE0
#define UI_RED        0xF986
#define UI_PURPLE     0xB39F
#define UI_ORANGE     0xFBA0
#define UI_TEAL       0x0758  // Remote Control Guide (Menu-only)

// ========================= Language Definitions =========================
enum LangID : uint8_t {
  LANG_EN = 0,
  LANG_ZH_TW = 1,
  LANG_COUNT
};
LangID currentLang = LANG_EN;

struct LangStrings {
  // Top bar titles (6)
  const char* tOverview;
  const char* tMenu;
  const char* tSystem;
  const char* tTracker;
  const char* tBattery;
  const char* tWifi;

  // Footer hints: left (4) & right (6)
  const char* fOverviewL;
  const char* fMenuL;
  const char* fNavL;
  const char* fMenuOnlyL;
  const char* fMenuR;
  const char* fOvR;
  const char* fSysR;
  const char* fTrkR;
  const char* fBatR;
  const char* fWifiR;

  // Overview labels (5)
  const char* lblTemp;
  const char* lblHeap;
  const char* lblBat;
  const char* lblCpuTrace;
  const char* overviewTraceRightFmt;

  // Menu items (13)
  const char* mOverviewTitle;  const char* mOverviewDesc;
  const char* mSysTitle;       const char* mSysDesc;
  const char* mTrkTitle;       const char* mTrkDesc;
  const char* mBatTitle;       const char* mBatDesc;
  const char* mWifiTitle;      const char* mWifiDesc;
  const char* mLangTitle;      const char* mLangDesc;
  const char* langBadge;

  // System summary (1)
  const char* sysSummaryFmt;

  // Tracker page (22)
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

  // Battery page (11)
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

  // Wi-Fi page (11)
  const char* wifiStatus;
  const char* wifiSsid;
  const char* wifiIp;
  const char* wifiRssi;
  const char* wifiWeb;
  const char* wifiConnected;
  const char* wifiDisconnected;
  const char* wifiPortalHint;
  const char* sigGood;
  const char* sigFair;
  const char* sigWeak;

  // Status overlays (10)
  const char* bootTitle;
  const char* bootLine1;
  const char* bootLine2;
  const char* portalTitle;
  const char* portalLine1;
  const char* portalLine2;
  const char* sleepTitle;
  const char* sleepLineWake;
  const char* sleepLineLight;
  const char* sleepLineDeep;

  // Toasts (6)
  const char* toastBlFmt;
  const char* toastSavedFmt;
  const char* toastWifiRetry;
  const char* toastNtpSync;
  const char* toastNtpOk;
  const char* toastSleep;

  // Remote Control Guide (Menu-only, 25)
  const char* tRemote;
  const char* fRemoteL;
  const char* fRemoteR;
  const char* mRemoteTitle;
  const char* mRemoteDesc;
  const char* rmtTab1Title;
  const char* rmtTab2Title;
  const char* rmtTab2Badge;
  const char* rmtLinkOn;
  const char* rmtLinkOff;
  const char* rmtUrlLabel;
  const char* rmtApLabel;
  const char* rmtStep1On;
  const char* rmtStep2On;
  const char* rmtStep3On;
  const char* rmtStep1Off;
  const char* rmtStep2Off;
  const char* rmtStep3Off;
  const char* rmtNote1;
  const char* rmtUse1;
  const char* rmtUse2;
  const char* rmtUse3;
  const char* rmtUse4;
  const char* rmtUse5;
  const char* rmtUse6;
};

const LangStrings STR[LANG_COUNT] = {
  // -------- English --------
  {
    "OVERVIEW", "MENU", "SYSTEM", "TRACKER", "BATTERY", "WI-FI",
    "A:NEXT B:MENU", "A:NEXT B:OK", "A:NEXT B:MENU", "B:MENU",
    "HOLD A:BL B:SLP", "HOLD A:BL", "1s HOLD A:BL", "HOLD A:SAVE", "ADC HOLD A:BL", "HOLD A:RETRY",
    "TEMP", "HEAP", "BAT", "CPU TRACE", "UP %s  BL:%u%%",
    "OVERVIEW", "CPU trace & live stats",
    "SYSTEM",   "CPU, temp, heap & PSRAM",
    "TRACKER",  "Link, cache & IO monitor",
    "BATTERY",  "Voltage, ADC & charge",
    "WI-FI",    "SSID, IP, RSSI & web",
    "LANG",     "English / 繁體中文", "EN",
    "UP %s  BAT %.2fV (%d%%)  BL:%u",
    "LINK STATUS", "LITTLEFS CACHE", "INPUTS & DISPLAY",
    "ONLINE", "OFFLINE", "Offline fallback", "RSSI: %d dBm",
    "UNMOUNTED", "SAVED", "LOADED", "EMPTY",
    "%lus ago #%lu", "Restored on boot", "Awaiting write",
    "A (IO14): LOW", "A (IO14): HIGH",
    "B (IO0):  LOW", "B (IO0):  HIGH",
    "BL:%u/255 P%u  MODE:%s", "NIGHT", "DIM", "ACTIVE",
    "PIN: GPIO1", "DIV: %.2fx",
    "VOLTAGE", "CHARGE", "RANGE", "STATE", "RAW ADC",
    "USB/HIGH", "GOOD", "LOW", "CRITICAL",
    "STATUS", "SSID", "IP", "RSSI", "WEB",
    "CONNECTED", "DISCONNECTED",
    "Hold A+B (2s) -> Setup AP",
    "GOOD", "FAIR", "WEAK",
    "STARTING", "Connecting to saved Wi-Fi...", "AP fallback: T-Display-S3-Setup",
    "WI-FI PORTAL", "AP: T-Display-S3-Setup", "IP: 192.168.4.1 (120s)",
    "SLEEP MODE", "Press A (IO14) to wake", "Light sleep...", "Deep sleep...",
    "BL P%u (%u%%)", "SAVED #%lu", "WIFI RETRY", "NTP SYNC...", "NTP SYNCED", "SLEEP",
    "REMOTE", "A:TAB B:MENU", "HOLD A:BL",
    "REMOTE", "Connect & web guide",
    "HOW TO CONNECT", "HOW TO USE", "LAN ONLY",
    "ONLINE Port 80", "OFFLINE AP Setup",
    "URL", "AP",
    "1. Join Wi-Fi: %s",
    "2. Open: http://%s",
    "3. Offline? Hold A+B 2s (AP)",
    "1. Hold A+B (2s) -> Setup AP",
    "2. Join AP: T-Display-S3-Setup",
    "3. Open 192.168.4.1 -> Wi-Fi",
    "A: Controls tab  B: Menu",
    "Live: CPU, temp, heap, PSRAM, bat",
    "Light: P1-P4 slider & sleep mode",
    "Run: Save cache, NTP, reconnect",
    "Cfg: Lang, TZ offset, cache sec",
    "Night mode: web & buttons wake",
    "Light/Deep: press A (IO14) wake"
  },
  // -------- Traditional Chinese (100% covered by cjk_font12.h 110 glyphs) --------
  {
    "總覽", "選單", "系統監控", "追蹤器", "電池監控", "Wi-Fi 設定",
    "A:下頁 B:選單", "A:下項 B:選取", "A:下頁 B:選單", "B:選單",
    "長A:亮度 長B:待機", "長A:亮度", "1秒更新 長A:亮度", "長A:儲存", "ADC即時 長A:亮度", "長A:連線",
    "溫度", "記憶體", "電池", "CPU 曲線", "運行 %s 亮度:%u%%",
    "總覽",  "即時監控與 CPU 曲線",
    "系統",  "CPU 溫度 記憶體 PSRAM",
    "追蹤",  "連線 離線快取 按鍵監控",
    "電池",  "電壓 ADC 原始值 電量",
    "Wi-Fi", "SSID IP 訊號 網頁設定",
    "語言",  "繁體中文 / English", "繁中",
    "運行 %s 電池 %.2fV %d%% 亮度:%u",
    "連線狀態", "離線快取", "按鍵與背光",
    "已連線", "離線", "離線快取備援", "訊號: %d dBm",
    "未掛載", "已儲存", "已載入", "空白",
    "%lu 秒前 #%lu", "開機已還原", "等待寫入",
    "A鍵(14): 按下", "A鍵(14): 放開",
    "B鍵(0):  按下", "B鍵(0):  放開",
    "背光:%u/255 P%u 模式:%s", "夜間", "調暗", "正常",
    "腳位: GPIO1", "分壓: %.2fx",
    "電壓", "電量", "範圍", "狀態", "原始值",
    "USB/偏高", "良好", "偏低", "危急",
    "狀態", "網路", "IP", "訊號", "網頁",
    "已連線", "未連線",
    "長按 A+B 2秒開啟熱點",
    "良好", "普通", "偏弱",
    "啟動中", "正在連線至已儲存 Wi-Fi...", "備用熱點: T-Display-S3-Setup",
    "Wi-Fi 門戶", "熱點: T-Display-S3-Setup", "IP: 192.168.4.1 (120秒)",
    "待機模式", "按 A 鍵開啟", "Light 待機中...", "Deep 待機中...",
    "亮度 P%u (%u%%)", "已儲存 #%lu", "Wi-Fi 連線中", "NTP 更新中", "NTP 已更新", "已待機",
    "網頁控", "A:下頁 B:選單", "長A:亮度",
    "網頁控", "連線與網頁控項",
    "連線設定", "網頁控項", "LAN",
    "已連線 Port 80", "離線 熱點備援",
    "網頁", "熱點",
    "1. 連至 Wi-Fi: %s",
    "2. 開啟: http://%s",
    "3. 未連線: 長按 A+B 2秒",
    "1. 長按 A+B 2秒開啟門戶",
    "2. 連熱點: T-Display-S3-Setup",
    "3. 開 192.168.4.1 設定 Wi-Fi",
    "A鍵: 控項頁  B鍵: 選單",
    "狀態: 監控 CPU 溫 記憶體 電池",
    "亮度: 調光 P1-P4 / 待機模式",
    "儲存: 快取 / NTP 更新 / 連線",
    "設定: 語言 / NTP TZ / 快取秒",
    "夜間待機: 網頁與按鍵開啟",
    "Light/Deep 待機: 按 A鍵 開啟"
  }
};

// ========================= Views & Menu =========================
enum ViewID : uint8_t {
  VIEW_OVERVIEW = 0,               // Quick Cycle 1/3 (Dashboard)
  VIEW_BATTERY,                    // Quick Cycle 2/3
  VIEW_WIFI,                       // Quick Cycle 3/3
  VIEW_CYCLE_COUNT,                // = 3, A-key infinite cycle limit
  VIEW_MENU = VIEW_CYCLE_COUNT,    // Default Menu hub (cursor shows 1/7..7/7)
  VIEW_SYSTEM,                     // Menu-only (1/1)
  VIEW_TRACKER,                    // Menu-only (1/1)
  VIEW_REMOTE                      // Menu-only (2 tabs: 1/2 <-> 2/2)
};
ViewID currentView = VIEW_MENU;

enum MenuIndex : uint8_t {
  // Quick-Cycle pages grouped at the top
  MENU_IDX_OVERVIEW = 0,
  MENU_IDX_BATTERY,
  MENU_IDX_WIFI,
  // Menu-only pages below divider
  MENU_IDX_SYSTEM,
  MENU_IDX_TRACKER,
  MENU_IDX_REMOTE,
  // Global toggle
  MENU_IDX_LANG,
  MENU_ITEM_COUNT                  // = 7
};

const uint8_t MENU_VISIBLE_ROWS = 6;
uint8_t menuSelected = 0;
uint8_t prevMenuSelected = 0;
uint8_t menuScrollTop = 0;
uint8_t prevMenuScrollTop = 0;
uint8_t remoteTab = 0;           // 0 = Connect (1/2), 1 = How to use (2/2)

enum SleepMode : uint8_t {
  SLEEP_NIGHT = 0,   // Backlight off, MCU & Wi-Fi remain active
  SLEEP_LIGHT = 1,   // Light Sleep, resumes execution on wake
  SLEEP_DEEP  = 2    // Deep Sleep, reboots setup() & restores LittleFS cache
};

// ========================= User Config (/config.json) =========================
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

AppConfig cfg = {
  3,
  {64, 140, 200, 255},
  45,
  15,
  0,
  SLEEP_NIGHT,
  480,
  60
};

// ========================= Runtime State =========================
bool rawLastA = HIGH, rawLastB = HIGH;
bool btnStateA = HIGH, btnStateB = HIGH;
uint32_t lastDebounceA = 0, lastDebounceB = 0;
const uint32_t DEBOUNCE_MS = 10;
const uint32_t LONG_A_MS = 700;
const uint32_t LONG_B_SLEEP_MS = 1000;
uint32_t pressStartA = 0, pressStartB = 0;
bool longFiredA = false, longFiredB = false;
bool abComboActive = false, abComboTriggered = false;
bool ignoreReleaseA = false, ignoreReleaseB = false;
uint32_t abComboStart = 0;

uint8_t backlightLevel = 255;
bool nightOff = false;
uint32_t lastActivityTime = 0;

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
uint32_t cacheSaveCount = 0;
time_t cacheSaveEpoch = 0;

bool prevWifiConnected = false;
bool ntpRequested = false;
bool ntpSynced = false;
time_t lastNtpSyncEpoch = 0;

WiFiManager wifiManager;
WebServer webServer(80);
bool webServerRunning = false;

bool wifiPortalRequested = false;
bool wifiReconnectRequested = false;
bool sleepRequested = false;
uint32_t deferredActionMs = 0;

bool needsFullRedraw = true;
bool lastTopBarWifi = false;
int lastTopBarBatPct = -1;
int lastTopBarClockSec = -2;
int lastTopBarMenuSel = -1;

char toastBuf[48] = {0};
uint16_t toastColor = UI_GREEN;
uint32_t toastUntilMs = 0;
bool toastActive = false;

// ========================= 5x7 ASCII Font (0x20-0x7E) =========================
const uint8_t font5x7[95][7] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x04,0x04,0x04,0x04,0x04,0x00,0x04},
  {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, {0x0A,0x1F,0x0A,0x1F,0x0A,0x1F,0x0A},
  {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, {0x11,0x0B,0x16,0x0C,0x17,0x11,0x11},
  {0x0E,0x11,0x13,0x1A,0x1C,0x11,0x0E}, {0x04,0x04,0x08,0x00,0x00,0x00,0x00},
  {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, {0x08,0x04,0x02,0x02,0x02,0x04,0x08},
  {0x04,0x0A,0x11,0x1F,0x11,0x0A,0x04}, {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
  {0x00,0x00,0x00,0x04,0x04,0x08,0x00}, {0x00,0x00,0x00,0x1F,0x00,0x00,0x00},
  {0x00,0x00,0x00,0x04,0x04,0x00,0x00}, {0x01,0x02,0x04,0x08,0x10,0x20,0x00},
  {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
  {0x1F,0x01,0x01,0x0F,0x10,0x10,0x1F}, {0x1F,0x01,0x01,0x0F,0x01,0x01,0x1F},
  {0x11,0x11,0x11,0x1F,0x01,0x01,0x01}, {0x1F,0x10,0x10,0x1F,0x01,0x01,0x1F},
  {0x1F,0x10,0x10,0x1F,0x11,0x11,0x1F}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
  {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x1F,0x11,0x11,0x1F,0x01,0x01,0x1F},
  {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, {0x00,0x04,0x04,0x00,0x04,0x04,0x08},
  {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00},
  {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, {0x1F,0x01,0x02,0x04,0x08,0x00,0x08},
  {0x0E,0x11,0x17,0x15,0x15,0x13,0x0E}, {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},
  {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
  {0x1F,0x11,0x11,0x11,0x11,0x11,0x1F}, {0x1F,0x10,0x10,0x1F,0x10,0x10,0x1F},
  {0x1F,0x10,0x10,0x1F,0x10,0x10,0x10}, {0x0E,0x11,0x10,0x17,0x11,0x11,0x0E},
  {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F},
  {0x01,0x01,0x01,0x01,0x11,0x11,0x0E}, {0x11,0x12,0x14,0x18,0x14,0x12,0x11},
  {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},
  {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
  {0x1F,0x11,0x11,0x1F,0x10,0x10,0x10}, {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},
  {0x1F,0x11,0x11,0x1F,0x14,0x12,0x11}, {0x1F,0x10,0x10,0x0F,0x01,0x01,0x1F},
  {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
  {0x11,0x11,0x11,0x11,0x0A,0x0A,0x04}, {0x11,0x11,0x11,0x15,0x15,0x1B,0x11},
  {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},
  {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},
  {0x10,0x08,0x04,0x02,0x01,0x00,0x00}, {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E},
  {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x1F},
  {0x04,0x02,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F},
  {0x10,0x10,0x16,0x19,0x11,0x11,0x1F}, {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E},
  {0x01,0x01,0x0F,0x11,0x11,0x11,0x0E}, {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E},
  {0x04,0x08,0x1F,0x08,0x08,0x08,0x08}, {0x00,0x00,0x0E,0x11,0x1F,0x01,0x0E},
  {0x10,0x10,0x16,0x19,0x11,0x11,0x11}, {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E},
  {0x01,0x00,0x03,0x01,0x01,0x11,0x0E}, {0x10,0x10,0x12,0x14,0x18,0x14,0x11},
  {0x04,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x00,0x00,0x1A,0x15,0x15,0x15,0x15},
  {0x00,0x00,0x16,0x19,0x11,0x11,0x11}, {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E},
  {0x00,0x00,0x1F,0x11,0x11,0x1F,0x10}, {0x00,0x00,0x0F,0x11,0x11,0x0F,0x01},
  {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E},
  {0x08,0x08,0x1F,0x08,0x08,0x09,0x06}, {0x00,0x00,0x11,0x11,0x11,0x11,0x0E},
  {0x00,0x00,0x11,0x11,0x0A,0x0A,0x04}, {0x00,0x00,0x11,0x15,0x15,0x1B,0x11},
  {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E},
  {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, {0x02,0x04,0x04,0x08,0x04,0x04,0x02},
  {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, {0x08,0x04,0x04,0x02,0x04,0x04,0x08},
  {0x00,0x08,0x15,0x02,0x00,0x00,0x00}
};

// ========================= Web Control Panel (PROGMEM, Zero CDN) =========================
static const char WEB_INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>T-Display-S3 Control</title>
<style>
  :root{--bg:#0b0f14;--card:#131922;--bd:#232d3b;--tx:#e8eef7;--dim:#8e9db2;--cy:#00c8ff;--gr:#2ee88a;--am:#ffbe0b;--rd:#ff5c5c;--pu:#b388ff;--or:#ff9e43;--bl:#4d94ff;--tl:#00d4b8}
  *{box-sizing:border-box;margin:0;padding:0}
  body{background:var(--bg);color:var(--tx);font-family:system-ui,-apple-system,sans-serif;padding:12px;max-width:760px;margin:auto;font-size:14px}
  header{display:flex;justify-content:space-between;align-items:center;padding:8px 4px 12px;border-bottom:1px solid var(--bd);margin-bottom:12px;flex-wrap:wrap;gap:6px}
  h1{font-size:17px;letter-spacing:.4px}
  .meta{color:var(--dim);font-size:12px}
  .dot{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:5px;background:var(--rd)}
  .dot.on{background:var(--gr)}
  .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:8px;margin-bottom:10px}
  .card{background:var(--card);border:1px solid var(--bd);border-radius:8px;padding:10px 12px}
  .lbl{font-size:11px;color:var(--dim);text-transform:uppercase;letter-spacing:.5px}
  .val{font-size:20px;font-weight:700;margin-top:2px}
  .sub{font-size:11px;color:var(--dim);margin-top:2px}
  .bar{height:5px;background:#1e2631;border-radius:3px;overflow:hidden;margin-top:6px}
  .bar>i{display:block;height:100%;width:0%}
  .chart{display:flex;align-items:flex-end;gap:2px;height:62px;padding-top:8px;border-bottom:1px solid var(--bd)}
  .chart b{flex:1;background:var(--cy);min-height:1px;border-radius:1px 1px 0 0}
  .row{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px;align-items:center}
  button{background:#1d2633;color:var(--tx);border:1px solid var(--bd);border-radius:6px;padding:7px 11px;cursor:pointer;font-size:12px}
  button:hover{border-color:var(--cy)}
  button.act{background:var(--bl);border-color:var(--bl);color:#fff}
  button.warn{border-color:var(--rd);color:#ffb0b0}
  label{display:flex;flex-direction:column;font-size:11px;color:var(--dim);gap:3px;min-width:110px;flex:1}
  input,select{background:#0e131b;color:var(--tx);border:1px solid var(--bd);border-radius:5px;padding:6px;font-size:13px}
  input[type=range]{padding:0;width:100%}
  .msg{font-size:12px;color:var(--gr);min-height:16px;margin-top:6px}
  .hint{font-size:11px;color:var(--dim);margin-top:8px;line-height:1.45}
</style>
</head>
<body>
<header>
  <div><h1><span id="wDot" class="dot"></span>T-Display-S3</h1><div class="meta" id="netInfo">Loading...</div></div>
  <div class="meta" style="text-align:right"><div id="ntpTime" style="font-size:16px;color:var(--cy);font-weight:600">--:--:--</div><div id="upTime">UP --:--:--</div></div>
</header>

<div class="grid">
  <div class="card"><div class="lbl">CPU</div><div class="val" id="vCpu">--%</div><div class="bar"><i id="bCpu" style="background:var(--cy)"></i></div></div>
  <div class="card"><div class="lbl">Temp</div><div class="val" id="vTemp">--°C</div><div class="bar"><i id="bTemp" style="background:var(--am)"></i></div></div>
  <div class="card"><div class="lbl">Heap</div><div class="val" id="vHeap">--K</div><div class="sub" id="sHeap"></div><div class="bar"><i id="bHeap" style="background:var(--pu)"></i></div></div>
  <div class="card"><div class="lbl">PSRAM</div><div class="val" id="vPs">--K</div><div class="sub" id="sPs"></div><div class="bar"><i id="bPs" style="background:var(--or)"></i></div></div>
  <div class="card"><div class="lbl">Battery</div><div class="val" id="vBat">--V</div><div class="sub" id="sBat"></div><div class="bar"><i id="bBat" style="background:var(--gr)"></i></div></div>
  <div class="card"><div class="lbl">Cache</div><div class="val" id="vCache">--</div><div class="sub" id="sCache"></div></div>
</div>

<div class="card" style="margin-bottom:10px">
  <div class="lbl">CPU Trace (48 samples)</div>
  <div class="chart" id="chart"></div>
</div>

<div class="card" style="margin-bottom:10px">
  <div class="lbl">Quick Actions</div>
  <div class="row">
    <button onclick="act('save')">Save Cache</button>
    <button onclick="act('ntp')">Sync NTP</button>
    <button onclick="act('reconnect')">Reconnect Wi-Fi</button>
    <button onclick="act('lang')">Toggle EN/繁中</button>
    <button onclick="act('wake')">Wake Screen</button>
    <button onclick="act('sleep')">Sleep Now</button>
    <button class="warn" onclick="if(confirm('Open Wi-Fi Setup AP (web panel stops temporarily)?'))act('portal')">Wi-Fi Portal</button>
  </div>
  <div class="lbl" style="margin-top:12px">Active Brightness: <span id="blVal">--</span>/255</div>
  <div class="row">
    <button id="p0" onclick="setPreset(0)">P1</button>
    <button id="p1" onclick="setPreset(1)">P2</button>
    <button id="p2" onclick="setPreset(2)">P3</button>
    <button id="p3" onclick="setPreset(3)">P4</button>
    <input id="blSlider" type="range" min="15" max="255" style="flex:1;min-width:140px"
      onpointerdown="blDrag=true" onpointerup="blDrag=false" onpointercancel="blDrag=false"
      oninput="slideBl(this.value,0)" onchange="blDrag=false;slideBl(this.value,1)">
  </div>
  <div class="msg" id="msg"></div>
</div>

<div class="card">
  <div class="lbl">Power, Brightness &amp; Time Config (/config.json)</div>
  <form onsubmit="saveCfg(event)">
    <div class="row">
      <label>P1 (15-255)<input id="cp0" type="number" min="15" max="255" required></label>
      <label>P2 (15-255)<input id="cp1" type="number" min="15" max="255" required></label>
      <label>P3 (15-255)<input id="cp2" type="number" min="15" max="255" required></label>
      <label>P4 (15-255)<input id="cp3" type="number" min="15" max="255" required></label>
    </div>
    <div class="row">
      <label>Dim Level (0-255)<input id="cDim" type="number" min="0" max="255" required></label>
      <label>Dim Delay (s,0=off)<input id="cDimS" type="number" min="0" max="3600" required></label>
      <label>Sleep Delay (s,0=off)<input id="cSlpS" type="number" min="0" max="86400" required></label>
      <label>Sleep Mode
        <select id="cMode">
          <option value="0">0: Night (Screen Off)</option>
          <option value="1">1: Light Sleep</option>
          <option value="2">2: Deep Sleep</option>
        </select>
      </label>
    </div>
    <div class="row">
      <label>TZ Offset (min, HKT=480)<input id="cTz" type="number" min="-720" max="840" required></label>
      <label>Cache Interval (s)<input id="cInt" type="number" min="30" max="600" required></label>
      <button type="submit" class="act" style="align-self:flex-end">Save Config</button>
    </div>
  </form>
  <div class="hint">Device UI: Quick cycle (A) = Overview (1/3) &rarr; Battery (2/3) &rarr; Wi-Fi (3/3). B always returns to Menu. System, Tracker &amp; Remote open from Menu only.</div>
</div>

<script>
const $=id=>document.getElementById(id);
let blDrag=false,blTmr=null;
function say(t,ok=true){$('msg').style.color=ok?'var(--gr)':'var(--am)';$('msg').textContent=t;}
async function act(cmd,extra=''){
  try{
    const r=await fetch('/api/action?cmd='+cmd+extra,{method:'POST'});
    if(!r.ok) throw new Error();
    const j=await r.json();
    say(j.msg||('OK: '+cmd),j.ok);
    if(cmd!=='portal'&&cmd!=='sleep') setTimeout(loadStatus,350);
  }catch(e){say('Request failed',false);}
}
function setPreset(i){act('bl','&preset='+i);}
function slideBl(v,sv){
  $('blVal').textContent=v;
  clearTimeout(blTmr);
  const send=()=>fetch('/api/action?cmd=bl&level='+encodeURIComponent(v)+'&save='+sv,{method:'POST'})
    .then(r=>r.json()).then(j=>{if(sv&&j.ok)say('Saved active preset: '+j.bl+'/255',true);})
    .catch(()=>say('Brightness update failed',false));
  if(sv) send(); else blTmr=setTimeout(send,80);
}
async function loadCfg(){
  try{
    const r=await fetch('/api/config');
    if(!r.ok) throw new Error();
    const c=await r.json();
    for(let i=0;i<4;i++)$('cp'+i).value=c.presets[i];
    $('cDim').value=c.dim;$('cDimS').value=c.dim_sec;$('cSlpS').value=c.sleep_sec;
    $('cMode').value=c.sleep_mode;$('cTz').value=c.tz_min;$('cInt').value=c.cache_sec;
  }catch(e){say('Config load failed',false);}
}
async function saveCfg(e){
  e.preventDefault();
  try{
    const p=new URLSearchParams({
      p0:$('cp0').value,p1:$('cp1').value,p2:$('cp2').value,p3:$('cp3').value,
      dim:$('cDim').value,dim_sec:$('cDimS').value,sleep_sec:$('cSlpS').value,
      sleep_mode:$('cMode').value,tz_min:$('cTz').value,cache_sec:$('cInt').value
    });
    const r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:p});
    if(!r.ok) throw new Error();
    const j=await r.json();
    say(j.ok?'Config saved to /config.json':'Save failed',j.ok);
    if(j.ok) loadCfg();
    loadStatus();
  }catch(e){say('Config save failed',false);}
}
async function loadStatus(){
  try{
    const r=await fetch('/api/status');
    if(!r.ok) return;
    const s=await r.json();
    $('wDot').className='dot'+(s.wifi?' on':'');
    $('netInfo').textContent=(s.wifi?s.ssid+' · '+s.ip+' · '+s.rssi+' dBm':'Offline')+' · '+s.lang;
    $('ntpTime').textContent=s.time_str||'--:--:--';
    $('upTime').textContent='UP '+s.uptime;
    $('vCpu').textContent=s.cpu.toFixed(1)+'%';
    $('bCpu').style.width=Math.min(100,s.cpu)+'%';
    $('bCpu').style.background=s.cpu>=80?'var(--rd)':s.cpu>=50?'var(--am)':'var(--cy)';
    $('vTemp').textContent=s.temp.toFixed(1)+'°C';
    $('bTemp').style.width=Math.max(0,Math.min(100,(s.temp-10)/70*100))+'%';
    $('vHeap').textContent=Math.round(s.heap_free/1024)+'K';
    $('sHeap').textContent='of '+Math.round(s.heap_total/1024)+'K';
    $('bHeap').style.width=(s.heap_total?((1-s.heap_free/s.heap_total)*100):0)+'%';
    $('vPs').textContent=s.psram_total?Math.round(s.psram_free/1024)+'K':'N/A';
    $('sPs').textContent=s.psram_total?'of '+Math.round(s.psram_total/1024)+'K':'';
    $('bPs').style.width=(s.psram_total?((1-s.psram_free/s.psram_total)*100):0)+'%';
    $('vBat').textContent=s.bat_v.toFixed(2)+'V';
    $('sBat').textContent=s.bat_pct+'% · ADC '+s.bat_raw;
    $('bBat').style.width=s.bat_pct+'%';
    $('bBat').style.background=s.bat_pct<20?'var(--rd)':s.bat_pct<45?'var(--am)':'var(--gr)';
    $('vCache').textContent=s.fs?('#'+s.cache_saves):'ERR';
    $('sCache').textContent=s.cache_ts_str||'--';
    if(!blDrag){
      $('blVal').textContent=s.bl;
      $('blSlider').value=s.bl_target;
    }
    for(let i=0;i<4;i++)$('p'+i).className=(i===s.bl_preset)?'act':'';
    const ch=$('chart');
    ch.innerHTML=s.hist.map(v=>`<b style="height:${Math.max(2,v)}%;background:${v>=80?'var(--rd)':v>=50?'var(--am)':'var(--cy)'}"></b>`).join('');
  }catch(e){}
}
loadCfg();loadStatus();setInterval(loadStatus,2000);
</script>
</body>
</html>
)rawliteral";

// ========================= Fast LCD 8080 Parallel Driver =========================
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
  lcdDcLow(); lcdCsLow(); lcdWriteByteFast(cmd); lcdCsHigh();
}
void lcdWriteData(uint8_t data) {
  lcdDcHigh(); lcdCsLow(); lcdWriteByteFast(data); lcdCsHigh();
}
void lcdWriteData16(uint16_t data) {
  lcdDcHigh(); lcdCsLow(); lcdWriteColorFast(data); lcdCsHigh();
}

void lcdSetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  lcdWriteCommand(0x2A); lcdWriteData16(x0 + LCD_X_OFFSET); lcdWriteData16(x1 + LCD_X_OFFSET);
  lcdWriteCommand(0x2B); lcdWriteData16(y0 + LCD_Y_OFFSET); lcdWriteData16(y1 + LCD_Y_OFFSET);
  lcdWriteCommand(0x2C);
}

void lcdReset() {
  digitalWrite(LCD_RES, HIGH); delay(10);
  digitalWrite(LCD_RES, LOW);  delay(10);
  digitalWrite(LCD_RES, HIGH); delay(120);
}

void lcdInit() {
  lcdInitDataLut();
  pinMode(LCD_POWER, OUTPUT); digitalWrite(LCD_POWER, HIGH); delay(10);
  pinMode(LCD_BL, OUTPUT); analogWrite(LCD_BL, backlightLevel);

  pinMode(LCD_CS, OUTPUT); pinMode(LCD_DC, OUTPUT); pinMode(LCD_WR, OUTPUT);
  pinMode(LCD_RD, OUTPUT); pinMode(LCD_RES, OUTPUT);
  pinMode(LCD_D0, OUTPUT); pinMode(LCD_D1, OUTPUT); pinMode(LCD_D2, OUTPUT); pinMode(LCD_D3, OUTPUT);
  pinMode(LCD_D4, OUTPUT); pinMode(LCD_D5, OUTPUT); pinMode(LCD_D6, OUTPUT); pinMode(LCD_D7, OUTPUT);

  digitalWrite(LCD_CS, HIGH); digitalWrite(LCD_WR, HIGH); digitalWrite(LCD_RD, HIGH);
  lcdReset();

  lcdWriteCommand(0x36); lcdWriteData(0x60);
  lcdWriteCommand(0x3A); lcdWriteData(0x05);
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
  lcdWriteCommand(0x21);
  lcdWriteCommand(0x11); delay(120);
  lcdWriteCommand(0x29); delay(80);
}

void lcdFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (x >= LCD_WIDTH || y >= LCD_HEIGHT || w == 0 || h == 0) return;
  if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
  if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;

  lcdSetAddressWindow(x, y, x + w - 1, y + h - 1);
  lcdDcHigh(); lcdCsLow();
  uint32_t total = (uint32_t)w * h;
  uint8_t hi = (uint8_t)(color >> 8);
  uint8_t lo = (uint8_t)(color & 0xFF);
  if (hi == lo) {
    REG_WRITE(GPIO_OUT1_W1TC_REG, LCD_DATA_MASK1);
    REG_WRITE(GPIO_OUT1_W1TS_REG, lcdDataLut[hi]);
    uint32_t writes = total * 2UL;
    for (uint32_t i = 0; i < writes; i++) lcdWrStrobe();
  } else {
    for (uint32_t i = 0; i < total; i++) { lcdWriteByteFast(hi); lcdWriteByteFast(lo); }
  }
  lcdCsHigh();
}

void lcdFillScreen(uint16_t color) { lcdFillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, color); }

// ========================= UTF-8 & Bilingual Text Rendering =========================
uint32_t nextUtf8Codepoint(const char** p) {
  const uint8_t* s = (const uint8_t*)(*p);
  if (*s == 0) return 0;
  if (*s < 0x80) { (*p)++; return *s; }
  else if ((*s & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
    uint32_t cp = ((uint32_t)(*s & 0x1F) << 6) | (s[1] & 0x3F); (*p) += 2; return cp;
  } else if ((*s & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
    uint32_t cp = ((uint32_t)(*s & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F); (*p) += 3; return cp;
  } else if ((*s & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
    uint32_t cp = ((uint32_t)(*s & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
                  ((uint32_t)(s[2] & 0x3F) << 6)  | (s[3] & 0x3F); (*p) += 4; return cp;
  }
  (*p)++; return '?';
}

#if HAS_CJK_FONT
const CjkGlyph12* findCjkGlyph(uint32_t cp) {
  int lo = 0, hi = (int)cjkGlyphCount12 - 1;
  while (lo <= hi) {
    int mid = lo + (hi - lo) / 2;
    uint32_t mcp = cjkGlyphs12[mid].codepoint;
    if (mcp == cp) return &cjkGlyphs12[mid];
    if (mcp < cp) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}
#endif

void drawAsciiChar(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg) {
  if (c < 0x20 || c > 0x7E) c = '?';
  if (x + 6 > LCD_WIDTH || y + 7 > LCD_HEIGHT) return;
  const uint8_t* glyph = font5x7[c - 0x20];
  lcdSetAddressWindow(x, y, x + 5, y + 6);
  lcdDcHigh(); lcdCsLow();
  for (uint8_t row = 0; row < 7; row++) {
    uint8_t bits = glyph[row];
    for (uint8_t col = 0; col < 5; col++) lcdWriteColorFast((bits & (1 << (4 - col))) ? fg : bg);
    lcdWriteColorFast(bg);
  }
  lcdCsHigh();
}

void drawAscii(uint16_t x, uint16_t y, const char* text, uint16_t fg, uint16_t bg) {
  uint16_t cx = x;
  while (*text && cx + 6 <= LCD_WIDTH) { drawAsciiChar(cx, y, *text, fg, bg); cx += 6; text++; }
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

uint16_t measureTextPx(const char* text) {
  uint16_t w = 0;
  const char* p = text;
  while (uint32_t cp = nextUtf8Codepoint(&p)) w += (cp < 0x80) ? 6 : 13;
  return w;
}

uint8_t drawUtf8GlyphCell(uint16_t x, uint16_t y, uint32_t cp, uint16_t fg, uint16_t bg) {
  if (cp < 0x80) {
    if (x + 6 > LCD_WIDTH || y + 12 > LCD_HEIGHT) return 6;
    char c = (cp >= 0x20 && cp <= 0x7E) ? (char)cp : '?';
    const uint8_t* glyph = font5x7[c - 0x20];
    lcdSetAddressWindow(x, y, x + 5, y + 11);
    lcdDcHigh(); lcdCsLow();
    for (uint8_t row = 0; row < 12; row++) {
      if (row < 2 || row >= 9) { for (uint8_t col = 0; col < 6; col++) lcdWriteColorFast(bg); }
      else {
        uint8_t bits = glyph[row - 2];
        for (uint8_t col = 0; col < 5; col++) lcdWriteColorFast((bits & (1 << (4 - col))) ? fg : bg);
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
  lcdDcHigh(); lcdCsLow();
  for (uint8_t row = 0; row < 12; row++) {
    uint16_t bits = g ? g->rows[row] : ((row == 1 || row == 10) ? 0x7FE0 : ((row > 1 && row < 10) ? 0x4020 : 0x0000));
    for (uint8_t col = 0; col < 12; col++) lcdWriteColorFast((bits & (1U << (15 - col))) ? fg : bg);
    lcdWriteColorFast(bg);
  }
  lcdCsHigh();
#else
  lcdSetAddressWindow(x, y, x + 12, y + 11);
  lcdDcHigh(); lcdCsLow();
  for (uint8_t row = 0; row < 12; row++) {
    uint16_t bits = (row == 1 || row == 10) ? 0x7FE0 : ((row > 1 && row < 10) ? 0x4020 : 0x0000);
    for (uint8_t col = 0; col < 12; col++) lcdWriteColorFast((bits & (1U << (15 - col))) ? fg : bg);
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
  uint16_t cx = x, maxX = min((int)(x + widthPx), LCD_WIDTH);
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
  if (tw > widthPx) { drawTextWidth(fieldX, y, text, widthPx, fg, bg); return; }
  uint16_t padW = widthPx - tw;
  if (padW > 0) lcdFillRect(fieldX, y, padW, 12, bg);
  drawText(fieldX + padW, y, text, fg, bg);
}

// ========================= Helpers (Time, Brightness, JSON) =========================
uint8_t currentActiveBrightness() {
  uint8_t idx = cfg.blActivePreset % 4;
  return constrain(cfg.blPresets[idx], 15, 255);
}

bool isBacklightDimmed(uint32_t now) {
  return (!nightOff && cfg.dimSec > 0 && (now - lastActivityTime) >= (uint32_t)cfg.dimSec * 1000UL);
}

void formatUptime(char* out, size_t size) {
  uint32_t s = millis() / 1000UL;
  snprintf(out, size, "%02lu:%02lu:%02lu",
           (unsigned long)(s / 3600UL),
           (unsigned long)((s % 3600UL) / 60UL),
           (unsigned long)(s % 60UL));
}

void formatEpochHms(time_t t, char* out, size_t size) {
  if (t < VALID_EPOCH_MIN) { snprintf(out, size, "--:--:--"); return; }
  struct tm ti;
  localtime_r(&t, &ti);
  snprintf(out, size, "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
}

void formatEpochFull(time_t t, char* out, size_t size) {
  if (t < VALID_EPOCH_MIN) { snprintf(out, size, "--"); return; }
  struct tm ti;
  localtime_r(&t, &ti);
  snprintf(out, size, "%04d-%02d-%02d %02d:%02d:%02d",
           ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
           ti.tm_hour, ti.tm_min, ti.tm_sec);
}

void jsonEscapeStr(const char* src, char* dst, size_t dstSize) {
  size_t j = 0;
  for (size_t i = 0; src[i] != '\0' && j + 2 < dstSize; i++) {
    char c = src[i];
    if (c == '"' || c == '\\') { dst[j++] = '\\'; dst[j++] = c; }
    else if ((uint8_t)c >= 0x20) { dst[j++] = c; }
  }
  dst[j] = '\0';
}

const char* jsonFindKeyValue(const char* json, const char* key) {
  char pat[40];
  snprintf(pat, sizeof(pat), "\"%s\":", key);
  const char* p = strstr(json, pat);
  if (!p) return nullptr;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  return p;
}

long jsonGetLong(const char* json, const char* key, long defVal) {
  const char* p = jsonFindKeyValue(json, key);
  if (!p) return defVal;
  return strtol(p, nullptr, 10);
}

unsigned long jsonGetULong(const char* json, const char* key, unsigned long defVal) {
  const char* p = jsonFindKeyValue(json, key);
  if (!p || *p == '-') return defVal;
  return strtoul(p, nullptr, 10);
}

float jsonGetFloat(const char* json, const char* key, float defVal) {
  const char* p = jsonFindKeyValue(json, key);
  if (!p) return defVal;
  return strtof(p, nullptr);
}

uint8_t jsonGetUIntArray(const char* json, const char* key, uint8_t* out, uint8_t maxLen) {
  const char* p = jsonFindKeyValue(json, key);
  if (!p || *p != '[') return 0;
  p++;
  uint8_t count = 0;
  while (*p && *p != ']' && count < maxLen) {
    while (*p == ' ' || *p == '\t' || *p == ',') p++;
    if (*p == ']' || *p == '\0') break;
    char* endPtr = nullptr;
    long v = strtol(p, &endPtr, 10);
    if (endPtr == p) break;
    out[count++] = (uint8_t)constrain(v, 0L, 255L);
    p = endPtr;
  }
  return count;
}

void drawCurrentFooter();
void stopWebServer();

void showToast(const char* msg, uint16_t color = UI_GREEN, uint32_t durMs = 1600) {
  snprintf(toastBuf, sizeof(toastBuf), "%s", msg);
  toastColor = color;
  toastUntilMs = millis() + durMs;
  toastActive = true;
  if (!nightOff) drawCurrentFooter();
}

// ========================= UI Primitives =========================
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
    default:                return VIEW_MENU;
  }
}

// ========================= Top Bar (18px, NTP Clock) & Footer (16px, Toast) =========================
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
    default: break;
  }
}

// ========================= Scrollable Menu Hub (3 Quick-Cycle + 3 Menu-Only + Lang) =========================
void updateMenuScroll() {
  if (menuSelected < menuScrollTop) {
    menuScrollTop = menuSelected;
  } else if (menuSelected >= menuScrollTop + MENU_VISIBLE_ROWS) {
    menuScrollTop = menuSelected - MENU_VISIBLE_ROWS + 1;
  }
}

uint16_t menuRowY(uint8_t idx, uint8_t slot) {
  uint16_t y = 22 + slot * 21;
  // Add a 2px breathing gap between Quick-Cycle trio (01..03) and Menu-only rows (04..07)
  if (idx >= MENU_IDX_SYSTEM && menuScrollTop <= MENU_IDX_WIFI) {
    y += 2;
  }
  return y;
}

void drawMenuGroupDivider() {
  if (menuScrollTop > MENU_IDX_WIFI) return;
  uint8_t splitSlot = (uint8_t)(MENU_IDX_SYSTEM - menuScrollTop);
  if (splitSlot == 0 || splitSlot >= MENU_VISIBLE_ROWS) return;
  uint16_t divY = (uint16_t)(22 + splitSlot * 21);
  lcdFillRect(16, divY, 288, 1, UI_BORDER);
}

void drawMenuScrollbar() {
  if (MENU_ITEM_COUNT <= MENU_VISIBLE_ROWS) return;
  const uint16_t trackX = 315, trackY = 22, trackW = 2, trackH = 126;
  lcdFillRect(trackX, trackY, trackW, trackH, UI_TRACK);

  uint16_t thumbH = (uint16_t)((uint32_t)trackH * MENU_VISIBLE_ROWS / MENU_ITEM_COUNT);
  if (thumbH < 16) thumbH = 16;
  uint8_t maxTop = MENU_ITEM_COUNT - MENU_VISIBLE_ROWS;
  uint16_t thumbY = trackY + (uint16_t)((uint32_t)(trackH - thumbH) * menuScrollTop / maxTop);
  lcdFillRect(trackX, thumbY, trackW, thumbH, UI_BLUE);
}

void drawMenuRow(uint8_t i, uint8_t slot) {
  if (slot >= MENU_VISIBLE_ROWS) return;
  const LangStrings* s = &STR[currentLang];
  uint16_t y = menuRowY(i, slot);
  bool sel = (i == menuSelected);
  uint16_t rowBg = sel ? UI_PANEL_SEL : UI_BG;
  uint16_t acc = menuAccent(i);

  lcdFillRect(8, y, 304, 19, rowBg);
  if (sel) {
    drawRectOutline(8, y, 304, 19, UI_BORDER);
    lcdFillRect(8, y, 3, 19, acc);
  }

  char idxBuf[4];
  snprintf(idxBuf, sizeof(idxBuf), "%02u", (unsigned)(i + 1));
  drawAscii(15, y + 5, idxBuf, sel ? acc : UI_TEXT_MUTE, rowBg);
  drawText(33, y + 3, menuTitle(s, i), sel ? UI_TEXT : UI_TEXT_DIM, rowBg);

  if (i == MENU_IDX_LANG) {
    #if HAS_CJK_FONT
      drawText(92, y + 3, s->mLangDesc, sel ? UI_TEXT_DIM : UI_TEXT_MUTE, rowBg);
      drawTextRightWidth(292, y + 3, s->langBadge, 36, sel ? UI_AMBER : UI_TEXT_DIM, rowBg);
    #else
      drawAscii(92, y + 5, "Run gen_font.py for ZH-TW", sel ? UI_AMBER : UI_TEXT_MUTE, rowBg);
      drawAsciiRightPadded(292, 5 + y, "EN", 3, sel ? UI_AMBER : UI_TEXT_DIM, rowBg);
    #endif
  } else {
    drawText(92, y + 3, menuDesc(s, i), sel ? UI_TEXT_DIM : UI_TEXT_MUTE, rowBg);
    if (i < VIEW_CYCLE_COUNT) {
      // Quick-cycle position badge: 1/3, 2/3, 3/3
      char qBuf[6];
      snprintf(qBuf, sizeof(qBuf), "%u/%u", (unsigned)(i + 1), (unsigned)VIEW_CYCLE_COUNT);
      drawAsciiRightPadded(292, y + 5, qBuf, 3, sel ? acc : UI_TEXT_MUTE, rowBg);
    } else if (i == MENU_IDX_REMOTE) {
      // Two tiny dots representing the 2 tabs inside Remote Guide
      lcdFillRect(281, y + 8, 3, 3, sel ? acc : UI_TEXT_MUTE);
      lcdFillRect(287, y + 8, 3, 3, sel ? UI_TEXT_DIM : UI_BORDER);
    }
  }
  if (sel) drawAscii(298, y + 5, ">", acc, rowBg);
}

void drawMenuVisibleList() {
  lcdFillRect(8, 22, 304, 128, UI_BG);
  for (uint8_t slot = 0; slot < MENU_VISIBLE_ROWS; slot++) {
    uint8_t idx = menuScrollTop + slot;
    if (idx < MENU_ITEM_COUNT) drawMenuRow(idx, slot);
  }
  drawMenuGroupDivider();
  drawMenuScrollbar();
}

void drawViewMenu() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tMenu, UI_BLUE, VIEW_MENU);
    drawMenuVisibleList();
    drawCurrentFooter();
    prevMenuSelected = menuSelected;
    prevMenuScrollTop = menuScrollTop;
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tMenu, UI_BLUE, VIEW_MENU);
    if (prevMenuScrollTop != menuScrollTop) {
      drawMenuVisibleList();
      prevMenuScrollTop = menuScrollTop;
      prevMenuSelected = menuSelected;
    } else if (prevMenuSelected != menuSelected) {
      if (prevMenuSelected >= menuScrollTop && prevMenuSelected < menuScrollTop + MENU_VISIBLE_ROWS) {
        drawMenuRow(prevMenuSelected, prevMenuSelected - menuScrollTop);
      }
      if (menuSelected >= menuScrollTop && menuSelected < menuScrollTop + MENU_VISIBLE_ROWS) {
        drawMenuRow(menuSelected, menuSelected - menuScrollTop);
      }
      prevMenuSelected = menuSelected;
    }
  }
}

// ========================= Sub-Pages (Quick Cycle 1/3..3/3 & Menu-Only) =========================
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
    default: break;
  }
}

// ========================= Battery Reading =========================
void readBattery() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < 4; i++) sum += (uint32_t)analogRead(BAT_ADC_PIN);
  batteryAdcRaw = (uint16_t)(sum / 4U);
  batteryVoltage = (batteryAdcRaw / 4095.0f) * 3.3f * BAT_VOLTAGE_DIVIDER;
  float pct = (batteryVoltage - BAT_MIN_V) / (BAT_MAX_V - BAT_MIN_V) * 100.0f;
  batteryPercent = (int)constrain(pct, 0.0f, 100.0f);
}

// ========================= LittleFS Config & Cache =========================
bool saveConfig() {
  if (!fsMounted) return false;
  File f = LittleFS.open("/config.json", "w");
  if (!f) return false;
  char buf[384];
  int n = snprintf(buf, sizeof(buf),
    "{\"lang\":%u,\"bl_idx\":%u,\"presets\":[%u,%u,%u,%u],\"dim\":%u,"
    "\"dim_sec\":%u,\"sleep_sec\":%u,\"sleep_mode\":%u,\"tz_min\":%d,\"cache_sec\":%u}",
    (unsigned)currentLang, (unsigned)(cfg.blActivePreset % 4),
    (unsigned)cfg.blPresets[0], (unsigned)cfg.blPresets[1],
    (unsigned)cfg.blPresets[2], (unsigned)cfg.blPresets[3],
    (unsigned)cfg.blDim, (unsigned)cfg.dimSec, (unsigned)cfg.sleepSec,
    (unsigned)cfg.sleepMode, (int)cfg.tzOffsetMin, (unsigned)cfg.cacheIntervalSec);
  bool ok = false;
  if (n > 0) {
    size_t toWrite = (size_t)min(n, (int)sizeof(buf) - 1);
    ok = (f.write((const uint8_t*)buf, toWrite) == toWrite);
  }
  f.close();
  return ok;
}

void loadConfig() {
  if (!fsMounted) return;
  if (!LittleFS.exists("/config.json")) {
    if (LittleFS.exists("/lang.cfg")) {
      File lf = LittleFS.open("/lang.cfg", "r");
      if (lf && lf.size() >= 1) {
        uint8_t v = lf.read();
        if (v < LANG_COUNT) currentLang = (LangID)v;
      }
      if (lf) lf.close();
    }
    #if !HAS_CJK_FONT
      currentLang = LANG_EN;
    #endif
    return;
  }
  File f = LittleFS.open("/config.json", "r");
  if (!f) return;
  size_t sz = f.size();
  if (sz > 0 && sz < 512) {
    char buf[512];
    size_t rd = f.read((uint8_t*)buf, sz);
    buf[rd] = '\0';
    long lg = jsonGetLong(buf, "lang", currentLang);
    if (lg >= 0 && lg < LANG_COUNT) currentLang = (LangID)lg;
    cfg.blActivePreset   = (uint8_t)constrain(jsonGetLong(buf, "bl_idx", cfg.blActivePreset), 0L, 3L);
    uint8_t pr[4];
    if (jsonGetUIntArray(buf, "presets", pr, 4) == 4) {
      for (int i = 0; i < 4; i++) cfg.blPresets[i] = constrain(pr[i], 15, 255);
    }
    cfg.blDim            = (uint8_t)constrain(jsonGetLong(buf, "dim", cfg.blDim), 0L, 255L);
    cfg.dimSec           = (uint16_t)constrain(jsonGetLong(buf, "dim_sec", cfg.dimSec), 0L, 3600L);
    cfg.sleepSec         = (uint16_t)constrain(jsonGetLong(buf, "sleep_sec", cfg.sleepSec), 0L, 86400L);
    cfg.sleepMode        = (uint8_t)constrain(jsonGetLong(buf, "sleep_mode", cfg.sleepMode), 0L, 2L);
    cfg.tzOffsetMin      = (int16_t)constrain(jsonGetLong(buf, "tz_min", cfg.tzOffsetMin), -720L, 840L);
    cfg.cacheIntervalSec = (uint16_t)constrain(jsonGetLong(buf, "cache_sec", cfg.cacheIntervalSec), 30L, 600L);
  }
  f.close();
  #if !HAS_CJK_FONT
    currentLang = LANG_EN;
  #endif
}

bool saveCache() {
  if (!fsMounted) return false;
  File f = LittleFS.open("/cache.json", "w");
  if (!f) return false;

  time_t nowEp = time(nullptr);
  time_t tsToSave = (nowEp >= VALID_EPOCH_MIN) ? nowEp : 0;
  uint32_t nextSaves = cacheSaveCount + 1;

  char histBuf[220];
  int hp = 0;
  for (uint8_t i = 0; i < cpuHistCount && hp < (int)sizeof(histBuf) - 6; i++) {
    int idx = (int)cpuHistIdx - cpuHistCount + i;
    while (idx < 0) idx += CPU_HIST_LEN;
    uint8_t val = cpuHist[idx % CPU_HIST_LEN];
    hp += snprintf(histBuf + hp, sizeof(histBuf) - hp, (i == 0) ? "%u" : ",%u", (unsigned)val);
  }
  histBuf[hp] = '\0';

  char buf[640];
  int n = snprintf(buf, sizeof(buf),
    "{\"cpu\":%.1f,\"temp\":%.1f,\"heap\":%lu,\"psram\":%lu,"
    "\"bat_v\":%.2f,\"bat_pct\":%d,\"ts\":%lu,\"ntp_ts\":%lu,"
    "\"saves\":%lu,\"hist\":[%s]}",
    cpuLoad, temperature, (unsigned long)freeHeap, (unsigned long)freePsram,
    batteryVoltage, batteryPercent,
    (unsigned long)tsToSave, (unsigned long)lastNtpSyncEpoch,
    (unsigned long)nextSaves, histBuf);

  bool ok = false;
  if (n > 0) {
    size_t toWrite = (size_t)min(n, (int)sizeof(buf) - 1);
    ok = (f.write((const uint8_t*)buf, toWrite) == toWrite);
  }
  f.close();
  if (ok) {
    cacheSaved = true;
    cacheSaveCount = nextSaves;
    cacheSaveEpoch = tsToSave;
    lastCacheSaveMs = millis();
  }
  return ok;
}

bool loadCache() {
  if (!fsMounted || !LittleFS.exists("/cache.json")) return false;
  File f = LittleFS.open("/cache.json", "r");
  if (!f) return false;
  size_t sz = f.size();
  bool ok = false;
  if (sz > 0 && sz < 640) {
    char buf[640];
    size_t rd = f.read((uint8_t*)buf, sz);
    buf[rd] = '\0';
    cpuLoad          = jsonGetFloat(buf, "cpu", 0.0f);
    temperature      = jsonGetFloat(buf, "temp", 0.0f);
    freeHeap         = (uint32_t)jsonGetULong(buf, "heap", 0);
    freePsram        = (uint32_t)jsonGetULong(buf, "psram", 0);
    batteryVoltage   = jsonGetFloat(buf, "bat_v", 0.0f);
    batteryPercent   = (int)constrain(jsonGetLong(buf, "bat_pct", 0), 0L, 100L);
    cacheSaveEpoch   = (time_t)jsonGetULong(buf, "ts", 0);
    lastNtpSyncEpoch = (time_t)jsonGetULong(buf, "ntp_ts", 0);
    cacheSaveCount   = (uint32_t)jsonGetULong(buf, "saves", 0);
    uint8_t loadedHist[CPU_HIST_LEN];
    uint8_t hc = jsonGetUIntArray(buf, "hist", loadedHist, CPU_HIST_LEN);
    if (hc > 0) {
      for (uint8_t i = 0; i < hc; i++) cpuHist[i] = min((uint8_t)100, loadedHist[i]);
      cpuHistCount = hc;
      cpuHistIdx = hc % CPU_HIST_LEN;
    }
    ok = true;
  }
  f.close();
  return ok;
}

// ========================= NTP Time Sync =========================
void startNtpSync() {
  if (WiFi.status() != WL_CONNECTED) return;
  configTime((long)cfg.tzOffsetMin * 60L, 0, NTP_SERVER_1, NTP_SERVER_2, NTP_SERVER_3);
  ntpRequested = true;
  ntpSynced = false;
}

void pollNtpSync() {
  if (!ntpRequested || ntpSynced) return;
  time_t nowSec = time(nullptr);
  if (nowSec >= VALID_EPOCH_MIN) {
    ntpSynced = true;
    lastNtpSyncEpoch = nowSec;
    showToast(STR[currentLang].toastNtpOk, UI_GREEN, 1600);
  }
}

// ========================= Brightness & Sleep Control =========================
void wakeBacklight(uint32_t now) {
  lastActivityTime = now;
  bool wasNight = nightOff;
  uint8_t target = currentActiveBrightness();
  if (wasNight || backlightLevel != target) {
    nightOff = false;
    if (wasNight) toastActive = false;  // Clear stale sleep toast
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
  showToast(tBuf, UI_AMBER, 1600);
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
    backlightLevel = currentActiveBrightness();
    analogWrite(LCD_BL, backlightLevel);

    WiFi.mode(WIFI_STA);
    WiFi.begin();

    rawLastA = btnStateA = digitalRead(BUTTON_A);
    rawLastB = btnStateB = digitalRead(BUTTON_B);
    ignoreReleaseA = (btnStateA == LOW);
    ignoreReleaseB = (btnStateB == LOW);
    lastDebounceA = lastDebounceB = millis();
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

// ========================= LAN Web Status & Control Panel =========================
void handleRoot() {
  webServer.send_P(200, "text/html; charset=utf-8", WEB_INDEX_HTML);
}

void handleApiConfigGet() {
  char buf[280];
  snprintf(buf, sizeof(buf),
    "{\"lang\":%u,\"bl_preset\":%u,\"presets\":[%u,%u,%u,%u],"
    "\"dim\":%u,\"dim_sec\":%u,\"sleep_sec\":%u,\"sleep_mode\":%u,"
    "\"tz_min\":%d,\"cache_sec\":%u}",
    (unsigned)currentLang, (unsigned)(cfg.blActivePreset % 4),
    (unsigned)cfg.blPresets[0], (unsigned)cfg.blPresets[1],
    (unsigned)cfg.blPresets[2], (unsigned)cfg.blPresets[3],
    (unsigned)cfg.blDim, (unsigned)cfg.dimSec, (unsigned)cfg.sleepSec,
    (unsigned)cfg.sleepMode, (int)cfg.tzOffsetMin, (unsigned)cfg.cacheIntervalSec);
  webServer.send(200, "application/json", buf);
}

void handleApiConfigPost() {
  if (webServer.hasArg("p0")) cfg.blPresets[0] = (uint8_t)constrain(webServer.arg("p0").toInt(), 15L, 255L);
  if (webServer.hasArg("p1")) cfg.blPresets[1] = (uint8_t)constrain(webServer.arg("p1").toInt(), 15L, 255L);
  if (webServer.hasArg("p2")) cfg.blPresets[2] = (uint8_t)constrain(webServer.arg("p2").toInt(), 15L, 255L);
  if (webServer.hasArg("p3")) cfg.blPresets[3] = (uint8_t)constrain(webServer.arg("p3").toInt(), 15L, 255L);
  if (webServer.hasArg("dim"))        cfg.blDim = (uint8_t)constrain(webServer.arg("dim").toInt(), 0L, 255L);
  if (webServer.hasArg("dim_sec"))    cfg.dimSec = (uint16_t)constrain(webServer.arg("dim_sec").toInt(), 0L, 3600L);
  if (webServer.hasArg("sleep_sec"))  cfg.sleepSec = (uint16_t)constrain(webServer.arg("sleep_sec").toInt(), 0L, 86400L);
  if (webServer.hasArg("sleep_mode")) cfg.sleepMode = (uint8_t)constrain(webServer.arg("sleep_mode").toInt(), 0L, 2L);
  if (webServer.hasArg("cache_sec"))  cfg.cacheIntervalSec = (uint16_t)constrain(webServer.arg("cache_sec").toInt(), 30L, 600L);

  bool tzChanged = false;
  if (webServer.hasArg("tz_min")) {
    int16_t newTz = (int16_t)constrain(webServer.arg("tz_min").toInt(), -720L, 840L);
    if (newTz != cfg.tzOffsetMin) { cfg.tzOffsetMin = newTz; tzChanged = true; }
  }
  bool ok = saveConfig();
  if (!nightOff) {
    backlightLevel = currentActiveBrightness();
    analogWrite(LCD_BL, backlightLevel);
  }
  if (tzChanged) startNtpSync();
  lastActivityTime = millis();
  needsFullRedraw = true;
  webServer.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void handleApiStatus() {
  bool connected = (WiFi.status() == WL_CONNECTED);
  char ssidEsc[80];
  jsonEscapeStr(connected ? WiFi.SSID().c_str() : "-", ssidEsc, sizeof(ssidEsc));

  char upBuf[16], timeBuf[24], cacheTsBuf[24];
  formatUptime(upBuf, sizeof(upBuf));
  formatEpochFull(time(nullptr), timeBuf, sizeof(timeBuf));
  formatEpochFull(cacheSaveEpoch, cacheTsBuf, sizeof(cacheTsBuf));

  char histBuf[220];
  int hp = 0;
  for (uint8_t i = 0; i < cpuHistCount && hp < (int)sizeof(histBuf) - 6; i++) {
    int idx = (int)cpuHistIdx - cpuHistCount + i;
    while (idx < 0) idx += CPU_HIST_LEN;
    hp += snprintf(histBuf + hp, sizeof(histBuf) - hp, (i == 0) ? "%u" : ",%u", (unsigned)cpuHist[idx % CPU_HIST_LEN]);
  }
  histBuf[hp] = '\0';

  char buf[960];
  snprintf(buf, sizeof(buf),
    "{\"wifi\":%s,\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,"
    "\"lang\":\"%s\",\"time_str\":\"%s\",\"uptime\":\"%s\","
    "\"cpu\":%.1f,\"temp\":%.1f,\"heap_free\":%lu,\"heap_total\":%lu,"
    "\"psram_free\":%lu,\"psram_total\":%lu,"
    "\"bat_v\":%.2f,\"bat_pct\":%d,\"bat_raw\":%u,"
    "\"fs\":%s,\"cache_saves\":%lu,\"cache_ts_str\":\"%s\","
    "\"bl\":%u,\"bl_target\":%u,\"bl_preset\":%u,\"hist\":[%s]}",
    connected ? "true" : "false", ssidEsc,
    connected ? WiFi.localIP().toString().c_str() : "0.0.0.0",
    connected ? WiFi.RSSI() : 0,
    (currentLang == LANG_EN) ? "EN" : "ZH-TW",
    timeBuf, upBuf,
    cpuLoad, temperature, (unsigned long)freeHeap, (unsigned long)totalHeap,
    (unsigned long)freePsram, (unsigned long)totalPsram,
    batteryVoltage, batteryPercent, (unsigned)batteryAdcRaw,
    fsMounted ? "true" : "false", (unsigned long)cacheSaveCount, cacheTsBuf,
    (unsigned)backlightLevel, (unsigned)currentActiveBrightness(),
    (unsigned)(cfg.blActivePreset % 4), histBuf);
  webServer.send(200, "application/json", buf);
}

void handleApiAction() {
  String cmd = webServer.arg("cmd");
  const LangStrings* s = &STR[currentLang];

  if (cmd == "save") {
    bool ok = saveCache();
    char t[32]; snprintf(t, sizeof(t), s->toastSavedFmt, (unsigned long)cacheSaveCount);
    if (ok) showToast(t, UI_GREEN, 1600);
    webServer.send(200, "application/json", ok ? "{\"ok\":true,\"msg\":\"Cache saved\"}" : "{\"ok\":false,\"msg\":\"LittleFS failed\"}");
  } else if (cmd == "ntp") {
    startNtpSync();
    showToast(s->toastNtpSync, UI_CYAN, 1500);
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"NTP sync requested\"}");
  } else if (cmd == "lang") {
    #if HAS_CJK_FONT
      currentLang = (currentLang == LANG_EN) ? LANG_ZH_TW : LANG_EN;
      saveConfig();
      needsFullRedraw = true;
      webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Language toggled\"}");
    #else
      webServer.send(200, "application/json", "{\"ok\":false,\"msg\":\"Missing cjk_font12.h\"}");
    #endif
  } else if (cmd == "wake") {
    wakeBacklight(millis());
    lcdDrawCurrentView();
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Screen awake\"}");
  } else if (cmd == "bl") {
    if (webServer.hasArg("preset")) {
      cfg.blActivePreset = (uint8_t)constrain(webServer.arg("preset").toInt(), 0L, 3L);
      nightOff = false;
      backlightLevel = currentActiveBrightness();
      analogWrite(LCD_BL, backlightLevel);
      saveConfig();
    } else if (webServer.hasArg("level")) {
      uint8_t lv = (uint8_t)constrain(webServer.arg("level").toInt(), 15L, 255L);
      nightOff = false;
      backlightLevel = lv;
      analogWrite(LCD_BL, backlightLevel);
      if (webServer.arg("save") == "1") {
        cfg.blPresets[cfg.blActivePreset % 4] = lv;
        saveConfig();
      }
    }
    lastActivityTime = millis();
    needsFullRedraw = true;
    char resp[88];
    snprintf(resp, sizeof(resp), "{\"ok\":true,\"bl\":%u,\"preset\":%u,\"msg\":\"Brightness updated\"}",
             (unsigned)backlightLevel, (unsigned)(cfg.blActivePreset % 4));
    webServer.send(200, "application/json", resp);
  } else if (cmd == "reconnect") {
    wifiReconnectRequested = true;
    deferredActionMs = millis() + 150;
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Reconnecting Wi-Fi...\"}");
  } else if (cmd == "sleep") {
    showToast(s->toastSleep, UI_PURPLE, 1000);
    sleepRequested = true;
    deferredActionMs = millis() + 180;
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Entering sleep...\"}");
  } else if (cmd == "portal") {
    wifiPortalRequested = true;
    deferredActionMs = millis() + 180;
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Opening Setup AP...\"}");
  } else {
    webServer.send(400, "application/json", "{\"ok\":false,\"msg\":\"Unknown cmd\"}");
  }
}

void startWebServer() {
  if (webServerRunning) return;
  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/api/status", HTTP_GET, handleApiStatus);
  webServer.on("/api/config", HTTP_GET, handleApiConfigGet);
  webServer.on("/api/config", HTTP_POST, handleApiConfigPost);
  webServer.on("/api/action", HTTP_POST, handleApiAction);
  webServer.begin();
  webServerRunning = true;
  if (currentView == VIEW_WIFI || currentView == VIEW_REMOTE) needsFullRedraw = true;
}

void stopWebServer() {
  if (!webServerRunning) return;
  webServer.stop();
  webServerRunning = false;
  if (currentView == VIEW_WIFI || currentView == VIEW_REMOTE) needsFullRedraw = true;
}

// ========================= Wi-Fi & Serial Debug =========================
void wifiConfigCallback(WiFiManager *myWiFiManager) {
  (void)myWiFiManager;
  const LangStrings* s = &STR[currentLang];
  nightOff = false;
  backlightLevel = currentActiveBrightness();
  analogWrite(LCD_BL, backlightLevel);
  drawStatusOverlay(s->portalTitle, s->portalLine1, s->portalLine2, UI_BLUE);
}

void initWiFi(bool skipPortal) {
  const LangStrings* s = &STR[currentLang];
  WiFi.mode(WIFI_STA);
  if (skipPortal) {
    // Deep Sleep wake: silently reconnect without blocking 120s portal
    WiFi.begin();
    return;
  }
  drawStatusOverlay(s->bootTitle, s->bootLine1, s->bootLine2, UI_CYAN);
  wifiManager.setAPCallback(wifiConfigCallback);
  wifiManager.setConfigPortalTimeout(120);
  wifiManager.autoConnect("T-Display-S3-Setup");
}

void reconnectWifiAndNtp() {
  showToast(STR[currentLang].toastWifiRetry, UI_BLUE, 1800);
  stopWebServer();
  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
  WiFi.begin();
  ntpSynced = false;
  ntpRequested = false;
}

void handleSerialCommands() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n' || c == ' ') continue;
    switch (c) {
      case 'h': case '?':
        Serial.println("[DBG] p=status s=save n=ntp r=reconnect b=brightness l=sleep w=portal");
        break;
      case 'p': {
        char tb[24]; formatEpochFull(time(nullptr), tb, sizeof(tb));
        Serial.printf("[DBG] time=%s wifi=%d ip=%s rssi=%d cpu=%.1f temp=%.1f heap=%lu bat=%.2fV(%d%%) cache=#%lu bl=%u(P%u) sleepMode=%u view=%u\n",
          tb, WiFi.status() == WL_CONNECTED, WiFi.localIP().toString().c_str(), WiFi.RSSI(),
          cpuLoad, temperature, (unsigned long)freeHeap, batteryVoltage, batteryPercent,
          (unsigned long)cacheSaveCount, backlightLevel, (unsigned)(cfg.blActivePreset + 1),
          (unsigned)cfg.sleepMode, (unsigned)currentView);
        break;
      }
      case 's': {
        bool ok = saveCache();
        Serial.printf("[DBG] saveCache: %s (#%lu)\n", ok ? "OK" : "FAIL", (unsigned long)cacheSaveCount);
        char t[32]; snprintf(t, sizeof(t), STR[currentLang].toastSavedFmt, (unsigned long)cacheSaveCount);
        if (ok) showToast(t, UI_GREEN, 1600);
        break;
      }
      case 'n': startNtpSync(); showToast(STR[currentLang].toastNtpSync, UI_CYAN, 1500); Serial.println("[DBG] NTP sync started"); break;
      case 'r': reconnectWifiAndNtp(); Serial.println("[DBG] Wi-Fi reconnect requested"); break;
      case 'b': cycleBrightnessPreset(); break;
      case 'l': sleepRequested = true; deferredActionMs = 0; Serial.println("[DBG] Entering sleep"); break;
      case 'w': wifiPortalRequested = true; deferredActionMs = 0; Serial.println("[DBG] Opening Wi-Fi portal"); break;
      default: break;
    }
  }
}

// ========================= Setup & Loop =========================
void setup() {
  Serial.begin(115200);
  delay(120);

  esp_sleep_wakeup_cause_t wakeCause = esp_sleep_get_wakeup_cause();
  bool wokeFromDeepSleep = (wakeCause == ESP_SLEEP_WAKEUP_EXT0);

  gpio_deep_sleep_hold_dis();
  gpio_hold_dis(LCD_POWER);
  if (wokeFromDeepSleep) rtc_gpio_deinit(BUTTON_A);

  pinMode(BUTTON_A, INPUT_PULLUP);
  pinMode(BUTTON_B, INPUT_PULLUP);
  rawLastA = btnStateA = digitalRead(BUTTON_A);
  rawLastB = btnStateB = digitalRead(BUTTON_B);
  ignoreReleaseA = (btnStateA == LOW);
  ignoreReleaseB = (btnStateB == LOW);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  fsMounted = LittleFS.begin(false);
  if (fsMounted) {
    loadConfig();
    cacheLoaded = loadCache();
  } else {
    Serial.println("[FS] LittleFS mount failed (check partition / upload FS image)");
  }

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

  if (webServerRunning) webServer.handleClient();
  pollNtpSync();

  // ---- Toast timeout restore ----
  if (toastActive && (int32_t)(now - toastUntilMs) >= 0) {
    toastActive = false;
    if (!nightOff) drawCurrentFooter();
  }

  // ---- Button debounce, long-press & A+B 2s combo ----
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
    bool wasNight = nightOff;
    wakeBacklight(now);
    if (wasNight) ignoreReleaseA = true;
    pressStartA = now;
    longFiredA = false;
    if (currentView == VIEW_TRACKER) trackerDirty = true;
  }
  if (btnStateB == LOW && prevB == HIGH) {
    bool wasNight = nightOff;
    wakeBacklight(now);
    if (wasNight) ignoreReleaseB = true;
    pressStartB = now;
    longFiredB = false;
    if (currentView == VIEW_TRACKER) trackerDirty = true;
  }

  // A + B hold 2s -> Wi-Fi Setup Portal
  if (btnStateA == LOW && btnStateB == LOW) {
    longFiredA = true;
    longFiredB = true;
    if (!abComboActive) {
      abComboActive = true;
      abComboTriggered = false;
      abComboStart = now;
    } else if (!abComboTriggered && (now - abComboStart >= 2000UL)) {
      abComboTriggered = true;
      ignoreReleaseA = true;
      ignoreReleaseB = true;
      wifiPortalRequested = true;
      deferredActionMs = 0;
    }
  } else {
    abComboActive = false;
  }

  // Long press A (0.7s)
  if (btnStateA == LOW && btnStateB == HIGH && !abComboActive && !longFiredA && !ignoreReleaseA) {
    if (now - pressStartA >= LONG_A_MS) {
      longFiredA = true;
      ignoreReleaseA = true;
      if (currentView == VIEW_TRACKER) {
        if (saveCache()) {
          char t[32]; snprintf(t, sizeof(t), STR[currentLang].toastSavedFmt, (unsigned long)cacheSaveCount);
          showToast(t, UI_GREEN, 1600);
        }
        trackerDirty = true;
      } else if (currentView == VIEW_WIFI) {
        reconnectWifiAndNtp();
      } else {
        cycleBrightnessPreset();
      }
    }
  }

  // Long press B (1.0s, Menu hub only)
  if (btnStateB == LOW && btnStateA == HIGH && !abComboActive && !longFiredB && !ignoreReleaseB) {
    if (currentView == VIEW_MENU && (now - pressStartB >= LONG_B_SLEEP_MS)) {
      longFiredB = true;
      ignoreReleaseB = true;
      showToast(STR[currentLang].toastSleep, UI_PURPLE, 800);
      sleepRequested = true;
      deferredActionMs = now + 200;
    }
  }

  // Short release A
  if (btnStateA == HIGH && prevA == LOW) {
    if (currentView == VIEW_TRACKER) trackerDirty = true;
    if (ignoreReleaseA) ignoreReleaseA = false;
    else {
      if (currentView == VIEW_MENU) {
        menuSelected = (menuSelected + 1) % MENU_ITEM_COUNT;
        updateMenuScroll();
        lcdDrawCurrentView();
      } else if (currentView == VIEW_REMOTE) {
        remoteTab = (remoteTab + 1) % 2;
        needsFullRedraw = true;
        lcdDrawCurrentView();
      } else if (currentView < VIEW_CYCLE_COUNT) {
        // Infinite Quick Cycle: OVERVIEW (1/3) -> BATTERY (2/3) -> WI-FI (3/3) -> OVERVIEW
        currentView = (ViewID)((currentView + 1) % VIEW_CYCLE_COUNT);
        needsFullRedraw = true;
        lcdDrawCurrentView();
      }
      // VIEW_SYSTEM & VIEW_TRACKER: Short A is intentionally a no-op.
    }
  }

  // Short release B (opens item on Menu; always returns to Menu from any sub-page)
  if (btnStateB == HIGH && prevB == LOW) {
    if (currentView == VIEW_TRACKER) trackerDirty = true;
    if (ignoreReleaseB) ignoreReleaseB = false;
    else {
      if (currentView == VIEW_MENU) {
        if (menuSelected == MENU_IDX_LANG) {
          #if HAS_CJK_FONT
            currentLang = (currentLang == LANG_EN) ? LANG_ZH_TW : LANG_EN;
            saveConfig();
            needsFullRedraw = true;
          #else
            Serial.println("Missing src/cjk_font12.h");
          #endif
        } else if (menuSelected == MENU_IDX_REMOTE) {
          remoteTab = 0;
          currentView = VIEW_REMOTE;
          needsFullRedraw = true;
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

  // ---- Deferred network / sleep actions ----
  if (wifiReconnectRequested && (deferredActionMs == 0 || (int32_t)(now - deferredActionMs) >= 0)) {
    wifiReconnectRequested = false;
    reconnectWifiAndNtp();
  }

  if (wifiPortalRequested && (deferredActionMs == 0 || (int32_t)(now - deferredActionMs) >= 0)) {
    wifiPortalRequested = false;
    stopWebServer();
    const LangStrings* s = &STR[currentLang];
    nightOff = false;
    backlightLevel = currentActiveBrightness();
    analogWrite(LCD_BL, backlightLevel);
    drawStatusOverlay(s->portalTitle, s->portalLine1, s->portalLine2, UI_BLUE);
    wifiManager.startConfigPortal("T-Display-S3-Setup");
    prevWifiConnected = false;  // Allow loop() to restart NTP & WebServer if connected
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
