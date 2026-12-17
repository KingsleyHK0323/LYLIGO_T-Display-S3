#pragma once
#include <Arduino.h>
#include <stdint.h>

uint32_t nextUtf8Codepoint(const char** p);
void drawAsciiChar(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg);
void drawAscii(uint16_t x, uint16_t y, const char* text, uint16_t fg, uint16_t bg);
void drawAsciiRightPadded(uint16_t xRight, uint16_t y, const char* text, uint8_t fieldChars, uint16_t fg, uint16_t bg);
uint16_t measureTextPx(const char* text);
uint8_t drawUtf8GlyphCell(uint16_t x, uint16_t y, uint32_t cp, uint16_t fg, uint16_t bg);
void drawText(uint16_t x, uint16_t y, const char* text, uint16_t fg, uint16_t bg);
void drawTextWidth(uint16_t x, uint16_t y, const char* text, uint16_t widthPx, uint16_t fg, uint16_t bg);
void drawTextRightWidth(uint16_t xRight, uint16_t y, const char* text, uint16_t widthPx, uint16_t fg, uint16_t bg);
