#include "bugriver.h"

#include <Arduino.h>

using Kind = RiverThing::Kind;

constexpr uint16_t BLACK  = 0x0000;
constexpr uint16_t WHITE  = 0xFFFF;
constexpr uint16_t GREY   = 0xAD56;
constexpr uint16_t TRACK  = 0x31A7;
constexpr uint16_t RED    = 0xF9A6;
constexpr uint16_t YELLOW = 0xFE87;
constexpr uint16_t COFFEE = 0x8A85;
constexpr uint16_t MORTAR = 0x5186;
constexpr uint16_t BRICK  = 0xC2A8;

// The land and the water change after each wall.
struct Colours { uint16_t land, plants, water, waves; };
static const Colours COLOURS[] = {
  {0x2C06, 0x1B04, 0x1A6F, 0x3375},       // grass
  {0xB48B, 0x8B47, 0x1B8F, 0x3C94},       // sand
  {0xC65A, 0x9D16, 0x1A2D, 0x3331},       // snow
  {0x49AC, 0x3109, 0x10A8, 0x298E},       // night
};

constexpr int32_t PUFF_MS = 300;
constexpr int16_t SCREEN_W = 160;
constexpr int16_t RIVER_H  = 114;          // the numbers are below it
constexpr int16_t RUNNER_Y = 92;
constexpr int16_t BANK_STEP = 32;          // between two banks
constexpr int32_t PART_BANKS = 22;         // from one wall to the next

constexpr float SIDE_SPEED = 0.090f;
constexpr float SHOT_SPEED = 0.200f;
constexpr uint32_t SHOT_EVERY_MS = 260;
constexpr float AWAKE_MS = 25000;          // from full to asleep
constexpr float DRINK_MS = 1000;           // from asleep to full
constexpr uint8_t  WALL_HITS = 3;          // to break a wall
constexpr int32_t  CUP_MS   = 600;         // to empty a cup
constexpr uint32_t FLASH_MS = 160;
constexpr uint32_t CRASH_MS = 1000;
constexpr uint32_t STEP_MS  = 10;

// The part of the creature that can be hit is a little smaller than its picture.
constexpr int16_t HIT_LEFT = 4, HIT_RIGHT = 14;
constexpr int16_t BANK_EDGE = 2;           // it can touch the land this much
constexpr float   HIT_LOW  = RIVER_H - RUNNER_Y - CREATURE_H + 1;   // above the bottom of the screen
constexpr float   HIT_HIGH = RIVER_H - RUNNER_Y - 1;

struct Size { int16_t w, h; };
static Size sizeOf(Kind kind) {
  switch (kind) {
    case Kind::Bug:    return {BUG_W, BUG_H};
    case Kind::Wasp:   return {13, 8};
    case Kind::Coffee: return {14, 15};
    case Kind::Wall:   return {SCREEN_W, 10};
    default:           return {12, 12};
  }
}

// ---------- The river ----------
RiverBank BugRiver::bankAt(float place) const {
  const float at = max(place, 0.0f) / BANK_STEP;
  const int32_t number = at;
  const float straight = at - number;
  const float part = straight * straight * (3 - 2 * straight);     // round bends, not corners
  const RiverBank &a = banks[number % BANKS], &b = banks[(number + 1) % BANKS];
  RiverBank between;
  between.left   = a.left   + (b.left   - a.left)   * part;
  between.right  = a.right  + (b.right  - a.right)  * part;
  between.island = a.island + (b.island - a.island) * part;
  return between;
}

bool BugRiver::isWater(float place, float from, float to) const {
  const RiverBank bank = bankAt(place);
  if (from < bank.left || to > bank.right) return false;
  const float middle = (bank.left + bank.right) / 2;
  return bank.island < 1 || to < middle - bank.island || from > middle + bank.island;
}

