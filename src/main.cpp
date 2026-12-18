// TINSEL - Tactical IoT Node for Scanning and Exploiting LEDs.
// A handheld LED-curtain caster: scans for IOTBT C2 16x16 curtains and casts
// the active content slot (text / image / GIF) to them.
#include <Arduino.h>
#include <vector>
#include "../include/config.h"
#include "ble/curtain_ble.h"
#include "content/content.h"
#include "ui/status.h"
#include "ui/display.h"
#include "ui/webui.h"

namespace ui { Status status; Commands commands; }

static ble::CurtainBle curtain;

// ---- status helpers -------------------------------------------------------
static void setResult(const char* r) {
  strncpy(ui::status.result, r, sizeof(ui::status.result) - 1);
  ui::status.result[sizeof(ui::status.result) - 1] = '\0';
}
static void setPhase(ui::Phase p) { ui::status.phase = p; display::render(); }
static void led(bool on) { if (PIN_STATUS_LED >= 0) digitalWrite(PIN_STATUS_LED, on ? HIGH : LOW); }

// Scan wrapper that records when we last saw the air, so a button press can
// reuse a recent result instead of waiting out another full scan.
static uint32_t gLastScanMs = 0;
static int doScan() {
  int n = curtain.scan(SCAN_WINDOW_S);
  gLastScanMs = millis();
  ui::status.curtainsInRange = n;
  return n;
}

// ---- cast the active slot to one curtain ----------------------------------
static bool castTo(const ble::Found& f) {
  strncpy(ui::status.target, f.addr.c_str(), sizeof(ui::status.target) - 1);
  ui::status.target[sizeof(ui::status.target) - 1] = '\0';
  ui::status.rssi = f.rssi;
  ui::status.progress = 0;
  setPhase(ui::CONNECTING);
  led(true);
  Serial.printf("[cast] -> %s (%d dBm), slot '%s'\n",
                f.addr.c_str(), f.rssi, content::at(content::active()).name);

#if RADIO_FOCUS
  webui::suspend();  // give BLE the whole radio for this cast
#endif

  // Connecting right after a scan, or reconnecting before the curtain has
  // released the previous link, often drops on the ESP32 - so retry a few times.
  bool opened = false;
  for (int attempt = 1; attempt <= 5 && !opened; ++attempt) {
    if (attempt > 1) { Serial.printf("[cast] connect retry %d/5\n", attempt); delay(400); }
    opened = curtain.open(f.addr);
  }
  if (!opened) {
    Serial.println("[cast] open/verify failed after 5 tries");
    setResult("connect/verify failed");
    setPhase(ui::FAILED); led(false);
#if RADIO_FOCUS
    webui::resume();
#endif
    return false;
  }
  Serial.printf("[cast] connected: product=0x%04X firmware=V%d mtu=%d\n",
                curtain.state().product, curtain.state().firmware, curtain.mtu());

  content::Slot& slot = content::at(content::active());
  setPhase(ui::PUSHING);
  bool ok = false;

  if (slot.kind == content::TEXT) {
    // Native scrolling text: E2 04 bitmap + E2 05 playback. Needs firmware V6.
    proto::Command bitmap;
    if (curtain.state().firmware != 6) {
      setResult("not V6: text unsupported");
    } else if (!proto::buildTextBitmap(slot.text, slot.color, bitmap)) {
      setResult("unsupported character");
    } else {
      ui::status.progress = 40;
      ok = curtain.send(bitmap);
      if (ok) {
        delay(60);
        ok = curtain.send(proto::buildTextPlayback(slot.speed, slot.brightness, slot.animation));
      }
      ui::status.progress = 100;
      setResult(ok ? "text cast" : "text write failed");
    }
  } else {  // IMAGE / GIF upload
    std::vector<std::vector<proto::RGB>> frames;
    content::imageFrames(slot, frames);
    std::vector<proto::UploadStep> steps;
    if (!proto::buildUpload(frames, steps)) {
      setResult("encode failed");
    } else {
      ok = curtain.upload(steps, 4000, [&](int done, int total) {
        ui::status.progress = total ? (done * 100 / total) : 0;
        display::render();
      });
      if (ok) ok = curtain.send(proto::play(1, slot.speed, slot.brightness));
      setResult(ok ? "image cast" : "upload failed");
    }
  }

  curtain.close();
  led(false);
#if RADIO_FOCUS
  webui::resume();
#endif
  Serial.printf("[cast] %s (%s)\n", ok ? "OK" : "FAILED", ui::status.result);
  if (ok) { ui::status.casts++; setPhase(ui::DONE); }
  else setPhase(ui::FAILED);
  return ok;
}

// ---- AUTO-mode recast cooldown --------------------------------------------
struct Cool { std::string addr; uint32_t until; };
static std::vector<Cool> gCooldown;
static bool inCooldown(const std::string& a) {
  uint32_t now = millis();
  for (auto it = gCooldown.begin(); it != gCooldown.end();) {
    if ((int32_t)(it->until - now) <= 0) it = gCooldown.erase(it);
    else ++it;
  }
  for (auto& c : gCooldown) if (c.addr == a) return true;
  return false;
}
static void markCast(const std::string& a) {
  gCooldown.push_back({a, millis() + AUTO_RECAST_COOLDOWN_MS});
}

