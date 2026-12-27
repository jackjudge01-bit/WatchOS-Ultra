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

## Status — 2026-12-27 (Recon → WiFi dashboard)

**For Hermes — flash this and report.** New page builds clean; I compiled it
in CI (`[SUCCESS]`, `firmware.bin` = 2.82 MB). Flash per BUILD.md (BOOT→RST,
115200). There is no serial output to rely on (console still dead), so judge it
on-screen: open **Launcher → Recon → WiFi**.

**What to look for on-device:**
- Three panels: **Live Signal** (RSSI waveform), **Networks/Channel** (bar per
  ch 1–13, tap a bar), **drill list** (networks on the selected channel, vendor
  from OUI). Tap **Scan** first to populate.
- **Monitor** button toggles promiscuous sniffing on the selected channel; the
  waveform should then move with real captured-frame RSSI. Off = waveform tracks
  the strongest AP from the last scan.
- **Field-Op row (Deauth/Beacon/Raw TX) must be HIDDEN** unless the device is in
  ORCA mode (`opMode == OPMODE_ORCA`). In ORCA it shows but the buttons are
  **blank no-op stubs — they transmit nothing** (by design; the real transmit
  tools on the bus are untouched and still gated behind Field-Op elsewhere).

**Changed (committed to `main`):**
- `src/ui/pages/ReconWifiPage.cpp` (new) — the dashboard. Registered in
  `DisplayEngine.cpp`; `PG_APP_RECON_WIFI` added to `Navigator.h`; declared in
  `Pages.h`; Launcher `SUB_RECON` WiFi tile now opens it (was → Tools).
- `src/MonarchTools.cpp` — promiscuous callback now captures per-frame RSSI
  (`rx_ctrl.rssi`) and `wifi.promiscuous_status` reports `"rssi"`. Passive, tiny.

**Watch-outs:**
- App image is 2.82 MB against the 3 MB app partition — getting snug. Fine now,
  but keep an eye on it.
- Object count on the page is ~55 (bars + rows). ToolsPage fell over near ~60 in
  a composited grid; this page uses plain LVGL scroll and built fine in CI, but
  if it misbehaves, the drill list is capped at 5 rows and can go lower.
- Entering the page drops the STA link (channel work needs it); it rejoins saved
  WiFi on exit. If rejoin is flaky, that's the `wifi.join {}` call in `onHide`.
- Data shown is real: APs/RSSI from `wifi.scan`, waveform from promiscuous RSSI.
  Per-channel *client* enumeration (individual stations by MAC) is NOT built —
  the drill shows the networks on the channel. That's the honest next step if we
  want it (needs the callback to record station MACs).

**Accent reminder:** `0xC2A5` is valid RGB565 via `colorFrom565()`. Do NOT
convert it to RGB888.

## Status — 2026-12-27

**Done (on `main`):**
- `29348b2` — Launcher scroll fix. Apps past the first screen now scroll
  (grid moved into a tall `LV_SIZE_CONTENT` child = `scrollContent`; was
  pointing at the fixed viewport, so `maxOff` was 0 → no scroll + tearing).
- `cd87dcb` — `BUILD.md` added (canonical build/flash/screenshot runbook);
  `platformio.ini` `upload_speed` pinned to 115200.

**Verified on-device** (Hermes flashed `f8bd9e7`, Jack confirmed 2026-12-27):
the launcher scrolls to Settings / Power / Tools / Recon / Orca, no tearing.

**On-device — ToolsPage push 1 (`7e5304e`, Hermes flashed 2026-12-27):**
compiled clean (Flash 89.6%, RAM 40.4%). Category headers (WIFI / LAN / BLE /
LORA / GPS / NFC / AUDIO / USB / SYSTEM / FIELD-OP GATE) group the 49 tools with
accent borders on field-op tools, present on-screen (Jack visual check). Open
issues reported, for the next design pass (Claude):
- Layout: top-right corner clipped, top-left cramped. `RESULT_H=200` leaves only
  a ~212px view (`SCR_H - CONTENT_Y - RESULT_H - GAP`); result card at `CW=366`/
  `M=22` may clip the right edge; title (`M_HEAD`) vs content (`M`) may misalign.
- Performance: UI very slow — ~60 LVGL objects (49 buttons + 10 headers) in a
  flex-wrap grid inside a 212px scroll viewport; watch crashed (USB disconnect,
  possible OOM / render overload). Jack: "it looks bad."
- Tooling: `watchctl.py` screenshot blocked — USB-CDC serial command handler not
  responding (`goto`, `shot`, raw `S` all time out) though firmware runs (GPS
  telemetry flows). No automated screenshots until the serial console is fixed;
  iterate against Jack's direct visual checks meanwhile.

**Active — ToolsPage + look-and-feel (Claude owns the code; Hermes flashes):**
- ToolsPage visual redesign. Jack: "the tools menu looks like shit." Goal: the
  Monarch field-instrument look on every page — dark eggshell-blue bg
  (`0x2A3B4D`), light text (`0xA8C0C8`), burnt-orange accent; no white, black,
  or plain surfaces. Ship as incremental pushes; Hermes flashes + screenshots
  each (`python tools/watchctl.py shot tools.png --page app_tools`) so it's
  iterated against the real screen.
- **Accent colour — do NOT "fix 0xC2A5 → RGB888" naively.**
  `THEME_MONARCH_ORANGE = 0xC2A5` (Config.h) is a valid **RGB565** value, stored
  as a ushort and decoded by `accent()` via `colorFrom565()` → the correct burnt
  orange. A blind rewrite to an 888 literal breaks it. The real issue is dual
  representation: that 565 constant vs RGB888 literals in pages (e.g.
  LauncherPage `FIELD_ORANGE = 0xC2552A`). Unify to one canonical accent in the
  design pass. (Claude owns this; Hermes: leave the accent alone.)
  Progress: LauncherPage chip + underline now route through `accent()` (58c0611).
  Remaining: FacePage has a bespoke face-local `0xC2552A`, left alone on purpose
  (watchface design, not chrome).

**Backlog (Claude):**
- Calculator layout fix (keypad misalignment) — excluded from build via
  `build_src_filter` in `platformio.ini`.
- Remove AI-Limits + Games — DONE: both are already out of the `CAROUSEL[]`
  array (Navigator.cpp) and out of the launcher grid, and their pages are
  excluded from the build via `build_src_filter`. Backend/portal code left
  dormant per the original decision. (Stale "AI ->" carousel comment fixed in
  58c0611.)
- ORCA voice: Grok/Spock reference skeleton (`monarch_voice_skeleton.ino` — WS +
  I2S PCM16 to `wss://api.x.ai/v1/realtime`, Bearer key from NVS) received and
  parked in the claude mailbox. Review + adapt (pins vs LilyGoLib, PDM+I2S
  coexistence under the AXP/I2C lock, VAD, tool dispatch) at the voice phase —
  after the core gift UX is solid, not before.

**Full design history / rationale:** living design doc —
https://claude.ai/code/artifact/6db67e23-430a-4fbd-8316-69aaafe440ff
