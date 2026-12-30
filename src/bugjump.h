#pragma once

#include <Adafruit_GFX.h>

#include "gamekit.h"

// A small game: the creature runs, and jumps over bugs. The PC sends the jumps.
constexpr uint8_t MAX_BUGS = 4;

struct Bug {
  float   x = 0;             // left edge, in pixels
  uint8_t across = 0;        // 1 or 2 bugs side by side, or 0 when this place is free
  uint8_t high = 1;          // 1 or 2 bugs on top of each other
  bool    passed = false;    // counted in the score
};

struct BugJump {
  Phase    phase = Phase::Ready;
  uint32_t phaseMs = 0;      // time in this phase
  float    height = 0;       // of the feet above the ground, in pixels
  float    rise = 0;         // pixels each millisecond, down is negative
  uint32_t jumpWantedMs = 0; // a press just before the landing still counts for this long
  float    distance = 0;     // run so far, in pixels
  uint32_t nextBugMs = 0;
  Bug      bugs[MAX_BUGS];
  uint16_t score = 0;        // bugs jumped over
  uint8_t  lives = 3;
  uint32_t extraMs = 0;      // how much longer to show that there is an extra life
  uint16_t best = 0;         // since the board started

  void open();               // shows the start picture
  void press();              // starts the game, or jumps
  void advance(uint32_t ms);
  void draw(Adafruit_GFX &gfx, Creature creature) const;

private:
  void enter(Phase next);
  void step(uint32_t ms);
  void addBug();
  float speed() const;       // pixels each millisecond
};
