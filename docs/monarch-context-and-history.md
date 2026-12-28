# Monarch — context & history

Dec 27, 2026 · Archived from the Monarch working doc

Background and decision history offloaded from the living working doc, so that doc stays current. Nothing here is an active task — it is the “why” behind the current design. The feature source of truth is the deduplicated suites in the working doc, not this archive.

## Firmware recon — driven, with verdicts

WatchOS-Ultra won: the only candidate both feature-rich and polished. The rest split into “good features, unusable UI” or “readable UI, almost no features.” Every candidate was flashed and driven on the real device before judging.

| Firmware | Features | UI | Verdict |
| --- | --- | --- | --- |
| NocSif | Rich RF multitool (WiFi/BLE/LoRa recon, wardriving, BadUSB, mesh) | Text far too small even at max scale; “orrery” theme | Features yes, UI dead |
| 13-37 | RF/wireless tools, undifferentiated | Best of the forks, but the on-screen keyboard is unusably tiny | UI was the takeaway |
| Argus / X-CALMATI | 13-37 forks (+ anti-surveillance / RF) | Same unusable tiny keyboard | Keyboard blocker |
| WDG family | Watch-Dogs / PipBoy themes, mesh | Overall UI too small | UI too small |
| BGTA | Basic — clock, alarm, torch, keyboard, fitness; no RF | Big, readable pixel font (the legibility win) | Readable but near-empty |
| CGB-Watch | 3x3 grid, calc, WiFi, ESP-NOW chat, LoRa, notes web-portal | Clean, English, has a keyboard; less polished | Working fallback |
| WatchOS-Ultra | Maps/GPS, Meshtastic, 9 games, activity+sleep, calendar, calculator, web portal, AI-Limits | Best of all — slick, fast, LVGL + compositor; German-only | Chosen base for Monarch |

## NocSif feature catalogue, split by mode

The reference set the feature review pulled from. Superseded as source of truth by the deduplicated suites in the working doc; kept here for provenance.

| Subsystem | PG-13 — passive | X / Field-Op — active |
| --- | --- | --- |
| WiFi | scan / join, reveal saved password, MAC randomize, promiscuous monitor, AP/station/probe parser, PCAP to SD + live to Wireshark, handshake / PMKID capture, deauth & evil-twin detectors | deauth / disassoc (spoofed BSSID), beacon TX + flood, Evil Portal (captive-portal credential logging), clone-AP, raw 802.11 TX, WEP key recovery (ARP-replay) |
| On-LAN | DNS toolkit, SSDP / mDNS discovery, HTTP / TLS cert recon | host sweep, port scan / banner grab, fingerprint, traceroute, packet crafter (spoofable source IP), netcat |
| BLE | device scan + advert decode, AirTag / tracker detect + anti-stalk alert, drone Remote-ID decode, card-skimmer heuristic, GATT read | advertise / iBeacon, BLE Spam (pairing-popup flood), BLE HID / BLE Ducky |
| LoRa / sub-GHz | band survey (902-928 MHz + retune), signal alerts, packet capture (.sub), signal hunt | P2P transmit, .sub transmit (raw replay / fixed-code / captured / de-Bruijn brute-force), Signal Blast (CW carrier) |
| NFC | read tag (UID / type) | emulate / write (shipped as stubs) |
| GPS | live fix, GPX logging, wardrive (-> WiGLE CSV), clock sync | — |
| USB | CDC console, MSC file share, read-only bootable-OS, desktop bridge | BadUSB HID / DuckyScript injection, “Grab Wi-Fi from PC” credential export |
| Signal Hunt | cross-radio RSSI + IMU direction finder | offensive hand-off -> deauth / handshake / WEP / emulate |

NocSif is explicitly “for authorized security testing only.” The PG-13 / X split is the Monarch goal: passive by default, the aggressive set behind Field-Op mode.

## Baseline 0.2 — NocSif review complete (2026-12-26)

Every NocSif tool/app triaged and tagged PG (normal mode) / X (Field-Op) / drop (foundation already covers it).

- New Monarch apps to build (fill gaps, all PG): Notes, Files, Voice Memos, Level, Weather, Timer / Alarm / World Clock, Movie mode, GeoFence, Microphone meter, Sound / tone generator (incl. the shopping-trolley unlock tone).
- Design notes captured: dynamic auto-download maps, WiFi client (station mode), Android companion (Gadgetbridge route), pre-rendered video player (Godzilla-intro milestone), Nokia multi-tap keypad as default text entry, remote control panel (browser-based), two-mode PG-13 / Field-Op, user-friendly LoRa app, GNSS sat-tracker eye-candy.
- Deferred (scope control): NocSif source-only block (113-117: undocumented MIFARE / iCLASS crypto, cellmon) and planned block (118-126: NFC cloning suite, DNS tunnelling, USB-Ethernet variants, watch-to-watch walkie-talkie).

## Baseline 0.3 — 13-37 review complete (2026-12-26)

All 13 delta items tagged — every one landed PG (Matrix wallpaper dropped for the Monarch look; find\_mesh\_key.py = host-PC concept only).

- Adds to Monarch: TPMS reader; Pager RX/TX; APRS RX/TX; Tesla charge-port opener (fits mom’s pre-2022 car); Flock + Flipper detectors (code also flags drones + smart glasses); slippy-map display; Monarch-HUD detector badges.
- Decisions it triggered: mixed maps (slippy raster tiles for display + optional thin vector layer for routing, auto-downloaded by region to SD); keep A/B OTA + repartition (shrink ffat now that maps live on SD, grow both app slots).

## SCR Terminal — G–K disposition

SCR Terminal is a WDGWatch (Watch Dogs Go) derivative — it syncs to watchdogsgo.com. Sections A–F (the actual tools) are folded into the deduplicated suites in the working doc. The scaffolding sections:

- G (CLI) + H (JSON API): not capabilities — the command/API surface for the A–F tools. The gold (shared target-store + select-then-act workflow) is captured in the WiFi/LAN suites and the remote control panel. No separate import.
- I (apps, 267-280): all PG — kept as Monarch utilities (flashlight, stopwatch, countdown, audio recorder, QR gen/history, ADS-B radar + route lookup, LED-sign controller, ultrasonic repeller, system telemetry).
- I(b) watchfaces (281-286): SKIPPED — the base firmware’s faces are good.
- J (system, 287-301): the base firmware already covers brightness / volume / haptic / time / RTC / alarm / battery / compass / GPS. Only keeper: 287 Retro boot sequence (restyle as a Titan / MONARCH systems-check boot); 300 GPS / sat-view kept; 288 boot-gesture-lock dropped.
- K (cloud, 302-304): DROPPED entirely — WDGWars sync phones home to watchdogsgo.com; the gift watch does not phone home.
