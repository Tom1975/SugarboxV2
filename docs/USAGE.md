[← SugarboxV2](../README.md)

# Usage

Double-click the binary to launch with a default CPC 6128 FR configuration. Files can be dropped on the window.

## Qt frontend

Choose the machine in the toolbar list (the configurations are in `CONF/`).

| Action | Menu |
|--------|------|
| Disks: insert, blank, flip, save | **Disks → Disk 1 / Disk 2** |
| Tapes: `.wav` `.cdt` `.csw` `.tzx` | **Tape** |
| Snapshots and SNR recordings | **Snapshots** |
| Cartridges (Plus only) | **Cartridges → Load Cartridge** |
| Autorun, paste, CSL script | **Files** |
| Speed: 10% to 400%, VSync, Sound, GSync, max | **Controls → Speed** |

| Key | Action |
|-----|--------|
| F1 | Full screen |
| F5 (debugger) | Run / break |
| F9 (debugger) | Toggle breakpoint |
| F10 / F11 / Shift+F11 (debugger) | Step / step in / step out |

## SDL frontend

The menus follow the same tasks: **File**, **Control**, **Machine**, **Disk**, **Tape**, **Snapshot**, **Cartridge**,
**Debug**, **Display** and **Sound**. The preferences are saved in `Sugarbox.ini`.
A toolbar under the menus gives the actions used most (open, power, pause, maximum speed, drives A and B, tape,
quick snapshots, screenshot, sound, full screen, debugger, settings); the Display menu hides it, or the status bar.
The media browser (folder button of the toolbar, or File > Media browser) shows the folders and the media recently
loaded; for a disk it shows its catalogue: a click on a file inserts the disk in drive A and runs the file. A disk
file dropped on the button of drive A or B of the toolbar goes to that drive (elsewhere on the window: drive A).
File > Recent media reloads one of the last 12 media.
A click on the light of a drive in the status bar opens its panel (head position, write protection, disk menu);
the tape recorder (Tape menu, tape button or tape counter) shows the counter, the keys and the blocks of the tape,
a click on a block or on the bar winds the tape there. The CPC keyboard (Control menu or toolbar) is drawn with
the characters of the keyboard of the machine (AZERTY, QWERTY...). The interface is in English or in French
(Settings > Emulator > Language; by default the language of the system).

| Key | Action |
|-----|--------|
| Alt+Enter | Full screen |
| F12 | Screenshot |
| Shift+F12 | Screenshot as shown, with the display shaders (SDL) |
| F5, F10, F11, Shift+F11 (debugger) | Run / break, step over, step into, step out |

On a gamepad, **Back** (View, Select) opens a menu made for it: media, CPC keyboard, tape recorder, saved state. See
[Steam](STEAM.md).

Extra options: `--speed <gsync|vsync|sound|full|percentage>`, `--fullscreen`, `--steam` ([Steam](STEAM.md)), and the media
to load (disk, tape, snapshot…).

**Display shaders** and G-Sync: see [Display](DISPLAY.md).

## Command-line options

```
Sugarbox [options]

  -cfg, --config <name>    Load a machine configuration by name
  -cart, --cartridge <path> Insert a cartridge (.cpr)
  -s, --csl <script>       Run a CSL script on start (at the speed of the emulation)
  --csl_full_speed         Run that script as fast as possible
  -d, --debug              Start with debugger open and emulator paused
  --ds, --debug_server <port>  Start the TCP debug server on <port>
  --hide                   Run headless (no window — for CI / scripting)
```

Example — headless with debug server:

```bash
./Sugarbox --hide -d --ds 1234
```
