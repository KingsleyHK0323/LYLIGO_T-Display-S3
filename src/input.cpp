#include "input.h"
// Modified by OpenCode: World Clock feature
#include <Arduino.h>
#include <stdio.h>
#include "app_state.h"
#include "config.h"
#include "hal/power.h"
#include "i18n.h"
#include "net/wifi_ntp.h"
#include "storage/storage.h"
#include "ui/ui_common.h"
#include "ui/ui_menu.h"
#include "ui/ui_pages.h"

// Private button debounce / long-press / combo state
static bool rawLastA = HIGH, rawLastB = HIGH;
static bool btnStateA = HIGH, btnStateB = HIGH;
static uint32_t lastDebounceA = 0, lastDebounceB = 0;
static uint32_t pressStartA = 0, pressStartB = 0;
static bool longFiredA = false, longFiredB = false;
static bool abComboActive = false, abComboTriggered = false;
static bool ignoreReleaseA = false, ignoreReleaseB = false;
static uint32_t abComboStart = 0;

void initInput() {
  pinMode(BUTTON_A, INPUT_PULLUP);
  pinMode(BUTTON_B, INPUT_PULLUP);
  resetInputStateAfterWake();
}

void resetInputStateAfterWake() {
  rawLastA = btnStateA = digitalRead(BUTTON_A);
  rawLastB = btnStateB = digitalRead(BUTTON_B);
  ignoreReleaseA = (btnStateA == LOW);
  ignoreReleaseB = (btnStateB == LOW);
  longFiredA = false;
  longFiredB = false;
  abComboActive = false;
  abComboTriggered = false;
  lastDebounceA = lastDebounceB = millis();
}

void pollButtons(uint32_t now) {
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
          char t[32];
          snprintf(t, sizeof(t), STR[currentLang].toastSavedFmt, (unsigned long)cacheSaveCount);
          requestToast(t, UI_GREEN, 1600);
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
      requestToast(STR[currentLang].toastSleep, UI_PURPLE, 800);
      sleepRequested = true;
      deferredActionMs = now + 200;
    }
  }

  // Short release A
  if (btnStateA == HIGH && prevA == LOW) {
    if (currentView == VIEW_TRACKER) trackerDirty = true;
    if (ignoreReleaseA) {
      ignoreReleaseA = false;
    } else {
      if (currentView == VIEW_MENU) {
        menuSelected = (menuSelected + 1) % MENU_ITEM_COUNT;
        updateMenuScroll();
        lcdDrawCurrentView();
      } else if (currentView == VIEW_REMOTE) {
        remoteTab = (remoteTab + 1) % 2;
        needsFullRedraw = true;
        lcdDrawCurrentView();
      } else if (currentView == VIEW_WORLD_CLOCK) {
        nextWorldCity();
        needsFullRedraw = true;
        lcdDrawCurrentView();
      } else if (currentView == VIEW_SETTING) {
        // Adjust selected setting
        switch (settingSel) {
          case 0: // Backlight
            backlightLevel = (uint8_t)((backlightLevel + 16) % 256);
            break;
          case 1: // Sleep Mode: NIGHT -> LIGHT -> DEEP -> NIGHT
            cfg.sleepMode = (SleepMode)((cfg.sleepMode + 1) % 3);
            break;
          case 2: // Timezone: +30 min steps, wrap -720..840
            cfg.tzOffsetMin = (int16_t)((cfg.tzOffsetMin + 30 > 840) ? -720 : cfg.tzOffsetMin + 30);
            break;
          case 3: // Cache Interval: 30 -> 60 -> 120 -> 300 -> 600 -> 30
            {
              const uint16_t intervals[] = {30, 60, 120, 300, 600};
              uint8_t idx = 0;
              for (uint8_t j = 0; j < 5; j++) {
                if (cfg.cacheIntervalSec == intervals[j]) { idx = j; break; }
              }
              cfg.cacheIntervalSec = intervals[(idx + 1) % 5];
            }
            break;
          case 4: // Save & Return
            saveConfig();
            currentView = VIEW_MENU;
            needsFullRedraw = true;
            lcdDrawCurrentView();
            return;
        }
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
    if (ignoreReleaseB) {
      ignoreReleaseB = false;
    } else {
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
      } else if (currentView == VIEW_SETTING) {
        saveConfig();
        currentView = VIEW_MENU;
        needsFullRedraw = true;
      } else {
        currentView = VIEW_MENU;
        needsFullRedraw = true;
      }
      lcdDrawCurrentView();
    }
  }

  if (trackerDirty) drawViewTracker();
}
