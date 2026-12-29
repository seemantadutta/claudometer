#include "screens.h"

#include "weather.h"

#include <Arduino.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

// ---------- Colours, as 16-bit RGB565 ----------
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
constexpr uint16_t BLACK  = rgb(0, 0, 0);
constexpr uint16_t WHITE  = rgb(255, 255, 255);
constexpr uint16_t RED    = rgb(255, 0, 0);
constexpr uint16_t GREEN  = rgb(0, 255, 0);
constexpr uint16_t BLUE   = rgb(0, 0, 255);
constexpr uint16_t YELLOW = rgb(255, 210, 60);
constexpr uint16_t GREY   = rgb(170, 170, 180);
constexpr uint16_t TRACK  = rgb(49, 52, 57);
constexpr uint16_t CLAUDE = rgb(250, 138, 90);
constexpr uint16_t CODEX  = rgb(90, 202, 250);

// A bar changes colour when its window is nearly used up.
constexpr uint8_t WARN_PERCENT   = 80;    // yellow from here
constexpr uint8_t ALMOST_PERCENT = 95;    // red from here

constexpr uint8_t CONTEXT_WARN_PERCENT   = 80;    // the same for the context
constexpr uint8_t CONTEXT_ALMOST_PERCENT = 90;

// ---------- Small drawing helpers ----------
static void text(Adafruit_GFX &gfx, int16_t x, int16_t y, const char *words,
                 uint16_t colour, uint8_t size = 1) {
  gfx.setFont();          // built-in font: each letter is 6 x 8 pixels
  gfx.setTextSize(size);
  gfx.setTextColor(colour);
  gfx.setCursor(x, y);
  gfx.print(words);
}

// The temperature, centred on `middle`. The built-in font has no degree sign that
// works at every size, so that is a small ring.
static void temperatureText(Adafruit_GFX &gfx, int16_t middle, int16_t y, const char *words,
                            uint8_t size, uint16_t colour) {
  const int16_t digits = strlen(words) - 1;
  if (digits < 1) return;
  const int16_t letter = 6 * size, ring = 2 * size + 2;
  const int16_t x = middle - (digits * letter + ring + letter) / 2;
  char number[6];
  strlcpy(number, words, sizeof(number));
  number[digits] = '\0';
  text(gfx, x, y, number, colour, size);
  gfx.drawRect(x + digits * letter, y, 2 * size, 2 * size, colour);
  text(gfx, x + digits * letter + ring, y, words + digits, colour, size);
}

static void textRight(Adafruit_GFX &gfx, int16_t right, int16_t y, const char *words,
                      uint16_t colour) {
  text(gfx, right - 6 * strlen(words), y, words, colour);
}

static void bar(Adafruit_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h,
                uint8_t percent, uint16_t colour) {
  const int16_t filled = w * percent / 100;
  gfx.fillRect(x, y, filled, h, colour);
  gfx.fillRect(x + filled, y, w - filled, h, TRACK);
}

// Draws in the big font, or in the small one when the big one is too wide.
// Returns where the words end.
static int16_t bigText(Adafruit_GFX &gfx, int16_t x, int16_t baseline, int16_t maxWidth,
                    const char *words, uint16_t colour,
                    const GFXfont *big, const GFXfont *small) {
  int16_t left, top;
  uint16_t w, h;
  gfx.setTextSize(1);
  gfx.setFont(big);
  gfx.getTextBounds(words, 0, 0, &left, &top, &w, &h);
  if (w > maxWidth) gfx.setFont(small);
  gfx.setTextColor(colour);
  gfx.setCursor(x, baseline);          // these fonts are placed by their baseline
  gfx.print(words);
  return gfx.getCursorX();
}

// ---------- Times in words ----------
static void timeLeft(char *out, size_t size, const UsageWindow &window) {
  if (!window.known || !window.resetKnown) {
    snprintf(out, size, "--");
    return;
  }
  const int64_t left = window.resetsAt - nowSeconds();
  if (left <= 0) {
    snprintf(out, size, "reset due");
    return;
  }
  const int days = left / 86400, hours = left % 86400 / 3600, minutes = left % 3600 / 60;
  if (days > 0)         snprintf(out, size, "%dd %dh", days, hours);
  else if (hours > 0)   snprintf(out, size, "%dh %dm", hours, minutes);
  else if (minutes > 0) snprintf(out, size, "%dm", minutes);
  else                  snprintf(out, size, "<1m");
}

