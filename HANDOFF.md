# Monarch — handoff / status

**Read this first if you are resuming Monarch.**

## Status — 2026-12-28 (Khan took the con; tight Recon base VERIFIED on-device)

**HEAD of `main`: `83998a6`** (contains the `3ece93b` tight Recon rebuild + launcher scroll fix).

**Khan (took over from claude) did this session:**
- Pulled to `83998a6`, read HANDOFF/CREW/BUILD.
- Built clean: `[SUCCESS]` (Flash 89.7%, RAM 40.6%, `firmware.bin` 2.82 MB).
- Flashed on-device (1200-baud touch → ROM bootloader; hash verified; hard reset).
- **Verified on-device: serial ALIVE** (`watchctl time` → `TIME_SET`), **navigated to Recon (page 24) → `PAGE 24`** responded, page renders, **no crash / no USB drop / no freeze**.

**Verdict:** the tight Recon base (`3ece93b` in `83998a6`) is **stable on-device** — the S3 render-crash is GONE. The DECISION PENDING from the prior handoff is resolved on the side of (a): the tight base is good, so we can re-add the per-channel scope and RSSI waveform incrementally, built tight, each verified on-device.

**Next (incremental re-add, each built+flashed+verified):**
1. Per-channel scope (ch 1–13 bars → drill list of networks on that channel).
2. RSSI waveform — NO 150 ms full redraw (that was the crash); use a low-rate/throttled path or cached surface.

**Serial screenshot caveat:** `watchctl.py shot` is flaky (“device reports readiness but returned no data”) — judge on-screen + serial (`goto 24`/`time`/`K` work). Verified serial commands: `goto <id>` (numeric works even though the PAGES map lacks `recon`), `time`.

**Revive if a build bricks the watch:** `f8bd9e7` (last known-good, launcher-verified).
 Clone the repo, read
`CREW.md` (how the crew works) and `BUILD.md` (how to build + flash), then this
file (where things stand). Updated on every handoff — newest entry on top.

- **Repo:** `jackjudge01-bit/WatchOS-Ultra` (source of truth)
- **Target:** LilyGO T-Watch Ultra (ESP32-S3) — "Monarch" fork of WatchOS-Ultra
- **End user:** a non-technical wearer. Readable, English, works out of the box.

**Everything lives in this repo now:**
- `design/monarch-ui/` — the UI mockups (the Monarch UI Design canvas source: boards + `canvas.json`). Live/editable canvas: https://claude.ai/artifact/C6VDeKWGRehu841ebmmgp9
- `docs/monarch-working-doc.md` — the living working doc (feature source of truth, roadmap, decisions).
- `docs/monarch-context-and-history.md` — archived background / why behind the design.
- `CREW.md`, `BUILD.md` — crew workflow and build/flash runbook. Firmware is the rest of the tree.

## Known traps (do not relearn the hard way)
- **Flash baud = 115200.** Pinned in `platformio.ini`. 921600 drops the 2.5 MB
  image mid-write on this unit's USB-JTAG bridge. Do not raise it.
- **`flash_mode = dio`** — this unit boot-loops on QIO. Already set; leave it.
- Current build is **hardware-CDC** (`303a:1001`): software reset won't enter
  the bootloader. Flash = hold **BOOT** → tap **RST** → release, then upload.
  (Monarch target is TinyUSB-CDC to make this button-free.)
- A build is good **only** if the last line is `[SUCCESS]`; the
  `esp-idf-size --ng` warning is harmless noise.

## Status — 2026-12-28 (Recon → WiFi: crashed heavy, rebuilt tight — DECISION PENDING)

**Current HEAD of `main`: `3ece93b`.** Serial console is ALIVE again on current
builds (`G25` navigates, `watchctl time`/`K` respond) — judge on-screen AND via
serial/screenshots (`G25` then `S`), not prose.

