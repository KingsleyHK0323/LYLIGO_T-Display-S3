#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app_state.h"
#include "config.h"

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
