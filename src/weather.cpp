#include "weather.h"

#include <Arduino.h>

constexpr int16_t BLOCK   = 2;                    // pixels
constexpr int16_t COLUMNS = WEATHER_W / BLOCK;
constexpr int16_t ROWS    = WEATHER_H / BLOCK;

// y = sun, w = cloud, g = darker cloud, 1 and 2 = rays that light up in turn
static const char *const SUNNY[ROWS] = {
  "      11      ",
  "  2        2  ",
  "     yyyy     ",
  "    yyyyyy    ",
  " 1  yyyyyy  1 ",
  " 1  yyyyyy  1 ",
  "    yyyyyy    ",
  "     yyyy     ",
  "  2        2  ",
  "      11      ",
};

static const char *const PARTLY[ROWS] = {
  "     1        ",
  " 2       2    ",
  "    yyy       ",
  "   yyyyy      ",
  "1  yyyywww    ",
  "   yywwwwwww  ",
  "   wwwwwwwwww ",
  "  wwwwwwwwwww ",
  "  wwwwwwwwwww ",
  "   wwwwwwwww  ",
};

static const char *const OVERCAST[ROWS] = {
  "       ggg    ",
  "     ggggggg  ",
  "    ggggggggg ",
  "    wwwgggggg ",
  "  wwwwwwwgggg ",
  " wwwwwwwwwggg ",
  "wwwwwwwwwwwg  ",
  "wwwwwwwwwwww  ",
  "wwwwwwwwwwww  ",
  " wwwwwwwwww   ",
};

// The rain or snow falls through the empty rows.
static const char *const CLOUD[ROWS] = {
  "     www      ",
  "   wwwwwww    ",
  "  wwwwwwwwww  ",
  " wwwwwwwwwwww ",
  " wwwwwwwwwwww ",
  "  wwwwwwwwww  ",
  "              ",
  "              ",
  "              ",
  "              ",
};

constexpr uint16_t SUN  = 0xFE87;
constexpr uint16_t DIM  = 0x8B40;
constexpr uint16_t DROP = 0x3C9F;
constexpr uint16_t FLAKE = 0xFFFF;
constexpr uint16_t WIND = 0x9E7D;
constexpr uint16_t LIGHT_CLOUD = 0xD69A;
constexpr uint16_t DARK_CLOUD  = 0x7BEF;
constexpr uint16_t MOON      = 0xFF97;
constexpr uint16_t MOON_DARK = 0x39E8;     // the part that the sun does not light
constexpr uint16_t CRATER      = 0xC5B0;
constexpr uint16_t CRATER_DARK = 0x2124;

uint32_t weatherFrame(const Sky &sky, uint32_t ms) {
  if (sky.alert != Alert::None) return ms / 200;
  switch (sky.weather) {
    case Weather::Sunny:
    case Weather::Partly: return ms / 800;
    case Weather::Rain:   return ms / 100;
    case Weather::Snow:   return ms / 450;
    default:              return 0;          // nothing moves
  }
}

uint32_t windFrame(const Sky &sky, uint32_t ms) {
  return sky.windy && sky.weather != Weather::None ? ms / 100 : 0;
}

static uint16_t inkFor(char letter, uint32_t frame) {
  switch (letter) {
    case 'y': return SUN;
    case '1': return frame % 2 == 0 ? SUN : DIM;
    case '2': return frame % 2 == 0 ? DIM : SUN;
    case 'g': return DARK_CLOUD;
    default:  return LIGHT_CLOUD;
  }
}

static bool isCrater(int16_t column, int16_t row) {
  constexpr int8_t CRATERS[][2] = {{-2, -2}, {1, -2}, {1, -1}, {2, -1}, {-3, 0}, {-1, 1}, {-1, 2}, {2, 2}};
  for (const auto &crater : CRATERS) {
    if (crater[0] == column && crater[1] == row) return true;
  }
  return false;
}

