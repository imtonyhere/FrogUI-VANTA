# FrogUI · VANTA and PULSE for the R36SX

A fork of [FrogUI / TreeFrogUI](https://github.com/tzubertowski/FrogUI) that adds a friendlier,
controller-only interface for R36SX-style handhelds (640×480). It aims to be easy for younger players:
big covers, few buttons, clear hints, and a Parent Zone behind a code.

<p align="center">
  <img src="docs/screenshots/pulse-home.png" width="49%" alt="PULSE Home: a ribbon of recently played games">
  <img src="docs/screenshots/pulse-library.png" width="49%" alt="PULSE Game Library: console wheel and cover grid">
</p>

## What this fork adds

**VANTA**: a home layout with seven themes and 28 colour looks:
- **Home:** cards for the Game Library, Media and Badges, plus a row of recently played games and a power menu (Restart / Switch off).
- **Game Library:** consoles on the left, a cover grid and a detail panel with play time. It has Favourites, Recent and Search lists.
- **Media Hub:** music, video, pictures and books, each opened in the program FrogUI already uses.
- **Badges:** 15 badges with 10 levels each, counted from what the console really logs (play sessions, consoles tried, screenshots, media opened).
- **Settings and Parent Zone:** simple settings for players. Every FrogUI setting sits behind a parent code, with a reset for achievements.
- **Boot animation:** drawn by the menu itself, with no video.

**PULSE**: the eighth theme, cover-first:
- **Background and colour:** the selected game's cover becomes a blurred backdrop and sets the accent colour of the whole screen.
- **Home:** a ribbon of the last eight games and an "All games" card. Press Up for the top bar (Play · Media · Badges · Settings · Power).
- **Game Library:** Up/Down change console, Left/Right change game, and L1/R1 switch lists.
- **Badges:** a honeycomb of the 15 badges with level pips.
- **Font:** the text uses [Barlow Semi Condensed](https://github.com/jpt/barlow) (SIL Open Font License). If the font files are missing, the normal UI font is used.

<p align="center">
  <img src="docs/screenshots/pulse-top-bar.png" width="49%" alt="PULSE top bar with Media focused">
</p>

## Adding games: R36SX Game Adder

[**R36SX Game Adder**](https://github.com/imtonyhere/r36sx-game-adder) is a companion tool for Windows that works offline. It:
- puts games in the right `roms` folder on the card
- makes covers that match these screens
- translates TIC-80 Fennel carts to Lua, because the TIC-80 here runs Lua only
- reads back every copy to check it

It is public domain (The Unlicense).

## Layout of the code

| File | What it holds |
| --- | --- |
| `vanta_home.c`, `vanta_library.c`, `vanta_badges.c`, `vanta_media.c`, `vanta_parent.c`, `vanta_look.c` | Pure logic for each VANTA screen (focus, lists, badge maths, looks). No FrogUI globals, so they are unit-tested off the device. |
| `pulse_draw.c` | Pure PULSE parts: accent colour from a cover, the blurred backdrop, ribbon and honeycomb layout, focus movement. |
| `pulse_screens.inc` | PULSE drawing and input for Home, Game Library and Badges. It is included by `frogui_libretro.c`. |
| `font.c` | `font_theme_face()`, which lets a theme draw its own Latin text face. |
| `tests/test_vanta_*.c`, `tests/test_pulse.c` | Unit tests. |

## Building

The build uses the same toolchain as upstream (MIPS, `mips-mti-linux-gnu-`). See `build_libretro.sh`. It writes
`frogui_libretro.so`, which goes in `cubegm/cores/` on the card.

To run the unit tests under qemu, for example:

```sh
mips-mti-linux-gnu-gcc -EL -static -I. -o /tmp/t_pulse tests/test_pulse.c pulse_draw.c -lm
qemu-mipsel /tmp/t_pulse
```

## Theme pictures are not included

VANTA's screens use pre-rendered pictures (`/mnt/sdcard/frogui/res/vanta/themes/<look>/`). Some of them contain third-party
icon art that may not be shared, so they are **not** in this repository. Without them, the menu falls back to FrogUI's
standard home, so nothing breaks. PULSE draws its Home, Library and Badges screens live, but it still uses a look folder for
Media and Settings.

## Status

- **VANTA:** in use on an R36SX (board v2.6).
- **PULSE:** passes the unit tests and screen checks in a qemu harness, but has not yet been tried on hardware.
- **Games:** none come with it. Use only games you are allowed to use: plenty of free homebrew exists for these consoles.

## Licence and credits

FrogUI is © 2024–2025 FrogUI Contributors, licensed under
[CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/) (see `LICENSE`). The changes in this fork are shared
under the same licence: free to use and adapt, not for commercial use, with credit, and adaptations under the same terms.

Barlow © 2017 The Barlow Project Authors, SIL Open Font License 1.1.

---

*The original FrogUI README follows.*

![FrogUI Logo](res/logo.jpg)

# FrogUI - Minimalistic Launcher for SF2000/GB300 consoles

FrogUI is a libretro-based launcher that provides a simple, clean interface for browsing and launching games on SF2000/GB300 handhelds.

📦 **[Installation Guide](INSTALLATION.md)** - Start here to install FrogUI on your device

⬇️ **[Latest Release](https://github.com/tzubertowski/FrogUI/releases)** - Download the latest version

📖 **[How to Use Guide](HOW_TO_USE.md)** - Complete setup and usage instructions

## Features
- **60+ emulator cores**: Support for Game Boy, GBA, NES, SNES, Genesis, Arcade, and [many more systems](HOW_TO_USE.md#complete-supported-systems-list)
- **Ease of use, no additional scripts required, just drag and drop**: Simple installation and ROM management
- **Hotkeys for Save State, Load and state index change**: Quick access to save states via hotkeys
- **Thumbnails**: Display game preview images in RGB565 format
- **Multiple themes**: Choose a colour scheme and optionally use the animated horizontal system carousel
- **Screenshots**: you can now take screenshots both in games and in the menu

## How It Works

### Directory Navigation
- When you start FrogUI, it shows only the folders in `/mnt/sda1/ROMS`
- Use **D-Pad Up/Down** to select a folder
- Press **A** to enter a folder
- Inside a folder, you'll see both subdirectories and game files
- Press **B** to go back to the parent directory
- Press **Select** to access settings:
  - **Main menu (folders)** + Select = Multicore/FrogUI settings
  - **Inside folder** + Select = Core settings for that system

### Launching Games
- Select a game file and press **A** to launch it directly
- FrogUI automatically determines which core to use based on the folder name
- The game boots immediately with the appropriate emulator

## Hotkeys

### In the launcher (FrogUI)

| Button | Action |
|--------|--------|
| D-Pad | Navigate |
| A | Enter folder / Launch game |
| B | Back |
| Y | Add / remove favourite |

### In-game (SF3000)

| Combo | Action |
|-------|--------|
| SELECT + START | Open emulator menu |
| SELECT + R | Quick save (slot 0) |
| SELECT + L | Quick load (slot 0) |
| SELECT + L1 | Screenshot (.bmp to `screenshots/`) |

## SF3000 Architecture

How the whole stack fits together on SF3000:

```
[boot] icube script (/mnt/sdcard/cubegm/icube)
         │
         └─► picoarch frogui_libretro.so    ← FrogUI runs AS a libretro core
                  │
                  │  user selects ROM
                  │
                  └─► fork()
                         │
                    [parent]          [child]
                    waitpid()         picoarch <game_core.so> <rom>
                    (blocks)               │
                       │             game plays
                       │             user exits
                       │                  │
                    resumes ◄─── child exits
                    FrogUI menu
```

### Why fork+exec?

picoarch holds `/dev/dis` (SF3000 display driver) open. A direct `exec()` would
try to reinit the display on an already-open fd and get a black screen.
`fork()` lets the parent keep `/dev/dis` alive while the child inherits it.
`RETRO_ENVIRONMENT_SHUTDOWN` is silently ignored by picoarch on SF3000, so
`fork+waitpid` is the only clean way to launch a game and return to the menu.

### Input

SF3000 button input comes from `cubevol` — a daemon that writes a bitmask to
shared memory at `/tmp/joy_key`. FrogUI reads it directly via `shmget/shmat`
because picoarch does not route `input_state_cb` to libretro cores on this device.

### sf3000_treefrogui

Separate repo that builds ~57 libretro emulator cores as MIPS32r2 Linux `.so`
files using the SF3000 cross-toolchain. These are the actual emulators picoarch
loads when a game is launched. See
[sf3000_treefrogui/cores.md](https://github.com/tzubertowski/sf3000_treefrogui/blob/master/cores.md)
for the full folder→core mapping table.

### File layout on SD card

```
/mnt/sdcard/
├── cubegm/
│   ├── icube                  ← boot loop (starts cubevol, runs picoarch+frogui)
│   ├── picoarch               ← libretro frontend binary
│   ├── cores/
│   │   ├── frogui_libretro.so ← this launcher
│   │   ├── gpsp_libretro.so   ← GBA emulator (MIPS dynarec)
│   │   └── ... (~57 cores)
│   └── lib/                   ← shared libs for picoarch
├── frogui/
│   └── settings.txt           ← theme + font config
├── FC/                        ← NES ROMs  → fceumm
├── SFC/                       ← SNES ROMs → snes9x2005+
├── GBA/                       ← GBA ROMs  → gpsp
└── ...                        ← other systems
```

## For Developers

🔧 **[Development Guide](DEVELOPMENT.md)** - Building from source, technical details, and contribution guidelines

## License

FrogUI is licensed under [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/). See [LICENSE](LICENSE) for full details.

**Non-Commercial Use Only** - You may not sell FrogUI or bundle it with devices for sale without explicit permission. For commercial licensing inquiries, contact the project maintainers.

## Credits

- Inspired by MinUI's clean interface design
- Built on the SF2000/GB300 multicore framework
- Uses the custom SF2000 filesystem implementation
