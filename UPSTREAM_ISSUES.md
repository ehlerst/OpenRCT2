# Upstream Issues Tracked in `ehlerst/OpenRCT2`

This file tracks `OpenRCT2/OpenRCT2` issues targeted by our `-et` fork. Mark items `[x]` once fixed, tested, and committed to the fork.

## Active / Queued
- [x] **#25904** — Starting `openrct2 --headless` without any other arguments initializes a glitched empty park *(Beads: `op-bxa` -> `op-c5o`)*  
  Fixed in `5949940` (branch `fix/server-issues`): fail fast in `HandleNoCommand()` when headless + no park URI; defense-in-depth `StartupAction::none` handler in `SwitchToStartUpScene()`.
- [x] **#10338** — Headless server does not honor `log_server_actions = true` *(Beads: `op-qo5` -> `op-7e3`)*  
  Fixed on branch `fix/server-issues`: `NetworkBase::BeginServerLog()` no longer uses `ServerName` as a subdirectory of `serverlogs/` (server names like `...[New? ...]` contain characters that are invalid in Windows directory names, so directory creation failed silently and nothing was ever logged). Server logs are now written directly into `serverlogs/`, matching the chat-log layout. Covered by new `NetworkServerLogTests` in `test/tests/NetworkTests.cpp`.

## Backlog (Multiplayer / Headless Server)
- [ ] **#24806** — Dedicated headless Linux server crashes when client builds pre-built attractions
- [ ] **#27386** — macOS: Server exits silently with `SIGPIPE` (exit code 141) when hosting multiplayer
- [ ] **#27174** — Desync from footpath tool auto-repairing intersections on hover
- [ ] **#26830** — Opening initially non-Mini Golf rides with Mini Golf vehicles freezes servers / clients
- [ ] **#20559** — Multiplayer desync when a ride crashes
- [ ] **#11523** — Cannot place signs or banners in multiplayer after a while, until server gets restarted
