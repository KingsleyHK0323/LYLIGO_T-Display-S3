#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "app_state.h"

enum DstRule : uint8_t {
  DST_MODE_NONE = 0,
  DST_MODE_EU   = 1,  // Last Sun Mar 01:00 UTC -> Last Sun Oct 01:00 UTC
  DST_MODE_US   = 2,  // 2nd Sun Mar 02:00 std  -> 1st Sun Nov 02:00 dst
  DST_MODE_AU   = 3   // 1st Sun Oct 02:00 std  -> 1st Sun Apr 03:00 dst
};

struct WorldCityDef {
  const char* code;
  int16_t stdOffsetMin;
  uint8_t dstRule;
};

struct WorldCityTime {
  uint8_t catalogId;
  const char* code;
  const char* name;
  int year;
  int month;
  int day;
  int wday;        // 0=Sun..6=Sat
  int hour;        // 0..23
  int min;
  int sec;
  int16_t offsetMin;
  bool isDst;
  bool isDay;      // 06:00..17:59
  int8_t dayShift; // relative to cfg.tzOffsetMin local date (-1, 0, +1)
};

extern const WorldCityDef WORLD_CITIES[WC_CATALOG_COUNT];

uint8_t clampWorldCityId(long id);
void computeWorldCityTime(time_t utc, uint8_t catalogId, WorldCityTime* out);
void formatUtcOffset(int16_t offsetMin, char* out, size_t size);
void formatRelOffset(int16_t cityOffsetMin, int16_t localOffsetMin, const char* localLabel, char* out, size_t size);
void formatWorldClockHm(const WorldCityTime* wt, bool use12h, char* hmOut, size_t hmSize, const char** amPmOut);
void formatWorldClockHms(const WorldCityTime* wt, bool use12h, char* out, size_t size);