// Draws a moon of `radius` blocks round the corner between four blocks. `drawBlock`
// puts one block on the screen.
template <typename DrawBlock>
static void drawMoon(int8_t phase, int16_t centreColumn, int16_t centreRow, int16_t radius,
                     DrawBlock drawBlock) {
  const float edge = cosf(phase * PI / 4);       // where the light ends: 1 is the rim
  for (int16_t row = -radius; row < radius; row++) {
    for (int16_t column = -radius; column < radius; column++) {
      const float dx = column + 0.5f, dy = row + 0.5f;
      const float space = radius * radius + 0.5f - dy * dy;
      if (dx * dx > space) continue;
      const float half = sqrtf(space);
      const bool lit = phase <= 4 ? dx > half * edge : dx < -half * edge;
      uint16_t ink = lit ? MOON : MOON_DARK;
      if (isCrater(column, row)) ink = lit ? CRATER : CRATER_DARK;
      drawBlock(centreColumn + column, centreRow + row, ink);
    }
  }
}

void drawWeather(Adafruit_GFX &gfx, const Sky &sky, int16_t x, int16_t y) {
  const uint32_t frame = sky.frame;
  const bool night = sky.moon >= 0;
  const auto block = [&](int16_t column, int16_t row, uint16_t ink) {
    gfx.fillRect(x + column * BLOCK, y + row * BLOCK, BLOCK, BLOCK, ink);
  };

  const char *const *picture;
  switch (sky.weather) {
    case Weather::Sunny:
      if (night) {
        drawMoon(sky.moon, 7, 5, 4, block);
        block(1, 1, frame % 2 == 0 ? FLAKE : DARK_CLOUD);      // three stars
        block(12, 3, frame % 2 == 0 ? DARK_CLOUD : FLAKE);
        block(2, 8, frame % 2 == 0 ? DARK_CLOUD : FLAKE);
        return;
      }
      picture = SUNNY;
      break;
    case Weather::Partly:   picture = PARTLY;   break;
    case Weather::Overcast: picture = OVERCAST; break;
    case Weather::Rain:
    case Weather::Snow:     picture = CLOUD;    break;
    default: return;
  }

  const bool moonBehind = night && sky.weather == Weather::Partly;
  if (moonBehind) drawMoon(sky.moon, 5, 3, 3, block);
  for (int16_t row = 0; row < ROWS; row++) {
    for (int16_t column = 0; column < COLUMNS; column++) {
      const char letter = picture[row][column];
      if (letter == ' ' || (moonBehind && letter != 'w')) continue;
      block(column, row, sky.weather == Weather::Rain ? DARK_CLOUD : inkFor(letter, frame));
    }
  }

  // Rain is a dark cloud with long, fast, blue streaks. Snow is a light cloud with
  // slow white flakes in the shape of a plus. Both start again below the cloud. The
  // wind blows them to the right.
  constexpr int16_t FALL_FROM = 6, FALL_ROWS = ROWS - FALL_FROM;
  constexpr uint8_t STARTS[] = {0, 2, 1, 3};
  for (int16_t i = 0; i < 4; i++) {
    const int16_t fallen = (frame + STARTS[i]) % FALL_ROWS;
    if (sky.weather == Weather::Rain) {
      const int16_t column = sky.windy ? 1 + 3 * i + fallen : 3 + 3 * i;
      block(column, FALL_FROM + fallen, DROP);
      if (fallen + 1 < FALL_ROWS) block(column + sky.windy, FALL_FROM + fallen + 1, DROP);
    } else if (sky.weather == Weather::Snow) {
      const int16_t drift = sky.windy ? 3 * fallen - 2 : (fallen % 2) * 2;
      const int16_t middleX = x + 5 + 6 * i + drift;
      const int16_t middleY = y + FALL_FROM * BLOCK + 1 + 2 * fallen;
      gfx.drawFastHLine(middleX - 1, middleY, 3, FLAKE);
      gfx.drawFastVLine(middleX, middleY - 1, 3, FLAKE);
    }
  }
}