static void ageInWords(char *out, size_t size, int64_t age) {
  if (age < 60)         snprintf(out, size, "now");
  else if (age < 3600)  snprintf(out, size, "%dm", (int)(age / 60));
  else if (age < 86400) snprintf(out, size, "%dh", (int)(age / 3600));
  else                  snprintf(out, size, "%dd", (int)(age / 86400));
}

// ---------- Live views ----------
// The words and colours for one service, shared by the small and large layouts.
// Old data keeps its numbers, but in grey and with a yellow age.
struct Look {
  char     percent[8], age[8], fiveHourLeft[16], sevenDay[12], sevenDayLeft[16];
  uint16_t number, fiveHourFill, sevenDayFill, ageColour;
  bool     old;
};

static uint16_t fillFor(const UsageWindow &window, uint16_t colour) {
  if (window.percent >= ALMOST_PERCENT) return RED;
  if (window.percent >= WARN_PERCENT)   return YELLOW;
  return colour;
}

static Look lookOf(const Usage &usage, uint16_t colour) {
  Look look;
  const int64_t age = nowSeconds() - usage.measuredAt;
  const bool old = age >= OLD_AFTER_SECONDS;
  if (usage.fiveHour.known) snprintf(look.percent, sizeof(look.percent), "%u%%", usage.fiveHour.percent);
  else                      snprintf(look.percent, sizeof(look.percent), "--");
  if (usage.sevenDay.known) snprintf(look.sevenDay, sizeof(look.sevenDay), "7d %u%%", usage.sevenDay.percent);
  else                      snprintf(look.sevenDay, sizeof(look.sevenDay), "7d --");
  ageInWords(look.age, sizeof(look.age), age);
  timeLeft(look.fiveHourLeft, sizeof(look.fiveHourLeft), usage.fiveHour);
  timeLeft(look.sevenDayLeft, sizeof(look.sevenDayLeft), usage.sevenDay);
  if (usage.sevenDay.resetKnown && usage.sevenDay.resetsAt > nowSeconds()) {
    strlcat(look.sevenDayLeft, " left", sizeof(look.sevenDayLeft));
  }
  look.old       = old;
  look.number    = old ? GREY : WHITE;
  look.fiveHourFill = old ? GREY : fillFor(usage.fiveHour, colour);
  look.sevenDayFill = old ? GREY : fillFor(usage.sevenDay, colour);
  look.ageColour = old ? YELLOW : GREY;
  return look;
}

static uint16_t contextColour(const Usage &usage, const Look &look) {
  if (look.old) return look.number;
  if (usage.contextUsed >= CONTEXT_ALMOST_PERCENT) return RED;
  if (usage.contextUsed >= CONTEXT_WARN_PERCENT)   return YELLOW;
  return look.number;
}

// Text with narrow spaces, for a line that is too long otherwise. Returns where it ends.
static int16_t tightText(Adafruit_GFX &gfx, int16_t x, int16_t y, const char *words,
                         uint16_t colour) {
  for (; *words; words++) {
    const char letter[2] = {*words, '\0'};
    if (*words != ' ') text(gfx, x, y, letter, colour);
    x += *words == ' ' ? 3 : 6;
  }
  return x;
}

static void drawColumn(Adafruit_GFX &gfx, int16_t x, const char *name, uint16_t colour,
                       const Usage &usage) {
  text(gfx, x, 5, name, colour);
  if (!usage.hasData) {
    text(gfx, x, 52, "waiting", GREY);
    text(gfx, x, 64, "for data", GREY);
    return;
  }

  const Look look = lookOf(usage, colour);
  textRight(gfx, x + 70, 5, look.age, look.ageColour);
  bigText(gfx, x - 2, 44, 72, look.percent, look.number, &FreeSansBold18pt7b, &FreeSansBold12pt7b);

  bar(gfx, x, 50, 69, 8, usage.fiveHour.percent, look.fiveHourFill);
  text(gfx, x, 63, "5h", GREY);
  if (usage.contextKnown) {
    char context[12];
    snprintf(context, sizeof(context), "Ctx: %u%%", usage.contextUsed);
    textRight(gfx, x + 70, 63, context, contextColour(usage, look));
  }
  // "Reset in 4h 54m" is wider than the column, so "in" is left out.
  const bool due = usage.fiveHour.resetKnown && usage.fiveHour.resetsAt <= nowSeconds();
  tightText(gfx, tightText(gfx, x, 73, "Reset ", GREY), 73, due ? "due" : look.fiveHourLeft,
            look.number);

  gfx.drawFastHLine(x, 87, 69, TRACK);

  text(gfx, x, 93, look.sevenDay, look.number);
  bar(gfx, x, 104, 69, 5, usage.sevenDay.percent, look.sevenDayFill);
  text(gfx, x, 114, look.sevenDayLeft, GREY);
}