void BugRiver::addBank() {
  const int32_t number = banksMade++;
  const int32_t toWall = wallBank - number;
  RiverBank bank;
  if (number < 5) {                        // a wide and quiet start
    bank.left = 34;
    bank.right = 126;
    banks[number % BANKS] = bank;
    return;
  }
  const RiverBank &last = banks[(number - 1) % BANKS];
  const float lastMiddle = (last.left + last.right) / 2;
  const bool narrow = toWall <= 5 || toWall >= PART_BANKS - 1;   // near a wall, on both sides
  // The first parts of the river are wide, with gentle bends.
  const float bend = min(7 + 2 * level, 17);
  const float narrowest = max(74 - 4 * level, 54);
  const float middle = narrow ? constrain(lastMiddle, 40.0f, 120.0f) : lastMiddle + random(-24, 25);
  const float half = narrow ? narrowest / 2 : random(narrowest / 2, 70);
  bank.left  = constrain(constrain(middle - half, last.left - bend, last.left + bend), 6.0f, 154 - narrowest);
  bank.right = constrain(constrain(middle + half, last.right - bend, last.right + bend), bank.left + narrowest, 154.0f);
  const float width = bank.right - bank.left;
  if (!narrow && level >= 2 && toWall > 6 && width >= 100 && random(100) < 40) bank.island = min(width / 2 - 40, 22.0f);
  banks[number % BANKS] = bank;

  const float place = (number - 1) * BANK_STEP;      // both banks round it are known
  if (toWall == 0) {
    wallBank += PART_BANKS;
  } else if (toWall == 1) {
    addThing(Kind::Wall, 0, (number + 0.5f) * BANK_STEP);
  } else if (toWall > 1 && toWall < PART_BANKS - 1) {
    const bool drink = number - coffeeBank >= min(5 + level, 10);
    if (!drink && random(100) < max(50 - 10 * level, 20)) return;
    const RiverBank at = bankAt(place);
    const float centre = (at.left + at.right) / 2;
    // Beside an island, on one of its two sides.
    const bool leftSide = random(2);
    const float from = at.island >= 1 && !leftSide ? centre + at.island : at.left;
    const float to   = at.island >= 1 && leftSide  ? centre - at.island : at.right;
    const auto somewhere = [&](Kind kind) {
      const Size size = sizeOf(kind);
      for (uint8_t tries = 0; tries < 8; tries++) {        // the banks can be steep here
        const float other = from + random(max(1, (int)(to - from) - size.w));
        if (isWater(place, other, other + size.w) && isWater(place + size.h, other, other + size.w)) return other;
      }
      return (from + to - size.w) / 2;
    };
    if (drink) {
      coffeeBank = number;
      addThing(Kind::Coffee, somewhere(Kind::Coffee), place);
    } else if (level >= 2 && random(100) < 25) {
      addThing(Kind::Wasp, random(2) ? 0 : SCREEN_W - 13, place, random(2) ? 0.045f : -0.045f);
    } else {
      const float fast = random(100) < 50 ? 0 : min(10 + 4 * level, 34) / 1000.0f;
      addThing(Kind::Bug, somewhere(Kind::Bug), place, random(2) ? fast : -fast);
    }
  }
}

void BugRiver::addThing(Kind kind, float x, float place, float drift) {
  for (RiverThing &thing : things) {
    if (thing.kind != Kind::None) continue;
    thing.kind = kind;
    thing.x = x;
    thing.place = place;
    thing.drift = drift;
    thing.leftMs = kind == Kind::Coffee ? CUP_MS : PUFF_MS;
    thing.hits = 0;
    return;
  }
}

void BugRiver::puff(float x, float place) {
  addThing(Kind::Puff, x, place);
}

// ---------- The game ----------
void BugRiver::enter(Phase next) {
  phase = next;
  phaseMs = 0;
}

void BugRiver::startPart() {
  for (RiverThing &thing : things) thing = RiverThing();
  for (RiverShot &shot : shots) shot = RiverShot();
  travel = 0;
  speed = 0;
  awake = 1;
  drinkMs = 0;
  shotWanted = false;
  x = (SCREEN_W - CREATURE_W) / 2;
  banksMade = 0;
  coffeeBank = 0;
  wallBank = PART_BANKS;
  while (banksMade < BANKS - 2) addBank();
}

void BugRiver::open() {
  const uint32_t keep = best;
  const uint8_t down = keys;
  *this = BugRiver();
  best = keep;
  keys = down;
  startPart();
}

void BugRiver::press() {
  if (phase == Phase::Running) {
    shotWanted = true;
  } else if (phase == Phase::Ready || (phase == Phase::Over && phaseMs >= OVER_MS)) {
    open();
    enter(Phase::Running);
  }
}

void BugRiver::crash() {
  puff(x + 3, travel + HIT_LOW);
  lives--;
  best = max(best, score);
  enter(lives > 0 ? Phase::Crashed : Phase::Over);
}

void BugRiver::advance(uint32_t ms) {
  ms = min(ms, (uint32_t)100);             // after a long pause, do not jump ahead
  while (ms > 0) {
    const uint32_t part = min(ms, STEP_MS);
    step(part);
    ms -= part;
  }
}

