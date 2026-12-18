#include "app_state.h"
#include <stdio.h>

LangID currentLang = LANG_EN;
ViewID currentView = VIEW_MENU;
uint8_t menuSelected = 0;
uint8_t menuScrollTop = 0;
uint8_t remoteTab = 0;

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
bool webServerRunning = false;

bool wifiPortalRequested = false;
bool wifiReconnectRequested = false;
bool sleepRequested = false;
uint32_t deferredActionMs = 0;

bool needsFullRedraw = true;

char toastBuf[48] = {0};
uint16_t toastColor = UI_GREEN;
uint32_t toastUntilMs = 0;
bool toastActive = false;
bool toastDirty = false;

uint8_t settingSel = 0;

void requestToast(const char* msg, uint16_t color, uint32_t durMs) {
  snprintf(toastBuf, sizeof(toastBuf), "%s", msg);
  toastColor = color;
  toastUntilMs = millis() + durMs;
  toastActive = true;
  toastDirty = true;
}
