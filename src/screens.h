#pragma once

#include <Adafruit_GFX.h>

#include "creature.h"
#include "usage.h"

constexpr uint8_t TEST_PAGE_COUNT = 2;

// Each function draws a complete 160 x 128 picture.
void drawView(Adafruit_GFX &gfx, View view, const UsageState &state, const Motion &motion,
              const Sky &sky);
void drawTestPage(Adafruit_GFX &gfx, uint8_t page, uint32_t pressCount);
