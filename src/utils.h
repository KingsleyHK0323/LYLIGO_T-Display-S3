#pragma once
#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

uint8_t currentActiveBrightness();
bool isBacklightDimmed(uint32_t now);

void formatUptime(char* out, size_t size);
void formatEpochHms(time_t t, char* out, size_t size);
void formatEpochFull(time_t t, char* out, size_t size);

void jsonEscapeStr(const char* src, char* dst, size_t dstSize);
const char* jsonFindKeyValue(const char* json, const char* key);
long jsonGetLong(const char* json, const char* key, long defVal);
unsigned long jsonGetULong(const char* json, const char* key, unsigned long defVal);
float jsonGetFloat(const char* json, const char* key, float defVal);
uint8_t jsonGetUIntArray(const char* json, const char* key, uint8_t* out, uint8_t maxLen);
