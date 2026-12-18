// Shared, single-threaded app state. The web server runs in the main loop
// (handleClient), so handlers and the state machine never run concurrently and
// no locking is needed.
#pragma once
#include <stdint.h>

namespace ui {

enum Phase { IDLE, SCANNING, CONNECTING, PUSHING, DONE, FAILED };

struct Status {
  Phase phase = IDLE;
  char target[20] = "";      // last/current curtain MAC
  int rssi = 0;
  int curtainsInRange = 0;
  bool autoMode = false;
  int progress = 0;          // 0-100 during a push
  char result[48] = "ready"; // short last-action message
  uint32_t casts = 0;        // successful pushes this session
};

// Commands set by the web UI / button and consumed by the state machine.
struct Commands {
  bool push = false;         // cast the active slot now
  bool cycle = false;        // advance to the next slot
  bool toggleAuto = false;
};

extern Status status;
extern Commands commands;

}  // namespace ui
