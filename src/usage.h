#pragma once

#include <stddef.h>
#include <stdint.h>

// One usage window: how much is used, and when it starts again.
struct UsageWindow {
  bool    known = false;       // the PC does not always know both windows
  bool    resetKnown = false;
  uint8_t percent = 0;
  int64_t resetsAt = 0;        // on the nowSeconds() clock
};

// Everything we know about one service.
struct Usage {
  bool        hasData = false;
  UsageWindow fiveHour;
  UsageWindow sevenDay;
  int64_t     measuredAt = 0;  // on the nowSeconds() clock, can be negative
};

struct UsageState {
  Usage claude;
  Usage codex;
};

// Seconds since the XIAO started. 64-bit, so it never wraps round.
int64_t nowSeconds();

// Data older than this is drawn as old.
constexpr int64_t OLD_AFTER_SECONDS = 5 * 60;

// The live views, in the order the button shows them.
enum class View : uint8_t { SideBySide, Claude, Codex };
constexpr uint8_t VIEW_COUNT = 3;
extern const char *const VIEW_NAMES[VIEW_COUNT];   // the names used over USB

enum class Weather : uint8_t { None, Sunny, Partly, Overcast, Rain, Snow };
constexpr uint8_t WEATHER_COUNT = 6;

// Official alerts. A watch means that it can happen, a warning that it does.
enum class Alert : uint8_t { None, TornadoWatch, TornadoWarning, FloodWatch, FloodWarning };
constexpr uint8_t ALERT_COUNT = 5;

struct Sky {
  Weather weather = Weather::None;
  char    temperature[6] = "";   // such as "72F" or "-5C", empty when not known
  int8_t  moon = -1;             // at night 0 (new) to 7, where 4 is full, or -1 by day
  bool    windy = false;         // on top of any weather
  Alert   alert = Alert::None;   // shown in place of the weather picture
  uint32_t frame = 0;            // which picture of the moving weather to draw
  uint32_t windFrame = 0;        // the same for the wind
};

enum class GameName : uint8_t { None, Jump, River };
constexpr uint8_t GAME_COUNT = 3;

// What the PC sets, apart from the usage.
struct Settings {
  View    view = View::SideBySide;
  uint8_t brightness = 100;    // percent, 0 is off
  Sky     sky;
  uint8_t animate = 30;        // seconds of movement in each minute: 0 is never, 60 always
  bool    flip = false;        // picture upside down, for a board mounted the other way up
  GameName game = GameName::None;   // on the screen in place of the usage
  uint8_t presses = 0;         // a count for the game, each change starts it, jumps or shoots
  uint8_t keys = 0;            // the keys that are down, see gamekit.h
};

// Reads one JSON line from the PC. When every value is good, it updates `state`
// and `settings` and returns true. Otherwise it leaves both alone and puts the
// reason in `error`.
bool parseLine(const char *line, UsageState &state, Settings &settings,
               char *error, size_t errorSize);
