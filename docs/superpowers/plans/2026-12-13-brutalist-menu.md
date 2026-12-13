# Brutalist menu restyle Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the mod's own menu a web-brutalist look via a new default "Brutal" theme and remove the
"AnalG3N" brand from every on-screen string.

**Architecture:** Five new theme keys are parsed into `am_theme_t`. A file-scope style copy, set at the top of
`am_draw_cascade`, lets the existing static drawing primitives (rounded rects, shadow, frames) switch to square,
hard-shadow, thick-border drawing without threading the theme through every call. Selection and header fills
read the theme directly at their call sites.

**Tech Stack:** C (bionic, aarch64), NDK r27c clang, host-style test binary run on the goggles over adb.

**Spec:** `docs/superpowers/specs/2026-12-13-brutalist-menu-design.md`

## Global Constraints

- DJI's stock UI is not touched; the in-flight analog HUD keeps its style.
- Old theme JSON without the new keys must render exactly as today.
- Brutal palette: ground `#0A0A0A`, text `#FFFFFF`, data `#FFFFFF`, accent `#FFE600`, quiet `#A0A0A0`,
  border `#FFFFFF`, line `#3A3A3A`; radius 0, border 4 px, hard 8 px black shadow, solid selection and header.
- Visible strings: header `ANALOG`, version `v<ver>`, `MENU BEEPS`, `MENU BEEPS: ON|MUTED`, `LIVE TELEMETRY`,
  banner `ANALOG SOURCE`. Logs, file names and macros keep their names.
- No host gcc: tests compile with
  `toolchain-ndk/android-ndk-r27c/toolchains/llvm/prebuilt/windows-x86_64/bin/aarch64-linux-android28-clang.cmd`
  and run on the goggles at `/data/local/tmp/am_test`.
- /vendor writes only via `AnalG3N/tools/root/vendor_push.py` (md5-verified, ro afterwards).

## Review Focus

- Theme JSON with a new key set to a nonsense value (e.g. `"border_w": 99`): clamp, never crash or overdraw.
- Solid selection: text on the selected row must use ground colour, or it is white-on-yellow and unreadable.
- Toast pill, theme picker popup and channel grid cells also use rounded primitives: they must go square too.
- A user who had deliberately chosen `dji-dark` keeps it after the update (no forced migration in code).
- Switching theme live from the picker must update the style the same frame (style set per draw, not cached).

---

### Task 1: Theme style keys

**Files:**
- Modify: `AnalG3N/mods/mods/analog-menu/analog_menu.c` (`am_theme_t`, `am_theme_defaults`, `am_theme_parse`)
- Test: `AnalG3N/mods/mods/analog-menu/test_analog_menu.c`

**Interfaces:**
- Produces: `am_theme_t` fields `int radius; int border_w; int shadow; int select_fill; int header_fill;`
  Defaults: `radius=-1, border_w=1, shadow=0, select_fill=0, header_fill=0`.
  Clamps: radius -1..32, border_w 1..12, shadow 0..2, select_fill 0..1, header_fill 0..1.

- [ ] **Step 1: Write failing tests** `theme style keys parse` and `theme style keys default/clamp`:
  parsing `{"radius":0,"border_w":4,"shadow":1,"select_fill":1,"header_fill":1}` gives exactly those values;
  parsing `themes/dji-dark/theme.json` text gives -1/1/0/0/0; parsing `{"border_w":99,"shadow":7}` gives 12/2.
- [ ] **Step 2: Compile test with NDK clang, push, run on device; expect compile FAIL (no such fields).**
- [ ] **Step 3: Add the fields, defaults, `am_json_int` reads and clamps.**
- [ ] **Step 4: Run on device; expect `0 failures` and all prior checks passing.**
- [ ] **Step 5: Commit** (`git commit -- <files>` only; other WIP stays uncommitted).

### Task 2: Style-aware drawing and the Brutal theme