void drawWind(Adafruit_GFX &gfx, const Sky &sky, int16_t left, int16_t right, int16_t y) {
  if (!sky.windy || sky.weather == Weather::None) return;
  // A gust is a long line with its front end curled up and back.
  static const char *const GUST[] = {
    "       ww ",
    "         w",
    "wwwwwwwww ",
  };
  constexpr int16_t GUST_ROWS = 3, GUST_COLUMNS = 10, GUSTS = 3;
  constexpr int16_t HEIGHTS[GUSTS] = {0, 14, 7};          // pixels below `y`
  const int16_t way = (right - left) / BLOCK + GUST_COLUMNS;
  for (int16_t gust = 0; gust < GUSTS; gust++) {
    const int16_t start = (sky.windFrame + gust * way / GUSTS) % way - GUST_COLUMNS;
    for (int16_t row = 0; row < GUST_ROWS; row++) {
      for (int16_t column = 0; column < GUST_COLUMNS; column++) {
        const int16_t x = left + (start + column) * BLOCK;
        if (GUST[row][column] != 'w' || x < left || x + BLOCK > right) continue;
        gfx.fillRect(x, y + HEIGHTS[gust] + row * BLOCK, BLOCK, BLOCK, WIND);
      }
    }
  }
}

// ---------- Alerts ----------
// t and d = funnel, r = roof, h = house, k = window, a = warning sign
static const char *const TORNADO[ROWS] = {
  "ttttttttt  aa ",
  "ddddddddd  aa ",
  " ttttttt   aa ",
  "  dddddd      ",
  "   ttttt   aa ",
  "   dddd       ",
  "    ttt       ",
  "    dd        ",
  "    tt        ",
  "   dddd       ",
};

// The water is drawn apart, because it moves.
static const char *const FLOOD[ROWS] = {
  "    r      aa ",
  "   rrr     aa ",
  "  rrrrr    aa ",
  " rrrrrrr      ",
  "  hhhhh    aa ",
  "  hkhkh       ",
  "  hhhhh       ",
  "              ",
  "              ",
  "              ",
};

uint16_t alertColour(Alert alert) {
  const bool warning = alert == Alert::TornadoWarning || alert == Alert::FloodWarning;
  return warning ? 0xF800 : 0xFE87;
}

void drawAlert(Adafruit_GFX &gfx, const Sky &sky, int16_t x, int16_t y) {
  const auto draw = [&](int16_t column, int16_t row, uint16_t ink) {
    gfx.fillRect(x + column * BLOCK, y + row * BLOCK, BLOCK, BLOCK, ink);
  };
  const bool tornado = sky.alert == Alert::TornadoWatch || sky.alert == Alert::TornadoWarning;
  const char *const *picture = tornado ? TORNADO : FLOOD;
  constexpr int8_t SWAY[] = {0, 1, 0, -1};                   // the lower part swings most
  for (int16_t row = 0; row < ROWS; row++) {
    for (int16_t column = 0; column < COLUMNS; column++) {
      uint16_t ink;
      int16_t sway = tornado && row > 3 ? SWAY[(sky.frame + row) % 4] : 0;
      switch (picture[row][column]) {
        case ' ': continue;
        case 't': ink = LIGHT_CLOUD; break;
        case 'd': ink = DARK_CLOUD;  break;
        case 'r': ink = 0xC2A8; break;
        case 'h': ink = LIGHT_CLOUD; break;
        case 'a': ink = alertColour(sky.alert); sway = 0; break;
        default:  ink = 0x0000; sway = 0; break;
      }
      draw(column + sway, row, ink);
    }
  }
  if (tornado) return;
  for (int16_t column = 0; column < COLUMNS; column++) {
    const bool crest = (column + sky.frame) % 4 < 2;
    if (crest) draw(column, 6, DROP);
    for (int16_t row = 7; row < ROWS; row++) {
      const bool light = row == 8 && (column + 40 - sky.frame % 4) % 4 == 0;
      draw(column, row, light ? WIND : DROP);
    }
  }
}
