# The Settings and Controls screens

Esc, then Settings, opens the player's preferences. Every change shows at once and is saved to
`data/settings.toml`. The fields live in `game/Settings.h`. The screen is `ui/SettingsScreen.h` / `.cpp`.

## Tabs

| Tab | What's on it |
|---|---|
| Game | Screen (toolbar, hints, damage numbers, combo display), Mouse and controller, Combat, Fishing, Saving |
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

## Looking at them without playing

A `VOXELRPG_SCRIPT` can open either screen for a screenshot:

- `settings <tab> [scroll]`: tab 0 Game … 6 Sound.
- `controls <0 keyboard | 1 controller> [scroll]`.
