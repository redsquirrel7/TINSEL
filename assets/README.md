# TINSEL content

Edit `manifest.toml`, drop your PNG/JPEG/GIF files here, then run from the
project root:

    python tools/bake_assets.py

and reflash. Images are resized to 16x16 and composited on black. Keep GIF
frame counts modest (<= 128; big ones use a lot of RAM during a push).

`hello.png` and `scrolling.gif` are sample content and can be replaced.
