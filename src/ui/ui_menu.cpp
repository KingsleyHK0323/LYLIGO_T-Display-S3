#include "ui_menu.h"
#include <Arduino.h>
#include <stdio.h>
#include "../app_state.h"
#include "../config.h"
#include "../hal/font_render.h"
#include "../hal/lcd_driver.h"
#include "../i18n.h"
#include "ui_common.h"

// Private Menu dirty-tracking state
static uint8_t prevMenuSelected = 0;
static uint8_t prevMenuScrollTop = 0;

void updateMenuScroll() {
  if (menuSelected < menuScrollTop) {
    menuScrollTop = menuSelected;
  } else if (menuSelected >= menuScrollTop + MENU_VISIBLE_ROWS) {
    menuScrollTop = menuSelected - MENU_VISIBLE_ROWS + 1;
  }
}

uint16_t menuRowY(uint8_t idx, uint8_t slot) {
  uint16_t y = 22 + slot * 21;
  // Add a 2px breathing gap between Quick-Cycle trio (01..03) and Menu-only rows (04..07)
  if (idx >= MENU_IDX_SYSTEM && menuScrollTop <= MENU_IDX_WIFI) {
    y += 2;
  }
  return y;
}

void drawMenuGroupDivider() {
  if (menuScrollTop > MENU_IDX_WIFI) return;
  uint8_t splitSlot = (uint8_t)(MENU_IDX_SYSTEM - menuScrollTop);
  if (splitSlot == 0 || splitSlot >= MENU_VISIBLE_ROWS) return;
  uint16_t divY = (uint16_t)(22 + splitSlot * 21);
  lcdFillRect(16, divY, 288, 1, UI_BORDER);
}

void drawMenuScrollbar() {
  if (MENU_ITEM_COUNT <= MENU_VISIBLE_ROWS) return;
  const uint16_t trackX = 315, trackY = 22, trackW = 2, trackH = 126;
  lcdFillRect(trackX, trackY, trackW, trackH, UI_TRACK);

  uint16_t thumbH = (uint16_t)((uint32_t)trackH * MENU_VISIBLE_ROWS / MENU_ITEM_COUNT);
  if (thumbH < 16) thumbH = 16;
  uint8_t maxTop = MENU_ITEM_COUNT - MENU_VISIBLE_ROWS;
  uint16_t thumbY = trackY + (uint16_t)((uint32_t)(trackH - thumbH) * menuScrollTop / maxTop);
  lcdFillRect(trackX, thumbY, trackW, thumbH, UI_BLUE);
}

void drawMenuRow(uint8_t i, uint8_t slot) {
  if (slot >= MENU_VISIBLE_ROWS) return;
  const LangStrings* s = &STR[currentLang];
  uint16_t y = menuRowY(i, slot);
  bool sel = (i == menuSelected);
  uint16_t rowBg = sel ? UI_PANEL_SEL : UI_BG;
  uint16_t acc = menuAccent(i);

  lcdFillRect(8, y, 304, 19, rowBg);
  if (sel) {
    drawRectOutline(8, y, 304, 19, UI_BORDER);
    lcdFillRect(8, y, 3, 19, acc);
  }

  char idxBuf[4];
  snprintf(idxBuf, sizeof(idxBuf), "%02u", (unsigned)(i + 1));
  drawAscii(15, y + 5, idxBuf, sel ? acc : UI_TEXT_MUTE, rowBg);
  drawText(33, y + 3, menuTitle(s, i), sel ? UI_TEXT : UI_TEXT_DIM, rowBg);

  if (i == MENU_IDX_LANG) {
    #if HAS_CJK_FONT
      drawText(92, y + 3, s->mLangDesc, sel ? UI_TEXT_DIM : UI_TEXT_MUTE, rowBg);
      drawTextRightWidth(292, y + 3, s->langBadge, 36, sel ? UI_AMBER : UI_TEXT_DIM, rowBg);
    #else
      drawAscii(92, y + 5, "Run gen_font.py for ZH-TW", sel ? UI_AMBER : UI_TEXT_MUTE, rowBg);
      drawAsciiRightPadded(292, 5 + y, "EN", 3, sel ? UI_AMBER : UI_TEXT_DIM, rowBg);
    #endif
  } else {
    drawText(92, y + 3, menuDesc(s, i), sel ? UI_TEXT_DIM : UI_TEXT_MUTE, rowBg);
    if (i < VIEW_CYCLE_COUNT) {
      // Quick-cycle position badge: 1/3, 2/3, 3/3
      char qBuf[6];
      snprintf(qBuf, sizeof(qBuf), "%u/%u", (unsigned)(i + 1), (unsigned)VIEW_CYCLE_COUNT);
      drawAsciiRightPadded(292, y + 5, qBuf, 3, sel ? acc : UI_TEXT_MUTE, rowBg);
    } else if (i == MENU_IDX_REMOTE) {
      // Two tiny dots representing the 2 tabs inside Remote Guide
      lcdFillRect(281, y + 8, 3, 3, sel ? acc : UI_TEXT_MUTE);
      lcdFillRect(287, y + 8, 3, 3, sel ? UI_TEXT_DIM : UI_BORDER);
    }
  }
  if (sel) drawAscii(298, y + 5, ">", acc, rowBg);
}

void drawMenuVisibleList() {
  lcdFillRect(8, 22, 304, 128, UI_BG);
  for (uint8_t slot = 0; slot < MENU_VISIBLE_ROWS; slot++) {
    uint8_t idx = menuScrollTop + slot;
    if (idx < MENU_ITEM_COUNT) drawMenuRow(idx, slot);
  }
  drawMenuGroupDivider();
  drawMenuScrollbar();
}

void drawViewMenu() {
  const LangStrings* s = &STR[currentLang];
  if (needsFullRedraw) {
    lcdFillScreen(UI_BG);
    drawTopBar(s->tMenu, UI_BLUE, VIEW_MENU);
    drawMenuVisibleList();
    drawCurrentFooter();
    prevMenuSelected = menuSelected;
    prevMenuScrollTop = menuScrollTop;
    needsFullRedraw = false;
  } else {
    drawTopBar(s->tMenu, UI_BLUE, VIEW_MENU);
    if (prevMenuScrollTop != menuScrollTop) {
      drawMenuVisibleList();
      prevMenuScrollTop = menuScrollTop;
      prevMenuSelected = menuSelected;
    } else if (prevMenuSelected != menuSelected) {
      if (prevMenuSelected >= menuScrollTop && prevMenuSelected < menuScrollTop + MENU_VISIBLE_ROWS) {
        drawMenuRow(prevMenuSelected, prevMenuSelected - menuScrollTop);
      }
      if (menuSelected >= menuScrollTop && menuSelected < menuScrollTop + MENU_VISIBLE_ROWS) {
        drawMenuRow(menuSelected, menuSelected - menuScrollTop);
      }
      prevMenuSelected = menuSelected;
    }
  }
}