// An alert takes the place of the weather and the wind.
static void drawSky(Adafruit_GFX &gfx, const Sky &sky, int16_t x, int16_t y, int16_t windFrom) {
  if (sky.alert != Alert::None) {
    drawAlert(gfx, sky, x, y);
    return;
  }
  drawWeather(gfx, sky, x, y);
  drawWind(gfx, sky, windFrom, 156, y);
}

// Two short lines in the title row, centred on `middle`.
static void alertText(Adafruit_GFX &gfx, int16_t middle, Alert alert) {
  const bool tornado = alert == Alert::TornadoWatch || alert == Alert::TornadoWarning;
  const bool warning = alert == Alert::TornadoWarning || alert == Alert::FloodWarning;
  const char *const lines[] = {tornado ? "TORNADO" : "FLOOD", warning ? "WARNING" : "WATCH"};
  for (int16_t i = 0; i < 2; i++) {
    text(gfx, middle - 3 * strlen(lines[i]), 3 + 9 * i, lines[i], alertColour(alert));
  }
}

// The creature walks in the space after the percentage, which ends at `numberEnd`,
// with the weather above it and the temperature in the title row. With "100%" there is
// no room, so the creature and the temperature change places. The creature is grey and
// stands still while the numbers are old.
static void placeCreature(Adafruit_GFX &gfx, int16_t numberEnd, int16_t nameEnd,
                          Creature creature, uint16_t colour, bool old, const Motion &motion,
                          const Sky &sky) {
  constexpr int16_t SIZE = 2;
  constexpr int16_t ROOM = 12;               // the least it needs to walk
  const Motion now = old ? Motion() : motion;
  const uint16_t ink = old ? GREY : colour;
  const int16_t weatherX = (numberEnd + 156 - WEATHER_W) / 2;
  Outfit outfit = Outfit::None;
  // An umbrella would hide the picture of an alert.
  if (sky.weather == Weather::Rain && sky.alert == Alert::None) outfit = Outfit::Umbrella;
  if (sky.weather == Weather::Snow)  outfit = Outfit::Parka;
  if (sky.weather == Weather::Sunny && sky.moon < 0) outfit = Outfit::Sunglasses;
  const int16_t titleMiddle = (nameEnd + 138) / 2;         // the age starts at 138
  if (156 - numberEnd >= SIZE * CREATURE_W + ROOM) {
    // The weather first, so that the umbrella hides the drops behind it.
    drawSky(gfx, sky, weatherX, 22, numberEnd);
    drawCreature(gfx, creature, outfit, now, numberEnd, 156, 45, SIZE, ink);
    if (sky.alert == Alert::None) temperatureText(gfx, titleMiddle, 5, sky.temperature, 2, WHITE);
    else                          alertText(gfx, titleMiddle, sky.alert);
  } else {
    const int16_t top = outfit == Outfit::Umbrella ? SIZE * UMBRELLA_H : 3;
    drawCreature(gfx, creature, outfit, now, nameEnd, 134, top, SIZE, ink);
    drawSky(gfx, sky, weatherX, 40, numberEnd);
    temperatureText(gfx, (numberEnd + 156) / 2, 28, sky.temperature, 1, WHITE);
  }
}

// One line such as "5h reset in 4h 56m   Ctx: 24%". It just fits with "Ctx: 100%".
static void resetAndContext(Adafruit_GFX &gfx, int16_t y, const Usage &usage, const Look &look) {
  const UsageWindow &window = usage.fiveHour;
  if (!window.known || !window.resetKnown) {
    tightText(gfx, tightText(gfx, 5, y, "5h reset ", GREY), y, "--", look.number);
  } else if (window.resetsAt <= nowSeconds()) {
    tightText(gfx, tightText(gfx, 5, y, "5h ", GREY), y, "reset due", look.number);
  } else {
    tightText(gfx, tightText(gfx, 5, y, "5h reset in ", GREY), y, look.fiveHourLeft, look.number);
  }
  if (!usage.contextKnown) return;
  char words[12];
  snprintf(words, sizeof(words), "Ctx: %u%%", usage.contextUsed);
  tightText(gfx, 156 - 6 * strlen(words) + 3, y, words, contextColour(usage, look));
}

