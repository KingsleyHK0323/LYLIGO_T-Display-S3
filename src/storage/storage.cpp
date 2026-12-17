#include "storage.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <stdio.h>
#include <time.h>
#include "../app_state.h"
#include "../config.h"
#include "../utils.h"

void initStorage() {
  fsMounted = LittleFS.begin(false);
  if (fsMounted) {
    loadConfig();
    cacheLoaded = loadCache();
  } else {
    Serial.println("[FS] LittleFS mount failed (check partition / upload FS image)");
  }
}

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
