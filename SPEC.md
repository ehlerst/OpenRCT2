# OpenRCT2 Reverse Engineering & Specification

## Issue #25904: Headless Startup Without Park URI

### Summary

When `openrct2 --headless` (or `openrct2-cli`) is invoked without a park URI,
the game enters the title scene in headless mode, which initializes an empty
park with no objects selected. Any subsequent interaction with park/guest info
or staff hire crashes because no objects are loaded.

### Exact Call Path

1. **Entry: `src/openrct2-cli/Cli.cpp:26`** (or `openrct2` main)
   - `main()` calls `CommandLineRun(argv, argc)`.
   - On `ExitCode::launch`, sets `gOpenRCT2Headless = true`,
     `gOpenRCT2NoGraphics = true`, then calls `context->RunOpenRCT2()`.

2. **Command dispatch: `src/openrct2/command_line/RootCommands.cpp`**
   - No subcommand → `HandleNoCommand()` (line 235).
   - `HandleCommandDefault()` (line 170) sets `gOpenRCT2Headless = _headless`
     (true), `gOpenRCT2NoGraphics = _headless` (true) at line 201–202.
   - `HandleNoCommand()` (line 237): calls `enumerator->TryPopString(&parkUri)`.
     With no park URI, `TryPopString` returns false.
   - `gOpenRCT2StartupAction` is **never set** — it retains its default value
     `StartupAction::title` (see `src/openrct2/OpenRCT2.cpp:16`).

3. **Initialization: `src/openrct2/Context.cpp`**
   - `RunOpenRCT2()` (line 314) calls `Initialise()`.
   - `Initialise()` (line 340) skips graphics, audio, UI windows when
     `gOpenRCT2Headless` is true. Calls `InitialiseRepositories()` directly
     (line 500) instead of going through the preloader scene.
   - Returns true → `Launch()` is called (line 1191).

