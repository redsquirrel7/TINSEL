#include "webui.h"
#include "../../include/config.h"

#if HAVE_WEBUI
#include <Arduino.h>
#include <string.h>
#include <WiFi.h>
#include <WebServer.h>
#include "status.h"
#include "../content/content.h"

static WebServer server(80);
static char gApInfo[48] = "";

static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>TINSEL</title><style>
body{font-family:system-ui,sans-serif;background:#0b1020;color:#e8ecff;margin:0;padding:16px}
h1{font-size:20px;margin:0 0 4px;letter-spacing:2px}
.sub{color:#8a93b8;font-size:12px;margin-bottom:14px}
.card{background:#161d36;border-radius:12px;padding:12px;margin-bottom:12px}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
button{background:#2b7cff;color:#fff;border:0;border-radius:10px;padding:10px 14px;font-size:15px}
button.sec{background:#2a3252}
button.on{background:#1db36b}
.slot{background:#2a3252;border-radius:10px;padding:10px;flex:1 1 40%;text-align:left}
.slot.active{outline:2px solid #2b7cff}
label{font-size:12px;color:#8a93b8;display:block;margin:8px 0 2px}
input,select{width:100%;box-sizing:border-box;background:#0b1020;color:#e8ecff;border:1px solid #2a3252;border-radius:8px;padding:8px}
.stat{font-size:13px}.ok{color:#1db36b}.warn{color:#ffb020}
.big{font-size:17px}
</style></head><body>
<h1>TINSEL</h1><div class=sub>curtain caster</div>

<div class=card>
<div class="row stat"><span id=phase class=big>...</span><span id=auto></span></div>
<div class="row stat" id=target style="margin-top:6px"></div>
<div class="row stat" id=result style="margin-top:6px;color:#8a93b8"></div>
<div class=row style="margin-top:10px">
<button onclick=act('push')>Cast now</button>
<button class=sec onclick=act('cycle')>Next slot</button>
<button class=sec id=autobtn onclick=act('auto')>Auto</button>
</div></div>

<div class=card><label>Content slots</label><div class=row id=slots></div></div>

<div class=card id=editcard style="display:none">
<label>Edit text (active slot)</label>
<input id=t maxlength=30 placeholder="MESSAGE">
<div class=row>
<div style=flex:1><label>Color</label><input type=color id=c value="#00ff00"></div>
<div style=flex:1><label>Animation</label><select id=a>
<option value=2>Scroll left</option><option value=3>Scroll right</option>
<option value=0>Fixed</option><option value=1>Twinkle</option>
<option value=4>Up</option><option value=5>Down</option></select></div>
</div>
<div class=row>
<div style=flex:1><label>Speed</label><input type=number id=s min=0 max=100 value=55></div>
<div style=flex:1><label>Brightness</label><input type=number id=b min=1 max=100 value=80></div>
</div>
<div class=row style=margin-top:10px><button onclick=saveText()>Save text</button></div>
</div>

<script>
let S={};
function h(t){return (t||'').replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]))}
async function refresh(){
 S=await (await fetch('/api/status')).json();
 phase.textContent=S.phase; phase.className='big '+(S.phase=='Cast OK'?'ok':S.phase=='Failed'?'warn':'');
 auto.textContent=S.auto?'AUTO':''; autobtn.className=S.auto?'on':'sec';
 target.innerHTML=S.target? h(S.target)+' &nbsp; '+S.rssi+' dBm':h(S.inrange+' curtain(s) in range');
 result.textContent=S.result+'  ('+S.casts+' cast)';
 let html='';
 S.slots.forEach((sl,i)=>{html+=`<div class="slot ${i==S.active?'active':''}" onclick="sel(${i})"><b>${h(sl.name)}</b><br><small>${sl.kind}${sl.kind=='text'?': '+h(sl.text):''}</small></div>`});
 slots.innerHTML=html;
 let a=S.slots[S.active];
 if(a&&a.kind=='text'){editcard.style.display='block';
  if(document.activeElement!=t){t.value=a.text;s.value=a.speed;b.value=a.bright;document.getElementById('a').value=a.anim;c.value=a.color;}}
 else editcard.style.display='none';
}
async function act(w){await fetch('/api/'+w,{method:'POST'});refresh()}
async function sel(i){await fetch('/api/select?i='+i,{method:'POST'});refresh()}
async function saveText(){
 let q=`text=${encodeURIComponent(t.value)}&color=${encodeURIComponent(c.value)}&anim=${document.getElementById('a').value}&speed=${s.value}&bright=${b.value}`;
 await fetch('/api/text',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:q});refresh()
}
setInterval(refresh,1200);refresh();
</script></body></html>)HTML";

static const char* phaseText(ui::Phase p) {
  switch (p) {
    case ui::SCANNING: return "Scanning...";
    case ui::CONNECTING: return "Connecting";
    case ui::PUSHING: return "Casting";
    case ui::DONE: return "Cast OK";
    case ui::FAILED: return "Failed";
    default: return "Idle";
  }
}

static void jstr(String& out, const char* s) {
  out += '"';
  for (const char* p = s; *p; ++p) {
    char c = *p;
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if (c == '\n') out += ' ';
    else out += c;
  }
  out += '"';
}

static void handleStatus() {
  const ui::Status& s = ui::status;
  String j = "{";
  j += "\"phase\":"; jstr(j, phaseText(s.phase));
  j += ",\"auto\":"; j += s.autoMode ? "true" : "false";
  j += ",\"target\":"; jstr(j, s.target);
  j += ",\"rssi\":"; j += s.rssi;
  j += ",\"inrange\":"; j += s.curtainsInRange;
  j += ",\"casts\":"; j += (unsigned long)s.casts;
  j += ",\"result\":"; jstr(j, s.result);
  j += ",\"active\":"; j += content::active();
  j += ",\"slots\":[";
  for (int i = 0; i < content::count(); ++i) {
    content::Slot& sl = content::at(i);
    if (i) j += ',';
    j += "{\"name\":"; jstr(j, sl.name);
    j += ",\"kind\":"; jstr(j, sl.kind == content::TEXT ? "text" : "image");
    if (sl.kind == content::TEXT) {
      char hex[8];
      snprintf(hex, sizeof(hex), "#%02x%02x%02x", sl.color.r, sl.color.g, sl.color.b);
      j += ",\"text\":"; jstr(j, sl.text);
      j += ",\"color\":"; jstr(j, hex);
      j += ",\"anim\":"; j += sl.animation;
      j += ",\"speed\":"; j += sl.speed;
      j += ",\"bright\":"; j += sl.brightness;
    }
    j += '}';
  }
  j += "]}";
  server.send(200, "application/json", j);
}

static void handleSelect() {
  if (server.hasArg("i")) content::setActive(server.arg("i").toInt());
  server.send(200, "text/plain", "ok");
}

static proto::RGB parseHex(const String& v) {
  proto::RGB c{0, 255, 0};
  if (v.length() == 7 && v[0] == '#') {
    auto nib = [](char h) -> int {
      if (h >= '0' && h <= '9') return h - '0';
      if (h >= 'a' && h <= 'f') return h - 'a' + 10;
      if (h >= 'A' && h <= 'F') return h - 'A' + 10;
      return 0;
    };
    c.r = nib(v[1]) * 16 + nib(v[2]);
    c.g = nib(v[3]) * 16 + nib(v[4]);
    c.b = nib(v[5]) * 16 + nib(v[6]);
  }
  return c;
}

static void handleText() {
  if (!content::count()) { server.send(200, "text/plain", "no slots"); return; }
  content::Slot& s = content::at(content::active());
  if (s.kind != content::TEXT) { server.send(200, "text/plain", "not text"); return; }
  if (server.hasArg("text")) {
    strncpy(s.text, server.arg("text").c_str(), sizeof(s.text) - 1);
    s.text[sizeof(s.text) - 1] = '\0';
  }
  if (server.hasArg("color")) s.color = parseHex(server.arg("color"));
  if (server.hasArg("anim")) s.animation = (uint8_t)constrain(server.arg("anim").toInt(), 0, 5);
  if (server.hasArg("speed")) s.speed = (uint8_t)constrain(server.arg("speed").toInt(), 0, 100);
  if (server.hasArg("bright")) s.brightness = (uint8_t)constrain(server.arg("bright").toInt(), 1, 100);
  server.send(200, "text/plain", "ok");
}

void webui::begin() {
  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP(AP_SSID, strlen(AP_PASSWORD) ? AP_PASSWORD : nullptr, AP_CHANNEL);
  IPAddress ip = WiFi.softAPIP();
  snprintf(gApInfo, sizeof(gApInfo), "%s @ %s", AP_SSID, ip.toString().c_str());
  if (!ok) gApInfo[0] = '\0';

  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/api/status", handleStatus);
  server.on("/api/select", HTTP_POST, handleSelect);
  server.on("/api/push", HTTP_POST, []() { ui::commands.push = true; server.send(200, "text/plain", "ok"); });
  server.on("/api/cycle", HTTP_POST, []() { ui::commands.cycle = true; server.send(200, "text/plain", "ok"); });
  server.on("/api/auto", HTTP_POST, []() { ui::commands.toggleAuto = true; server.send(200, "text/plain", "ok"); });
  server.on("/api/text", HTTP_POST, handleText);
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  server.begin();
}

void webui::poll() { server.handleClient(); }

void webui::suspend() {
  server.stop();
  WiFi.mode(WIFI_OFF);
}

void webui::resume() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, strlen(AP_PASSWORD) ? AP_PASSWORD : nullptr, AP_CHANNEL);
  server.begin();
}

const char* webui::apInfo() { return gApInfo; }

#else  // no web UI
void webui::begin() {}
void webui::poll() {}
void webui::suspend() {}
void webui::resume() {}
const char* webui::apInfo() { return ""; }
#endif