// ---- button: short press = cast, long press = next slot -------------------
// Latched on a GPIO interrupt so a press is captured even while a (blocking)
// BLE scan is running. Short/long is decided from press duration on release.
static volatile uint32_t gBtnDownMs = 0;
static volatile uint32_t gBtnUpMs = 0;
static volatile bool gBtnReleased = false;

static void IRAM_ATTR buttonISR() {
  bool pressed = (digitalRead(PIN_BUTTON) == (BUTTON_ACTIVE_LOW ? LOW : HIGH));
  uint32_t now = millis();
  if (pressed) gBtnDownMs = now;
  else { gBtnUpMs = now; gBtnReleased = true; }
}

static void handleButton() {
  if (!gBtnReleased) return;
  gBtnReleased = false;
  uint32_t dur = gBtnUpMs - gBtnDownMs;
  if (dur < 30) return;                        // debounce / contact bounce
  if (dur > 600) ui::commands.cycle = true;    // long press -> next slot
  else ui::commands.push = true;               // short press -> cast
}

// ---- idle scan to refresh the in-range count / target ---------------------
static void refreshInRange() {
  int n = doScan();
  static int lastN = -1;
  if (n != lastN) {
    Serial.printf("[scan] %d curtain(s) in range\n", n);
    for (const auto& r : curtain.results())
      Serial.printf("   %s  %d dBm  %s\n", r.addr.c_str(), r.rssi, r.name.c_str());
    lastN = n;
  }
  ui::status.curtainsInRange = n;
  if (n > 0) {
    const ble::Found& top = curtain.results()[0];
    strncpy(ui::status.target, top.addr.c_str(), sizeof(ui::status.target) - 1);
    ui::status.target[sizeof(ui::status.target) - 1] = '\0';
    ui::status.rssi = top.rssi;
  } else {
    ui::status.target[0] = '\0';
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  if (PIN_STATUS_LED >= 0) pinMode(PIN_STATUS_LED, OUTPUT);
  pinMode(PIN_BUTTON, BUTTON_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
  attachInterrupt(digitalPinToInterrupt(PIN_BUTTON), buttonISR, CHANGE);

  content::init();
  ui::status.autoMode = AUTO_PUSH_DEFAULT;
  display::begin();
  // Initialize the BLE controller BEFORE Wi-Fi. On the ESP32 the BT controller
  // must claim its radio memory first; starting the Wi-Fi SoftAP first makes
  // esp_bt_controller_init() fail with ESP_ERR_INVALID_STATE (0x103).
  curtain.begin();
  webui::begin();

  Serial.println("TINSEL - Tactical IoT Node for Scanning and Exploiting LEDs");
  Serial.println("ready.");
  if (webui::apInfo()[0]) Serial.printf("Web UI: join \"%s\" -> http://192.168.4.1\n", AP_SSID);
  setResult("ready");
  setPhase(ui::IDLE);
}

void loop() {
  webui::poll();
  handleButton();

  if (ui::commands.toggleAuto) {
    ui::commands.toggleAuto = false;
    ui::status.autoMode = !ui::status.autoMode;
    setResult(ui::status.autoMode ? "auto on" : "auto off");
  }
  if (ui::commands.cycle) {
    ui::commands.cycle = false;
    content::cycle();
    setResult("slot changed");
    setPhase(ui::IDLE);
  }

  // Manual cast: use the curtain a recent scan already found (instant), else
  // scan now, then cast the strongest in range.
  if (ui::commands.push) {
    ui::commands.push = false;
    int n = (int)curtain.results().size();
    bool fresh = (n > 0) && (millis() - gLastScanMs < 12000);
    if (fresh) {
      Serial.printf("[push] using recent scan: %s (%d dBm)\n",
                    curtain.results()[0].addr.c_str(), curtain.results()[0].rssi);
    } else {
      setPhase(ui::SCANNING);
      n = doScan();
      Serial.printf("[push] scan found %d curtain(s)\n", n);
      for (const auto& r : curtain.results())
        Serial.printf("   %s  %d dBm  %s\n", r.addr.c_str(), r.rssi, r.name.c_str());
    }
    if (n == 0) { setResult("no curtain in range"); setPhase(ui::FAILED); }
    else { castTo(curtain.results()[0]); }
  }

  // AUTO mode: cast to every new curtain seen, honouring the cooldown.
  if (ui::status.autoMode) {
    setPhase(ui::SCANNING);
    doScan();
    for (const auto& f : curtain.results()) {
      if (inCooldown(f.addr)) continue;
      if (castTo(f)) markCast(f.addr);
      webui::poll();  // keep the UI responsive between units
    }
    if (ui::status.phase != ui::DONE && ui::status.phase != ui::FAILED)
      setPhase(ui::IDLE);
  } else {
    // Idle: refresh the in-range display roughly every 10 s.
    static uint32_t lastScan = 0;
    if (millis() - lastScan > 10000) {
      lastScan = millis();
      setPhase(ui::SCANNING);
      refreshInRange();
      setPhase(ui::IDLE);
    }
  }

  display::render();
  delay(20);
}
