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

// Reads one JSON line from the PC. When every value is good, it updates `state`
// and returns true. Otherwise it leaves `state` alone and puts the reason in
// `error`.
bool parseUsageLine(const char *line, UsageState &state, char *error, size_t errorSize);
