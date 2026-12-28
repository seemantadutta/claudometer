#include "creature.h"

constexpr uint16_t FACE  = 0x0000;     // black, the same as the background
constexpr uint16_t FUR   = 0xE73C;
constexpr uint16_t BOOTS = 0x8AA5;
constexpr uint16_t POLE  = 0xAD55;
constexpr uint16_t CLAUDE_CLOTHES = 0x14B1;    // the coat and the umbrella
constexpr uint16_t CODEX_CLOTHES  = 0xD9E8;

static const char *const CLAUDE_BODY[CREATURE_H] = {
  "   ############   ",
  "   ############   ",
  "   ############   ",
  "   ############   ",
  "   ############   ",      // the arms are drawn apart, because they move
  "   ############   ",
  "   ############   ",
  "   ############   ",
  "                  ",      // the legs are drawn apart too
  "                  ",
};

static const char *const CODEX_BODY[CREATURE_H] = {
  "      #####       ",
  "    #########     ",
  "  ##############  ",
  " ################ ",
  "##################",
  "##################",
  "##################",
  " ################ ",
  "  #####  ######   ",
  "                  ",      // the ends of its two feet are drawn apart
};

// ---------- Movement ----------
constexpr uint32_t ACT_EVERY_MS = 6000;
constexpr uint32_t ACT_STEP_MS  = 150;
constexpr uint32_t ACT_MS       = 1500;   // it stands still for this long
constexpr uint32_t WALK_STEP_MS = 100;

static Pose actPose(uint32_t cycle, uint32_t ms) {
  // One letter for each step: Blink, Left, Right, Happy. Anything else is standing.
  static const char *const ACTS[] = {"B", "LLLL.RRRR", "B.B", "B", "HHH.HHH"};
  constexpr uint32_t ACT_COUNT = sizeof(ACTS) / sizeof(ACTS[0]);

  const char *act = ACTS[cycle % ACT_COUNT];
  const uint32_t step = ms / ACT_STEP_MS;
  if (step >= strlen(act)) return Pose::Stand;
  switch (act[step]) {
    case 'B': return Pose::Blink;
    case 'L': return Pose::LookLeft;
    case 'R': return Pose::LookRight;
    case 'H': return Pose::Happy;
    default:  return Pose::Stand;
  }
}

Motion creatureMotion(uint32_t ms, bool resting) {
  const uint32_t cycle = ms / ACT_EVERY_MS;
  const uint32_t inCycle = ms % ACT_EVERY_MS;
  Motion motion;
  motion.steps = cycle * ((ACT_EVERY_MS - ACT_MS) / WALK_STEP_MS);
  if (resting) {
    motion.pose = Pose::Stand;
    if (inCycle > ACT_MS) motion.steps += (inCycle - ACT_MS) / WALK_STEP_MS;
  } else if (inCycle < ACT_MS) {
    motion.pose = actPose(cycle, inCycle);
  } else {
    motion.pose = Pose::Walk;
    motion.steps += (inCycle - ACT_MS) / WALK_STEP_MS;
  }
  return motion;
}

// ---------- Drawing ----------
// The opening of the hood. The fur is the ring of blocks round it.
struct Hood { int16_t left, right, top, bottom; };
constexpr Hood CLAUDE_HOOD = {5, 12, 2, 4};
constexpr Hood CODEX_HOOD  = {4, 13, 2, 6};

static uint16_t parkaInk(const Hood &hood, int16_t column, int16_t row, uint16_t skin,
                         uint16_t coat) {
  const auto within = [&](int16_t edge) {
    return column >= hood.left - edge && column <= hood.right + edge &&
           row >= hood.top - edge && row <= hood.bottom + edge;
  };
  if (within(0)) return skin;
  return within(1) ? FUR : coat;
}

