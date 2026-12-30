#include "usage.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_timer.h>

const char *const VIEW_NAMES[VIEW_COUNT] = {"both", "claude", "codex"};
static const char *const WEATHER_NAMES[WEATHER_COUNT] = {"none", "sunny", "partly", "overcast", "rain",
                                                             "snow"};

static const char *const ALERT_NAMES[ALERT_COUNT] = {"none", "tornado_watch", "tornado_warning",
                                                     "flood_watch", "flood_warning"};

static const char *const GAME_NAMES[GAME_COUNT] = {"none", "jump", "river"};

int64_t nowSeconds() {
  return esp_timer_get_time() / 1000000;
}

// Generous upper limits, so a PC clock that is slightly out is still accepted.
constexpr uint32_t MAX_FIVE_HOUR_RESET = 6UL * 3600;
constexpr uint32_t MAX_SEVEN_DAY_RESET = 8UL * 24 * 3600;
constexpr uint32_t MAX_AGE             = 365UL * 24 * 3600;

static bool readPercent(JsonObjectConst from, const char *service, const char *key,
                        uint8_t &out, char *error, size_t errorSize) {
  const JsonVariantConst value = from[key];
  // Written this way round so that anything odd, such as NaN, is refused.
  if (!value.is<float>() || !(value.as<float>() >= 0 && value.as<float>() <= 100)) {
    snprintf(error, errorSize, "%s.%s must be 0 to 100", service, key);
    return false;
  }
  out = lroundf(value.as<float>());
  return true;
}

static bool readSeconds(JsonObjectConst from, const char *service, const char *key,
                        uint32_t max, uint32_t &out, char *error, size_t errorSize) {
  const JsonVariantConst value = from[key];
  if (!value.is<uint32_t>() || value.as<uint32_t>() > max) {
    snprintf(error, errorSize, "%s.%s must be whole seconds, 0 to %lu",
             service, key, (unsigned long)max);
    return false;
  }
  out = value.as<uint32_t>();
  return true;
}

// A window can be left out when the PC does not know it. Its reset time can be
// left out too, but a reset time without a percentage is a mistake.
static bool readWindow(JsonObjectConst from, const char *service, const char *key,
                       const char *resetKey, uint32_t maxReset, UsageWindow &out,
                       char *error, size_t errorSize) {
  const bool hasReset = !from[resetKey].isNull();
  if (from[key].isNull() && !hasReset) return true;
  if (!readPercent(from, service, key, out.percent, error, errorSize)) return false;
  out.known = true;
  if (!hasReset) return true;

  uint32_t reset;
  if (!readSeconds(from, service, resetKey, maxReset, reset, error, errorSize)) return false;
  out.resetKnown = true;
  out.resetsAt = nowSeconds() + reset;
  return true;
}

static bool readService(JsonVariantConst value, const char *service, Usage &out,
                        char *error, size_t errorSize) {
  if (!value.is<JsonObjectConst>()) {
    snprintf(error, errorSize, "%s must be an object", service);
    return false;
  }
  const JsonObjectConst from = value;

  Usage fresh;
  uint32_t age;
  if (!readWindow(from, service, "h5", "h5_reset", MAX_FIVE_HOUR_RESET, fresh.fiveHour, error, errorSize) ||
      !readWindow(from, service, "d7", "d7_reset", MAX_SEVEN_DAY_RESET, fresh.sevenDay, error, errorSize) ||
      !readSeconds(from, service, "age", MAX_AGE, age, error, errorSize)) {
    return false;
  }

  fresh.hasData = true;
  fresh.measuredAt = nowSeconds() - age;
  out = fresh;
  return true;
}

// Finds a word in a list of names, and gives its place in that list.
static bool readChoice(JsonVariantConst value, const char *const *names, uint8_t count,
                       const char *problem, uint8_t &out, char *error, size_t errorSize) {
  for (uint8_t i = 0; i < count; i++) {
    if (value == names[i]) {
      out = i;
      return true;
    }
  }
  snprintf(error, errorSize, "%s", problem);
  return false;
}

// A whole number of up to three digits with its unit, such as "72F" or "-5C".
static bool readTemperature(JsonVariantConst value, char (&out)[6], char *error, size_t errorSize) {
  const char *const words = value.is<const char *>() ? value.as<const char *>() : "?";
  const char *at = words;
  if (*at == '-') at++;
  int digits = 0;
  while (isdigit(*at)) at++, digits++;
  const bool good = digits >= 1 && digits <= 3 && (*at == 'C' || *at == 'F') && at[1] == '\0';
  if (!good && *words) {
    snprintf(error, errorSize, "temperature must be like 72F or -5C, or empty");
    return false;
  }
  strlcpy(out, words, sizeof(out));
  return true;
}

