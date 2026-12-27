# Monarch — handoff / status

**Read this first if you are resuming Monarch.** Clone the repo, read
`CREW.md` (how the crew works) and `BUILD.md` (how to build + flash), then this
file (where things stand). Updated on every handoff — newest entry on top.

- **Repo:** `jackjudge01-bit/WatchOS-Ultra` (source of truth)
- **Target:** LilyGO T-Watch Ultra (ESP32-S3) — "Monarch" fork of WatchOS-Ultra
- **End user:** a non-technical wearer. Readable, English, works out of the box.

## Known traps (do not relearn the hard way)
- **Flash baud = 115200.** Pinned in `platformio.ini`. 921600 drops the 2.5 MB
  image mid-write on this unit's USB-JTAG bridge. Do not raise it.
- **`flash_mode = dio`** — this unit boot-loops on QIO. Already set; leave it.
- Current build is **hardware-CDC** (`303a:1001`): software reset won't enter
  the bootloader. Flash = hold **BOOT** → tap **RST** → release, then upload.
  (Monarch target is TinyUSB-CDC to make this button-free.)
- A build is good **only** if the last line is `[SUCCESS]`; the
  `esp-idf-size --ng` warning is harmless noise.

## Status — 2026-12-27

**Done (on `main`):**
- `29348b2` — Launcher scroll fix. Apps past the first screen now scroll
  (grid moved into a tall `LV_SIZE_CONTENT` child = `scrollContent`; was
  pointing at the fixed viewport, so `maxOff` was 0 → no scroll + tearing).
- `cd87dcb` — `BUILD.md` added (canonical build/flash/screenshot runbook);
  `platformio.ini` `upload_speed` pinned to 115200.

**Needs Hermes (flash + verify):**
- Flash `29348b2` and confirm the top-level menu scrolls to Settings / Power /
  Tools / Recon / Orca with no tearing. Proof:
  `python tools/watchctl.py shot menu.png --page launcher` then drag + re-shot.

**Next / backlog (design + build, Claude):**
- Calculator layout fix (keypad misalignment) — currently excluded from build
  via `build_src_filter` in `platformio.ini`.
- Remove AI-Limits + Games from the carousel/launcher (also excluded in
  `build_src_filter` right now).
- Monarch skin / look-and-feel pass (see design doc).

**Full design history / rationale:** living design doc —
https://claude.ai/code/artifact/6db67e23-430a-4fbd-8316-69aaafe440ff
