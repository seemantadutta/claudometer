/*
  Claudometer: shows Claude and Codex usage on a small desk screen
  ----------------------------------------------------------------
  Board    : Seeed XIAO ESP32-S3
  Screen   : 1.8" 128x160 SPI TFT, ST7735 driver

  SCREEN POWER
  VCC goes to 5V because J1 on the back of this screen board is open
  (checked 26 Dec 2026). A board with J1 shorted takes 3.3V only.

        XIAO pin        Screen pin
        D0  (GPIO1) --> RST
        D1  (GPIO2) --> CS
        D3  (GPIO4) --> D/C
        D10 (GPIO9) --> DIN
        D8  (GPIO7) --> CLK
        3V3         --> BL
        5V          --> VCC   (J1 open, see above)
        GND         --> GND

        D4  (GPIO5) --> button --> GND   (no resistor needed)

  WHAT IT DOES
  The PC sends one line of JSON over USB for each update (see README.md).
  The XIAO answers "OK" or "ERR <reason>". Lines that start with "#" are notes
  for a person reading the serial monitor. The PC app also reads "# view".

  Short press: next view (both, Claude, Codex)
  Long press : in or out of the screen test pages
*/

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>

#include "bugjump.h"
#include "bugriver.h"
#include "screens.h"
#include "usage.h"
#include "weather.h"

// ---------- Wiring ----------
constexpr uint8_t PIN_TFT_RST = D0;
constexpr uint8_t PIN_TFT_CS  = D1;
constexpr uint8_t PIN_TFT_DC  = D3;
constexpr uint8_t PIN_TFT_CLK = D8;
constexpr uint8_t PIN_TFT_DIN = D10;
constexpr uint8_t PIN_BUTTON  = D4;

// ---------- Two settings you may need to change ----------
// Coloured dots along an edge, or the frame is cut off?
// Try INITR_GREENTAB, then INITR_REDTAB.
constexpr uint8_t SCREEN_TYPE = INITR_BLACKTAB;

// Which way up the picture is when "flip" is off. The PC app can flip it, so this
// rarely needs a change. 1 and 3 are the landscape ways up.
constexpr uint8_t SCREEN_ROTATION = 1;

constexpr uint32_t DEBOUNCE_MS   = 25;
constexpr uint32_t LONG_PRESS_MS = 1000;
constexpr uint32_t GAME_FRAME_MS = 16;     // about 60 pictures each second