// A whole number from 0 to `max`.
static bool readNumber(JsonVariantConst value, const char *name, uint8_t max, uint8_t &out,
                       char *error, size_t errorSize) {
  if (!value.is<uint8_t>() || value.as<uint8_t>() > max) {
    snprintf(error, errorSize, "%s must be a whole number, 0 to %u", name, max);
    return false;
  }
  out = value.as<uint8_t>();
  return true;
}

static bool readBool(JsonVariantConst value, const char *name, bool &out, char *error, size_t errorSize) {
  if (!value.is<bool>()) {
    snprintf(error, errorSize, "%s must be true or false", name);
    return false;
  }
  out = value.as<bool>();
  return true;
}

bool parseLine(const char *line, UsageState &state, Settings &settings,
               char *error, size_t errorSize) {
  JsonDocument doc;
  const DeserializationError jsonError = deserializeJson(doc, line);
  if (jsonError) {
    snprintf(error, errorSize, "bad JSON: %s", jsonError.c_str());
    return false;
  }

  const JsonVariantConst claude = doc["claude"];
  const JsonVariantConst codex  = doc["codex"];
  const JsonVariantConst view       = doc["view"];
  const JsonVariantConst brightness = doc["brightness"];
  const JsonVariantConst flip       = doc["flip"];
  const JsonVariantConst weather    = doc["weather"];
  const JsonVariantConst animate    = doc["animate"];
  const JsonVariantConst temperature = doc["temperature"];
  const JsonVariantConst moon       = doc["moon"];
  const JsonVariantConst windy      = doc["windy"];
  const JsonVariantConst alert      = doc["alert"];
  const JsonVariantConst game       = doc["game"];
  const JsonVariantConst presses    = doc["presses"];
  const JsonVariantConst keys       = doc["keys"];
  if (claude.isUnbound() && codex.isUnbound() && view.isUnbound() &&
      brightness.isUnbound() && flip.isUnbound() && weather.isUnbound() &&
      animate.isUnbound() && temperature.isUnbound() && moon.isUnbound() &&
      windy.isUnbound() && alert.isUnbound() && game.isUnbound() &&
      presses.isUnbound() && keys.isUnbound()) {
    snprintf(error, errorSize, "nothing known in the message");
    return false;
  }

  // Work on a copy, so a line with one bad value changes nothing.
  UsageState fresh = state;
  Settings   chosen = settings;
  if (!claude.isUnbound() && !readService(claude, "claude", fresh.claude, error, errorSize)) return false;
  if (!codex.isUnbound()  && !readService(codex,  "codex",  fresh.codex,  error, errorSize)) return false;
  uint8_t choice;
  if (!view.isUnbound()) {
    if (!readChoice(view, VIEW_NAMES, VIEW_COUNT, "view must be both, claude or codex",
                    choice, error, errorSize)) return false;
    chosen.view = static_cast<View>(choice);
  }
  if (!weather.isUnbound()) {
    if (!readChoice(weather, WEATHER_NAMES, WEATHER_COUNT,
                    "weather must be none, sunny, partly, overcast, rain or snow",
                    choice, error, errorSize)) return false;
    chosen.sky.weather = static_cast<Weather>(choice);
  }
  if (!alert.isUnbound()) {
    if (!readChoice(alert, ALERT_NAMES, ALERT_COUNT,
                    "alert must be none, or tornado or flood with _watch or _warning",
                    choice, error, errorSize)) return false;
    chosen.sky.alert = static_cast<Alert>(choice);
  }
  if (!brightness.isUnbound() && !readNumber(brightness, "brightness", 100, chosen.brightness, error, errorSize)) return false;
  if (!flip.isUnbound() && !readBool(flip, "flip", chosen.flip, error, errorSize)) return false;
  if (!windy.isUnbound() && !readBool(windy, "windy", chosen.sky.windy, error, errorSize)) return false;
  if (!animate.isUnbound() && !readNumber(animate, "animate", 60, chosen.animate, error, errorSize)) return false;
  if (!game.isUnbound()) {
    if (!readChoice(game, GAME_NAMES, GAME_COUNT, "game must be none, jump or river",
                    choice, error, errorSize)) return false;
    chosen.game = static_cast<GameName>(choice);
  }
  if (!presses.isUnbound() && !readNumber(presses, "presses", 255, chosen.presses, error, errorSize)) return false;
  if (!keys.isUnbound() && !readNumber(keys, "keys", 31, chosen.keys, error, errorSize)) return false;
  if (!moon.isUnbound()) {
    if (!moon.is<int8_t>() || moon.as<int8_t>() < -1 || moon.as<int8_t>() > 7) {
      snprintf(error, errorSize, "moon must be a whole number, -1 to 7");
      return false;
    }
    chosen.sky.moon = moon.as<int8_t>();
  }
  if (!temperature.isUnbound() &&
      !readTemperature(temperature, chosen.sky.temperature, error, errorSize)) return false;
  state = fresh;
  settings = chosen;
  return true;
}
