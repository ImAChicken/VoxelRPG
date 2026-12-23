# The Settings and Controls screens

Esc, then Settings, opens the player's preferences. Every change shows at once and is saved to
`data/settings.toml`. The fields live in `game/Settings.h`. The screen is `ui/SettingsScreen.h` / `.cpp`.

## Tabs

| Tab | What's on it |
|---|---|
| Game | Screen (toolbar, hints, damage numbers, combo display), Mouse and controller, Combat, Fishing, Start menu, Saving |
| Display | The graphics preset, how far you see (chunk and render distance), Speed (render scale, loading threads, hidden chunk culling, draw order, particles), Shadow speed, Tree speed |
| World | The preset, Ground, Buildings, Water, Sky |
| Nature | The preset, Grass, Plants, Trees |
| Light | The preset, Sun and shadows, Lamps and torches |
| Characters | The preset, Outlines, Look |
| Sound | Volume, Effects |

Every row is still there (Eddie, 2026-12-17: "Lets not delete or hide any features, just cleanup layout"). They're
now grouped under headings rather than in one long Graphics list.

## Light bake and falloff

Light → Lamps and torches has two independent controls. Light bake selects Classic or Architectural (game.architectural_light, 0 or 1). Light fade changes the shader response (game.light_fade). For a low-cost comparison start with Classic and keep the same time of day. Ground and tree geometry are separate choices. See [baked lighting](../rendering/baked-lighting.md).

## Sky walls

World > Sky > **Sky walls** (`sky_walls` in settings.toml `[world]`): the walls round a pocket's sky rooms
([corruption](../world/corruption.md#the-sky-rooms)) drawn as the sky behind them (Sky, the default), or as plain
pale blue blocks (Plain). Plain also stops the copy of the sky each frame (`OpenGLRenderer::copySky`).

## The graphics preset

The **Graphics preset** row (CPU (low), Recommended, Real-time light, Custom) heads every graphics tab. It's the same
setting each time (`gSettings.graphics`). Picking a preset sets the rows it covers on all the tabs
(`GameSettings::forGraphics` lists them). Changing any of those rows by hand turns the preset to Custom. The
distances and the render scale are never touched by a preset.

## What a row does

The line above the buttons explains the row under the mouse, or under the controller's focus. Each row carries that
sentence where it's added.

## Adding a setting

1. Add a field to `game/Settings.h`, with lines in `load()`, `save()`, `clamp()` and `resetToDefaults()`.
2. In the `SettingsScreen` constructor, add one `addChoice(label, &field, { names }, help)` or
   `addSlider(label, &field, lo, hi, format, help)` under the right `heading()` of the right `page()`.
3. If the presets should set it, add it to `forGraphics`.

Rows appear in the order they're added. The UI font has no `%` sign, so shares are written `x0.85` or `60 / 100`.

## The Controls screen

`ui/ControlsScreen.h` / `.cpp`: a Keyboard tab and a Controller tab, one row per action under its section. Click a
binding, then press the new key (or button). The screen has a solid panel and a scroll bar when the list is longer
than the window. A long action name narrows its key box to fit, down to 200 pixels, before it falls back to small
type.

## Which controllers work

(Claude, 2026-12-21: Eddie's new Xbox controller was ignored on Linux.) The game reads a controller only when GLFW
takes it as a gamepad, and GLFW 3.4 takes one only if its built-in list has that exact model *and firmware
version*. A newer firmware than the list knows (Eddie's Xbox Series pad reports 0509; GLFW knows up to 0505) is
skipped. Windows reads Xbox pads through XInput and doesn't have the problem.

- **The mapping file**, `data/controls/gamecontrollerdb.txt` (SDL_GameControllerDB lines: a GUID, a name, which
  button and axis is which, the platform), is handed to GLFW at start (`input/PadMappings.cpp`, `padmap::install`
  after `glfwInit`). A line there wins over GLFW's own for the same controller. It holds Eddie's pad and GLFW 3.4's
  Linux lines for Microsoft pads.
- **A newer firmware:** for a controller GLFW still doesn't know, the game looks in the file for the same model with
  another firmware version (the GUID without its 13th-16th hex digits, `padmap::model`) and gives GLFW that line
  under the controller's own GUID, so a firmware update alone doesn't lose the pad.
- **The log:** every controller found, at start and when plugged in, goes in `logs/game.txt` with its GUID: a
  gamepad (and as what), or not known, with a line to add to the file (Xbox-style buttons to start from: check
  them in game).
- Test: `controls_test` (Eddie's line, every line well formed, a newer firmware found, not another platform's or
  model's).

## Looking at them without playing

A `VOXELRPG_SCRIPT` can open either screen for a screenshot:

- `settings <tab> [scroll]`: tab 0 Game … 6 Sound.
- `controls <0 keyboard | 1 controller> [scroll]`.
