// TINSEL build-time configuration. Edit this file, then reflash.
#pragma once
#include <stdint.h>

// ---------------------------------------------------------------------------
// Hardware pins (ESP32-WROOM-32 dev board defaults)
// ---------------------------------------------------------------------------
// Push button to GND (internal pull-up used). Short press = push to the
// nearest curtain; long press = cycle to the next content slot.
#define PIN_BUTTON        0     // GPIO0 = the onboard BOOT button on most dev boards
#define BUTTON_ACTIVE_LOW 1

// Status LED (optional). Onboard LED is usually GPIO2. Set to -1 to disable.
#define PIN_STATUS_LED    2

// SSD1306 128x64 I2C OLED. Set HAVE_OLED 0 if you are not using one.
#define HAVE_OLED         1
#define OLED_SDA          21
#define OLED_SCL          22
#define OLED_ADDR         0x3C
#define OLED_WIDTH        128
#define OLED_HEIGHT       64
// Using an ST7735/ST7789 TFT instead? Leave HAVE_OLED 0 and tell the author;
// src/ui/display.* is written behind a small interface so a TFT can drop in.

// ---------------------------------------------------------------------------
// Wi-Fi web UI (SoftAP). Join this network from a phone, open 192.168.4.1.
// Set HAVE_WEBUI 0 to run OLED + button only (saves ~1s boot, less RAM).
// ---------------------------------------------------------------------------
#define HAVE_WEBUI        1
#define AP_SSID           "TINSEL-cast"
// CHANGE THIS before flashing: anyone who knows the password can join the
// network and control TINSEL (and, through it, your curtains).
#define AP_PASSWORD       "changeme123"  // >= 8 chars, or "" for an open AP
#define AP_CHANNEL        6

// ---------------------------------------------------------------------------
// Targeting / behavior
// ---------------------------------------------------------------------------
// Curtains advertise a BLE name beginning with this prefix.
#define CURTAIN_NAME_PREFIX "IOTBT"

// Only consider advertisements at or above this RSSI (dBm). Pushing still aims
// at the strongest curtain in range, so a low floor just lets it SEE curtains
// farther away; -95 is near the practical sensitivity limit. Raise it (e.g.
// -75) if you only ever want to hit a curtain you're standing right next to.
#define MIN_RSSI          -95

// AUTO mode: when true, TINSEL pushes the active slot to every new curtain it
// sees, without a button press. When false (default), it only pushes on a
// button press / web-UI trigger, to the strongest curtain in range. AUTO can
// also be toggled live from the web UI.
#define AUTO_PUSH_DEFAULT false

// After pushing to a curtain in AUTO mode, ignore it for this long (ms) so the
// device moves on instead of re-pushing the same unit.
#define AUTO_RECAST_COOLDOWN_MS 60000UL

// Seconds of scanning between (re)evaluating targets. Scanning is continuous;
// this is the window used to rank candidates by RSSI.
#define SCAN_WINDOW_S     3

// Radio-focus: shut Wi-Fi off during each cast so BLE gets the whole radio
// (Wi-Fi and BLE share one 2.4 GHz radio; a live SoftAP steals airtime and
// raises noise on a weak link). The phone web UI drops for the few seconds of
// a cast and reconnects afterward. Set 0 to keep Wi-Fi up during casts.
#define RADIO_FOCUS       1

// BLE ATT MTU to request. The upload path works at any MTU via segmentation;
// a larger MTU just means fewer BLE writes. 517 is the practical maximum.
#define REQUEST_MTU       517

// ---------------------------------------------------------------------------
// NOTE ON AUTHORIZATION
// These commercial curtains are owned by whoever hung them. "Any IOTBT curtain
// in range" can include a neighbour's unit. Only cast to curtains you own or
// are authorized to control. If you want to restrict TINSEL to your own units,
// list their MAC addresses in content/allowlist and flip USE_ALLOWLIST on.
// ---------------------------------------------------------------------------
#define USE_ALLOWLIST     0
// Example (lower-case, colon-separated) MACs when USE_ALLOWLIST is 1:
#define ALLOWLIST_MACS    { "aa:bb:cc:dd:ee:ff" }
