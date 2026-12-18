#include "display.h"
#include "../../include/config.h"
#include "status.h"
#include "../content/content.h"

#if HAVE_OLED
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

static Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
static bool gReady = false;

static const char* phaseText(ui::Phase p) {
  switch (p) {
    case ui::SCANNING:   return "Scanning...";
    case ui::CONNECTING: return "Connecting";
    case ui::PUSHING:    return "Casting";
    case ui::DONE:       return "Cast OK";
    case ui::FAILED:     return "Failed";
    default:             return "Idle";
  }
}

void display::begin() {
  Wire.begin(OLED_SDA, OLED_SCL);
  gReady = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (!gReady) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(0, 0);
  oled.println("TINSEL");
  oled.setTextSize(1);
  oled.setCursor(0, 22);
  oled.println("Tactical IoT Node");
  oled.println("for Scanning &");
  oled.println("Exploiting LEDs");
  oled.display();
}

void display::render() {
  if (!gReady) return;
  const ui::Status& s = ui::status;
  oled.clearDisplay();

  oled.setTextSize(2);
  oled.setCursor(0, 0);
  oled.println("TINSEL");

  oled.setTextSize(1);
  oled.setCursor(0, 18);
  oled.print(phaseText(s.phase));
  oled.setCursor(92, 18);
  oled.print(s.autoMode ? "AUTO" : "MAN");

  // Active slot name
  oled.setCursor(0, 30);
  if (content::count()) {
    content::Slot& slot = content::at(content::active());
    oled.print(">");
    oled.print(slot.name);
  }

  // Target + RSSI
  oled.setCursor(0, 42);
  if (s.target[0]) { oled.print(s.target); oled.print(" "); oled.print(s.rssi); }
  else { oled.print(s.curtainsInRange); oled.print(" curtain(s) seen"); }

  // Progress bar / result line
  oled.setCursor(0, 54);
  if (s.phase == ui::PUSHING) {
    oled.drawRect(0, 54, 100, 9, SSD1306_WHITE);
    oled.fillRect(0, 54, s.progress, 9, SSD1306_WHITE);
    oled.setCursor(104, 55);
    oled.print(s.casts);
  } else {
    oled.print(s.result);
  }
  oled.display();
}

#else  // no OLED
void display::begin() {}
void display::render() {}
#endif
