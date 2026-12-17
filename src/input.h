#pragma once
#include <stdint.h>

void initInput();
void resetInputStateAfterWake();
void pollButtons(uint32_t now);