4. **Scene selection: `Context.cpp:SwitchToStartUpScene()` (line 1019)**
   - Line 1022: `if (gOpenRCT2Headless)` → enters block.
   - Line 1024: `if (gOpenRCT2StartupAction != StartupAction::open)` → TRUE
     (it's `title`, not `open`).
   - Line 1026: **Forces** `gOpenRCT2StartupAction = StartupAction::none`.
   - Line 1038: `switch (gOpenRCT2StartupAction)` — there is **no case for
     `StartupAction::none`**, so it falls to `default:` (line 1127) →
     `nextScene = _sceneManager->getTitleScene()`.

5. **Title scene in headless mode: `src/openrct2/scenes/title/TitleScene.cpp`**
   - `TitleScene::Load()` (line 92):
     - `gameStateInitAll(getGameState(), kDefaultMapSize)` (line 109):
       **Initializes an empty park** with a default flat map.
     - `TitleInitialise()` (line 112): returns immediately if headless (line 207).
     - `TryLoadSequence()` may fail silently (no park objects).
   - `TitleScene::Tick()` (line 136):
     - `if (!gOpenRCT2Headless && GameIsNotPaused())` (line 152): skips
       title sequence updates and `gameStateUpdateLogic()` in headless mode.
   - Result: the game loop runs with an **empty, uninitialized park** — no
     objects, no rides, no guests, but the game state is "running".

### Root Cause

The core problem is in `Context.cpp:SwitchToStartUpScene()` (lines 1022–1027
and 1127–1130):

1. When headless and `gOpenRCT2StartupAction != StartupAction::open`, the code
   forces the action to `StartupAction::none` (line 1026). This is intentional
   per the comment ("NONE or OPEN are the only allowed actions for headless
   mode").

2. However, the `switch` statement has **no `case StartupAction::none:`**,
   so it falls through to `default:` which assigns the **title scene**.

3. The title scene is inherently graphical — it expects title sequences,
   UI windows (`titleMenu`, `titleExit`, etc.), and a valid park state for
   the title sequence park. None of these work in headless mode, but the
   scene still initializes an empty game state via `gameStateInitAll()`.

4. The `TitleScene::Tick()` correctly skips most logic in headless mode,
   but the damage is already done: an empty park is initialized and the
   game loop runs with it.

### Why This Works With a Park URI

When a park URI is provided (e.g., `openrct2 --headless ./my_park.sv6` or
`openrct2 host ./my_park.sv6 --headless`):

- `HandleNoCommand()` or `HandleCommandHost()` sets
  `gOpenRCT2StartupAction = StartupAction::open` and stores the path in
  `gOpenRCT2StartupActionPath`.
- In `SwitchToStartUpScene()`, the headless check at line 1024 sees
  `gOpenRCT2StartupAction == StartupAction::open` and does **not** override it.
- The `StartupAction::open` case (line 1051) loads the park from the URI
  and sets `nextScene = _sceneManager->getGameScene()`.

### Recommended Minimal Fix

**Option A: Exit with error when no park URI in headless mode** (preferred)

In `src/openrct2/command_line/RootCommands.cpp`, `HandleNoCommand()` (line 235):

When `gOpenRCT2Headless` is true and no park URI was provided, print an error
and return `ExitCode::fail` instead of `ExitCode::launch`.

```cpp
// In HandleNoCommand(), after TryPopString fails:
if (gOpenRCT2Headless)
{
    Console::Error::WriteLine("A park URI is required in headless mode.");
    Console::Error::WriteLine("Usage: openrct2 --headless <park_uri>");
    return ExitCode::fail;
}
```

**Option B: Handle `StartupAction::none` properly in `SwitchToStartUpScene()`**

In `src/openrct2/Context.cpp`, `SwitchToStartUpScene()` (line 1038):

Add a `case StartupAction::none:` before `default:` that either exits cleanly
or falls through to a safe shutdown instead of loading the title scene.

```cpp
case StartupAction::none:
{
    // Headless mode with no park URI: nothing to do.
    Console::Error::WriteLine("No startup action specified. Exiting.");
    Finish();
    return;
}
```

**Recommendation:** Implement **Option A** as the primary fix (fail fast at
the command-line parsing stage, before any initialization) and **Option B**
as a defense-in-depth safeguard.

### Files Involved

| File | Key Functions | Lines |
|------|--------------|-------|
| `src/openrct2-cli/Cli.cpp` | `main()` | 19–35 |
| `src/openrct2/command_line/RootCommands.cpp` | `HandleNoCommand()`, `HandleCommandDefault()`, `HandleCommandHost()` | 170–310 |
| `src/openrct2/OpenRCT2.cpp` | `gOpenRCT2Headless`, `gOpenRCT2StartupAction` (default) | 16–17, 25 |
| `src/openrct2/OpenRCT2.h` | `StartupAction` enum | 17–24 |
| `src/openrct2/Context.cpp` | `RunOpenRCT2()`, `Initialise()`, `Launch()`, `SwitchToStartUpScene()` | 314–318, 340–510, 1019–1135, 1191–1224 |
| `src/openrct2/scenes/title/TitleScene.cpp` | `TitleScene::Load()`, `TitleScene::Tick()`, `TitleInitialise()` | 92–170, 205–207 |

## Build Notes

- **Missing system package:** `libzip-dev` (libzip>=1.0) is not installed on this
  host and cannot be installed without sudo. The cmake configure step fails with:
  `Package 'libzip', required by 'virtual:world', not found`.
  To build: `sudo apt-get install libzip-dev`
- Diffs have been manually verified for syntactic correctness against the
  surrounding code style (Console::Error::WriteLine usage, ExitCode enum,
  StartupAction enum, Finish() method availability).

## OTLP HTTP/JSON Emitter

### Goal

Add an optional `--otlp-endpoint <url>` CLI flag so the dedicated server emits
OTLP/HTTP JSON metrics and logs to an OpenTelemetry collector (e.g.
`http://localhost:4318`) without blocking the 40 Hz game loop.

### Architecture Overview

```
┌─────────────────────────────────────────────────────────┐
│ Main Thread (40 Hz)                                     │
│  Context::RunFrame() → Tick() → Network::Update()       │
│                         │                               │
│   Every ~10s (400 ticks):                               │
│     OtlpEmitter::EnqueueMetrics(snapshot) ─────────┐    │
│                                                    │    │
│   On log event:                                    │    │
│     OtlpEmitter::EnqueueLog(record) ───────────────┤    │
│                                                    │    │
│   Context::RunFrame() tail:                        │    │
│     _backgroundWorker.dispatchCompleted()          │    │
└────────────────────────────────────────────────────┼────┘
                                                     │
                    ┌────────────────────────────────┼────┐
                    │ OtlpEmitter (lock-free SPSC    │    │
                    │  queue + BackgroundWorker)     │    │
                    │                                │    │
                    │  Dequeue → build JSON →        │    │
                    │  Http::DoAsync(POST) ──────────┼──▶ │
                    │                                │    │  OTLP Collector
                    │  On response: log errors,      │    │  :4318
                    │  discard payload               │    │
                    └────────────────────────────────┴────┘
```

### 1. CLI Flag Wiring

**File:** `src/openrct2/command_line/RootCommands.cpp`

Add a static variable and option definition following the existing pattern
(e.g. `_port`, `_password`):

```cpp
// Static variable (line ~59, near _password):
static u8string _otlpEndpoint = {};

// Option definition (line ~82, in kStandardOptions[]):
{ CMDLINE_TYPE_STRING, &_otlpEndpoint, kNAC, "otlp-endpoint",
  "OTLP HTTP endpoint for metrics and logs (e.g. http://localhost:4318)" },
```

In `HandleCommandDefault()` (line ~225), after the `_password` block, store
the endpoint in a new global:

```cpp
if (!_otlpEndpoint.empty())
{
    gOtlpEndpoint = _otlpEndpoint;
}
```

**New global (in `src/openrct2/OpenRCT2.cpp` / `.h`):**

```cpp
// OpenRCT2.cpp (~line 17):
std::string gOtlpEndpoint;

// OpenRCT2.h:
extern std::string gOtlpEndpoint;
```

**Config persistence (optional, future):** add `std::string otlpEndpoint` to
`Network` struct in `src/openrct2/config/Config.h` alongside `logServerActions`.

### 2. OTLP/HTTP JSON Schema

**Endpoint:** `POST {base_url}/v1/metrics`
**Content-Type:** `application/json`
**Body:** OTLP JSON `ExportMetricsServiceRequest` (simplified — single resource,
single scope, gauges only):

```json
{
  "resourceMetrics": [{
    "resource": {
      "attributes": [
        { "key": "service.name", "value": { "stringValue": "openrct2" } },
        { "key": "service.version", "value": { "stringValue": "<gVersionInfoTag>" } }
      ]
    },
    "scopeMetrics": [{
      "scope": { "name": "openrct2.server" },
      "metrics": [
        {
          "name": "openrct2.park.rating",
          "description": "Current park rating (0-999)",
          "unit": "1",
          "gauge": {
            "dataPoints": [{
              "asDouble": 850.0,
              "timeUnixNano": "1733443200000000000"
            }]
          }
        },
        {
          "name": "openrct2.park.guests",
          "description": "Number of guests currently in park",
          "unit": "1",
          "gauge": {
            "dataPoints": [{
              "asInt": "1234",
              "timeUnixNano": "1733443200000000000"
            }]
          }
        },
        {
          "name": "openrct2.park.cash",
          "description": "Current cash (GBP * 10)",
          "unit": "GBP",
          "gauge": {
            "dataPoints": [{
              "asDouble": 5000.0,
              "timeUnixNano": "1733443200000000000"
            }]
          }
        },
        {
          "name": "openrct2.park.value",
          "description": "Total park value (GBP * 10)",
          "unit": "GBP",
          "gauge": {
            "dataPoints": [{
              "asDouble": 250000.0,
              "timeUnixNano": "1733443200000000000"
            }]
          }
        },
        {
          "name": "openrct2.server.players",
          "description": "Connected player count",
          "unit": "1",
          "gauge": {
            "dataPoints": [{
              "asInt": "4",
              "timeUnixNano": "1733443200000000000"
            }]
          }
        },
        {
          "name": "openrct2.server.tick_ms",
          "description": "Main loop tick duration in milliseconds",
          "unit": "ms",
          "gauge": {
            "dataPoints": [{
              "asDouble": 5.2,
              "timeUnixNano": "1733443200000000000"
            }]
          }
        }
      ]
    }]
  }]
}
```

**Endpoint:** `POST {base_url}/v1/logs`
**Content-Type:** `application/json`
**Body:** OTLP JSON `ExportLogsServiceRequest`:

```json
{
  "resourceLogs": [{
    "resource": {
      "attributes": [
        { "key": "service.name", "value": { "stringValue": "openrct2" } }
      ]
    },
    "scopeLogs": [{
      "scope": { "name": "openrct2.server" },
      "logRecords": [
        {
          "timeUnixNano": "1733443200000000000",
          "severityNumber": 9,
          "severityText": "INFO",
          "body": { "stringValue": "Player 'Tim' joined the server" }
        }
      ]
    }]
  }]
}
```

### 3. Implementation Files

#### 3a. New: `src/openrct2/core/OtlpEmitter.h` / `.cpp`

```cpp
// OtlpEmitter.h
#pragma once

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace OpenRCT2::Otlp
{
    struct MetricSnapshot
    {
        uint16_t parkRating;
        uint32_t numGuests;
        money64 cash;
        money64 parkValue;
        int32_t numPlayers;
        float tickDurationMs;
    };

    struct LogRecord
    {
        std::string body;
        // severity / timestamp added at emit time
    };

    class OtlpEmitter
    {
    public:
        explicit OtlpEmitter(std::string endpoint);
        ~OtlpEmitter();

        // Called from main thread (lock-free enqueue).
        void EnqueueMetrics(const MetricSnapshot& snapshot);
        void EnqueueLog(LogRecord record);

        // Called from BackgroundWorker thread.
        void Flush();

        bool IsEnabled() const { return !_endpoint.empty(); }

    private:
        std::string _endpoint;
        std::string _serviceVersion;

        // SPSC queues (lock-free with mutex fallback for simplicity).
        std::mutex _metricsMutex;
        std::deque<MetricSnapshot> _pendingMetrics;

        std::mutex _logsMutex;
        std::deque<LogRecord> _pendingLogs;

        std::chrono::steady_clock::time_point _lastMetricsFlush;
        static constexpr auto kMetricsInterval = std::chrono::seconds(10);

        void SendMetrics(const std::vector<MetricSnapshot>& batch);
        void SendLogs(const std::vector<LogRecord>& batch);
        std::string BuildMetricsJson(const MetricSnapshot& s, uint64_t timeUnixNano);
        std::string BuildLogsJson(const std::vector<LogRecord>& records);
    };
}
```

**Key design decisions:**
- `EnqueueMetrics` / `EnqueueLog` are called from the main 40 Hz thread.
  They only lock a mutex to push onto a deque — O(1), non-blocking in practice.
- `Flush()` is dispatched to the BackgroundWorker (existing thread pool) via
  `GetContext().GetBackgroundWorker().Run(...)`. It drains the queues, builds
  JSON, and calls `Http::DoAsync()` so the HTTP POST runs on a `std::async`
  thread — the BackgroundWorker thread is not blocked on I/O.
- Metrics are batched every 10 seconds (400 ticks). Logs are flushed whenever
  any log record is enqueued (or batched up to ~100ms).
- All code is guarded by `#ifndef DISABLE_HTTP`.

#### 3b. Hook points

**Metrics collection — in `Context::Tick()` or `Context::RunFrame()`:**

Add a call after `Tick()` returns (or every Nth tick), guarded by headless:

```cpp
// In Context::RunFixedFrame(), after the Tick() while-loop (~line 1346):
if (gOpenRCT2Headless && _otlpEmitter && _otlpEmitter->IsEnabled())
{
    static int tickCounter = 0;
    if (++tickCounter >= 400) // 10 seconds at 40 Hz
    {
        tickCounter = 0;
        auto& gs = getGameState();
        Otlp::MetricSnapshot snap;
        snap.parkRating = gs.park.rating;
        snap.numGuests = gs.park.numGuestsInPark;
        snap.cash = gs.park.cash;
        snap.parkValue = gs.park.value;
#ifndef DISABLE_NETWORK
        snap.numPlayers = network.GetTotalNumPlayers();
#else
        snap.numPlayers = 1;
#endif
        // tick duration: measure in RunFrame or use _ticksAccumulator delta
        _otlpEmitter->EnqueueMetrics(snap);
    }
}
```

**Log hook — in `NetworkBase::AppendServerLog()`:**

```cpp
// In NetworkBase::AppendServerLog(const std::string& s) (~line 1262):
void NetworkBase::AppendServerLog(const std::string& s)
{
    if (Config::Get().network.logServerActions && _server_log_fs.is_open())
    {
        AppendLog(_server_log_fs, s);
    }
#ifndef DISABLE_HTTP
    auto* emitter = GetContext().GetOtlpEmitter();
    if (emitter && emitter->IsEnabled())
    {
        emitter->EnqueueLog({s});
    }
#endif
}
```

**Background flush — in `Context::RunFrame()`:**

```cpp
// In Context::RunFrame(), after Network::Flush() (~line 1300):
if (_otlpEmitter && _otlpEmitter->IsEnabled())
{
    _backgroundWorker.Run([]() {
        GetContext().GetOtlpEmitter()->Flush();
    });
}
```

Wait — the above pattern needs care. The `Flush()` itself calls `Http::DoAsync`
which returns a `std::future`. The BackgroundWorker's `Run()` should not block.
Better approach: schedule Flush periodically (every ~1 second) from the main
thread, and let Flush spawn async HTTP requests.

**Revised flush approach:**

```cpp
// In Context::RunFrame(), after the Tick while-loop:
if (_otlpEmitter && _otlpEmitter->IsEnabled())
{
    static auto lastFlush = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    if (now - lastFlush >= std::chrono::seconds(1))
    {
        lastFlush = now;
        _otlpEmitter->Flush();  // drains queues, fires async HTTP, returns immediately
    }
}
```

`Flush()` implementation:

```cpp
void OtlpEmitter::Flush()
{
    // Drain metrics queue
    std::vector<MetricSnapshot> metricsBatch;
    {
        std::lock_guard<std::mutex> lock(_metricsMutex);
        metricsBatch.assign(_pendingMetrics.begin(), _pendingMetrics.end());
        _pendingMetrics.clear();
    }
    if (!metricsBatch.empty())
        SendMetrics(metricsBatch);

    // Drain logs queue
    std::vector<LogRecord> logsBatch;
    {
        std::lock_guard<std::mutex> lock(_logsMutex);
        logsBatch.assign(_pendingLogs.begin(), _pendingLogs.end());
        _pendingLogs.clear();
    }
    if (!logsBatch.empty())
        SendLogs(logsBatch);
}
```

### 4. Dependencies & Guards

- All OTLP code is guarded by `#ifndef DISABLE_HTTP` since it depends on
  `Http::Do()` / `Http::DoAsync()`.
- The `Context` class gets a new member:
  `std::unique_ptr<Otlp::OtlpEmitter> _otlpEmitter;`
- The emitter is constructed in `Context::Initialise()` after the network
  and config are ready, only if `!gOtlpEndpoint.empty()`.
- `gOtlpEndpoint` defaults to empty string — no emitter unless `--otlp-endpoint`
  is explicitly passed.

### 5. Unit Test Plan

File: `test/tests/OtlpEmitterTest.cpp` (or similar)

Tests (no real HTTP — mock or validate JSON output):

1. **Disabled by default:** `OtlpEmitter("").IsEnabled() == false`.
2. **Enabled with endpoint:** `OtlpEmitter("http://localhost:4318").IsEnabled() == true`.
3. **Metrics JSON format:** Build a MetricSnapshot, call `BuildMetricsJson()`,
   validate it parses as valid JSON with expected metric names and types.
4. **Logs JSON format:** Build LogRecords, call `BuildLogsJson()`, validate
   JSON structure matches OTLP schema.
5. **Queue drain:** Enqueue metrics, call `Flush()`, verify queues are empty
   after flush (without real HTTP — stub `SendMetrics`/`SendLogs`).

### 6. Files Summary

| File | Action | Purpose |
|------|--------|---------|
| `src/openrct2/core/OtlpEmitter.h` | **NEW** | Emitter class declaration |
| `src/openrct2/core/OtlpEmitter.cpp` | **NEW** | JSON building, queue mgmt, HTTP dispatch |
| `src/openrct2/command_line/RootCommands.cpp` | Modify | Add `--otlp-endpoint` flag + `gOtlpEndpoint` wiring |
| `src/openrct2/OpenRCT2.h` | Modify | Declare `extern std::string gOtlpEndpoint` |
| `src/openrct2/OpenRCT2.cpp` | Modify | Define `gOtlpEndpoint` |
| `src/openrct2/Context.h` | Modify | Add `_otlpEmitter` member + accessor |
| `src/openrct2/Context.cpp` | Modify | Construct emitter, hook metrics + flush in game loop |
| `src/openrct2/network/NetworkBase.cpp` | Modify | Hook `AppendServerLog` for OTLP log export |
| `src/openrct2/config/Config.h` | Modify (optional) | Add `otlpEndpoint` to `Network` config struct |
| `test/tests/OtlpEmitterTest.cpp` | **NEW** | Unit tests for JSON format + queue behavior |
| `src/openrct2/CMakeLists.txt` | Modify | Add new source files to build |

## Issue #10338: Headless `log_server_actions = true` Not Logging

### Summary

When running a headless server with `log_server_actions = true` in `config.ini`,
the `serverlogs/` folder stays empty or actions are not logged. The root cause
is that `BeginServerLog` creates a **subdirectory named after the server's
in-game name** (`ServerName`) under `serverlogs/`. On Windows, server names can
contain characters that are invalid in directory names (e.g., `?`, `<`, `>`,
`:`, `"`, `/`, `\`, `|`, `*`). When the directory creation fails silently,
the log file cannot be opened, and all `AppendServerLog` calls become no-ops.

This was confirmed by the original reporter in 2026 after 5 years of
troubleshooting: their server name `{TOPAZ}Mozar's{PALEGOLD} Free For All
{YELLOW}[New? Join us here]` contained a `?` which is illegal in Windows
paths.

### Exact Initialization Order

1. **Config load** (`src/openrct2/config/Config.cpp:511`):
   - `ReadNetwork()` reads `log_server_actions` from `[network]` section of
     `config.ini` into `Config::Get().network.logServerActions`.
   - Default: `false`. Set to `true` by user in `config.ini`.

2. **CLI parsing** (`src/openrct2/command_line/RootCommands.cpp:312`):
   - `host` subcommand sets `gNetworkStart = Network::Mode::server`.

3. **Context startup** (`src/openrct2/Context.cpp:1153-1173`):
   - `InitNetworkGame(true)` is called when entering the game scene.
   - `gNetworkStart == Network::Mode::server` → calls
     `_network.BeginServer(gNetworkStartPort, gNetworkStartAddress)`.

4. **`NetworkBase::BeginServer()`** (`src/openrct2/network/NetworkBase.cpp:354`):
   - Line 355: `Close()` — calls `CloseServerLog()` (no-op if file not open).
   - Line 356: `Init()` — sets `status = Status::ready`.
   - Line 359: `mode = Mode::server`.
   - Line 377: `ServerName = Config::Get().network.serverName` — reads the
     **in-game server name** from config (may contain special characters).
   - Line 389: `BeginServerLog()` — opens the log file.

5. **`NetworkBase::BeginServerLog()`** (`src/openrct2/network/NetworkBase.cpp:1237`):
   - Line 1239-1240: Gets `serverlogs` directory path via
     `PlatformEnvironment::GetDirectoryPath(DirBase::user, DirId::serverLogs)`.
     - `DirId::serverLogs` (index 4) maps to `"serverlogs"` in
       `kDirectoryNamesOpenRCT2[]` (`PlatformEnvironment.cpp:52`).
     - Full path on Linux: `~/.config/OpenRCT2/serverlogs`.
   - Line 1241: `_serverLogPath = BeginLog(directory, ServerName, _serverLogFilenameFormat)`.
     - **`ServerName` is used as a subdirectory name!**
     - `_serverLogFilenameFormat` = `"%Y%m%d-%H%M%S.txt"` (line 208 in header).
   - Line 1242: `_server_log_fs.open(fs::u8path(_serverLogPath), std::ios::out | std::ios::app | std::ios::binary)`.

6. **`NetworkBase::BeginLog()`** (`src/openrct2/network/NetworkBase.cpp:1172`):
   - Generates timestamp-based filename via `strftime`.
   - Line 1186: `auto directoryMidName = Path::Combine(directory, midName)` —
     combines `serverlogs/` with `ServerName`.
   - Line 1187: **`Path::CreateDirectory(directoryMidName)`** — creates the
     subdirectory. **Return value is IGNORED.**
   - Line 1188: Returns `Path::Combine(directoryMidName, filename)` — full
     path like `serverlogs/<ServerName>/20260101-120000.txt`.

7. **`Path::CreateDirectory()`** (`src/openrct2/core/Path.cpp:50`):
   - Calls `fs::create_directories(fs::u8path(path), ec)`.
   - Returns `true` if no error code, `false` on failure.
   - **On Windows, `fs::create_directories` fails if the path contains
     invalid characters** (`<`, `>`, `:`, `"`, `/`, `\`, `|`, `?`, `*`).
   - `BeginLog` does NOT check the return value — continues with the
     (invalid) path.

8. **File open** (back in `BeginServerLog` line 1242):
   - `_server_log_fs.open()` fails silently because the parent directory
     wasn't created.
   - `_server_log_fs.is_open()` returns `false` forever.

9. **Logging attempts**:
   - `NetworkBase::AppendServerLog()` (line 1262) checks:
     ```cpp
     if (Config::Get().network.logServerActions && _server_log_fs.is_open())
     ```
   - `logServerActions` is `true`, but `_server_log_fs.is_open()` is `false`.
   - **Result: nothing is written. No error is logged.**

### Where AppendServerLog Is Called (and Skipped)

All call sites are inside `#ifndef DISABLE_NETWORK` (real implementations),
compiled for headless server builds (`DISABLE_NETWORK` is OFF by default).

| Call Site | File:Line | What It Logs |
|-----------|-----------|-------------|
| `BeginServerLog` | `NetworkBase.cpp:1259` | Server/client start event |
| `CloseServerLog` | `NetworkBase.cpp:1287` | Server/client stop event |
| `AddClient` | `NetworkBase.cpp:2132` | Client connection info |
| `ServerClientDisconnected` | `NetworkBase.cpp:2175` | Player disconnect event |
| `ServerClientJoined` | `NetworkBase.cpp:2468` | Player join event |
| `SetPlayerGroup` | `NetworkBase.cpp:3676` | Player group change |
| `AppendServerLog` (free fn bridge) | `NetworkBase.cpp:4062` | Called from `GameActionRunner` |
| `LogActionFinish` | `GameActionRunner.cpp:261` | **All game actions** (ride, path, scenery, etc.) |

**All of these are silently skipped** when `_server_log_fs.is_open()` is
`false` — which happens whenever the server name contains filesystem-invalid
characters (primarily a Windows issue, but could affect Linux with `/` in the
server name).

### Note on DISABLE_NETWORK Stub

`NetworkBase.cpp` contains an empty stub `AppendServerLog` at line 4372 inside
`#else // DISABLE_NETWORK`. This is NOT the cause of the bug — `DISABLE_NETWORK`
is a CMake testing option (off by default) and is independent of
`DISABLE_GUI` (headless). The headless server uses the real implementation at
line 4059.

### Contrast with Chat Logs (Which Work)

`BeginChatLog()` (`NetworkBase.cpp:1218`) passes an **empty string** `""` as
`midName` to `BeginLog`:
```cpp
_chatLogPath = BeginLog(directory, "", _chatLogFilenameFormat);
```
This means chat logs are written directly into `chatlogs/` without a
subdirectory. Server logs should do the same.

### Recommended Minimal Fix

**File:** `src/openrct2/network/NetworkBase.cpp`
**Function:** `NetworkBase::BeginServerLog()` (line 1237)

**Change line 1241 from:**
```cpp
_serverLogPath = BeginLog(directory, ServerName, _serverLogFilenameFormat);
```
**To:**
```cpp
_serverLogPath = BeginLog(directory, "", _serverLogFilenameFormat);
```

This writes server logs directly into `serverlogs/` instead of a
`serverlogs/<ServerName>/` subdirectory, matching the chat log behavior and
avoiding all filesystem-invalid character issues.

**Alternative (if subdirectory-per-server is desired):**
Sanitize `ServerName` before passing to `BeginLog` by replacing or stripping
characters invalid for the host filesystem. However, the chat-log approach
(no subdirectory) is simpler and sufficient — the log filename already
includes a unique timestamp.
