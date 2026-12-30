#pragma once

#include <Adafruit_GFX.h>

#include "creature.h"

// What the games share.
enum class Phase : uint8_t { Ready, Running, Crashed, Over };

constexpr uint32_t OVER_MS = 600;          // presses just after the end do not start a new game

// The keys that are down, as the PC sends them.
constexpr uint8_t KEY_LEFT = 1, KEY_RIGHT = 2, KEY_UP = 4, KEY_DOWN = 8, KEY_FIRE = 16;

// The picture of a bug, two pixels for each block.
constexpr int16_t BUG_W = 14;
constexpr int16_t BUG_H = 10;
void drawBug(Adafruit_GFX &gfx, int16_t x, int16_t y);

uint16_t creatureColour(Creature creature);

// One line of text in the middle of the screen.
void centred(Adafruit_GFX &gfx, int16_t y, const char *words, uint16_t colour, uint8_t size);
