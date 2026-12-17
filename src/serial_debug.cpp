#include "serial_debug.h"
#include <Arduino.h>
#include <WiFi.h>
#include <stdio.h>
#include <time.h>
#include "app_state.h"
#include "hal/power.h"
#include "i18n.h"
#include "net/wifi_ntp.h"
#include "storage/storage.h"
#include "utils.h"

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
        if (ok) requestToast(t, UI_GREEN, 1600);
        break;
      }
      case 'n': startNtpSync(); requestToast(STR[currentLang].toastNtpSync, UI_CYAN, 1500); Serial.println("[DBG] NTP sync started"); break;
      case 'r': reconnectWifiAndNtp(); Serial.println("[DBG] Wi-Fi reconnect requested"); break;
      case 'b': cycleBrightnessPreset(); break;
      case 'l': sleepRequested = true; deferredActionMs = 0; Serial.println("[DBG] Entering sleep"); break;
      case 'w': wifiPortalRequested = true; deferredActionMs = 0; Serial.println("[DBG] Opening Wi-Fi portal"); break;
      default: break;
    }
  }
}