**Files:**
- Modify: `AnalG3N/mods/mods/analog-menu/analog_menu.c` (primitives at ~561-630, `am_draw_glass_box`, rail,
  sub-panel rows, picker popup, toast, `AM_DEFAULT_THEME`, `g_theme_names`/`g_theme_swatches` initialisers)
- Create: `AnalG3N/mods/mods/analog-menu/themes/brutal/theme.json`
- Test: `AnalG3N/mods/mods/analog-menu/test_analog_menu.c`

**Interfaces:**
- Consumes: Task 1 fields.
- Produces: `static void am_style_set(const am_theme_t *t)` called first in `am_draw_cascade`; file-scope
  `static am_theme_t g_am_style` (only style fields read). `AM_DEFAULT_THEME "brutal"`.

- [ ] **Step 1: Write failing tests** `brutal theme renders square`: render the brutal theme to a buffer and
  assert the rail panel's top-left corner pixel (rail.x, rail.y) equals the border colour (a rounded corner
  leaves it untouched); `default theme is brutal`: `am_theme_defaults` name is `brutal`; `dji-dark corner
  still rounded`: same pixel with dji-dark is not the border colour.
- [ ] **Step 2: Run on device; expect FAIL.**
- [ ] **Step 3: Implement.** When `g_am_style.radius >= 0`, round primitives use `min(r, radius)`;
  `am_shadow_rect` draws an opaque black rect offset (+8,+8) for shadow 1 and nothing for 2; glass box frame
  uses `border_w`, skips the `rim_hi` glint when radius is 0; header_fill paints the header band solid
  `t->text` and header titles/pills on it use `t->ground`; select_fill paints selected rows/cells opaque
  `t->accent` and their label, value, badge and chevron text use `t->ground`. Write `themes/brutal/theme.json`
  with the palette and keys from Global Constraints, `"name": "Brutal"`, opaque `bg_alpha` 255, same panel
  as dji-dark, no background image.
- [ ] **Step 4: Run tests on device; expect 0 failures. Render previews (rail and channel pages, both menu
  sides) for brutal and dji-dark, convert to PNG and view them; dji-dark must match `cur0.png`.**
- [ ] **Step 5: Commit.**

### Task 3: Remove the brand from visible strings

**Files:**
- Modify: `AnalG3N/mods/mods/analog-menu/analog_menu.c` (lines ~1159, 1347, 1771, 2015, 2647)
- Modify: `AnalG3N/mods/mods/sdr-view/sdr_view.c` (line ~372)
- Test: `AnalG3N/mods/mods/analog-menu/test_analog_menu.c` (update checks at ~346-349, 405, 420)

- [ ] **Step 1: Update tests:** VERSION row equals `"v" ANALG3N_VERSION`; beeps row label is `MENU BEEPS`;
  add `no visible AnalG3N`: render every category page and assert no row label/value buffer contains
  `AnalG3N` (use the existing row-meta/value helpers the test already calls).
- [ ] **Step 2: Run; expect FAIL.**
- [ ] **Step 3: Change the strings per Global Constraints.**
- [ ] **Step 4: Run; expect 0 failures.**
- [ ] **Step 5: Commit.**

### Task 4: Build and deploy to the goggles

- [ ] **Step 1:** Build `mod_analog_menu.so` and `mod_sdr_view.so` with NDK clang (flags from `build.sh`);
  run `tools/patch_tmp_paths.py` on `mod_sdr_view.so` (and on `mod_analog_menu.so` if `strings` shows
  `/tmp/odji-`).
- [ ] **Step 2:** Push both to `/vendor` with `vendor_push.py`; push `themes/brutal/` to
  `/data/local/tmp/odji/themes/brutal/`; set `theme=brutal` in the device's `analog.conf` (user asked for it).
- [ ] **Step 3:** Relaunch the UI via the RCE (`ui_vendor.sh`), open the menu (`touch analog-on`), and grab a
  screenshot with the menu's SCREENSHOT dump (`analog-shot.ppm`) to confirm on-device rendering, then close it.
- [ ] **Step 4:** Ask the user to open it on the goggles.
