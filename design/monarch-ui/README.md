# Monarch UI — design source

These are the Monarch UI mockups: the look-and-feel reference the firmware is
built against. They are the source files of a Claude **Design** canvas (artboards
in `project/*.dc.html`, indexed by `project/canvas.json`).

## Boards
- `project/Launcher.dc.html` — top-level launcher (Faces, Calendar, Stopwatch,
  Position, LoRa, Notifs, Data Bank, Settings, Power, Tools, Recon, Orca, …).
- `project/Main.dc.html` — Tools suite.
- `project/Recon.dc.html` — Recon categories (WiFi, Bluetooth, LoRa, NFC, Thread,
  Zigbee, Misc).
- `project/ReconWifi.dc.html` — the WiFi recon dashboard (full-featured design:
  live-signal RSSI waveform, networks/channel scope with tap-to-drill, actions,
  Field-Op). NOTE: firmware v1 (`ReconWifiPage.cpp`) ships a trimmed, crash-safe
  subset of this; the waveform + per-channel scope are being re-added to firmware
  incrementally. This board is the target design.
- `project/Settings.dc.html` — Settings (join network, saved networks, reveal
  saved password, time & NTP).
- `project/Control.dc.html` — Control centre (companion AP + web panel).

## Editing
These render in the Claude Design canvas (open beside a chat, or from
claude.ai/artifacts → "Monarch UI"). They are `.dc.html` with DCLogic components
and a `data-props`/`renderVals()` model — not standalone pages; they rely on the
Design runtime to render. Treat this copy as the versioned snapshot; edit in the
canvas and re-export here, or edit here and re-publish to the canvas.

Accent token across boards: `#C2552A` (burnt orange). In firmware this is the
RGB565 value `0xC2A5` decoded via `colorFrom565()` — do not naively convert to
RGB888.
