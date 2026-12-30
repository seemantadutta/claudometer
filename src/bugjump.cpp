#include "bugjump.h"

#include <Arduino.h>

constexpr uint16_t BLACK  = 0x0000;
constexpr uint16_t WHITE  = 0xFFFF;
constexpr uint16_t GREY   = 0xAD56;
constexpr uint16_t DUST   = 0x528A;
constexpr uint16_t RED    = 0xF9A6;

constexpr int16_t SCREEN_W = 160;
constexpr int16_t GROUND_Y = 108;
constexpr int16_t RUNNER_X = 10;
constexpr int16_t SIZE     = 2;            // pixels for each block of a picture

// A jump lasts 600 ms and is 45 pixels high.
constexpr float JUMP_SPEED = 0.30f;
constexpr float GRAVITY    = 0.0010f;
constexpr uint32_t EARLY_PRESS_MS = 120;
constexpr uint32_t STEP_MS        = 10;
constexpr uint32_t CRASH_MS       = 1000;
constexpr uint32_t FIRST_BUG_MS   = 800;
constexpr uint16_t EXTRA_LIFE_AT  = 50;    // jumps
constexpr uint32_t EXTRA_SHOWN_MS = 1500;

// What can be hit is a little smaller than the pictures, so a near miss is a miss.
constexpr int16_t RUNNER_LEFT  = RUNNER_X + 8;
constexpr int16_t RUNNER_RIGHT = RUNNER_X + 28;
constexpr int16_t BUG_EDGE     = 2;

void BugJump::enter(Phase next) {
  phase = next;
  phaseMs = 0;
}

void BugJump::open() {
  const uint16_t keep = best;
  *this = BugJump();
  best = keep;
}

void BugJump::press() {
  if (phase == Phase::Running) {
    jumpWantedMs = EARLY_PRESS_MS;
  } else if (phase == Phase::Ready || (phase == Phase::Over && phaseMs >= OVER_MS)) {
    open();
    enter(Phase::Running);
    nextBugMs = FIRST_BUG_MS;
  }
}

float BugJump::speed() const {
  return min(100 + 4 * score, 190) / 1000.0f;
}

void BugJump::addBug() {
  for (Bug &bug : bugs) {
    if (bug.across) continue;
    bug = Bug();
    bug.x = SCREEN_W;
    bug.across = 1;
    const long kind = random(100);
    if (score >= 5 && kind < 30)       bug.high = 2;
    else if (score >= 10 && kind < 60) bug.across = 2;
    return;
  }
}

void BugJump::advance(uint32_t ms) {
  ms = min(ms, (uint32_t)100);             // after a long pause, do not jump ahead
  while (ms > 0) {
    const uint32_t part = min(ms, STEP_MS);
    step(part);
    ms -= part;
  }
}

void BugJump::step(uint32_t ms) {
  phaseMs += ms;
  if (phase == Phase::Crashed && phaseMs >= CRASH_MS) {     // goes on with an empty road
    for (Bug &bug : bugs) bug = Bug();
    height = rise = 0;
    jumpWantedMs = 0;
    nextBugMs = FIRST_BUG_MS;
    enter(Phase::Running);
  }
  if (phase != Phase::Running) return;
  extraMs -= min(extraMs, ms);

  if (jumpWantedMs > 0 && height <= 0) {
    rise = JUMP_SPEED;
    jumpWantedMs = 0;
  }
  jumpWantedMs -= min(jumpWantedMs, ms);
  height += rise * ms;
  rise -= GRAVITY * ms;
  if (height <= 0) height = rise = 0;

  const float moved = speed() * ms;
  distance += moved;
  if (nextBugMs <= ms) {
    addBug();
    nextBugMs = random(900, 1800);
  } else {
    nextBugMs -= ms;
  }

  for (Bug &bug : bugs) {
    if (!bug.across) continue;
    bug.x -= moved;
    const float right = bug.x + bug.across * BUG_W;
    if (bug.x + BUG_EDGE < RUNNER_RIGHT && right - BUG_EDGE > RUNNER_LEFT &&
        height < bug.high * BUG_H - BUG_EDGE) {
      best = max(best, score);
      lives--;
      enter(lives > 0 ? Phase::Crashed : Phase::Over);
      return;
    }
    if (!bug.passed && right < RUNNER_LEFT) {
      bug.passed = true;
      score++;
      if (score == EXTRA_LIFE_AT) {
        lives++;
        extraMs = EXTRA_SHOWN_MS;
      }
    }
    if (right < 0) bug.across = 0;
  }
}

// ---------- Drawing ----------
void BugJump::draw(Adafruit_GFX &gfx, Creature creature) const {
  gfx.fillScreen(BLACK);
  gfx.setFont();

  char words[24];
  gfx.setTextSize(1);
  gfx.setTextColor(GREY);
  gfx.setCursor(4, 4);
  gfx.printf("Best %u", best);
  for (uint8_t i = 0; i < lives; i++) gfx.fillRect(4 + i * 7, 15, 5, 5, creatureColour(creature));
  snprintf(words, sizeof(words), "%u", score);
  gfx.setTextSize(2);
  gfx.setTextColor(WHITE);
  gfx.setCursor(SCREEN_W - 2 - (int16_t)strlen(words) * 12, 4);
  gfx.print(words);

  // The marks under the ground move with it, so that you can see the speed.
  gfx.drawFastHLine(0, GROUND_Y, SCREEN_W, GREY);
  const int16_t offset = (uint32_t)distance % 40;
  for (int16_t x = -offset; x < SCREEN_W; x += 40) {
    gfx.drawFastHLine(x + 4, GROUND_Y + 6, 10, DUST);
    gfx.drawFastHLine(x + 26, GROUND_Y + 12, 6, DUST);
  }

  for (const Bug &bug : bugs) {
    for (uint8_t i = 0; i < bug.across; i++) {
      for (uint8_t j = 1; j <= bug.high; j++) drawBug(gfx, lroundf(bug.x) + i * BUG_W, GROUND_Y - j * BUG_H);
    }
  }

  Motion motion;
  if (phase == Phase::Over || phase == Phase::Crashed) {
    motion.pose = Pose::Blink;
  } else if (height > 0) {
    motion.pose = Pose::Happy;
  } else if (phase == Phase::Running) {
    motion.pose = Pose::Walk;
    motion.steps = (uint32_t)distance / 8 * 2;   // even, so that only its feet move
  }
  drawCreature(gfx, creature, Outfit::None, motion, RUNNER_X, RUNNER_X,
               GROUND_Y - CREATURE_H * SIZE - lroundf(height), SIZE,
               creatureColour(creature));

  if (phase == Phase::Ready) {
    centred(gfx, 32, "BUG JUMP", WHITE, 2);
    centred(gfx, 56, "Press Space to start", GREY, 1);
  } else if (phase == Phase::Over) {
    centred(gfx, 32, "GAME OVER", RED, 2);
    centred(gfx, 56, "Space to play again", GREY, 1);
  } else if (extraMs > 0) {
    centred(gfx, 26, "EXTRA LIFE", WHITE, 2);
  }
}
