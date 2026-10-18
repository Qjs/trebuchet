# Menus, Campaign and Endless Design

Status: approved in conversation on 2026-10-18.

## Goal

The game gets a front end and an ending:

- a **main menu** with New Campaign, Endless, Options and Quit (Quit is
  native only);
- a **pause menu** on Esc;
- an **Options** screen;
- a **12-island campaign** that ends in a victory screen and can continue into
  **endless** mode;
- saved **settings** and **bests**.

## Flow

- **Launch:** the game opens on the **main menu**, drawn over the paused island
  with a slowly orbiting camera.
  - The footer shows the bests.
  - **New Campaign** and **Endless** start a fresh run of that mode on a new
    seed.
- **In play:** Esc opens the **pause** menu and stops simulation, the island
  timer and input. Its options are Resume, Options, Abandon run (back to the
  main menu) and Quit game (native only). There is no "restart island", to
  keep the roguelite rule.
- **Defeat:** the run-over panel adds "New best!" lines when they apply. R
  starts a new run of the same mode. The main menu is reached through the
  pause menu.
- **Campaign win:** toppling the castle on island `RUN_CAMPAIGN_ISLANDS` (12)
  in campaign mode pays rewards as usual, then shows **CAMPAIGN COMPLETE**
  instead of the victory panel. It shows the score and any "New best!", plus
  two choices:
  - **Keep going (Enter/R):** the run becomes endless, marked as a cleared
    campaign, and opens the workshop.
  - **Main menu.**
- **Endless** has no finish line.

## Run

- A new enum: `typedef enum RunMode { RUN_CAMPAIGN, RUN_ENDLESS } RunMode;`.
- `Run` gains `RunMode mode` and `bool campaign_cleared`.
- `run_start(Run *, uint32_t castle_seed, RunMode mode)`.
- `run_campaign_won(const Run *)` is true when the mode is campaign, the
  campaign isn't cleared yet, and `island == RUN_CAMPAIGN_ISLANDS`. It is
  checked on the island just won.
- `run_keep_going(Run *)` sets `mode = RUN_ENDLESS` and
  `campaign_cleared = true`.
- `RUN_CAMPAIGN_ISLANDS` (12) goes in `TREB_CASTLE_TUNING`.

## Settings and bests (`src/world/settings.{h,c}`, headless)

```c
/* X(field, kind, default, min, max); kind FLOAT or BOOL. The file key is the field name. */
#define TREB_SETTINGS(X)                               \
    X(orbit_sensitivity, FLOAT, 1.0f, 0.25f, 3.0f)     \
    X(invert_orbit_y, BOOL, 0, 0, 1)                   \
    X(zoom_speed, FLOAT, 1.0f, 0.25f, 3.0f)            \
    X(fullscreen, BOOL, 0, 0, 1)                       \
    X(ui_scale, FLOAT, 1.0f, 0.75f, 1.5f)              \
    X(show_shot_graph, BOOL, 1, 0, 1)                  \
    X(master_volume, FLOAT, 1.0f, 0.0f, 1.0f)          \
    X(sfx_volume, FLOAT, 1.0f, 0.0f, 1.0f)

/* X(field) */
#define TREB_BESTS(X) X(campaign_best_score) X(campaign_clears) X(endless_best_island) X(endless_best_score)
```

- `Settings` and `Bests` structs are generated from these tables.
- `settings_default()`.
- `settings_write(const Settings*, const Bests*, char *buf, size_t cap)`
  writes `key=value` lines.
- `settings_parse(const char *text, Settings*, Bests*)`:
  - fills fields over whatever the structs already hold, normally the
    defaults;
  - ignores unknown keys and garbage;
  - clamps values to the min/max range;
  - never lets bests go negative.
- **Recording bests.** Both functions return `BEST_*` flags for what
  improved:
  - `bests_campaign_clear(Bests*, int score)` adds a clear and updates the
    best campaign score.
  - `bests_endless(Bests*, int island, int score)` is called when an endless
    run ends, by defeat or abandon. It updates the best endless island and
    score.

## Storage (`src/platform/storage.{h,c}`)

- `storage_load(char *buf, size_t cap)` and `storage_save(const char *text)`.
- **Native:** `SDL_GetPrefPath("QED Laboratory", "Trebuchet")` +
  `trebuchet.cfg`, through `SDL_LoadFile` and `SDL_SaveFile`.
- **Web:** `localStorage["trebuchet.cfg"]`, through `EM_JS`.
- Saving happens when a setting changes (on closing Options) and when a best
  is recorded.

## Effects of the settings

| Setting | Effect |
|---|---|
| Orbit sensitivity | scales camera orbit |
| Invert vertical | inverts the vertical orbit |
| Zoom speed | scales the wheel |
| Fullscreen | `SDL_SetWindowFullscreen` (on web the browser may refuse without a click) |
| UI scale | multiplies the HUD layout scale |
| Show shot graph | the starting state of the G toggle |
| Volumes | stored for future audio |

## UI (`hud.cpp`)

The menu, pause, options and campaign-complete windows are styled like the
workshop. `HudModel` gains:

- `screen` (menu or play);
- `paused`;
- `settings` and `bests`;
- `best_flags`;
- `campaign_complete`;
- `web`, which hides the Quit buttons.

`HudActions` gains these requests:

- `new_campaign`, `new_endless`;
- `quit`;
- `resume`, `abandon`;
- `keep_going`, `to_menu`;
- `settings_changed`.

Options edits `Settings` in place through `HudActions.settings`.

## Input

- Esc no longer quits; `escape_pressed` is a key edge.
- Only closing the window quits.

## Tests

- **Settings:**
  - defaults;
  - the write/parse round-trip;
  - garbage and unknown keys are ignored;
  - out-of-range values are clamped.
- **Bests:**
  - `bests_campaign_clear` counts every clear, and only a higher score
    replaces the best;
  - `bests_endless` updates island and score independently and returns the
    right flags.
- **Run:**
  - `run_campaign_won` is true only on island 12 of an uncleared campaign;
  - `run_keep_going` switches to endless;
  - after keep going, `run_campaign_won` is false.
- **Visual check:** screenshots of the menu, options, pause, campaign
  complete, and run over with "New best!".