void BugRiver::step(uint32_t ms) {
  phaseMs += ms;
  for (RiverThing &thing : things) {       // smoke goes on after a crash
    if (thing.kind != Kind::Puff) continue;
    thing.leftMs -= ms;
    if (thing.leftMs <= 0) thing.kind = Kind::None;
  }
  if (phase == Phase::Crashed && phaseMs >= CRASH_MS) {
    startPart();
    enter(Phase::Running);
  }
  if (phase != Phase::Running) return;

  // Up is faster and down is slower. The speed changes smoothly.
  float wanted = min(32 + 3 * level, 60) / 1000.0f;
  if (keys & KEY_UP)   wanted *= 1.7f;
  if (keys & KEY_DOWN) wanted *= 0.6f;
  speed += (wanted - speed) * min(1.0f, ms / 150.0f);
  travel += speed * ms;
  while ((banksMade - 2) * BANK_STEP < travel + RIVER_H + BANK_STEP) addBank();

  if (keys & KEY_LEFT)  x -= SIDE_SPEED * ms;
  if (keys & KEY_RIGHT) x += SIDE_SPEED * ms;

  nextShotMs -= min(nextShotMs, ms);
  if ((shotWanted || (keys & KEY_FIRE)) && nextShotMs == 0) {
    for (RiverShot &shot : shots) {
      if (shot.flies) continue;
      shot.flies = true;
      shot.x = x + CREATURE_W / 2 - 1;
      shot.place = travel + HIT_HIGH;
      nextShotMs = SHOT_EVERY_MS;
      break;
    }
    shotWanted = false;
  }

  awake -= ms / AWAKE_MS;
  drinkMs -= min(drinkMs, ms);
  moveThings(ms);
  moveShots(ms);
  if (phase != Phase::Running) return;     // it hit something
  if (awake <= 0 || !isWater(travel + HIT_LOW, x + HIT_LEFT + BANK_EDGE, x + HIT_RIGHT - BANK_EDGE) ||
      !isWater(travel + HIT_HIGH, x + HIT_LEFT + BANK_EDGE, x + HIT_RIGHT - BANK_EDGE)) {
    crash();
  }
}

void BugRiver::moveThings(uint32_t ms) {
  for (RiverThing &thing : things) {
    if (thing.kind == Kind::None) continue;
    const Size size = sizeOf(thing.kind);
    if (thing.place + size.h < travel) {   // below the screen
      thing.kind = Kind::None;
      continue;
    }
    if (thing.kind == Kind::Puff) continue;
    if (thing.place < travel + RIVER_H && thing.drift != 0) {     // only when you can see it
      const float next = thing.x + thing.drift * ms;
      if (thing.kind == Kind::Wasp) {      // flies over the land, and comes back
        thing.x = next;
        if (next < 0)                 thing.drift = fabsf(thing.drift);
        if (next > SCREEN_W - size.w) thing.drift = -fabsf(thing.drift);
      } else if (isWater(thing.place, next, next + size.w) &&
                 isWater(thing.place + size.h, next, next + size.w)) {
        thing.x = next;
      } else {
        thing.drift = -thing.drift;
      }
    }
    const bool touches = thing.x < x + HIT_RIGHT && thing.x + size.w > x + HIT_LEFT &&
                         thing.place < travel + HIT_HIGH && thing.place + size.h > travel + HIT_LOW;
    if (!touches) continue;
    if (thing.kind == Kind::Coffee) {
      awake = min(1.0f, awake + ms / DRINK_MS);
      drinkMs = FLASH_MS;
      thing.leftMs -= ms;
      if (thing.leftMs <= 0) thing.kind = Kind::None;
    } else {
      thing.kind = Kind::None;
      crash();
      return;
    }
  }
}

void BugRiver::moveShots(uint32_t ms) {
  for (RiverShot &shot : shots) {
    if (!shot.flies) continue;
    shot.place += SHOT_SPEED * ms;
    if (shot.place > travel + RIVER_H || !isWater(shot.place, shot.x, shot.x + 2)) {
      shot.flies = false;
      continue;
    }
    for (RiverThing &thing : things) {
      if (thing.kind == Kind::None || thing.kind == Kind::Puff) continue;
      const Size size = sizeOf(thing.kind);
      if (shot.x + 2 < thing.x || shot.x > thing.x + size.w ||
          shot.place + 4 < thing.place || shot.place > thing.place + size.h) continue;
      shot.flies = false;
      if (thing.kind == Kind::Wall && ++thing.hits < WALL_HITS) {
        puff(shot.x - 5, thing.place - 4);
        break;
      }
      switch (thing.kind) {
        case Kind::Bug:    score += 10; break;
        case Kind::Wasp:   score += 20; break;
        case Kind::Coffee: score += 5;  break;
        default:
          score += 50;
          level = min(level + 1, 99);
      }
      const float where = thing.kind == Kind::Wall ? shot.x - 5 : thing.x;
      const float place = thing.place;
      thing.kind = Kind::None;
      puff(where, place);
      break;
    }
  }
}