Adafruit_ST7735 tft(&SPI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

// Each picture is drawn here in memory, then sent to the screen in one go.
// The screen never shows a half-drawn picture, so it does not flicker.
GFXcanvas16 canvas(160, 128);

UsageState usage;
Settings   settings;
int64_t    heardAt = 0;             // when the PC last sent a good line
bool       testMode = false;
uint8_t    testPage = 0;
uint32_t   pressCount = 0;
bool       needsRedraw = true;
Motion     motion;                  // of the creature in the Claude and Codex views
BugJump    bugJump;
BugRiver   bugRiver;

// Makes the picture darker. The backlight is wired to 3V3 and stays on, so this
// changes the pixels. A colour that is not black never becomes black above 0%,
// so the smallest settings can still be read.
void dimCanvas(uint8_t percent) {
  const auto dim = [percent](uint16_t level) -> uint16_t {
    return (level * percent + 99) / 100;
  };
  uint16_t *pixel = canvas.getBuffer();
  for (int32_t i = 0; i < canvas.width() * canvas.height(); i++) {
    const uint16_t c = pixel[i];
    pixel[i] = dim(c >> 11) << 11 | dim(c >> 5 & 0x3F) << 5 | dim(c & 0x1F);
  }
}

void redraw() {
  needsRedraw = false;
  if (testMode) {
    drawTestPage(canvas, testPage, pressCount);   // always at full brightness
  } else if (settings.game != GameName::None) {
    const Creature player = settings.view == View::Codex ? Creature::Codex : Creature::Claude;
    if (settings.game == GameName::Jump) bugJump.draw(canvas, player);
    else                                 bugRiver.draw(canvas, player);
    if (settings.brightness < 100) dimCanvas(settings.brightness);
  } else {
    // The weather has no age on the screen, so it goes away when the PC is silent.
    const bool silent = nowSeconds() - heardAt >= OLD_AFTER_SECONDS;
    drawView(canvas, settings.view, usage, motion, silent ? Sky() : settings.sky);
    if (settings.brightness < 100) dimCanvas(settings.brightness);
  }
  tft.setRotation(settings.flip ? (SCREEN_ROTATION + 2) % 4 : SCREEN_ROTATION);
  tft.drawRGBBitmap(0, 0, canvas.getBuffer(), canvas.width(), canvas.height());
}

// ---------- Button ----------
enum class Press { None, Short, Long };

// A real button "bounces": it flickers between on and off for a few
// milliseconds. We accept a change only once it has held for 25 ms.
// A long press counts as soon as it is long enough. A short press counts when
// the button is let go, because only then do we know it was short.
Press readButton() {
  static bool     stable = HIGH;     // HIGH = not pressed (pull-up)
  static bool     lastRaw = HIGH;
  static uint32_t changedAt = 0;
  static uint32_t pressedAt = 0;
  static bool     longSent = false;

  const uint32_t now = millis();
  const bool raw = digitalRead(PIN_BUTTON);
  if (raw != lastRaw) {
    lastRaw = raw;
    changedAt = now;
  }
  if (raw != stable && now - changedAt >= DEBOUNCE_MS) {
    stable = raw;
    if (stable == LOW) {
      pressedAt = now;
      longSent = false;
    } else if (!longSent) {
      return Press::Short;
    }
  }
  if (stable == LOW && !longSent && now - pressedAt >= LONG_PRESS_MS) {
    longSent = true;
    return Press::Long;
  }
  return Press::None;
}

void handlePress(Press press) {
  if (press == Press::Long) {
    testMode = !testMode;
    testPage = 0;
    pressCount = 0;
    Serial.printf("# %s\n", testMode ? "test pages" : "live views");
  } else if (testMode) {
    pressCount++;
    testPage = (testPage + 1) % TEST_PAGE_COUNT;
    Serial.printf("# test page %u\n", testPage + 1);
  } else {
    const uint8_t next = (static_cast<uint8_t>(settings.view) + 1) % VIEW_COUNT;
    settings.view = static_cast<View>(next);
    Serial.printf("# view %s\n", VIEW_NAMES[next]);   // the PC app reads this note
  }
}

// ---------- Games ----------
// A new game opens its start picture. After that, each press counts.
void updateGame(GameName oldGame, uint8_t oldPresses) {
  const bool opens = settings.game != oldGame, pressed = settings.presses != oldPresses;
  bugRiver.keys = settings.keys;
  if (settings.game == GameName::Jump) {
    if (opens)        bugJump.open();
    else if (pressed) bugJump.press();
  } else if (settings.game == GameName::River) {
    if (opens)        bugRiver.open();
    else if (pressed) bugRiver.press();
  }
}

// ---------- USB: one line in, one answer out ----------
void handleLine(const char *line) {
  char error[80];
  const GameName oldGame = settings.game;
  const uint8_t  oldPresses = settings.presses;
  if (parseLine(line, usage, settings, error, sizeof(error))) {
    Serial.println("OK");
    heardAt = nowSeconds();
    updateGame(oldGame, oldPresses);
    needsRedraw = true;
  } else {
    // USB sends 64 bytes at a time, and the PC waits for more after a full packet.
    // An empty line ends an answer of exactly that length.
    if (Serial.printf("ERR %s\n", error) % 64 == 0) Serial.println();
  }
}

void readSerial() {
  static char   line[512];
  static size_t length = 0;
  static bool   tooLong = false;

  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n') {
      line[length] = '\0';
      if (tooLong)         Serial.println("ERR line too long");
      else if (length > 0) handleLine(line);
      length = 0;
      tooLong = false;
    } else if (c != '\r') {
      if (length < sizeof(line) - 1) line[length++] = c;
      else                           tooLong = true;
    }
  }
}

void setup() {
  Serial.setRxBufferSize(2048);      // room for lines that arrive while we draw
  Serial.begin(115200);
  Serial.setTxTimeoutMs(10);         // do not stall when no program is listening
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  SPI.begin(PIN_TFT_CLK, -1, PIN_TFT_DIN, -1);   // the screen never talks back
  tft.initR(SCREEN_TYPE);
  canvas.setTextWrap(false);
  redraw();
}

void loop() {
  static uint32_t drawnAt = 0;
  static uint32_t playedAt = 0;

  const Press press = readButton();
  if (press != Press::None) {
    handlePress(press);
    needsRedraw = true;
  }
  readSerial();                      // read every waiting line, then draw once

  if (settings.game != GameName::None && !testMode) {
    const uint32_t passed = millis() - playedAt;
    if (passed >= GAME_FRAME_MS) {
      playedAt += passed;
      if (settings.game == GameName::Jump) bugJump.advance(passed);
      else                                 bugRiver.advance(passed);
      redraw();
    }
    // Back to the usage when the PC app has stopped.
    if (nowSeconds() - heardAt >= OLD_AFTER_SECONDS) settings.game = GameName::None;
    return;
  }

  // The creature and the weather move for the first part of each minute, then rest.
  // This clock stops during the rest, so everything goes on from where it was.
  const uint32_t now = millis();
  const uint32_t movingMs = settings.animate * 1000UL;
  const uint32_t inMinute = now % 60000;
  const bool resting = inMinute >= movingMs;
  const uint32_t clock = now / 60000 * movingMs + min(inMinute, movingMs);
  const Motion nextMotion = creatureMotion(clock, resting);
  const uint32_t nextFrame = weatherFrame(settings.sky, clock);
  const uint32_t nextWind = windFrame(settings.sky, clock);
  if (nextMotion != motion || nextFrame != settings.sky.frame ||
      nextWind != settings.sky.windFrame) {
    motion = nextMotion;
    settings.sky.frame = nextFrame;
    settings.sky.windFrame = nextWind;
    if (!testMode && settings.view != View::SideBySide) needsRedraw = true;
  }

  // Once a second, so the countdowns and ages stay right.
  if (needsRedraw || millis() - drawnAt >= 1000) {
    drawnAt = millis();
    redraw();
  }
}
