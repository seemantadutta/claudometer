#pragma once

#include <Adafruit_GFX.h>

#include "usage.h"

constexpr int16_t WEATHER_W = 28;
constexpr int16_t WEATHER_H = 20;

// Rain and snow fall, and the rays of the sun twinkle. Draw again when this changes.
uint32_t weatherFrame(Weather weather, uint32_t ms);

// Draws the picture for this weather with (x, y) as its top left corner.
void drawWeather(Adafruit_GFX &gfx, Weather weather, uint32_t frame, int16_t x, int16_t y);