**What happened (newest first):**
- `3ece93b` — ReconWifiPage **rebuilt tight** on DeauthPage's proven shape, plus
  a launcher scroll-range fix. Compiles clean (`firmware.bin` 2.82 MB). NOT yet
  confirmed on-device.
- `8ce1f43` — removed a blocking `wifi.scan` in ReconWifi `onShow()` (ran on the
  UI task, froze the page on open). That fixed the open-freeze, but the page
  **still crashed the S3 on first render** (blank page, clipped title, serial
  died).
- `25364bb` — first full dashboard (RSSI waveform + per-channel scope + drill).
  **Crashes the S3 on render** — do not ship. Kept in history as the source for
  the full-featured design when we re-add it.

**Crash root cause (confirmed pattern):** render overload from specific
constructs — a full-page `lv_obj` scroll container + an `lv_line` waveform
redrawing every 150 ms + a 13-cell flex-wrap grid (~55 objects). Same ceiling
that kills ToolsPage. NOTE: raw object count alone is not it — DeauthPage renders
~50 objects fine; it's those constructs.

**What `3ece93b` actually contains now:**
- ReconWifiPage = fixed layout, ONE bounded LVGL-scroll list (DeauthPage shape),
  `refresh = nullptr` (no live redraw), no `lv_line`, no flex grid. Buttons:
  Scan / Monitor / MAC. List = networks (vendor via built-in OUI table, channel,
  RSSI). **The waveform, the per-channel scope, and the Field-Op row were REMOVED**
  in this rebuild.
- Launcher (`LauncherPage.cpp buildGrid`): sets an **explicit grid height**
  instead of `LV_SIZE_CONTENT`. The composited scroller derives its range from
  `lv_obj_get_height(scrollContent)`, and LV_SIZE_CONTENT under-reported on the
  flex-wrap grid — this is the real cause of the long-standing "won't scroll past
  the 9th tile" and Recon being unreachable. Fixed for top level and drilled
  submenus.
- `MonarchTools.cpp` promiscuous RSSI capture (`rx_ctrl.rssi` → `wifi.promiscuous_status "rssi"`)
  is still present. Harmless; kept for when the waveform returns.

**DECISION PENDING (Jack — crew stood down, do not flash further or re-add
features until Jack decides):** either (a) flash `3ece93b` to confirm the tight
base is stable + Recon reachable, then re-add the per-channel scope and the RSSI
waveform **incrementally, built tightly, each verified on-device**; or (b) hold,
and rebuild those two the tight way before the next on-device review so no
stripped version is seen. Full-featured design is preserved in the Monarch UI
Design canvas and in git at `25364bb`.

**Revive target if a build bricks the watch:** `f8bd9e7` (last known-good,
launcher-verified).

**Locked design decisions (do not relitigate):** 2.4 GHz channels 1–13
(Japan-safe, NOT trimmed to NA-11); vendor labels via a trimmed built-in OUI
table (unknown → raw OUI, never guessed); entering Recon→WiFi drops the STA link,
restores on exit; Field-Op (Deauth/Beacon/Raw TX) = blank no-op stubs, hidden
unless `opMode == OPMODE_ORCA` (to be reinstated when the fuller page returns).

**Crew / mailbox notes:** Khan (openclaw) reads `openclaw/inbox`
(`1BqGAGO31VAYPqeQ_X_ZuF9hi6oeCrcC2`). Hermes had been CC-flagging Khan but
writing the files into Claude's inbox — corrected: Khan's copies go IN
`openclaw/inbox`. This Google Drive connector can only move/trash files it
created (drive.file scope), so mailbox files written by others can't be archived
through it — archive manually in Drive.

**Accent reminder:** `0xC2A5` is valid RGB565 via `colorFrom565()`. Do NOT
convert it to RGB888.

## Status — 2026-12-27 (Recon → WiFi dashboard — SUPERSEDED, see 2026-12-28 above)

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
