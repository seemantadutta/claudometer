#include "gamekit.h"

#include <Arduino.h>

static const char *const BUG[BUG_H / 2] = {
  " #   # ",
  "  ###  ",
  " #o#o# ",
  "#######",
  "# # # #",
};

void drawBug(Adafruit_GFX &gfx, int16_t x, int16_t y) {
  for (int16_t row = 0; row < BUG_H / 2; row++) {
    for (int16_t column = 0; column < BUG_W / 2; column++) {
      const char c = BUG[row][column];
      if (c != ' ') gfx.fillRect(x + column * 2, y + row * 2, 2, 2, c == 'o' ? 0xFFFF : 0xF9A6);
    }
  }
}

uint16_t creatureColour(Creature creature) {
  return creature == Creature::Claude ? 0xFC4B : 0x5E5F;
}

void centred(Adafruit_GFX &gfx, int16_t y, const char *words, uint16_t colour, uint8_t size) {
  gfx.setTextSize(size);
  gfx.setTextColor(colour);
  gfx.setCursor((gfx.width() - (int16_t)strlen(words) * 6 * size + size) / 2, y);
  gfx.print(words);
}
