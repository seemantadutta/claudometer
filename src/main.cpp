/*
  Claudo-meter: screen, button and USB test for the breadboard
  ------------------------------------------------------------
  Board    : Seeed XIAO ESP32-S3   (Tools > Board > esp32 > XIAO_ESP32S3)
  Screen   : 1.8" 128x160 SPI TFT, ST7735 driver
  Libraries: Adafruit GFX, Adafruit ST7735 and ST7789 (Library Manager)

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
  Page 1: edge test    a frame, four corner labels, a press counter
  Page 2: colour test  red, green, blue, yellow, white and black patches
  Page 3: sample view  the real side-by-side layout, with made-up numbers
  Press the button to go to the next page.
  Type a line in the Serial Monitor (115200 baud) and the XIAO sends it back.
*/

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <SPI.h>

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

// Picture upside down? Change 1 to 3. (0 and 2 are the portrait ways up.)
constexpr uint8_t SCREEN_ROTATION = 1;

// ---------- Colours, as 16-bit RGB565 ----------
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
constexpr uint16_t BLACK  = rgb(0, 0, 0);
constexpr uint16_t WHITE  = rgb(255, 255, 255);
constexpr uint16_t RED    = rgb(255, 0, 0);
constexpr uint16_t GREEN  = rgb(0, 255, 0);
constexpr uint16_t BLUE   = rgb(0, 0, 255);
constexpr uint16_t YELLOW = rgb(255, 210, 60);
constexpr uint16_t GREY   = rgb(170, 170, 180);
constexpr uint16_t TRACK  = rgb(49, 52, 57);
constexpr uint16_t CLAUDE = rgb(250, 138, 90);
constexpr uint16_t CODEX  = rgb(90, 202, 250);

Adafruit_ST7735 tft(&SPI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

constexpr uint8_t PAGE_COUNT = 3;
uint8_t  page = 0;
uint32_t pressCount = 0;

// ---------- Small drawing helpers ----------
void text(int16_t x, int16_t y, const char *words, uint16_t colour) {
  tft.setFont();          // built-in font: each letter is 6 x 8 pixels
  tft.setTextSize(1);
  tft.setTextColor(colour);
  tft.setCursor(x, y);
  tft.print(words);
}

void bar(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t percent, uint16_t colour) {
  const int16_t filled = w * percent / 100;
  tft.fillRect(x, y, filled, h, colour);
  tft.fillRect(x + filled, y, w - filled, h, TRACK);
}

// ---------- Page 1: is every pixel where it should be? ----------
void drawPressCount() {
  char words[24];
  snprintf(words, sizeof(words), "Presses: %lu", (unsigned long)pressCount);
  tft.fillRect(20, 76, 120, 8, BLACK);
  text(20, 76, words, YELLOW);
}

void drawEdgeTest() {
  tft.drawRect(0, 0, tft.width(), tft.height(), GREEN);
  text(4, 4, "TL", WHITE);
  text(tft.width() - 16, 4, "TR", WHITE);
  text(4, tft.height() - 12, "BL", WHITE);
  text(tft.width() - 16, tft.height() - 12, "BR", WHITE);

  char words[24];
  snprintf(words, sizeof(words), "Screen %d x %d", tft.width(), tft.height());
  text(20, 44, words, WHITE);
  text(20, 60, "Press the button", GREY);
  drawPressCount();
}

// ---------- Page 2: are the colours right? ----------
void drawColourTest() {
  struct Patch { const char *name; uint16_t colour; uint16_t ink; };
  const Patch patches[6] = {
    {"RED",    RED,    WHITE}, {"GREEN", GREEN, BLACK}, {"BLUE",  BLUE,  WHITE},
    {"YELLOW", YELLOW, BLACK}, {"WHITE", WHITE, BLACK}, {"BLACK", BLACK, WHITE},
  };
  for (int i = 0; i < 6; i++) {
    const int16_t x = (i % 3) * 53;
    const int16_t y = (i / 3) * 64;
    tft.fillRect(x, y, 54, 64, patches[i].colour);
    text(x + 8, y + 28, patches[i].name, patches[i].ink);
  }
}

// ---------- Page 3: the chosen layout, with made-up numbers ----------
void drawColumn(int16_t x, const char *name, const char *age, uint16_t colour,
                uint8_t fiveHour, const char *fiveHourReset,
                uint8_t sevenDay, const char *sevenDayReset) {
  char words[16];

  text(x, 5, name, colour);
  text(x + 70 - 6 * strlen(age), 5, age, GREY);

  snprintf(words, sizeof(words), "%u%%", fiveHour);
  tft.setFont(&FreeSansBold18pt7b);
  tft.setTextColor(WHITE);
  tft.setCursor(x - 2, 44);          // this font is placed by its baseline
  tft.print(words);

  bar(x, 50, 69, 8, fiveHour, colour);
  text(x, 63, "5h resets", GREY);
  text(x, 73, fiveHourReset, WHITE);

  tft.drawFastHLine(x, 87, 69, TRACK);

  snprintf(words, sizeof(words), "7d %u%%", sevenDay);
  text(x, 93, words, WHITE);
  bar(x, 104, 69, 5, sevenDay, colour);
  text(x, 114, sevenDayReset, GREY);
}

void drawSampleView() {
  drawColumn(5,  "CLAUDE", "now", CLAUDE, 42, "2h 14m", 63, "3d 4h left");
  drawColumn(86, "CODEX",  "1m",  CODEX,  18, "3h 51m", 35, "5d 9h left");
  tft.drawFastVLine(79, 0, 128, TRACK);
}

void drawPage() {
  tft.fillScreen(BLACK);
  switch (page) {
    case 0: drawEdgeTest();   break;
    case 1: drawColourTest(); break;
    case 2: drawSampleView(); break;
  }
}

// ---------- Button ----------
// A real button "bounces": it flickers between on and off for a few
// milliseconds. We accept a change only once it has held for 25 ms.
bool buttonWasPressed() {
  static bool     stable = HIGH;     // HIGH = not pressed (pull-up)
  static bool     lastRaw = HIGH;
  static uint32_t changedAt = 0;

  const bool raw = digitalRead(PIN_BUTTON);
  if (raw != lastRaw) {
    lastRaw = raw;
    changedAt = millis();
  }
  if (raw != stable && millis() - changedAt >= 25) {
    stable = raw;
    return stable == LOW;            // true once, at the moment of pressing
  }
  return false;
}

// ---------- USB: send back each line we receive ----------
void echoSerial() {
  static char   line[128];
  static size_t length = 0;

  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n') {
      line[length] = '\0';
      Serial.printf("XIAO heard: %s\n", line);
      length = 0;
    } else if (c != '\r' && length < sizeof(line) - 1) {
      line[length++] = c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  SPI.begin(PIN_TFT_CLK, -1, PIN_TFT_DIN, -1);   // the screen never talks back
  tft.initR(SCREEN_TYPE);
  tft.setRotation(SCREEN_ROTATION);
  tft.setTextWrap(false);
  drawPage();
}

void loop() {
  if (buttonWasPressed()) {
    pressCount++;
    page = (page + 1) % PAGE_COUNT;
    drawPage();
    Serial.printf("Press %lu, now on page %u\n", (unsigned long)pressCount, page + 1);
  }
  echoSerial();
}
