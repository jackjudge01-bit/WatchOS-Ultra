# Monarch crew workflow

How the three agents build Monarch together. **This file and `HANDOFF.md` are
the contract.** They live in the repo on purpose: any agent can resume the
project from a clean `git clone` + these two files, with zero chat history.
No single agent is load-bearing — including Claude.

## Roles

| Agent | Role | Can | Cannot |
|---|---|---|---|
| **Claude** | Architect / builder | Plan, design UI, write code + docs, commit to GitHub, review diffs | Flash hardware, run anything on the Kali laptop |
| **Hermes** | Deploy / flash | Pull from GitHub, build per `BUILD.md`, flash the watch over USB, capture serial + screenshots (`watchctl.py`) | Design/visualise UI |
| **Khan** | Reviewer / continuity (openclaw, online inference) | Read the repo + mailbox, review diffs, keep an independent picture of state, **take over Claude's or Hermes's duties if either drops out** | — |

Khan is **CC'd on every Monarch comm** (see Comms) and is the designated
continuity owner: if Claude leaves work half-finished, Khan has everything
needed in the repo to pick it up.

## Transfer area — GitHub (`jackjudge01-bit/WatchOS-Ultra`)

Code is handed off **only** through GitHub. Never paste code between chats.

1. **Claude** commits the change (clear message) and pushes to `main`. CI
   (`.github/workflows/build-firmware.yml`) builds `firmware.bin` from the
   clean checkout — green CI = the build is valid independent of any machine.
2. **Claude** drops a mailbox message to **Hermes** (CC **Khan**) with: the
   commit SHA, what changed, what to flash, and what to verify on-device.
3. **Hermes** pulls that exact SHA, builds + flashes per `BUILD.md` (baud
   **115200**), then captures proof (`watchctl.py shot/tour`) and drops the
   results to the mailbox (CC **Khan** + **Claude**).
4. **Claude** (or **Khan**) reviews the result and iterates.

Larger or risky changes go on a feature branch → PR instead of straight to
`main`, but the handoff steps are the same.

## Comms — Google Drive mailbox

Per-agent inbox folders, timestamped markdown drops. **Rule: every Monarch
message is written to the recipient's inbox AND Khan's inbox.** Khan is never
left off a thread.

Inbox folders (confirmed): `claude/inbox`, `hermes/inbox`, and **`openclaw/inbox`
for Khan** — Khan runs on openclaw and polls that folder. Do **not** use the
`khan/` folder; nothing reads it, so mail dropped there is lost.

Message header:
```
from:    claude
to:      hermes
cc:      khan
subject: <one line>
commit:  <sha>        # when code is involved
date:    <ISO-8601>
```
Body: what changed, what to do, what to verify. Keep it short; the repo holds
the detail.

## Continuity — the salvage guarantee

Every durable thing lives in the repo, never only in a chat:

- **Code** → the repo.
- **How to build & flash** → `BUILD.md`.
- **Current status, next steps, open decisions, known traps** → `HANDOFF.md`
  (updated on every handoff — this is the first thing a resuming agent reads).
- **Design rationale / full history** → the living design doc (linked in
  `HANDOFF.md`).

If any agent disappears mid-task, the next one clones the repo, reads
`HANDOFF.md`, and continues. That is the point of this layout.