void drawCreature(Adafruit_GFX &gfx, Creature creature, Outfit outfit, const Motion &motion,
                  int16_t left, int16_t right, int16_t y, int16_t size, uint16_t colour) {
  const Pose pose = motion.pose;

  // There and back again: the second half of the way counts down.
  const int16_t room = max(1, right - left - CREATURE_W * size);
  const int16_t way = motion.steps % (2 * room);
  const bool goesRight = way < room;
  const int16_t x = left + (goesRight ? way : 2 * room - way);
  const auto blocks = [&](int16_t column, int16_t row, int16_t w, int16_t h, uint16_t ink) {
    gfx.fillRect(x + column * size, y + row * size, w * size, h * size, ink);
  };

  const bool isClaude = creature == Creature::Claude;
  const bool parka = outfit == Outfit::Parka;
  const uint16_t clothes = isClaude ? CLAUDE_CLOTHES : CODEX_CLOTHES;
  const Hood &hood = isClaude ? CLAUDE_HOOD : CODEX_HOOD;
  const char *const *body = isClaude ? CLAUDE_BODY : CODEX_BODY;
  for (int16_t row = 0; row < CREATURE_H; row++) {
    for (int16_t column = 0; column < CREATURE_W; column++) {
      if (body[row][column] != '#') continue;
      blocks(column, row, 1, 1, parka ? parkaInk(hood, column, row, colour, clothes) : colour);
    }
  }

  int16_t look = 0;
  if (pose == Pose::LookLeft)  look = -1;
  if (pose == Pose::LookRight) look = 1;
  if (pose == Pose::Walk)      look = goesRight ? 1 : -1;

  // While it walks, one foot of each pair is off the ground, in turn.
  const bool walks = pose == Pose::Walk;
  const bool firstUp  = walks && motion.steps / 2 % 2 == 0;
  const bool secondUp = walks && !firstUp;
  const uint16_t limbs = parka ? clothes : colour;

  if (outfit == Outfit::Umbrella) {
    blocks(6, -4, 6, 1, clothes);
    blocks(3, -3, 12, 1, clothes);
    blocks(1, -2, 16, 1, clothes);
    blocks(16, -1, 1, 6, POLE);                                // down to its hand
  }
  const bool shades = outfit == Outfit::Sunglasses;
  // Two lenses with a bridge. The shine jumps across a lens instead of a blink.
  const auto sunglasses = [&](int16_t first, int16_t second, int16_t row) {
    blocks(first + look, row, second + 4 - first, 1, FACE);
    for (const int16_t lens : {first, second}) {
      blocks(lens + look, row, 4, 3, FACE);
      blocks(lens + look + (pose == Pose::Blink ? 2 : 1), row + 1, 1, 1, FUR);
    }
  };

  if (isClaude) {
    const int16_t arms = pose == Pose::Happy ? 1 : 4;          // up, or at its sides
    blocks(1, arms, 2, 2, limbs);
    blocks(15, arms, 2, 2, limbs);
    for (const int16_t leg : {4, 11}) {
      blocks(leg,     8, 1, firstUp  ? 1 : 2, colour);
      blocks(leg + 2, 8, 1, secondUp ? 1 : 2, colour);
      if (parka) {
        blocks(leg - 1, firstUp  ? 8 : 9, 2, 1, BOOTS);
        blocks(leg + 2, secondUp ? 8 : 9, 2, 1, BOOTS);
      }
    }
    if (shades) {
      sunglasses(4, 10, 2);
      return;
    }
    for (const int16_t eye : {5, 12}) {
      if (pose == Pose::Blink) blocks(eye, 3, 1, 1, FACE);
      else                     blocks(eye + look, 2, 1, 2, FACE);
    }
    return;
  }

  if (parka) {
    blocks(3,  firstUp  ? 8 : 9, 4, 1, BOOTS);
    blocks(10, secondUp ? 8 : 9, 4, 1, BOOTS);
  } else {
    if (!firstUp)  blocks(3, 9, 3, 1, colour);
    if (!secondUp) blocks(10, 9, 4, 1, colour);
  }
  if (shades) {
    sunglasses(4, 10, 2);
    blocks((pose == Pose::Happy ? 6 : 7) + look, 6, pose == Pose::Happy ? 5 : 3, 1, FACE);   // the mouth
  } else if (pose == Pose::Happy) {                            // ^ ^
    for (const int16_t eye : {5, 10}) {
      blocks(eye, 4, 1, 1, FACE);
      blocks(eye + 1, 3, 1, 1, FACE);
      blocks(eye + 2, 4, 1, 1, FACE);
    }
  } else {                                                     // >_
    for (int16_t i = 0; i < 5; i++) blocks(5 + look + (i < 3 ? i : 4 - i), 2 + i, 1, 1, FACE);
    if (pose != Pose::Blink) blocks(9 + look, 6, 4, 1, FACE);
  }
}
