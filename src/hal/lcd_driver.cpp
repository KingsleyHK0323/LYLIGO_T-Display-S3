#include "lcd_driver.h"
#include "../app_state.h"

uint32_t lcdDataLut[256];

void lcdInitDataLut() {
  for (int i = 0; i < 256; i++) {
    uint32_t m = 0;
    if (i & 0x01) m |= (1UL << (LCD_D0 - 32));
    if (i & 0x02) m |= (1UL << (LCD_D1 - 32));
    if (i & 0x04) m |= (1UL << (LCD_D2 - 32));
    if (i & 0x08) m |= (1UL << (LCD_D3 - 32));
    if (i & 0x10) m |= (1UL << (LCD_D4 - 32));
    if (i & 0x20) m |= (1UL << (LCD_D5 - 32));
    if (i & 0x40) m |= (1UL << (LCD_D6 - 32));
    if (i & 0x80) m |= (1UL << (LCD_D7 - 32));
    lcdDataLut[i] = m;
  }
}

void lcdWriteCommand(uint8_t cmd) {
  lcdDcLow(); lcdCsLow(); lcdWriteByteFast(cmd); lcdCsHigh();
}
void lcdWriteData(uint8_t data) {
  lcdDcHigh(); lcdCsLow(); lcdWriteByteFast(data); lcdCsHigh();
}
void lcdWriteData16(uint16_t data) {
  lcdDcHigh(); lcdCsLow(); lcdWriteColorFast(data); lcdCsHigh();
}

void lcdSetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  lcdWriteCommand(0x2A); lcdWriteData16(x0 + LCD_X_OFFSET); lcdWriteData16(x1 + LCD_X_OFFSET);
  lcdWriteCommand(0x2B); lcdWriteData16(y0 + LCD_Y_OFFSET); lcdWriteData16(y1 + LCD_Y_OFFSET);
  lcdWriteCommand(0x2C);
}

void lcdReset() {
  digitalWrite(LCD_RES, HIGH); delay(10);
  digitalWrite(LCD_RES, LOW);  delay(10);
  digitalWrite(LCD_RES, HIGH); delay(120);
}

void lcdInit() {
  lcdInitDataLut();
  pinMode(LCD_POWER, OUTPUT); digitalWrite(LCD_POWER, HIGH); delay(10);
  pinMode(LCD_BL, OUTPUT); analogWrite(LCD_BL, backlightLevel);

  pinMode(LCD_CS, OUTPUT); pinMode(LCD_DC, OUTPUT); pinMode(LCD_WR, OUTPUT);
  pinMode(LCD_RD, OUTPUT); pinMode(LCD_RES, OUTPUT);
  pinMode(LCD_D0, OUTPUT); pinMode(LCD_D1, OUTPUT); pinMode(LCD_D2, OUTPUT); pinMode(LCD_D3, OUTPUT);
  pinMode(LCD_D4, OUTPUT); pinMode(LCD_D5, OUTPUT); pinMode(LCD_D6, OUTPUT); pinMode(LCD_D7, OUTPUT);

  digitalWrite(LCD_CS, HIGH); digitalWrite(LCD_WR, HIGH); digitalWrite(LCD_RD, HIGH);
  lcdReset();

  lcdWriteCommand(0x36); lcdWriteData(0x60);
  lcdWriteCommand(0x3A); lcdWriteData(0x05);
  lcdWriteCommand(0xB2); lcdWriteData(0x0C); lcdWriteData(0x0C); lcdWriteData(0x00); lcdWriteData(0x33); lcdWriteData(0x33);
  lcdWriteCommand(0xB7); lcdWriteData(0x35);
  lcdWriteCommand(0xBB); lcdWriteData(0x19);
  lcdWriteCommand(0xC0); lcdWriteData(0x2C);
  lcdWriteCommand(0xC2); lcdWriteData(0x01); lcdWriteData(0xFF);
  lcdWriteCommand(0xC3); lcdWriteData(0x12);
  lcdWriteCommand(0xC4); lcdWriteData(0x20);
  lcdWriteCommand(0xC6); lcdWriteData(0x0F);
  lcdWriteCommand(0xD0); lcdWriteData(0xA4); lcdWriteData(0xA1);
  lcdWriteCommand(0xE0); lcdWriteData(0xD0); lcdWriteData(0x00); lcdWriteData(0x02); lcdWriteData(0x07); lcdWriteData(0x0A); lcdWriteData(0x28); lcdWriteData(0x32); lcdWriteData(0x44); lcdWriteData(0x42); lcdWriteData(0x06); lcdWriteData(0x0E); lcdWriteData(0x12); lcdWriteData(0x14); lcdWriteData(0x17);
  lcdWriteCommand(0xE1); lcdWriteData(0xD0); lcdWriteData(0x00); lcdWriteData(0x02); lcdWriteData(0x07); lcdWriteData(0x0A); lcdWriteData(0x28); lcdWriteData(0x31); lcdWriteData(0x44); lcdWriteData(0x46); lcdWriteData(0x04); lcdWriteData(0x0E); lcdWriteData(0x12); lcdWriteData(0x14); lcdWriteData(0x17);
  lcdWriteCommand(0x21);
  lcdWriteCommand(0x11); delay(120);
  lcdWriteCommand(0x29); delay(80);
}

void lcdFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if (x >= LCD_WIDTH || y >= LCD_HEIGHT || w == 0 || h == 0) return;
  if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
  if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;

  lcdSetAddressWindow(x, y, x + w - 1, y + h - 1);
  lcdDcHigh(); lcdCsLow();
  uint32_t total = (uint32_t)w * h;
  uint8_t hi = (uint8_t)(color >> 8);
  uint8_t lo = (uint8_t)(color & 0xFF);
  if (hi == lo) {
    REG_WRITE(GPIO_OUT1_W1TC_REG, LCD_DATA_MASK1);
    REG_WRITE(GPIO_OUT1_W1TS_REG, lcdDataLut[hi]);
    uint32_t writes = total * 2UL;
    for (uint32_t i = 0; i < writes; i++) lcdWrStrobe();
  } else {
    for (uint32_t i = 0; i < total; i++) { lcdWriteByteFast(hi); lcdWriteByteFast(lo); }
  }
  lcdCsHigh();
}

void lcdFillScreen(uint16_t color) { lcdFillRect(0, 0, LCD_WIDTH, LCD_HEIGHT, color); }
