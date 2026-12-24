# TINSEL — handheld LED-curtain caster

**T**actical **I**oT **N**ode for **S**canning and **E**xploiting **L**EDs

**Point it at a Christmas LED curtain, press a button, and your text / image /
GIF takes over the display.**

TINSEL is ESP32-WROOM firmware for a small handheld device that scans for
Surplife **IOTBT "C2 V6" 16×16 addressable LED curtains** over Bluetooth LE and
pushes your own baked-in content to them. It has an OLED status screen and a
phone Wi-Fi web UI for picking and editing content on the go.

It is a from-scratch firmware re-implementation of the curtain BLE protocol
implemented by [`ha-surplife-ble`](https://github.com/NathanBland/ha-surplife-ble)
and used by the Linux [CurtainDOOM](https://github.com/redsquirrel7/CurtainDOOM)
`curtain` CLI. The framing, pixel packing, LZ4 animation upload, and native
scrolling-text commands are ported to C++ and verified byte-for-byte against
that reference library. See **Credits & protocol** below.

> ### ⚠️ Only cast to curtains you own or are authorized to control
> These are commercial curtains; "any IOTBT in range" can include a neighbour's
> unit. The default build will push to any curtain it sees, but it is on
>  you to aim it at your own displays.
> To hard-limit TINSEL to your own units, set `USE_ALLOWLIST 1` and list their MACs in
> `include/config.h`. Pushing replaces whatever the curtain is currently
> showing; the owner can restore their stored animation by power-cycling it or
> re-selecting it in the Surplife app.

---

## What it does

- **Scans** continuously for curtains advertising the `IOTBT` name.
- **Casts the active content slot** to the strongest curtain in range on a
  button press (or from the web UI).
- **AUTO mode**: casts to every new curtain it sees, with a per-unit cooldown so
  it moves on instead of hammering one display. Toggle from the button-config or
  the web UI.
- **Content slots**, baked at build time:
  - **Text** — native scrolling text rendered on the curtain (fast, no upload).
    Editable live from the web UI (message, colour, animation, speed,
    brightness).
  - **Image / GIF** — up to 128 frames, HSV16-packed + LZ4-compressed and
    uploaded to the curtain, then played.

## Hardware

| Part | Notes |
| --- | --- |
| ESP32-WROOM-32 dev board | Any generic one (`esp32dev`). For more range, use a **WROOM-32U** board with an external antenna — same firmware, see below. |
| Push button | To `GPIO0` (the onboard BOOT button works) + GND. |
| SSD1306 128×64 I²C OLED | SDA `GPIO21`, SCL `GPIO22`, addr `0x3C`. Optional. |
| LiPo + charger (optional) | To make it truly handheld. |

All pins, the OLED, the Wi-Fi AP, and behaviour live in **`include/config.h`** —
edit that first. Using an ST7735/ST7789 TFT instead of the OLED? Leave
`HAVE_OLED 0` for now; `src/ui/display.*` is behind a tiny interface so a TFT
driver drops in — say the word and it'll be added.

## Build & flash (PlatformIO)

```sh
# 1. Bake your content into firmware (see "Content" below)
python -m pip install pillow
python tools/bake_assets.py

# 2. Build and flash
pio run -t upload

# 3. Watch it boot
pio device monitor
```

### WROOM-32U / external-antenna boards

The `-32U` variant (U.FL connector for an external antenna) is electrically
identical to the plain WROOM-32 — same chip, same pinout, same `esp32dev`
target — so it runs the **same firmware with no code changes**. Just screw the
antenna onto the U.FL connector *before* powering it up, so the radio never
transmits into an open connector.

Some `-32U` boards ship with a USB-serial chip that can't hold the default
`921600` upload baud and fail at the `Changing baud rate to 921600` step with
`Unable to verify flash chip connection (No serial data received.)`. This is a
flashing-transport issue, not a firmware one — the build and the chip are fine.
`platformio.ini` therefore pins `upload_speed = 460800`; drop it to `115200` if
a board still fails. (A marginal/charge-only USB cable causes the same error.)

## Content

Edit **`assets/manifest.toml`**, drop any image/GIF files next to it, then run
`python tools/bake_assets.py` and reflash. The baker resizes images to 16×16,
composites transparency on black, expands GIF frames by their display duration,
and writes `src/content/assets.cpp`.

```toml
[[text]]
name = "Merry"
text = "MERRY XMAS"
color = "green"        # red & green are hardware-verified; others approximate
animation = "left"     # fixed | twinkle | left | right | up | down
speed = 55
brightness = 80

[[image]]
name = "Scroller"
file = "scrolling.gif"
max_frames = 40
speed = 75
brightness = 30
```

Text slots stay editable at runtime from the web UI; the manifest values are the
power-on defaults (restored on reflash). Image slots are fixed in flash.

## Using it

**Button** (`GPIO0`):
- **Short press** → cast the active slot to the strongest curtain in range.
- **Long press** (>0.6 s) → cycle to the next content slot.

**OLED** shows phase (Scanning / Connecting / Casting / Cast OK), the active
slot, the current target MAC + RSSI, AUTO/MAN, a progress bar during uploads,
and the session cast count.

**Phone web UI**: join Wi-Fi **`TINSEL-cast`**, open **http://192.168.4.1**.
Pick a slot, edit a text slot live, toggle AUTO, and hit **Cast now**.

> **Set your own Wi-Fi password first.** The default `AP_PASSWORD` in
> `include/config.h` is the placeholder `changeme123`. Anyone in range who
> knows it can join and control TINSEL, so change it before flashing.

## How a cast works (protocol)

1. Active BLE scan, filter by `IOTBT` name + RSSI (+ allowlist if enabled).
2. Connect, find GATT service `FFFF` (write `FF01`, notify `FF02`), request MTU,
   subscribe, read the `EA 81` state and confirm product `0x00C2`.
3. **Text slot** → `E2 04` glyph bitmap + `E2 05` playback (needs firmware V6).
   **Image slot** → `EA 01` header → `EA 02` address → `EA 03` per-frame LZ4
   block (ACK-gated on `FF02`) → `EA 04` end → `E2 09` play.

All frames use the MagicHome2 transport envelope with the `0x40` segmentation
scheme (182-byte segments), identical to the phone app.

## Limitations & notes

- **ESP32 radio coexistence**: Wi-Fi SoftAP and BLE share one radio on the
  WROOM. TINSEL scans in short bursts rather than continuously to keep both
  happy; the web UI pauses briefly during a scan/cast. If you hit instability,
  build with `HAVE_WEBUI 0` for BLE-only operation.
- **Native text needs firmware V6.** Non-V6 curtains will report "not V6" for
  text slots; use an image slot there (an on-device text→frames fallback is a
  possible future add).
- **Big GIFs use heap.** 128 frames ≈ 100 KB RAM during a push. Keep frame
  counts modest; watch the serial log for allocation failures.
- **No flash-wear guarantees.** Like the source project, whether the curtain
  writes uploads to internal flash is unknown. Avoid unattended high-rate loops.
- Colour on the curtain is hue/saturation only (value/brightness is global), so
  non-red/green colours are approximate.

## Credits & protocol

TINSEL stands on other people's protocol work:

- **[ha-surplife-ble](https://github.com/NathanBland/ha-surplife-ble)** by
  Nathan Bland (MIT): the Surplife/IOTBT BLE protocol library and Home Assistant
  integration that TINSEL's framing, LZ4 upload and native-text commands are
  ported from and verified against.
- **[oliv3r/ha-surplife-ble](https://github.com/oliv3r/ha-surplife-ble)**, the
  fork with C2 curtain work by Olliver Schinagl, which the reference build used.
- **[Surplife smartcurtain notes](https://gist.github.com/marcelrv/36f9d2c66a273289211cc5fa73b00018)**
  by marcelrv: community protocol observations.
- The upstream projects credited in ha-surplife-ble's `NOTICE.md`
  (`flux_led`, `led-ble`, `magichome2-ble`, `lednetwf_ble`), whose documented
  MagicHome2 transport it builds on.
- **[CurtainDOOM](https://github.com/redsquirrel7/CurtainDOOM)**: the Linux
  `curtain` CLI (16×16 support and the testing TINSEL was checked against).

The portable layer (`src/protocol/*`) is unit-checked against the reference
library's framing and LZ4 implementations. See `THIRD_PARTY_NOTICES.md` for the
ha-surplife-ble license. Not affiliated with Surplife or the curtain
manufacturer.

## License

MIT, see `LICENSE`.

## Layout

```
platformio.ini          build config (NimBLE + SSD1306 pinned)
include/config.h         pins, Wi-Fi, targeting, behaviour — edit this
src/protocol/            framing, lz4, curtain commands, glyphs (portable, tested)
src/ble/                 NimBLE scan/connect + ACK-gated transport
src/content/             slot model + generated assets.cpp
src/ui/                  OLED display + phone web UI + shared status
src/main.cpp             state machine, button, AUTO mode
tools/bake_assets.py     content -> assets.cpp generator
assets/                  manifest.toml + your images
```
