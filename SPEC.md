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
