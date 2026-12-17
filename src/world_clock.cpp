#include "world_clock.h"
#include <stdio.h>
#include "i18n.h"

const WorldCityDef WORLD_CITIES[WC_CATALOG_COUNT] = {
  {"HKG",  480, DST_MODE_NONE},  // 0: Hong Kong
  {"TYO",  540, DST_MODE_NONE},  // 1: Tokyo
  {"LON",    0, DST_MODE_EU},    // 2: London
  {"NYC", -300, DST_MODE_US},    // 3: New York
  {"SYD",  600, DST_MODE_AU},    // 4: Sydney
  {"DXB",  240, DST_MODE_NONE},  // 5: Dubai
  {"PAR",   60, DST_MODE_EU},    // 6: Paris
  {"LAX", -480, DST_MODE_US},    // 7: Los Angeles
  {"TPE",  480, DST_MODE_NONE},  // 8: Taipei
  {"SIN",  480, DST_MODE_NONE},  // 9: Singapore
  {"SEL",  540, DST_MODE_NONE},  // 10: Seoul
  {"BKK",  420, DST_MODE_NONE},  // 11: Bangkok
  {"BER",   60, DST_MODE_EU},    // 12: Berlin
  {"CHI", -360, DST_MODE_US},    // 13: Chicago
  {"SFO", -480, DST_MODE_US},    // 14: San Francisco
  {"UTC",    0, DST_MODE_NONE}   // 15: UTC
};

// Howard Hinnant's days_from_civil: days since 1970-01-01
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= (m <= 2);
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

static int dayOfWeekFromCivil(int y, unsigned m, unsigned d) {
  int dow = (int)((daysFromCivil(y, m, d) + 4) % 7);
  if (dow < 0) dow += 7;
  return dow;  // 0=Sun..6=Sat
}

static unsigned nthSundayOfMonth(int y, unsigned m, int nth) {
  int dow1 = dayOfWeekFromCivil(y, m, 1);
  unsigned firstSun = 1U + (unsigned)((7 - dow1) % 7);
  return firstSun + (unsigned)(nth - 1) * 7U;
}

static unsigned lastSundayOf31DayMonth(int y, unsigned m) {
  int dowLast = dayOfWeekFromCivil(y, m, 31U);
  return 31U - (unsigned)dowLast;
}

static int64_t floorDivDays(int64_t epochSec) {
  return (epochSec >= 0) ? (epochSec / 86400LL) : ((epochSec - 86399LL) / 86400LL);
}

static bool isDstActive(int64_t utcSec, int year, int16_t stdOffsetMin, uint8_t rule) {
  if (rule == DST_MODE_EU) {
    int64_t startUtc = daysFromCivil(year, 3, lastSundayOf31DayMonth(year, 3)) * 86400LL + 3600LL;
    int64_t endUtc   = daysFromCivil(year, 10, lastSundayOf31DayMonth(year, 10)) * 86400LL + 3600LL;
    return (utcSec >= startUtc && utcSec < endUtc);
  }
  if (rule == DST_MODE_US) {
    int64_t startUtc = daysFromCivil(year, 3, nthSundayOfMonth(year, 3, 2)) * 86400LL
                     + 7200LL - (int64_t)stdOffsetMin * 60LL;
    int64_t endUtc   = daysFromCivil(year, 11, nthSundayOfMonth(year, 11, 1)) * 86400LL
                     + 7200LL - (int64_t)(stdOffsetMin + 60) * 60LL;
    return (utcSec >= startUtc && utcSec < endUtc);
  }
  if (rule == DST_MODE_AU) {
    int64_t endUtc   = daysFromCivil(year, 4, nthSundayOfMonth(year, 4, 1)) * 86400LL
                     + 10800LL - (int64_t)(stdOffsetMin + 60) * 60LL;
    int64_t startUtc = daysFromCivil(year, 10, nthSundayOfMonth(year, 10, 1)) * 86400LL
                     + 7200LL - (int64_t)stdOffsetMin * 60LL;
    return (utcSec < endUtc || utcSec >= startUtc);
  }
  return false;
}

