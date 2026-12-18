#pragma once
// Modified by OpenCode: World Clock feature
#include "app_state.h"

struct LangStrings {
  // Top bar titles (7)
  const char* tOverview;
  const char* tMenu;
  const char* tSystem;
  const char* tTracker;
  const char* tBattery;
  const char* tWifi;
  const char* tWorldClock;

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
  const char* fWcL;
  const char* fWcR;

  // World Clock header labels (3)
  const char* wcHdrCity;
  const char* wcHdrTime;
  const char* wcHdrOffset;

  // World Clock NTP waiting message (1)
  const char* wcNtpWaiting;

  // Setting page (13)
  const char* tSetting;
  const char* fSettingL;
  const char* fSettingR;
  const char* mSettingTitle;
  const char* mSettingDesc;
  const char* stBacklight;
  const char* stSleepMode;
  const char* stTimezone;
  const char* stCacheInterval;
  const char* stSaveReturn;
  const char* stSleepNight;
  const char* stSleepLight;
  const char* stSleepDeep;

  // Overview labels (5)
  const char* lblTemp;
  const char* lblHeap;
  const char* lblBat;
  const char* lblCpuTrace;
  const char* overviewTraceRightFmt;

  // Menu items (14)
  const char* mOverviewTitle;  const char* mOverviewDesc;
  const char* mSysTitle;       const char* mSysDesc;
  const char* mTrkTitle;       const char* mTrkDesc;
  const char* mBatTitle;       const char* mBatDesc;
  const char* mWifiTitle;      const char* mWifiDesc;
  const char* mWcTitle;        const char* mWcDesc;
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

extern const LangStrings STR[LANG_COUNT];

// World Clock city names per language: [lang][cityId]
extern const char* const WC_CITY_NAME[LANG_COUNT][WC_CATALOG_COUNT];
