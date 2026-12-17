#pragma once
#include <Arduino.h>

#ifndef HAS_CJK_FONT
  #if __has_include("cjk_font12.h")
    #define HAS_CJK_FONT 1
  #else
    #define HAS_CJK_FONT 0
  #endif
#endif

// ========================= Hardware Pins =========================
#define BUTTON_A GPIO_NUM_14   // BUTTON_2 (RTC_GPIO14, sleep wake pin)
#define BUTTON_B GPIO_NUM_0    // BUTTON_1 (strapping pin, not used for deep sleep wake)

#define LCD_BL    GPIO_NUM_38  // Backlight PWM
#define LCD_POWER GPIO_NUM_15  // LCD power enable
#define LCD_CS    GPIO_NUM_6   // OUT bank (0-31)
#define LCD_DC    GPIO_NUM_7   // OUT bank (0-31)
#define LCD_WR    GPIO_NUM_8   // OUT bank (0-31)
#define LCD_RD    GPIO_NUM_9
#define LCD_RES   GPIO_NUM_5

#define LCD_D0 GPIO_NUM_39     // OUT1 bank (32+)
#define LCD_D1 GPIO_NUM_40
#define LCD_D2 GPIO_NUM_41
#define LCD_D3 GPIO_NUM_42
#define LCD_D4 GPIO_NUM_45
#define LCD_D5 GPIO_NUM_46
#define LCD_D6 GPIO_NUM_47
#define LCD_D7 GPIO_NUM_48

// Battery ADC (GPIO1 / 1.0f; change to GPIO_NUM_4 / 2.0f if using onboard divider)
#define BAT_ADC_PIN         GPIO_NUM_1
#define BAT_VOLTAGE_DIVIDER 1.0f
#define BAT_MIN_V           3.0f
#define BAT_MAX_V           4.2f

// NTP servers (default UTC+8 Hong Kong / Taiwan)
#define NTP_SERVER_1        "pool.ntp.org"
#define NTP_SERVER_2        "time.google.com"
#define NTP_SERVER_3        "stdtime.gov.hk"
#define VALID_EPOCH_MIN     1700000000L

// World Clock catalog size (must match WORLD_CITIES entry count)
#define WC_CATALOG_COUNT 16

// ========================= Display Geometry =========================
#define LCD_WIDTH     320
#define LCD_HEIGHT    170
#define LCD_X_OFFSET  0
#define LCD_Y_OFFSET  35

// ========================= Theme Palette (RGB565) =========================
#define UI_BG         0x0000
#define UI_PANEL      0x10A3
#define UI_PANEL_SEL  0x1946
#define UI_BORDER     0x29A7
#define UI_TRACK      0x18C3

#define UI_TEXT       0xFFFF
#define UI_TEXT_DIM   0xAD55
#define UI_TEXT_MUTE  0x6B4D

#define UI_CYAN       0x06FF
#define UI_BLUE       0x44BF
#define UI_GREEN      0x2F4B
#define UI_AMBER      0xFDE0
#define UI_RED        0xF986
#define UI_PURPLE     0xB39F
#define UI_ORANGE     0xFBA0
#define UI_TEAL       0x0758  // Remote Control Guide (Menu-only)
#define UI_ROSE       0xFB53  // World Clock (Menu-only)
