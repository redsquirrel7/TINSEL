// Phone web UI over a Wi-Fi SoftAP. Pick/edit content, toggle AUTO, trigger a
// cast. No-ops when HAVE_WEBUI is 0. begin() starts the AP; poll() must be
// called from loop().
#pragma once

namespace webui {
void begin();
void poll();
void suspend();         // drop Wi-Fi (radio-focus: give BLE the whole radio)
void resume();          // bring the SoftAP back up
const char* apInfo();   // "ssid @ 192.168.4.1" for the OLED/log, or ""
}  // namespace webui
