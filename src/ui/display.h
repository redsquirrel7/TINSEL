// SSD1306 OLED status screen. No-ops cleanly when HAVE_OLED is 0, and tolerates
// a missing/failed panel so the handheld still works headless.
#pragma once

namespace display {
void begin();
void render();   // draw current ui::status + active slot
}  // namespace display
