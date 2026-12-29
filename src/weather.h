#pragma once

#include <Adafruit_GFX.h>

#include "usage.h"

constexpr int16_t WEATHER_W = 28;
constexpr int16_t WEATHER_H = 20;

// Rain and snow fall, the rays of the sun twinkle, and alerts move too. Draw again when
// this changes.
uint32_t weatherFrame(const Sky &sky, uint32_t ms);

// The same for the wind, which can blow in any weather.
uint32_t windFrame(const Sky &sky, uint32_t ms);

// Draws the picture for this weather with (x, y) as its top left corner. At night
// the moon, in its phase, takes the place of the sun.
void drawWeather(Adafruit_GFX &gfx, const Sky &sky, int16_t x, int16_t y);

// When it is windy, draws gusts that blow from `left` to `right`, over a weather
// picture with its top at `y`.
void drawWind(Adafruit_GFX &gfx, const Sky &sky, int16_t left, int16_t right, int16_t y);

// Yellow for a watch and red for a warning.
uint16_t alertColour(Alert alert);

// Draws a tornado or a flooded house with an exclamation mark, with (x, y) as its top left
// corner. It is as large as the weather picture.
void drawAlert(Adafruit_GFX &gfx, const Sky &sky, int16_t x, int16_t y);
