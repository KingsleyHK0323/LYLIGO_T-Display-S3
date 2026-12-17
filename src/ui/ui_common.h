#pragma once
#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>
#include "../app_state.h"
#include "../i18n.h"

// UI primitives
void drawRectOutline(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void drawPanel(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t bg, uint16_t border, uint16_t accent = 0);
void drawBar(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t pct, uint16_t track, uint16_t fill);
void drawSignalBars(uint16_t x, uint16_t y, int rssi, bool connected);

uint16_t batteryColor(int pct);
uint16_t loadColor(float pct);

uint16_t menuAccent(uint8_t i);
const char* menuTitle(const LangStrings* s, uint8_t i);
const char* menuDesc(const LangStrings* s, uint8_t i);
ViewID menuTarget(uint8_t i);

// Chrome: Top Bar, Footer, Toast & Overlay
void formatTopBarPageBadge(char* out, size_t size, uint8_t pageIndex);
void drawTopBar(const char* title, uint16_t accent, uint8_t pageIndex);
void drawFooter(const char* leftHint, const char* rightHint, uint8_t pageIndex, uint16_t accent);
void drawCurrentFooter();
void flushToast(uint32_t now);
void drawStatusOverlay(const char* title, const char* line1, const char* line2, uint16_t accent);

// View dispatcher
void lcdDrawCurrentView();
