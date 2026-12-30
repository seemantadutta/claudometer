#pragma once

#include <Adafruit_GFX.h>

#include "gamekit.h"

// The creature flies up a river. It shoots bugs, drinks coffee to stay awake, and breaks
// the wall at the end of each part of the river.
//
// Places along the river are in pixels from the start of the game, and grow upwards.
struct RiverThing {
  enum class Kind : uint8_t { None, Bug, Wasp, Coffee, Wall, Puff };
  Kind    kind = Kind::None;
  float   x = 0;             // left edge
  float   place = 0;         // bottom edge, along the river
  float   drift = 0;         // sideways, pixels each millisecond
  int32_t leftMs = 0;        // of a puff of smoke, or of drinking from a cup
  uint8_t hits = 0;          // on a wall
};

struct RiverShot {
  bool  flies = false;
  float x = 0, place = 0;
};

// The banks at one place. Between two of these, they are straight lines.
struct RiverBank {
  float left = 0, right = 0;
  float island = 0;          // half the width of an island in the middle, or 0
};

struct BugRiver {
  static constexpr uint8_t THINGS = 12, SHOTS = 3, BANKS = 8;

  Phase      phase = Phase::Ready;
  uint32_t   phaseMs = 0;
  uint32_t   score = 0;
  uint32_t   best = 0;       // since the board started
  uint8_t    lives = 3;
  uint8_t    level = 1;      // one more for each wall
  float      x = 0;          // left edge of the creature
  float      travel = 0;     // the place at the bottom of the screen
  float      speed = 0;      // pixels each millisecond
  float      awake = 1;      // 1 is full of coffee, 0 falls asleep
  uint32_t   drinkMs = 0;    // how much longer the coffee bar flashes
  uint8_t    keys = 0;
  bool       shotWanted = false;
  uint32_t   nextShotMs = 0;
  int32_t    banksMade = 0;
  int32_t    wallBank = 0;   // the number of the bank with the next wall
  int32_t    coffeeBank = 0; // the number of the bank with the last coffee
  RiverBank  banks[BANKS];
  RiverThing things[THINGS];
  RiverShot  shots[SHOTS];

  void open();
  void press();              // starts the game, or shoots
  void advance(uint32_t ms);
  void draw(Adafruit_GFX &gfx, Creature creature) const;
  RiverBank bankAt(float place) const;
  bool isWater(float place, float from, float to) const;

private:
  void enter(Phase next);
  void startPart();          // at the start of the game, and after a crash
  void addBank();
  void addThing(RiverThing::Kind kind, float x, float place, float drift = 0);
  void puff(float x, float place);
  void step(uint32_t ms);
  void moveThings(uint32_t ms);
  void moveShots(uint32_t ms);
  void crash();
};
