#include "weather.h"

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

uint32_t weatherFrame(Weather weather, uint32_t ms) {
  switch (weather) {
    case Weather::Sunny:
    case Weather::Partly: return ms / 800;
    case Weather::Rain:   return ms / 150;
    case Weather::Snow:   return ms / 450;
    default:              return 0;          // nothing moves
  }
}

static uint16_t inkFor(char letter, uint32_t frame) {
  switch (letter) {
    case 'y': return SUN;
    case '1': return frame % 2 == 0 ? SUN : DIM;
    case '2': return frame % 2 == 0 ? DIM : SUN;
    case 'g': return 0x7BEF;
    default:  return 0xD69A;
  }
}

void drawWeather(Adafruit_GFX &gfx, Weather weather, uint32_t frame, int16_t x, int16_t y) {
  const char *const *picture;
  switch (weather) {
    case Weather::Sunny:    picture = SUNNY;    break;
    case Weather::Partly:   picture = PARTLY;   break;
    case Weather::Overcast: picture = OVERCAST; break;
    case Weather::Rain:
    case Weather::Snow:     picture = CLOUD;    break;
    default: return;
  }
  const auto block = [&](int16_t column, int16_t row, uint16_t ink) {
    gfx.fillRect(x + column * BLOCK, y + row * BLOCK, BLOCK, BLOCK, ink);
  };
  for (int16_t row = 0; row < ROWS; row++) {
    for (int16_t column = 0; column < COLUMNS; column++) {
      const char letter = picture[row][column];
      if (letter != ' ') block(column, row, inkFor(letter, frame));
    }
  }

  // Each drop or flake falls four rows, then starts again below the cloud.
  constexpr int16_t FALL_FROM = 6, FALL_ROWS = ROWS - FALL_FROM;
  constexpr uint8_t STARTS[] = {0, 2, 1, 3, 0, 2};
  if (weather == Weather::Rain || weather == Weather::Snow) {
    for (int16_t i = 0; i < 6; i++) {
      const int16_t fallen = (frame + STARTS[i]) % FALL_ROWS;
      const int16_t column = 2 + 2 * i;
      if (weather == Weather::Rain) block(column, FALL_FROM + fallen, DROP);
      else block(column - fallen % 2, FALL_FROM + fallen, FLAKE);
    }
  }
}
