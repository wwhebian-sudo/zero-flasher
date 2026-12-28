# Zero Flasher (Zero 刷机)

<p align="center">
  <img src="assets/images/zero-flasher.png" width="112" alt="Zero Flasher Icon" />
</p>

A portable, beginner-friendly **bilingual (EN / 中文) ESP32 firmware flasher** running directly on **M5Stack Cardputer Zero** (320×170 px / 46-key keyboard / Debian ARM64). Flash **Cardputer-Adv**, **StackChan**, **CoreS3**, and other ESP32 devices right from your pocket!

## Features (v1.1.0)

- **Online Firmware Library**: Loads curated `firmwares.json` entries, downloads `.bin` files via `curl`, and caches them in `~/firmwares/` for offline classroom/field flashing.
- **TF Card / Local `.bin` Browser**: Automatically scans `~/firmwares/`, `~/Downloads/`, `/media/`, and `/mnt/`.
- **USB Serial Detection**: Detects `/dev/ttyACM*` and `/dev/ttyUSB*` devices cleanly.
- **Real-time `esptool` Flashing**: Uses `PYTHONUNBUFFERED=1` for smooth live percentage progress, automatic `--no-stub` fallback on stripped Debian `esptool`, and locks `Esc` during flashing to prevent accidental interruption.
- **Native Cardputer Zero Controls**: `F/Z/X/C` arrows (no `Fn` needed), `Enter`/`Space` confirm, `Tab` EN/ZH toggle on Home (or offset toggle `0x0`/`0x10000` in Tools), `Esc` back.

## Build & Test

```bash
cmake -B build -DZEROFLASHER_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## License

[MIT](LICENSE)
