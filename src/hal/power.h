#pragma once
#include <stdint.h>

void readBattery();
void wakeBacklight(uint32_t now);
void cycleBrightnessPreset();
void updateBacklight(uint32_t now);
void waitButtonsReleased(uint32_t maxMs);
void enterSleep();
