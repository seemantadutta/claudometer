#pragma once

#include <Adafruit_GFX.h>

// The small pixel creatures in the Claude and Codex views.
enum class Creature : uint8_t { Claude, Codex };

enum class Pose : uint8_t { Stand, Walk, Blink, LookLeft, LookRight, Happy };

// What it wears or holds. The umbrella needs UMBRELLA_H more blocks above the creature.
enum class Outfit : uint8_t { None, Umbrella, Parka, Sunglasses };
constexpr int16_t UMBRELLA_H = 4;

// Both creatures are this many blocks wide and high.
constexpr int16_t CREATURE_W = 18;
constexpr int16_t CREATURE_H = 10;

// What the creature does at one moment. Draw again when it changes.
struct Motion {
  Pose     pose = Pose::Stand;
  uint32_t steps = 0;          // walked since the start, one pixel each

  bool operator!=(const Motion &other) const {
    return pose != other.pose || steps != other.steps;
  }
};

// It walks most of the time, and stops for a short act every few seconds. While it
// rests, it stands where it is.
Motion creatureMotion(uint32_t ms, bool resting);

// Draws it between `left` and `right`, where it walks to and fro and turns at the
// edges. `y` is the top. Each block is `size` pixels.
void drawCreature(Adafruit_GFX &gfx, Creature creature, Outfit outfit, const Motion &motion,
                  int16_t left, int16_t right, int16_t y, int16_t size, uint16_t colour);
