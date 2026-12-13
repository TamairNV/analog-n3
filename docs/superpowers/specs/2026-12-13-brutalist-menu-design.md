# Brutalist menu restyle and brand removal (short design)

## Intent

The user finds the current mod UI (soft teal, rounded, glowing) generic and the "AnalG3N" name embarrassing.
Restyle the mod's own screens in a web-brutalist style and remove the brand from everything visible.

## Scope

- In: the analog menu (`mods/analog-menu`) and the mod's own on-screen labels (`mods/sdr-view` banner).
- Out (user decision): DJI's stock UI is not touched. The in-flight analog HUD keeps its style (readability).
- Out: log lines, file names, version header names and wallpaper file names (never shown on screen).

## Approaches

1. Colour theme only: cheap, but corners, glows and shadows are hard-coded, so it cannot look brutalist.
2. Style knobs in the theme (corner radius, border width, hard shadow, inverted selection) plus a new
   "Brutal" theme as the default. Old themes keep their look and stay pickable. **Picked.**
3. Rewrite all drawing as brutalist and drop the old themes: simpler code, loses existing themes.

## Design

- Brand strings: header `ANALOG`, version row `v<ver>`, `MENU BEEPS`, `MENU BEEPS: ON|MUTED`,
  `LIVE TELEMETRY`, banner `ANALOG SOURCE`.
- New theme keys (defaults reproduce today's look): `radius` (-1 = current per-element radii, 0 = square),
  `border_w` (px, default 1), `shadow` (0 soft, 1 hard offset, 2 none), `select_fill` (0 tint, 1 solid
  accent block with ground-coloured text), `header_fill` (0 tint, 1 solid text-colour bar).
- "Brutal" theme: ground `#0A0A0A`, text `#FFFFFF`, data `#FFFFFF`, accent `#FFE600`, quiet `#A0A0A0`,
  border `#FFFFFF`, line `#3A3A3A`, opaque panels, radius 0, border 4 px, hard 8 px black shadow,
  solid selection, solid header. Becomes the default theme for new and existing installs that use the
  stock default.
- Host test checks: default theme parses with the new keys; old theme JSON without them parses unchanged;
  no visible string contains "AnalG3N".
- Previews rendered off-device and shown to the user before deploying to the goggles' /vendor.

## Left to the builder

Exact pixel offsets, how each card/pill maps onto the knobs, and the theme directory name (`brutal`).