static void drawLarge(Adafruit_GFX &gfx, const char *name, uint16_t colour, const Usage &usage,
                      Creature creature, const Motion &motion, const Sky &sky) {
  text(gfx, 5, 5, name, colour, 2);
  if (!usage.hasData) {
    text(gfx, 5, 60, "waiting for data", GREY);
    return;
  }

  const Look look = lookOf(usage, colour);
  textRight(gfx, 156, 8, look.age, look.ageColour);
  const int16_t end = bigText(gfx, 3, 62, 152, look.percent, look.number,
                              &FreeSansBold24pt7b, &FreeSansBold18pt7b);
  placeCreature(gfx, end + 2, 5 + 12 * strlen(name) + 4, creature, colour, look.old, motion,
                sky);

  bar(gfx, 5, 69, 150, 10, usage.fiveHour.percent, look.fiveHourFill);
  resetAndContext(gfx, 83, usage, look);

  gfx.drawFastHLine(5, 96, 150, TRACK);

  text(gfx, 5, 102, look.sevenDay, look.number);
  textRight(gfx, 156, 102, look.sevenDayLeft, GREY);
  bar(gfx, 5, 114, 150, 7, usage.sevenDay.percent, look.sevenDayFill);
}

void drawView(Adafruit_GFX &gfx, View view, const UsageState &state, const Motion &motion,
              const Sky &sky) {
  gfx.fillScreen(BLACK);
  switch (view) {
    case View::SideBySide:
      drawColumn(gfx, 5,  "CLAUDE", CLAUDE, state.claude);
      drawColumn(gfx, 86, "CODEX",  CODEX,  state.codex);
      gfx.drawFastVLine(79, 0, 128, TRACK);
      break;
    case View::Claude:
      drawLarge(gfx, "CLAUDE", CLAUDE, state.claude, Creature::Claude, motion, sky);
      break;
    case View::Codex:
      drawLarge(gfx, "CODEX", CODEX, state.codex, Creature::Codex, motion, sky);
      break;
  }
}

// ---------- Test page 1: is every pixel where it should be? ----------
static void drawEdgeTest(Adafruit_GFX &gfx, uint32_t pressCount) {
  gfx.drawRect(0, 0, gfx.width(), gfx.height(), GREEN);
  text(gfx, 4, 4, "TL", WHITE);
  text(gfx, gfx.width() - 16, 4, "TR", WHITE);
  text(gfx, 4, gfx.height() - 12, "BL", WHITE);
  text(gfx, gfx.width() - 16, gfx.height() - 12, "BR", WHITE);

  char words[24];
  snprintf(words, sizeof(words), "Screen %d x %d", gfx.width(), gfx.height());
  text(gfx, 20, 44, words, WHITE);
  text(gfx, 20, 60, "Hold button to exit", GREY);
  snprintf(words, sizeof(words), "Presses: %lu", (unsigned long)pressCount);
  text(gfx, 20, 76, words, YELLOW);
}

// ---------- Test page 2: are the colours right? ----------
static void drawColourTest(Adafruit_GFX &gfx) {
  struct Patch { const char *name; uint16_t colour; uint16_t ink; };
  const Patch patches[6] = {
    {"RED",    RED,    WHITE}, {"GREEN", GREEN, BLACK}, {"BLUE",  BLUE,  WHITE},
    {"YELLOW", YELLOW, BLACK}, {"WHITE", WHITE, BLACK}, {"BLACK", BLACK, WHITE},
  };
  for (int i = 0; i < 6; i++) {
    const int16_t x = (i % 3) * 53;
    const int16_t y = (i / 3) * 64;
    gfx.fillRect(x, y, 54, 64, patches[i].colour);
    text(gfx, x + 8, y + 28, patches[i].name, patches[i].ink);
  }
}

void drawTestPage(Adafruit_GFX &gfx, uint8_t page, uint32_t pressCount) {
  gfx.fillScreen(BLACK);
  if (page == 0) drawEdgeTest(gfx, pressCount);
  else           drawColourTest(gfx);
}