// ---------- Drawing ----------
static void drawPicture(Adafruit_GFX &gfx, int16_t x, int16_t y, const char *const *rows, int16_t count) {
  for (int16_t row = 0; row < count; row++) {
    for (int16_t column = 0; rows[row][column]; column++) {
      uint16_t ink;
      switch (rows[row][column]) {
        case 'w': ink = WHITE;  break;
        case 'y': ink = YELLOW; break;
        case 'k': ink = BLACK;  break;
        case 'c': ink = COFFEE; break;
        case 'g': ink = GREY;   break;
        default:  continue;
      }
      gfx.drawPixel(x + column, y + row, ink);
    }
  }
}

static const char *const WASP[] = {
  "  ww     ww  ",
  " wwww   wwww ",
  "  wwww wwww  ",
  "   wwwwwww   ",
  " yykkyykkyyy ",
  "yyykkyykkyyky",
  " yykkyykkyyy ",
  "   k  k  k   ",
};

static const char *const CUP[] = {
  "   g   g      ",
  "    g   g     ",
  "   g   g      ",
  "              ",
  "w         w   ",
  "w         w   ",
  "w         www ",
  "w         w ww",
  "w         w  w",
  "w         w ww",
  "w         www ",
  "w         w   ",
  "w         w   ",
  " wwwwwwwww    ",
};
constexpr int16_t CUP_TOP = 4, CUP_DEEP = 9, CUP_WIDE = 9;

// The coffee in the glass goes down while the creature drinks.
static void drawCup(Adafruit_GFX &gfx, int16_t x, int16_t y, int32_t leftMs) {
  const int16_t deep = (CUP_DEEP - 1) * max(leftMs, (int32_t)0) / CUP_MS;
  gfx.fillRect(x + 1, y + CUP_TOP, CUP_WIDE, CUP_DEEP, GREY);
  gfx.fillRect(x + 1, y + CUP_TOP + CUP_DEEP - deep, CUP_WIDE, deep, COFFEE);
  const bool steams = leftMs == CUP_MS;          // until the first sip
  drawPicture(gfx, x, y + (steams ? 0 : CUP_TOP), CUP + (steams ? 0 : CUP_TOP), steams ? 14 : 10);
}

static void drawWall(Adafruit_GFX &gfx, int16_t left, int16_t right, int16_t y) {
  gfx.fillRect(left, y, right - left, 10, MORTAR);
  for (int16_t row = 0; row < 3; row++) {
    for (int16_t x = left - (row % 2 ? 5 : 0); x < right; x += 10) {
      const int16_t from = max(x, left), to = min((int16_t)(x + 9), right);
      if (to > from) gfx.fillRect(from, y + 1 + row * 3, to - from, 2, BRICK);
    }
  }
}

