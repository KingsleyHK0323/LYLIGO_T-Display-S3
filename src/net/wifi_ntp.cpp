#include "wifi_ntp.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <time.h>
#include "../app_state.h"
#include "../config.h"
#include "../i18n.h"
#include "../ui/ui_common.h"
#include "../utils.h"
#include "web_panel.h"

static WiFiManager wifiManager;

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
    requestToast(STR[currentLang].toastNtpOk, UI_GREEN, 1600);
  }
}

// ========================= Wi-Fi Management =========================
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
  requestToast(STR[currentLang].toastWifiRetry, UI_BLUE, 1800);
  stopWebServer();
  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
  WiFi.begin();
  ntpSynced = false;
  ntpRequested = false;
}

void openWifiPortal() {
  stopWebServer();
  const LangStrings* s = &STR[currentLang];
  nightOff = false;
  backlightLevel = currentActiveBrightness();
  analogWrite(LCD_BL, backlightLevel);
  drawStatusOverlay(s->portalTitle, s->portalLine1, s->portalLine2, UI_BLUE);
  wifiManager.setAPCallback(wifiConfigCallback);
  wifiManager.setConfigPortalTimeout(120);
  wifiManager.startConfigPortal("T-Display-S3-Setup");
  prevWifiConnected = false;  // Allow loop() to restart NTP & WebServer if connected
}
