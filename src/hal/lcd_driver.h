#pragma once
#include <Arduino.h>
#include "soc/soc.h"
#include "soc/gpio_reg.h"
#include "../config.h"

extern uint32_t lcdDataLut[256];

constexpr uint32_t LCD_CS_MASK = (1UL << LCD_CS);
constexpr uint32_t LCD_DC_MASK = (1UL << LCD_DC);
constexpr uint32_t LCD_WR_MASK = (1UL << LCD_WR);
constexpr uint32_t LCD_DATA_MASK1 =
    (1UL << (LCD_D0 - 32)) | (1UL << (LCD_D1 - 32)) |
    (1UL << (LCD_D2 - 32)) | (1UL << (LCD_D3 - 32)) |
    (1UL << (LCD_D4 - 32)) | (1UL << (LCD_D5 - 32)) |
    (1UL << (LCD_D6 - 32)) | (1UL << (LCD_D7 - 32));

inline void lcdCsLow()  { REG_WRITE(GPIO_OUT_W1TC_REG, LCD_CS_MASK); }
inline void lcdCsHigh() { REG_WRITE(GPIO_OUT_W1TS_REG, LCD_CS_MASK); }
inline void lcdDcLow()  { REG_WRITE(GPIO_OUT_W1TC_REG, LCD_DC_MASK); }
inline void lcdDcHigh() { REG_WRITE(GPIO_OUT_W1TS_REG, LCD_DC_MASK); }

inline void lcdWrStrobe() {
  REG_WRITE(GPIO_OUT_W1TC_REG, LCD_WR_MASK);
  __asm__ __volatile__("nop; nop; nop; nop;");
  REG_WRITE(GPIO_OUT_W1TS_REG, LCD_WR_MASK);
}

inline void lcdWriteByteFast(uint8_t data) {
  REG_WRITE(GPIO_OUT1_W1TC_REG, LCD_DATA_MASK1);
  REG_WRITE(GPIO_OUT1_W1TS_REG, lcdDataLut[data]);
  lcdWrStrobe();
}

inline void lcdWriteColorFast(uint16_t color) {
  lcdWriteByteFast((uint8_t)(color >> 8));
  lcdWriteByteFast((uint8_t)(color & 0xFF));
}

void lcdInitDataLut();
void lcdWriteCommand(uint8_t cmd);
void lcdWriteData(uint8_t data);
void lcdWriteData16(uint16_t data);
void lcdSetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void lcdReset();
void lcdInit();
void lcdFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void lcdFillScreen(uint16_t color);
