# Monarch — T-Watch Ultra Firmware

Living working doc · Dec 26, 2026 · owner @john

A smartwatch that works out of the box for a non-technical user — readable text, English, no setup gymnastics — built as a Christmas present. Every candidate firmware was flashed and driven on the real device before judging it, not read about.

Background and decision history — the firmware recon, the NocSif/13-37/SCR feature reviews, the baselines and the G–K disposition — now lives in the [Monarch — context & history](https://claude.ai/artifact/BAYDiEPuj2iEUyyHup4Qyf) doc, so this one stays current only.

## The decision — Monarch forks WatchOS-Ultra

Monarch is our fork of WatchOS-Ultra (“Kronos” v1.4.1, repo `diggaknoxville/WatchOS-Ultra`). It is **MIT licensed**, so forking it into Monarch is fully legitimate — we keep the MIT notice and attribution. It has the nicest, most responsive UI of everything driven, and a feature set worth inheriting rather than rebuilding from zero.

## The engine Monarch is built on

Arduino-ESP32 3.3.0 via the pioarduino platform (ESP-IDF 5.5 underneath), built with PlatformIO. The UI is LVGL 9.4 driven by a custom compositor — pages render once, cache as RLE surfaces, and DMA-push to the AMOLED over QSPI, TE-synced. That compositor is why it feels so smooth: no full repaints per frame.

| Layer | What it is | Role |
| --- | --- | --- |
| Framework | Arduino-ESP32 3.3.0 / pioarduino (ESP-IDF 5.5) | Build + runtime |
| UI | LVGL 9.4 + custom compositor | Smooth, cached rendering to CO5300 AMOLED |
| Radio | RadioLib 7.4 | SX1262 LoRa / Meshtastic |
| Power | XPowersLib | AXP2101 PMU |
| Motion | SensorLib | BHI260AP (steps, activity, tilt) |
| BLE | NimBLE-Arduino | Phone companion, media remote |
| Board support | vendored LilyGoLib fork + TinyGPSPlus | Hardware bring-up, GNSS |

Fonts: Orbitron (numerals) + Rajdhani (text) subsets, Material Symbols icons. NFC libraries are present but disabled.

## What it already does (inherited)

Carousel: Launcher · Watch face · AI-Limits · Activity · Agenda · Position (GPS) · LoRa · System. Apps: Calendar, Maps/Navi, Stopwatch, LoRa messenger, Connect, Settings, Faces (14), Power, Media remote, Calibration, Games (9), scientific Calculator. Plus always-on display, wrist-wake, haptics, I2S audio, USB mass-storage.

The standout is the built-in **web portal**: the watch spins up its own WiFi hotspot (scan a QR to join) and serves a real API.

| Endpoint | What it does |
| --- | --- |
| `/api/notify` | Push a notification to the watch |
| `/api/lora`, `/api/inbox` | Send / read LoRa mesh messages from a browser |
| `/api/calendar` | Push calendar events |
| `/api/find` | Find-my-watch (ring / buzz) |
| `/api/media` | Media remote control |
| `/api/ailimits` | Feed the AI-usage dashboard (over WiFi) |
| `/api/ota/upload` | Update firmware over WiFi — no cable, no buttons |
| `/api/sd/upload` | Upload files to the SD card |
| `/api/settings`, `/api/status`, `/api/time` | Config + status |

**AI-Limits** is a wrist dashboard of AI rate-limit usage % for Claude and Gemini (5-hour and weekly windows), with separate fields for agent/coding usage. It is display-only — numbers are pushed in over BLE or WiFi (`/api/ailimits`). The feeder is not in the repo, so it shows zeros until something feeds it. There is no on-watch chatbot.

## Monarch roadmap

1. **English (the gating one).** WatchOS is German-only — strings hardcoded, no language setting. Monarch’s first job: pull the German text out of the UI source and translate it, then rebuild. This is what makes it usable as the present.
2. **Painless flashing.** Build Monarch in TinyUSB mode so the button-free 1200-baud touch works, add a serial reboot-to-bootloader command, and use the portal’s `/api/ota` for cable-free WiFi updates. Ends the button/RST struggle (Jack has arthritis — the physical combo is agony).
3. **Live AI-Limits.** A small laptop script that POSTs real Claude/Gemini usage to `/api/ailimits`, so that dashboard shows true numbers — no phone app needed.

## Flashing playbook (hard-won)

- **Button-free download mode:** a 1200-baud serial touch drops *TinyUSB-CDC* firmwares (enumerate `303a:8227`) straight into the ROM bootloader — no buttons.
- **The wall:** *hardware-CDC* firmwares (`ARDUINO_USB_MODE=1`, enumerate `303a:1001` while running — BGTA, CGB, WatchOS) refuse every software reset. Those need the physical BOOT + RST combo. Monarch will ship TinyUSB mode to avoid this.
- **Buttons:** two on the left edge — lower-left is BOOT, upper is power. RST is a recessed pinhole by USB-C. The watch never powers off while on USB.
- **Always force `flash_mode = dio`** — this unit boot-loops on QIO.
- **Flash the big (2.5 MB) image at 115200** — higher baud drops mid-write on the flaky USB-JTAG.
- **pioarduino first-build fix:** run `tool-esptoolpy`’s `package-postinstall.py` manually once, then `pio run` works.

> ℹ️ Nothing here can brick the watch: the ESP32-S3 has a mask-ROM bootloader in silicon that always answers over USB. An interrupted write is the state we recover *from*, not a dead device.

## Current state & next step

On the watch now: WatchOS-Ultra, flashed clean and booting (German). CGB and BGTA builds are kept as fallbacks. Durable build artifacts live under `/home/jack/twatch-ultra-flash/`.

English pass complete (2026-12-26): all \~470 UI strings translated German → English via an auditable per-file map (3 script passes + manual fixes), swept to convergence. It builds clean (2.53 MB, 80% of the app slot) and the firmware binary is verified English — 38 English strings present, zero German left. Left for later: the WordClock face (a German letter-grid that needs a redesign, not a translation), the offline-map German place names, and the code comments (still German, build-irrelevant). The English build is now flashed and running on the watch (button-free USB flash).

## Build log

Scope lock: keep the current look and feel — no reskin yet (the Monarch aesthetic comes later). Each change request and its state:

> ⚑ **PRIORITY DIRECTIVE — Jack, direct order (2026-12-26):** Include **ALL X-tagged (Field-Op) tools** in Monarch. Settled scope — not to be re-litigated, second-guessed, or re-debated. Execute decisions as given.

| Change | Status | Notes |
| --- | --- | --- |
| English translation | Done | All German UI strings → English over 6 passes; verified by spell-checking the binary against English; flashed button-free. WordClock grid + map place names stay German by design. |
| Remove AI-Limits | Planned | Drop from the carousel + the launcher so it is gone from the watch; backend code left dormant (full strip optional later). |
| Fix Calculator layout | Planned | Keypad digits misaligned. Cause: the LVGL flex SPACE\_BETWEEN wrap grid (and the grid box is 290px tall vs 294px of content). Fix: rebuild on a deterministic 4-column grid, same colours/sizes. |
| Remove Games | Planned | Drop the Games launcher entry + build; reclaims \~80 KB flash (file strip optional). |
| WiFi client (station mode) | Backlog | DECISION (committed): add a WiFi client (station mode) so the watch can get online. Enter home SSID/password via the companion portal (the on-watch keyboard is too small), save to NVS, auto-connect. Prerequisite for the dynamic maps download, NTP time sync, and feeding live data without a phone. |
| Dynamic maps (auto-download) | Backlog | Maps app reported an SD-card problem. Offline maps need a KNAV map file at /map/germany.knav on an inserted SD card; with none it falls back to a built-in Stuttgart-area map + city list and shows “No map (check SD)”. The maps are Germany-only today. For real offline maps here: confirm the SD card reads/writes, then compile a KNAV map of our own region with the host tool (tools/build\_germany\_map.cpp) and write it to /map/ on the card. Goal: maps should be dynamic (auto-load the region you are in) or global. Feasibility — a single detailed global map is not practical: the grid is hard-coded to Germany, and the place list + routing graph load resident in the 8 MB PSRAM, so a planet-wide road graph cannot fit (no global turn-by-turn on-device). Practical path: several regional .knav files on the card, auto-switched by GPS position (the V3 header already stores a per-file bounding box); optionally a coarse display-only world basemap, since map cells already stream from SD on demand — the limits are RAM and the fixed grid, not card size. DECISION (committed): build a dynamic maps system — whenever the watch is online (via the WiFi client) it auto-downloads the local region’s map to the SD in the background and switches to it by GPS, with NO user in the loop; cached regions stay usable offline. Needs: the WiFi client, a hosted region-map source, and the grid un-hardcoded from Germany. APPROACH (from 13-37): use slippy raster map tiles — standard OSM-style pre-rendered PNGs named /map/z/x/y.png on the SD — for the DISPLAY layer. They look great, render by just blitting PNGs, and can be sourced for anywhere on Earth with no custom builder (which kills the Germany-grid problem). This is the natural fit for auto-download: when online, pull the z/x/y tiles for the current region, cache to SD, pan them offline. Trade-offs: tiles are heavy (a city ≈ tens of MB, a country ≈ several GB, the whole planet impractical) so it is a cached region, not the globe; and tiles are pictures, so they give no on-device routing. If turn-by-turn is wanted, keep a thin vector layer (KNAV-style) underneath purely for routing. NET DESIGN: slippy tiles for display (pretty + auto-downloaded + works anywhere) + an optional vector layer only when we want routing. |
| Audio / video player | Planned | Play media from the SD card. Audio (MP3/WAV via the watch’s built-in I2S speaker) is feasible. DECISION: no on-device video decode. A PC-side converter pre-renders each video into watch-native frames at the screen resolution/fps — ideally the compositor’s RLE surface format (cheap to unpack, already how the UI draws) rather than raw RGB565 (\~0.4 MB/frame) — with PCM audio, packed in one file. The watch just streams frames from SD → DMA → AMOLED, audio via I2S, in parallel. Very feasible: it reuses the existing compositor/DMA path, no codec. Main tradeoff is file size/read bandwidth, which the RLE format keeps down. First milestone / reference: play the Godzilla: The Series (1998) animated opening (youtube.com/watch?v=1b2CtgkwJQA) — 2D cel animation, on-theme for Monarch; a \~1-min clip at the watch resolution is the target to prove the pipeline. |
| Two-mode: PG-13 / Field-Op | Planned | Core architecture goal. Normal (PG-13) = passive recon tool, the default. Field-Op (X) = unlocks the active/inject capabilities. See the Modes section for the NocSif feature split; other recon forks feed the same two buckets. |
| Remote control panel (web + USB) | Planned | HARD YES — keep NocSif’s Companion / desktop-bridge control panel: see the watch screen live AND fully operate it (touch, type, side buttons, brightness, SD files, reboot) from a phone/laptop browser or a PC over USB. Directly answers the tiny-UI / old-eyes problem — drive the watch from a big screen with a real keyboard. Must lock it down for Monarch: NocSif’s is an open AP with no auth (“owner-only” by policy only) — require a password/pairing. DELIVERY = browser-based (chosen): a Monarch web page using WebSerial / esptool-js plus the Companion, covering flash + backup/restore + screen-mirror + control + SD — cross-platform, zero install (the same approach as NocSif’s own web flasher). This folds in the useful parts of the native Desktop Bridge app (NocSif item 112), so no native .exe / AppImage gets built. Backup/restore also fixes the earlier “no backup kept” problem. **TRANSPORT (from SCR #31):** two transports over ONE JSON command API — (a) USB (WebSerial / esptool-js) for flashing, backup/restore and high-bandwidth screen mirror; (b) BLE Nordic-UART (NUS) for wireless live control from a phone or browser (Web Bluetooth), PIN-gated. Same JSON command vocabulary (SCR’s /api/cmd catalogue) works over both; the panel UI uses whichever transport is connected. BLE is command-only (too slow for video) — mirror + file transfer ride USB or WiFi-HTTP. The BLE-NUS API is also the hook for the Android companion. |
| Keypad text entry (Nokia multi-tap) | Planned | Monarch DEFAULT text-entry method, replacing the tiny QWERTY that made every fork’s keyboard unusable. Classic late-90s Nokia multi-tap: \~12 large keys (1-9, 0, \*, #); press a key repeatedly to cycle its letters (2 → a/b/c), a short timeout or the next key commits the character. Fewer, bigger, easier-to-hit buttons = far more legible, and the text line stays visible while typing. Key map: large keys, backspace, space (0), shift/case and symbol toggles, cursor. Optional later: predictive T9 (dictionary disambiguation) as an alternate mode. The tethered control panel keyboard (above) remains the big-text option when connected. |
| Android phone companion (notifications + media) | Planned | NocSif’s Phone Companion (feature 38) is iOS-only (Apple ANCS/AMS) — useless for the Android phone this watch is for, so item 38 is dropped. Monarch needs its own Android path: mirror phone notifications + media/music control over BLE. Recommended: speak a Gadgetbridge-compatible protocol (mature FOSS Android app that already does notifications, calls, media and weather for many watches, no vendor cloud). Alternative: a small custom companion app using Android’s NotificationListenerService + MediaSession. |
| User-friendly LoRa app | Backlog | DESIGN NOTE (a conversation, not yet speced). LoRa is genuinely useful tech — long-range, off-grid, no-infrastructure messaging and sensing — but has an unfortunately high entry bar for non-techies (frequencies, modes, mesh jargon). Goal: a Monarch LoRa app that makes it approachable for ordinary people, e.g. simple name-to-name or group messaging and presence without exposing the RF plumbing. Real use case: off-grid comms between the watch and family (him and his mom). To design together later. |
| GNSS sat-tracker (eye-candy) | Backlog | DESIGN NOTE: GNSS as functional eye-candy for the cosplay / tactical look. A live satellite sky-plot / radar — plot each satellite by its real azimuth & elevation (from the NMEA GSV data), per-sat detail cards (constellation: GPS / GLONASS / Galileo / BeiDou; PRN/ID; signal-strength bars; used-in-fix vs merely visible), animated sweep. All from data the u-blox M10 already streams — receive-only, no extra RF, so it is pure presentation polish. Reality check on the “aircraft ID” analogy: we can show rich per-satellite metadata we RECEIVE, but we cannot interactively query satellites, and we CANNOT receive ADS-B aircraft IDs (that is 1090 MHz — no hardware for it). So “pull details” = present the broadcast metadata beautifully. Strong showcase surface; make it sexy. TWO-LAYER DESIGN: (1) LIVE from the satellite — sky position (az/el), signal strength, health flag, used-in-fix; the u-blox M10 even exposes the raw nav subframes to decode on-watch. (2) ENRICHED from a small bundled database keyed on the broadcast PRN/SVID — satellite name, block/generation (e.g. GPS Block IIF / III), NORAD catalog ID, launch date, status. Together this gives an aircraft-tracker-style detail card per satellite, legitimately — live telemetry we can actually receive, plus identity/launch data from a local lookup table rather than beamed down. |
| Flash repartition (keep A/B OTA) | Planned | DECISION: keep A/B OTA (two app slots) so the gift watch can take safe, self-rollback firmware updates over WiFi after it’s given away — fix bugs remotely, no re-cabling. Current layout (app3M\_fat9M\_16MB): app0 3 MB + app1 3 MB + ffat \~9.9 MB. REPARTITION PLAN: since maps move to the SD card (slippy tiles + thin vector), the big internal ffat map blob is no longer needed — reclaim most of ffat and grow BOTH app slots, e.g. app0 5 MB + app1 5 MB + ffat \~4 MB. Nearly doubles code room while keeping A/B rollback. Note: repartition is applied at flash time, and it wipes ffat — do it deliberately, with a backup. |
| WiFi recon suite — base on SCR Terminal stack | Planned | PIVOT: adopt SCR Terminal’s WiFi stack + its shared-target toolchain (scan → target store → select → act) as Monarch’s WiFi base; adapt our tooling toward it rather than bolting SCR tools onto ours. PG: scan, results, recon radar, deauth radar, packet sniffer, deauth detect, active deauth shield, wardrive, CSI human radar + active probe, station join, NTP clock. X/Field-Op: targeted deauth, blackout, evil twin, beacon spam. |
| On-LAN recon — target recon pipeline | Planned | Base = NocSif On-LAN recon (richer, all PG). Adopt SCR’s IP-tracer WORKFLOW as a one-target-to-report pipeline: tap a host from Host discovery → chain resolve (NocSif DNS) → GeoIP (SCR, new) → port scan+banner (NocSif 22) → OS/device fingerprint (NocSif 23) → service discovery (NocSif 26) → HTTP/TLS recon (NocSif 27) → unified report + SD CSV. Keep SCR’s orchestration/CSV/GeoIP; drop its thin DNS/port-scan steps. |

## Modes: PG-13 (passive) & X / Field-Op (active)

*Goal definition only — which features exist and which mode they live in. Practicalities (how the gate works, what builds, how it is unlocked) are decided later.*

Monarch has two global modes:

- **Normal mode (PG-13)** — the default, and all the watch is unless deliberately changed. A useful, passive, hi-tech tool: scan, sniff, monitor, locate, log. Nothing transmits aggressively, nothing injects.
- **Monarch Field-Op mode (X)** — unlocks the aggressive, transmit / inject class of capability from the recon firmwares.

### Monarch WiFi + LAN suite — deduplicated master

*One row per capability, merging NocSif (WiFi 1–20, On-LAN 21–30) + SCR Terminal (A WiFi, B LAN). SCR = over-the-air front-end + select-then-act architecture; NocSif = deeper On-LAN recon + the capabilities SCR lacks. Superseded duplicates are folded in, not listed twice.*

### PG — WiFi recon / passive

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 1 | Scan + target list + select-then-act radar | SCR A2/3/4 base + NocSif 5 | P | PG |
| 2 | Promiscuous monitor / packet sniffer (+ activity spectrum) | SCR A6 + NocSif 4 | P | PG |
| 3 | Packet capture → SD pcap + live-to-Wireshark | NocSif 6 (keep Wireshark stream) | P | PG |
| 4 | Handshake / PMKID capture + hashcat export | NocSif 7 (SCR lost this with the dropped pet) | P | PG |
| 5 | WEP key recovery (IVs + ARP-replay farming) | NocSif 8 | P/A | PG |
| 6 | Anomaly detection + Deauth Radar (deauth-rate, evil-twin detect) | SCR A5/A7 + NocSif 9 | P | PG |
| 7 | CSI Human Radar + active probe | SCR A14/A15 | P/A | PG |
| 8 | Wardriving (APs + BSSID↔GPS log to SD) | SCR A13 + NocSif 12 | P | PG |
| 9 | Identity / MAC spoofing (randomise or adopt a seen MAC, hostname) | NocSif 2 | A | PG |
| 10 | Omit list (hide your own devices) | NocSif 11 | P | PG |
| 11 | Grab Wi-Fi from PC (BadUSB creds export) | NocSif 3 | A | PG |
| 12 | Station join + saved-network store + reveal saved pw | SCR A16 + NocSif 1/19 | P | PG |
| 13 | Software AP + web server (hosts the control panel) | SCR A1 + NocSif 15 | A | PG |
| 14 | NTP clock / time sync | SCR A17 + NocSif 12 | P | PG |
| 15 | Active Deauth Shield (defensive counter-deauth) | SCR A8 | A | PG |
| 16 | Target traffic sniff (ipsniff — passive, open-net only) | SCR B22 | P | PG |

### PG — On-LAN recon (NocSif suite as base)

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 17 | Host discovery (ICMP sweep + ARP + NBNS) | NocSif 21 (supersedes SCR B18) | A | PG |
| 18 | Port scan + banner + service guess | NocSif 22 | A | PG |
| 19 | Deep-dive fingerprint (OS / device) | NocSif 23 | A | PG |
| 20 | DNS toolkit (all record types) | NocSif 24 | P | PG |
| 21 | Traceroute | NocSif 25 + SCR IP tracer | A | PG |
| 22 | Service discovery (SSDP / UPnP / mDNS) | NocSif 26 | A | PG |
| 23 | HTTP + TLS recon (headers + cert) | NocSif 27 | A | PG |
| 24 | Packet crafter (hping-style, spoofable source) | NocSif 28 | A | PG |
| 25 | Netcat (raw TCP/UDP console) | NocSif 29 | A | PG |
| 26 | GeoIP lookup | SCR B24 (new) | P | PG |
| 27 | Result logging to SD | NocSif 30 + SCR B26 | P | PG |

> **DECISION (On-LAN):** keep NocSif’s On-LAN recon as the base (richer, all-PG), and adopt SCR’s **IP-tracer workflow** as a Monarch **“target recon pipeline”**: one target (IP, or a host tapped from Host discovery) auto-chains → resolve (NocSif DNS toolkit) → GeoIP (SCR, the one new step) → port scan + banner + service guess (NocSif 22) → OS/device fingerprint (NocSif 23) → service discovery (NocSif 26) → HTTP/TLS recon (NocSif 27) → unified report + SD CSV. KEEP from SCR: the pipeline/orchestration, one-target-to-report flow, CSV output, GeoIP. DROP SCR’s thin DNS/port-scan steps (superseded by NocSif). All PG.

### X / Field-Op — transmit / inject / intercept

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 28 | Targeted deauth + Blackout | SCR A9/A10 + NocSif 13 | A | X |
| 29 | Beacon spam / SSID flood | SCR A12 + NocSif 14 | A | X |
| 30 | Evil Twin + captive portal (creds logging) | NocSif 16 base + SCR A11 | A | X |
| 31 | Clone AP / beacon a probed SSID | NocSif 17 | A | PG (active beacon, but legit uses) |
| 32 | Raw 802.11 TX injection primitive | NocSif 18 | A | X |
| 33 | ARP MitM + traffic logger (HTTP/DNS/TLS) | SCR B19/B20 | A | X |
| 34 | Group Block (LAN client isolation) | SCR B21 | A | X |

---

## Monarch BLE suite — deduplicated master

*One row per capability, merging NocSif (BLE 31–41) + SCR Terminal (section C) + 13-37’s BLE detectors. SCR #31 (NUS control) is folded into the Remote control panel; SCR #32 (radio toggle) and NocSif #38 (iOS-only companion) dropped.*

### PG — BLE recon / passive

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 1 | BLE scan + device list + auto-sort/flag known types (Meshtastic/Flipper/AirTag/SmartTag/cameras) | NocSif 31 + SCR 27/28/29 + 13-37 scan | P | PG |
| 2 | Tracker detection (AirTag / Tile / SmartTag anti-stalk) | NocSif 32 + 13-37 AirTag | P | PG |
| 3 | Drone Remote-ID decode (drone + operator ID/location) | NocSif 33 (SCR lacks) | P | PG |
| 4 | Card-skimmer scan (flag skimmer BLE modules) | NocSif 34 + 13-37 skimmer | P | PG |
| 5 | GATT Explore (read services / characteristics) | NocSif 35 | P | PG |
| 6 | BLE Whisper Pair Auditor (Fast Pair vuln check) | SCR 30 (specialised GATT probe) | A | PG |
| 7 | Omit list (hide your own devices) | NocSif 41 | P | PG |

### PG — BLE output / control

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 8 | Advertise / Beacon (advert / iBeacon) | NocSif 36 | A | PG |
| 9 | BLE HID controller (keyboard/mouse/media/presenter for your OWN host) | NocSif 39 + SCR air-mouse | A | PG |

### X / Field-Op

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 10 | BLE Spam (pairing-popup flood: Apple/Google/Samsung/MS) | NocSif 37 | A | X |
| 11 | BLE HID injection — BadBLE / BLE Ducky (scripted DuckyScript over BLE) | NocSif 40 + SCR 33 | A | X |

*Dropped: NocSif 38 Phone companion (iOS-only → replaced by the Android companion build item); SCR 32 WATCH DOGS CONNECT (just a radio toggle). Folded: SCR 31 BLE-NUS control → Remote control panel transport.*

---

## Monarch LoRa / Sub-GHz suite — deduplicated master

*Merges the base firmware (Kronos: own 2-way mesh chat, position-over-mesh, Meshtastic DECODE, EU spectrum view) + NocSif (42–49) + SCR Terminal (D 34–58). “Bring in what’s better” = SCR upgrades us from Meshtastic listen-only to full send/receive, adds MeshCore + Bruce + a multi-protocol selector + region presets + POCSAG TX. The actual Monarch deliverable on top of all this is the backlog “user-friendly LoRa app” UX.*

### PG — messaging & mesh (the comms stack)

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 1 | Mesh text chat (2-way send/receive) | base P2P mesh + SCR lora send | A | PG |
| 2 | **Meshtastic client — decode + SEND/NodeInfo** (upgrade: base only decoded) | base RX/decode + SCR 46 TX | A | PG |
| 3 | MeshCore (authenticated mesh, HMAC + Ed25519 signed adverts) | SCR 42/44/45 (new) | A | PG |
| 4 | Bruce FSK chat | SCR 48 (new) | A | PG |
| 5 | Share GPS position over mesh | base (NavEngine) | A | PG |
| 6 | Multi-protocol mode selector (mesh / Meshtastic / pager / Bruce) | SCR lora start 0–3 (architecture) | P | PG |
| 7 | Node name/identity, message history, SD logging, console view | SCR 50/51/57/58 + base inbox | P | PG |

### PG — pager (POCSAG)

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 8 | POCSAG pager RX + TX (+ RIC / func / inversion config) | 13-37 pager + SCR 47/53/54/55 | A | PG |

### PG — spectrum / band / capture

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 9 | Band Survey / spectrum (902–928, retune 150–960, CAD detect) | NocSif 43 (richer) + base view | P | PG |
| 10 | Channel omit list | NocSif 44 | P | PG |
| 11 | Signal alerts (background band-watch → alert) | NocSif 45 | P | PG |
| 12 | Frequency / region selector (EU / US / AU / AS / 433) | SCR 56 + NocSif retune | P | PG |
| 13 | Sub-GHz capture / replay to .sub (FSK/LoRa, Flipper-style) | NocSif 46 | P/A | PG |
| 14 | Set frequency + rf stop/status + stuck-radio self-recovery | SCR 52/35/36 + NocSif 49 | P | PG |

### X / Field-Op

| # | Capability | Source / merge | P/A | Call |
| --- | --- | --- | --- | --- |
| 15 | Sub-GHz transmit — replay / encode / brute .sub (fixed-code only) | NocSif 47 | A | X |
| 16 | Signal Blast / RF jammer (CW carrier + timed jam) | NocSif 48 + SCR 34 | A | X |
| 17 | BADLoRa — remote BadUSB trigger over LoRa (!run/!cmd/!type, PIN-gated) | SCR 37–41 | A | X |

---

## Monarch NFC suite — consolidation

*NFC is **wholesale SCR Terminal (section E)** — nothing to dedupe. Base firmware has no NFC (the ST25R3916 is only powered, never used); NocSif only reads a tag UID (its emulate/write/key-recovery were unshipped stubs); 13-37 reads + writes NDEF data to blank tags. Both are strict subsets of SCR’s, which is the only shipping NFC implementation we found.*

**PG:** read/scan (59), stop/save/list/next/status/delete (60–65), export — Base64 + Flipper .nfc (66–67), **emulate a card you hold (68)**, write your own NTAG213/215/216/Ultralight tags (69–72), NDEF payloads — vCard/URL/WiFi/phone/SMS/text (73–78), live field monitor / skimmer detector (81), QR-to-NFC (82), RFAL plumbing (83).

**X / Field-Op:** Mifare Classic dictionary attack (79) — the break-in half of card cloning; EMV contactless payment-card reader (80) — kept behind X rather than dropped.

**Clone-your-own-card chain:** 79 dump keys + sectors (X) → 68 emulate (PG). This is the “copy my own hotel key / office fob” capability; the break-in (79) is X-gated, plain replay of held cards (68) stays PG. Physical cloning to another card isn’t supported (SCR’s writers are NTAG/Ultralight, not Mifare magic cards) — emulation is the clone endpoint.

---

## Monarch USB / HID suite — consolidation

*Section F is \~80% duplicate. **Base = NocSif’s USB section (52–60):** USB mode picker (CDC/HID/MSC/BootOS), CDC console + live PCAP, MSC file share (SD as a USB drive), bootable-OS serving (boot Tails off the watch), the full DuckyScript engine + macro picker (USB and BLE), and the desktop bridge (folded into the Remote control panel). BLE HID keyboard injection already lives in the BLE dedup (BadBLE / BLE-Ducky, X).*

**SCR’s F adds only three genuinely new things:**

- **Web DuckyScript editor (91/92)** — author payloads in a browser; pairs with the control panel. **PG** (authoring; running stays X).
- **Air Mouse (95/96)** — IMU-driven host cursor; the fun version of NocSif’s HID-mouse controller. **PG**.
- **Host file pull/push (102/103)** — automated exfil to /exfil + payload file-drop via the BadUSB chain. **X**.

*Everything else in F (BadUSB keyboard, run-script/inline, abort/list/read/save, layout/status, mouse click/scroll, media keys, USB CDC) duplicates NocSif’s engine/controllers or the BLE dedup — dropped as dupes. NocSif’s USB section is the base. X = injection + exfil; PG = authoring, air-mouse, mouse/media controls, operational.*

---

## Monarch Agent + Control Architecture (“ORCA”)

**Core design — one JSON command bus is the spine.** Every action = a JSON command dispatched to a tool (SCR’s JSON API is the model). All control surfaces are thin clients emitting the *same* JSON: the screen + on-screen keyboard, the remote control app (BLE-NUS / USB WebSerial), voice, and the AI agent. **The PG/X gate lives at the dispatcher** — one enforcement point; the AI can do nothing a human couldn’t do from the same mode. Adding a surface = a thin front-end, not a new backend.

**Mode toggle — Manual vs ORCA.**

- **Manual** — human-driven, the default.
- **ORCA** (MonsterVerse: the device that commands the Titans) — AI/Auto mode; a tool-using agent drives the onboard tools. **Human-triggered autonomy**: a human starts the task, ORCA plans + executes. **PG/X stays hard under ORCA** — ORCA touches only PG tools in normal mode; X tools still need the explicit Field-Op unlock, AI-driven or not.

**How the agent works:** a C++ loop in firmware sends the query + tool definitions to a *remote* model over HTTPS; the model returns tool calls; the firmware executes them locally (its own radios/sensors = the agent’s tools); results feed back; repeat. **No LLM on the device** (S3 only runs toy models — 260K–29M params, babble). Native tool-calling where the model supports it, prompt-based JSON fallback otherwise. Memory on SD. Verified precedents: esp32-harness (\~200-line C++ agent loop), Espressif **ESP-Claw** (needs ≥8MB flash + 8MB PSRAM — watch meets it), ESPAI / ESP32\_AI\_Connect (Arduino libs, tool-calling + TLS).

**Providers — OpenAI-compatible chat, selectable in UI, config on SD:**

- **Nous Portal** — `https://inference-api.nousresearch.com/v1` — Hermes 4.3-36B / 4-70B / 4-405B. Strong agentic tool-calling → primary ORCA brain.
- **Venice.ai** — `https://api.venice.ai/api/v1` (NOT `venice.ai` — that’s the web app) — tool-calling is model-specific; good for uncensored general chat.
- **xAI / Grok** — `https://api.grok.com/v1` — OpenAI-compatible chat **plus** the voice pipeline below.

**Key handling:** API keys live on **SD** (config file), never baked into firmware. Optional hardening: encrypt with an eFuse-MAC-derived key (file only works on that watch). For the xAI realtime voice path, use **ephemeral tokens** — the real `XAI_API_KEY` stays on Jack’s box; the box mints a 5-min token (`POST /v1/realtime/client_secrets`, `{"expires_after":{"seconds":300}}`) handed to the watch per session, so the watch never holds the long-lived key.

**Voice (ORCA’s ear/mouth) — verified xAI endpoints (docs.grok.com; auth `Authorization: Bearer $XAI_API_KEY`):**

- **STT:** `POST https://api.grok.com/v1/stt` (multipart `model`+`file`), model `grok-voice-transcribe-2.0`. **$0.10/hr REST, $0.20/hr streaming.** 38+ languages, word-level timestamps, Smart-Turn end-of-turn detection, diarization, 15 audio formats.
- **TTS:** `POST https://api.grok.com/v1/tts` (`text`/`voice_id`/`language` → MP3 / μ-law). **$15 / 1M chars.**
- **Realtime speech-to-speech:** `wss://api.grok.com/v1/realtime?model=grok-voice-latest`, model grok-voice-3.0. **$0.08/min ($4.80/hr) + $0.004 / text input.** Server VAD, tools, voices (default “eve”); audio arrives base64 in `response.output_audio.delta`.
- Reference builds (ESP32-S3): **thepuk** (S3 + AMOLED — closest hardware match to the watch), **grok-voice-esp32-openclaw** (thin device + bridge + OpenAI-compatible agent, \~$0.003–$0.006/turn — closest architecture, OpenClaw-based).

**Cost model — two voice paths:**

- *Cheap (default):* STT ($0.10/hr of audio) → text agent → screen (± TTS). A few-second command ≈ sub-cent; 10–50 turns/day ≈ **$1.50–$7.50/mo**.
- *Premium (conversational):* realtime speech-to-speech at $0.08/min — only while actively talking; 10 min/day ≈ **$24/mo**.
- **A VAD / wake-word gate is mandatory** — no speech detected, no audio streamed, no billing. This is what prevents cost runaway (the scary “$60/mo” only happens with 24/7 continuous streaming, which never occurs).

**Voice tiers:**

1. **Offline** wake-word + fixed commands via Espressif **ESP-SR** (WakeNet + MultiNet, S3, \~3–4MB PSRAM) — hands-free tool triggers, no internet, no key. Biggest single integration lift (ESP-IDF into the LVGL firmware) + a model partition in flash.
2. **Free-form** voice → xAI STT → agent → answer. Needs WiFi + xAI. (Local Whisper on Jack’s box once the GPU is back = free + private.)

**Build order (don’t build sideways):** (1) JSON command bus + PG/X gate — the spine; (2) screen + keyboard → bus; (3) remote app (BLE/USB) → bus; (4) ORCA agent (Nous/Venice/xAI, tool-calling → JSON); (5) voice (Tier-1 offline, then Tier-2 cloud) — last, heaviest. Don’t let voice block 1–4.

**Open caveats:** no useful on-device LLM (S3 toy-only); every agent/voice turn needs connectivity (WiFi, or BLE-tether to a phone); the realtime audio **codec / sample-rate for a microcontroller is not yet confirmed** — fetch the docs.grok.com speech-to-speech page before building the realtime path. GPU down → cloud-only for now; local Whisper/inference returns with the replacement GPU. (STT $0.10/hr and S2S $0.08/min confirmed from docs.grok.com; Grok’s mailbox note had the base URL as api.x.ai — the live examples use **api.grok.com/v1**.)

---

## Skinnable UI (Monarch Skins)

*Decision (Jack, 2026-12-26): the UI is fully **skinnable**, Windows-95-themes style. Every skin asset loads from **`/media/` on the SD card** — nothing baked in (fits the autonomous / user-provisioned model: skins are user content, dropped on the card).*

- A **skin** = a folder under `/media/skins/<name>/` holding: **wallpaper(s)**, an **icon set**, **sound effects** (WAV, played via the existing I2S path), and a **manifest** (`theme.json`: accent/palette, fonts, and which WAV maps to which event — boot, mode-switch, notify, alert, etc.).
- Firmware scans available skins, user picks one in Settings, assets load at runtime (LVGL images from SD + WAV playback). Builds on the base’s existing **Faces / theme engine**, so it’s an extension, not from scratch.
- **ORCA skin** = the signature example: ORCA-style sound set for events (boot, switch-to-ORCA, alerts). The user drops their own audio onto the SD — not baked, which also keeps the distributable firmware clean of third-party audio.
- Good **early visible/audible milestone** (wallpaper + icons + a WAV from SD) — slots in right after the Manual/ORCA mode shell.

## Aesthetic — a field instrument for a Monarch operative

Monarch should look like standard-issue field kit from MONARCH, the MonsterVerse agency: mid-century Atomic-Age government science, worn but precise. Pale eggshell-blue panel, bold black type, stamped status, monospace data readouts — a working instrument, not a consumer smartwatch. This also serves the core goal: high-contrast and daylight-legible.

### The org (for context)

MONARCH is the scientific organization that tracks Titan (Kaiju) activity across the MonsterVerse — founded in the 1950s by Bill Randa, Keiko Miura and Lee Shaw, running a global network of monitoring outposts, and the through-line of the films and the Apple TV series *Monarch: Legacy of Monsters* (told across 1950s and 2015 timelines). Our user is a **field operative**: readings, coordinates, comms, alerts.

### The look

- **Palette:** eggshell-blue background (institutional, archival), bold near-black ink. Accent colour reserved for meaning only — stamp-red for alerts, hazard-amber for caution, instrument-green for OK.
- **Type:** a heavy grotesque or slab for labels and the Monarch “M” crest; **monospace for all data** (coordinates, frequencies, counts, timecodes) — the field-instrument tell.
- **Motifs:** the Monarch “M” crest; stencilled / stamped labels (OUTPOST, FIELD UNIT, clearance level); a faint reticle or grid; redaction-bar styling for locked items.
- **Feel:** labelled like a real instrument, nothing rounded-and-cute; every screen reads as a logged readout.

### Proposed tokens (draft — to lock)

| Token | Value (draft) | Use |
| --- | --- | --- |
| bg | eggshell blue \~#DCE6E6 | panel background |
| ink | near-black \~#141414, heavy weight | text, crest, rules |
| alert | stamp red | critical / Titan alert |
| caution | hazard amber | warnings |
| ok | instrument green | normal status |
| data | monospace face | all numeric readouts |

### Open questions

- Lock the exact eggshell shade and the accent-red.
- Monarch “M” crest on the watch face — prominent, or a small corner mark?

Sources: role — [wikizilla](https://wikizilla.org/wiki/Monarch), [Den of Geek](https://www.denofgeek.com/tv/monsterverse-recap-what-is-monarch/); title/visual design — [Shine Studio](https://www.shinestudio.com/project-pages/broadcast/monarch-legacy-of-monsters).  JJ)  I like the first logo from wikizilla, and this is cosplay so it shoild be prominent.