void BugRiver::draw(Adafruit_GFX &gfx, Creature creature) const {
  const Colours &colours = COLOURS[(level - 1) % (sizeof(COLOURS) / sizeof(COLOURS[0]))];
  gfx.setFont();
  // The same whole pixel for everything, or things shake against the banks.
  const int32_t base = travel;
  const auto screenY = [&](float place) -> int16_t { return RIVER_H - ((int32_t)place - base); };

  gfx.fillRect(0, 0, SCREEN_W, RIVER_H, colours.land);
  for (int16_t y = 0; y < RIVER_H; y++) {
    const RiverBank bank = bankAt(base + RIVER_H - y);
    const int16_t left = bank.left, right = bank.right;
    gfx.drawFastHLine(left, y, right - left, colours.water);
    gfx.drawFastHLine(left - 2, y, 2, colours.plants);
    gfx.drawFastHLine(right, y, 2, colours.plants);
    if (bank.island >= 1) {
      const int16_t half = bank.island, middle = (left + right) / 2;
      gfx.drawFastHLine(middle - half, y, 2 * half, colours.land);
      gfx.drawPixel(middle - half, y, colours.plants);
      gfx.drawPixel(middle + half - 1, y, colours.plants);
    }
  }
  // Small marks that move with the land and the water, so that you can see the speed.
  for (int32_t mark = base / 9; mark <= (base + RIVER_H) / 9; mark++) {
    const uint32_t mixed = (uint32_t)mark * 2654435761u;
    const int16_t x = (mixed >> 16) % (SCREEN_W - 6);
    const int16_t y = screenY(mark * 9);
    if (y < 1 || y >= RIVER_H - 1) continue;
    if (isWater(mark * 9, x, x + 6)) gfx.drawFastHLine(x, y, 6, colours.waves);
    else                             gfx.fillRect(x, y - 1, 3, 2, colours.plants);
  }

  for (const RiverThing &thing : things) {
    if (thing.kind == Kind::None) continue;
    const int16_t x = lroundf(thing.x);
    const int16_t y = screenY(thing.place) - sizeOf(thing.kind).h;
    if (y >= RIVER_H) continue;
    switch (thing.kind) {
      case Kind::Bug:    drawBug(gfx, x, y); break;
      case Kind::Wasp:   drawPicture(gfx, x, y, WASP, 8); break;
      case Kind::Coffee: drawCup(gfx, x, y, thing.leftMs); break;
      case Kind::Wall: {
        const RiverBank bank = bankAt(thing.place + 5);
        drawWall(gfx, bank.left - 3, bank.right + 3, y);
        break;
      }
      default: {
        const int16_t wide = 2 + (PUFF_MS - thing.leftMs) / 50;
        gfx.drawCircle(x + 6, y + 6, wide, YELLOW);
        gfx.fillCircle(x + 6, y + 6, wide / 2, WHITE);
      }
    }
  }
  for (const RiverShot &shot : shots) {
    if (shot.flies) gfx.fillRect(lroundf(shot.x), screenY(shot.place) - 4, 2, 5, YELLOW);
  }

  if (phase == Phase::Ready || phase == Phase::Running) {
    const int16_t at = lroundf(x);
    Motion motion;
    if (keys & KEY_LEFT)       motion.pose = Pose::LookLeft;
    else if (keys & KEY_RIGHT) motion.pose = Pose::LookRight;
    // Its two flames are longer when it is faster.
    const int16_t flame = (keys & KEY_UP ? 6 : keys & KEY_DOWN ? 2 : 4) + phaseMs / 60 % 2;
    for (const int16_t foot : {4, 11}) {
      gfx.fillRect(at + foot, RUNNER_Y + CREATURE_H, 3, flame, YELLOW);
      gfx.drawFastVLine(at + foot + 1, RUNNER_Y + CREATURE_H, flame - 1, WHITE);
    }
    drawCreature(gfx, creature, Outfit::None, motion, at, at, RUNNER_Y, 1, creatureColour(creature));
  }

  // The numbers below the river.
  gfx.fillRect(0, RIVER_H, SCREEN_W, gfx.height() - RIVER_H, BLACK);
  gfx.setTextSize(1);
  gfx.setTextColor(GREY);
  gfx.setCursor(3, RIVER_H + 4);
  gfx.print("COFFEE");
  gfx.fillRect(42, RIVER_H + 4, 50, 7, TRACK);
  uint16_t bar = awake < 0.25f ? RED : YELLOW;
  if (drinkMs > 0 && phaseMs / 80 % 2) bar = WHITE;
  gfx.fillRect(42, RIVER_H + 4, lroundf(50 * constrain(awake, 0.0f, 1.0f)), 7, bar);
  for (uint8_t i = 0; i < lives; i++) gfx.fillRect(98 + i * 7, RIVER_H + 5, 5, 5, creatureColour(creature));
  char words[24];
  snprintf(words, sizeof(words), "%lu", (unsigned long)score);
  gfx.setTextColor(WHITE);
  gfx.setCursor(SCREEN_W - 2 - (int16_t)strlen(words) * 6, RIVER_H + 4);
  gfx.print(words);

  if (phase == Phase::Ready || phase == Phase::Over) {
    const bool over = phase == Phase::Over;
    gfx.fillRect(5, 20, 150, 48, BLACK);
    centred(gfx, 26, over ? "GAME OVER" : "BUG RIVER", over ? RED : WHITE, 2);
    snprintf(words, sizeof(words), "Best %lu", (unsigned long)best);
    centred(gfx, 45, over ? words : "Arrows fly, Space shoots", GREY, 1);
    centred(gfx, 56, over ? "Space to play again" : "Press Space to start", GREY, 1);
  }
}
