#pragma once

#include <Adafruit_GFX.h>

#include "usage.h"

// The live views, in the order the button shows them.
enum class View : uint8_t { SideBySide, Claude, Codex };
constexpr uint8_t VIEW_COUNT = 3;
constexpr uint8_t TEST_PAGE_COUNT = 2;

// Each function draws a complete 160 x 128 picture.
void drawView(Adafruit_GFX &gfx, View view, const UsageState &state);
void drawTestPage(Adafruit_GFX &gfx, uint8_t page, uint32_t pressCount);