uint8_t clampWorldCityId(long id) {
  if (id < 0) return 0;
  if (id >= (long)WC_CATALOG_COUNT) return (uint8_t)(WC_CATALOG_COUNT - 1);
  return (uint8_t)id;
}

void computeWorldCityTime(time_t utc, uint8_t catalogId, WorldCityTime* out) {
  uint8_t id = (catalogId < WC_CATALOG_COUNT) ? catalogId : 0;
  const WorldCityDef& def = WORLD_CITIES[id];

  struct tm utcTm;
  gmtime_r(&utc, &utcTm);
  int utcYear = utcTm.tm_year + 1900;

  int64_t utcSec = (int64_t)utc;
  bool dst = isDstActive(utcSec, utcYear, def.stdOffsetMin, def.dstRule);
  int16_t effOffsetMin = (int16_t)(def.stdOffsetMin + (dst ? 60 : 0));

  int64_t cityEpoch  = utcSec + (int64_t)effOffsetMin * 60LL;
  int64_t localEpoch = utcSec + (int64_t)cfg.tzOffsetMin * 60LL;

  time_t cityT = (time_t)cityEpoch;
  struct tm ct;
  gmtime_r(&cityT, &ct);

  out->catalogId = id;
  out->code      = def.code;
  out->name      = WC_CITY_NAME[currentLang][id];
  out->year      = ct.tm_year + 1900;
  out->month     = ct.tm_mon + 1;
  out->day       = ct.tm_mday;
  out->wday      = ct.tm_wday;
  out->hour      = ct.tm_hour;
  out->min       = ct.tm_min;
  out->sec       = ct.tm_sec;
  out->offsetMin = effOffsetMin;
  out->isDst     = dst;
  out->isDay     = (ct.tm_hour >= 6 && ct.tm_hour < 18);
  out->dayShift  = (int8_t)(floorDivDays(cityEpoch) - floorDivDays(localEpoch));
}

void formatUtcOffset(int16_t offsetMin, char* out, size_t size) {
  char sign = (offsetMin < 0) ? '-' : '+';
  int absMin = (offsetMin < 0) ? -offsetMin : offsetMin;
  int h = absMin / 60;
  int m = absMin % 60;
  if (m == 0) snprintf(out, size, "UTC%c%d", sign, h);
  else        snprintf(out, size, "UTC%c%d:%02d", sign, h, m);
}

void formatRelOffset(int16_t cityOffsetMin, int16_t localOffsetMin, const char* localLabel, char* out, size_t size) {
  int diff = (int)cityOffsetMin - (int)localOffsetMin;
  if (diff == 0) {
    snprintf(out, size, "%s", localLabel);
    return;
  }
  char sign = (diff < 0) ? '-' : '+';
  int absMin = (diff < 0) ? -diff : diff;
  int h = absMin / 60;
  int m = absMin % 60;
  if (m == 0) snprintf(out, size, "%c%dh", sign, h);
  else        snprintf(out, size, "%c%dh%02d", sign, h, m);
}

void formatWorldClockHm(const WorldCityTime* wt, bool use12h, char* hmOut, size_t hmSize, const char** amPmOut) {
  if (!use12h) {
    snprintf(hmOut, hmSize, "%02d:%02d", wt->hour, wt->min);
    if (amPmOut) *amPmOut = "";
    return;
  }
  int h12 = wt->hour % 12;
  if (h12 == 0) h12 = 12;
  snprintf(hmOut, hmSize, "%2d:%02d", h12, wt->min);
  if (amPmOut) *amPmOut = (wt->hour >= 12) ? "PM" : "AM";
}

void formatWorldClockHms(const WorldCityTime* wt, bool use12h, char* out, size_t size) {
  if (!use12h) {
    snprintf(out, size, "%02d:%02d:%02d", wt->hour, wt->min, wt->sec);
    return;
  }
  int h12 = wt->hour % 12;
  if (h12 == 0) h12 = 12;
  snprintf(out, size, "%2d:%02d:%02d %s", h12, wt->min, wt->sec, (wt->hour >= 12) ? "PM" : "AM");
}