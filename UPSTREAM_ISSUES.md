# Upstream Issues Tracked in `ehlerst/OpenRCT2`

This file tracks `OpenRCT2/OpenRCT2` issues targeted by our `-et` fork. Mark items `[x]` once fixed, tested, and committed to the fork.

## Active / Queued
- [x] **#25904** — Starting `openrct2 --headless` without any other arguments initializes a glitched empty park *(Beads: `op-bxa` -> `op-c5o`)*  
  Fixed in `5949940` (branch `fix/server-issues`): fail fast in `HandleNoCommand()` when headless + no park URI; defense-in-depth `StartupAction::none` handler in `SwitchToStartUpScene()`.
- [ ] **#10338** — Headless server does not honor `log_server_actions = true` *(Beads: `op-qo5` -> `op-7e3`)*
- [x] **#22771** — `[Plugin]` Crash when calling `captureImage` on a headless instance *(Bead: `op-kis`)*
  Fixed in `b2feb85abc` (branch `pr-27328`, port of upstream PR #27328): `CaptureImage()` in `Screenshot.cpp` now throws a script-visible `std::runtime_error` when `gOpenRCT2NoGraphics` is set (headless), instead of asserting on the empty sprite set.

## Backlog (Multiplayer / Headless Server)
- [x] **#7270** — Hosting a server crashes when `users.json` is read-only *(Bead: `op-u0c`)*  
  Fixed in `49a572845c` (branch `pr-27329`, port of upstream PR #27329): wrap `Json::WriteToFile` in `UserManager::save()` in a try/catch that logs `Unable to save <path>`, so a read-only `users.json` no longer aborts the server on startup.
- [x] **#27330** — Hosting a server hangs or crashes when `users.json` contains anything but a list of users *(Bead: `op-ie9`)*  
  Fixed in `47adb15cfc` (branch `pr-27330`, port of upstream PR #27330): in `UserManager::save()`, step past entries that are not objects (`it++`) and reset a non-array root to an empty array before updating users, so a malformed `users.json` no longer loops forever or throws.
- [ ] **#24806** — Dedicated headless Linux server crashes when client builds pre-built attractions
- [x] **#27386** — macOS: Server exits silently with `SIGPIPE` (exit code 141) when hosting multiplayer *(Bead: `op-yzg`)*  
  Fixed in `f1747f339e` (branch `pr-27446`, port of upstream PR #27446): set `SO_NOSIGPIPE` on every TCP socket we create (listening, accepted, connecting) on `__APPLE__` in `Socket.cpp`, mirroring `MSG_NOSIGNAL` on Linux.
- [ ] **#27174** — Desync from footpath tool auto-repairing intersections on hover
- [ ] **#26830** — Opening initially non-Mini Golf rides with Mini Golf vehicles freezes servers / clients
- [ ] **#20559** — Multiplayer desync when a ride crashes
- [ ] **#11523** — Cannot place signs or banners in multiplayer after a while, until server gets restarted
