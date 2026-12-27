# Monarch / WatchOS-Ultra — Build & Flash (canonical)

**This file is the single source of truth for building and flashing.**
If anything else (the German `README.md`, `REVIEW*.md`, `INTENT.md`, or the
design doc) disagrees with this file, **this file wins.** Follow it verbatim.

Target hardware: **LilyGO T-Watch Ultra** (ESP32-S3, 16 MB flash, 8 MB PSRAM).

---

## 0. One-time setup (do once per machine)

```bash
# PlatformIO Core
pip install -U platformio

# Host tools for watchctl.py (screenshots, time sync)
pip install pyserial Pillow
```

The pinned toolchain (pioarduino Arduino core 3.3.0 / ESP-IDF 5.5, LVGL 9.4,
RadioLib, etc.) is declared in `platformio.ini` and installs itself on the
first build. No manual SDK install.

**First-build gotcha (pioarduino):** if the very first `pio run` fails inside
`tool-esptoolpy`, run its `package-postinstall.py` once by hand, then re-run
`pio run`. After that it never recurs.

---

## 1. Build

```bash
pio run                      # or: ./build_firmware.sh build
```

- Output: `.pio/build/twatch-ultra/firmware.bin` (~2.52 MB, ≈80% of the 3 MB app slot).
- `flash_mode = dio` is forced in `platformio.ini`. **Do not change it** — this
  unit boot-loops on QIO.
- Harmless noise you can ignore: `esp-idf-size ... No such option: --ng` /
  `No module named esp_idf_size`. The build still reports `[SUCCESS]`; the
  `.bin` is produced. A build is good **only** if the last line is
  `========= [SUCCESS] =========`.

---

## 2. Flash (USB cable)

The current WatchOS-Ultra build enumerates as **hardware-CDC** (`303a:1001`)
and will **not** take a software reset, so you must drop it into the ROM
bootloader by hand before flashing:

1. Plug the watch into USB. It never powers off while on USB.
2. **Hold BOOT** (lower-left side button) → **tap RST** (recessed pinhole next
   to the USB-C port) → **release BOOT**. The watch is now in the bootloader.
3. Flash:

```bash
pio run -t upload --upload-port /dev/ttyACM0          # Linux
pio run -t upload --upload-port COM5                  # Windows
# or: ./build_firmware.sh upload --port /dev/ttyACM0
```

> **Flash baud is pinned to 115200** in `platformio.ini` (`upload_speed`).
> This is deliberate: the USB-JTAG bridge on this unit drops the 2.5 MB image
> mid-write at higher speeds. 115200 is slow but always completes. **Leave it
> at 115200.** Only try faster (`--upload-speed 921600`) if you have a reason
> to, and expect it to fail on this hardware.

**You cannot brick it.** The ESP32-S3 has a mask-ROM bootloader in silicon that
always answers over USB. A failed/interrupted flash is recovered by repeating
step 2–3, not a dead watch.

> **Monarch target:** build in **TinyUSB-CDC** mode so the button-free
> 1200-baud touch (`303a:8227`) drops straight into the bootloader with no
> BOOT+RST combo. Until that ships, the manual combo above is required.

---

## 3. Verify it's running

```bash
./build_firmware.sh monitor --port /dev/ttyACM0       # serial console @115200
python tools/watchctl.py --port /dev/ttyACM0 time     # set RTC + time zone from this PC
```

---

## 4. Screenshots (look-and-feel review)

The watch streams its framebuffer over the USB console. This is how you capture
the UI for review — **no phone, no camera.**

```bash
python tools/watchctl.py tour screenshots/            # every watch face + page → screenshots/
python tools/watchctl.py shot display.png --page system   # one page
python tools/watchctl.py face bauhaus                 # jump to a face first
python tools/watchctl.py goto position                # page names: include/ui/Navigator.h
```

Requires `pyserial` + `Pillow`. Port = `--port`, else `$WATCHCTL_PORT`, else
auto-detect (Espressif VID `0x303A`).

---

## 5. Continuous integration

`.github/workflows/build-firmware.yml` builds on every push and uploads
`firmware.bin` / `.elf` / `.map` as artifacts; tagging `v*` cuts a GitHub
release with the binary. **If CI is green, the build is good** — check there
before debugging a local build.

---

## Current build scope (from platformio.ini)

`build_src_filter` currently **excludes**: `CalculatorPage.cpp`,
`AiLimitsPage.cpp`, and `ui/games/`. Re-enable a page by removing its
`-<...>` entry from `build_src_filter`.
