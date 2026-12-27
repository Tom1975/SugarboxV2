![Sugarbox V2](https://raw.githubusercontent.com/Tom1975/SugarboxV2/master/SplashScreen.bmp)

[![Windows](https://github.com/Tom1975/SugarboxV2/actions/workflows/windows.yml/badge.svg)](https://github.com/Tom1975/SugarboxV2/actions/workflows/windows.yml)
[![Ubuntu](https://github.com/Tom1975/SugarboxV2/actions/workflows/ubuntu.yml/badge.svg)](https://github.com/Tom1975/SugarboxV2/actions/workflows/ubuntu.yml)
[![MacOS](https://github.com/Tom1975/SugarboxV2/actions/workflows/macos.yml/badge.svg)](https://github.com/Tom1975/SugarboxV2/actions/workflows/macos.yml)

# SugarboxV2

**The Amstrad CPC as it was: original disks and tapes, protections included, on emulated chips checked against real
machines, on a screen that looks like a CTM644.**

CPC 464, 664, 6128, CPC+ and GX4000, on Windows, Linux and macOS.

[**Download**](https://github.com/Tom1975/SugarboxV2/releases) · [Usage](docs/USAGE.md) · [Changelog](CHANGELOG.md) ·
[Build](docs/BUILD.md)

<table>
<tr>
<td><img src="docs/screenshots/shader_ctm644.jpg" width="400" alt="Overflow Previews with the CTM644 shader"></td>
<td><img src="docs/screenshots/sonic_gx_green_hill.png" width="400" alt="Sonic GX, Green Hill Zone"></td>
</tr>
</table>

---

## 💾 Original dumps, protections included

Kryoflux, SuperCard Pro, IPF, HFE, DSK, CDT, WAV: the dump runs as it is. Disks are turned into tracks of bits read by an
emulated FDC, with their weak bits, bad CRCs and hidden data. Tapes go through the input circuit of the CPC.

Speedlock, Alkatraz, Bleepload, Hexagon… **171 disks and tapes** are started and checked by the tests.

→ [**Formats, protections, how it works**](docs/DUMPS.md)

## 🎯 Accuracy, down to the pixel

The five CRTC types are modelled as electronics: counters, comparators, flip-flops and clock edges, not a list of known
effects. They are tested against the *CRTC Compendium*, more than 1,700 SHAKER screens and measures on real CPCs.
What still differs is listed too.

→ [**What is modelled, how it is checked, what is left**](docs/ACCURACY.md)

## 📺 A real monitor on your screen

- **G-Sync / FreeSync**: the screen refreshes at the rate of the CPC, whatever the program makes of it. Smooth scrolling,
  no tearing, sound in step.
- **CRT shaders** (SDL frontend): CTM644 colour monitor, GT65 green monitor, scanlines, or your own settings.

<table>
<tr>
<td><img src="docs/screenshots/shader_sharp.png" width="260" alt="Sharp"></td>
<td><img src="docs/screenshots/shader_ctm644.jpg" width="260" alt="CTM644"></td>
<td><img src="docs/screenshots/shader_gt65.jpg" width="260" alt="GT65"></td>
</tr>
<tr>
<td align="center">Sharp</td>
<td align="center">CTM644</td>
<td align="center">GT65</td>
</tr>
</table>

→ [**G-Sync mode and shader settings**](docs/DISPLAY.md)

## And also

<a id="peripherals"></a>

- 🔌 **[Peripherals](docs/DEVICES.md)**, plugged on the emulated connectors: Multiface II, PlayCity, M4 Board, Albireo,
  SYMBiFACE II, light guns, mouse, printer…
- 🐞 **[Debugging](docs/DEBUGGING.md)**: built-in debugger, JSON debug server, and a
  [VS Code extension](https://github.com/Tom1975/amstrad-cpc-debug) with source-level Z80 debugging.
- 🎬 **Scripts**: CSL scripts and a headless mode, for automated tests.

---

## Install

Two frontends share the same emulation. The binary is named `Sugarbox` in both.

| Package | Interface | Platforms | |
|---------|-----------|-----------|---|
| **SugarboxV2Qt** | Qt 6 | Windows, Linux, macOS | |
| **SugarboxV2SDL** | SDL3 and Dear ImGui | Windows, Linux | CRT shaders, media browser |

Download the latest release for your platform from the [Releases](https://github.com/Tom1975/SugarboxV2/releases) page.

### Windows

One archive per frontend (`SugarboxV2Qt-<version>-Windows.7z`, `SugarboxV2SDL-<version>-Windows.7z`). Extract it and run
`Sugarbox.exe`. No installer needed.

### Linux (x86_64, Ubuntu 24.04 or later)

One AppImage per frontend:

```bash
chmod +x SugarboxV2Qt-Linux-x86_64.AppImage
./SugarboxV2Qt-Linux-x86_64.AppImage
```

`SugarboxV2SDL-Linux-x86_64.tar.gz` is the SDL frontend as a plain folder: extract it and run `Sugarbox`.

### Steam and Steam Deck

The SDL frontend can be added to Steam, and played with a gamepad: [docs/STEAM.md](docs/STEAM.md).

### macOS

Extract the `.tar.gz` archive and open `Sugarbox.app`.

To build from the sources: [docs/BUILD.md](docs/BUILD.md).

---

## Gallery

<table>
<tr>
<td><img src="docs/screenshots/sonic_gx_green_hill.png" width="400" alt="Sonic GX, Green Hill Zone"></td>
<td><img src="docs/screenshots/overflow_waves.png" width="400" alt="Overflow Previews, waves and giant sinus-scroll"></td>
</tr>
<tr>
<td><b>Sonic GX</b> (Condense, 6128 Plus cartridge): scrolling, hardware sprites and 4096-colour palette of the
ASIC.</td>
<td><b>Overflow Previews</b>, waves and giant sinus-scroll (Overflow, 1992), CRTC 0: R.V.I., 2 µs lines with
R0 = 1.</td>
</tr>
<tr>
<td><img src="docs/screenshots/crtc3.png" width="400" alt="CRTC³, Amstrad Plus demo"></td>
<td><img src="docs/screenshots/batman_forever.png" width="400" alt="Batman Forever demo"></td>
</tr>
<tr>
<td><b>CRTC³</b> (Logon System, Alchimie 2017), Amstrad Plus demo.</td>
<td><b>Batman Forever</b> (Batman Group, 2011), demo.</td>
</tr>
<tr>
<td><img src="docs/screenshots/crtc_lab_beam.png" width="400" alt="CRTC LAB, light beam demo"></td>
<td></td>
</tr>
<tr>
<td><b>CRTC LAB</b> (LambdaMikel and Claude, 2026), light beam demo, CRTC 0: one-line frames, the R6 = 0
alternation of picture and border bytes, switched off by the skew of R8 within the line.</td>
<td></td>
</tr>
</table>

---

## What's new

**2.3.2**: CRTC 0, 1 and 2 fixes from SHAKER and from the measures of the CRTC LAB on real CPCs;
disk controller fixes from breiztiger's `FDCTOUT`, whose 251 tests now all pass.

**2.3.1**: macOS fixes (Retina screens, CRT shaders, Qt 6.12).

**2.3.0**:

- display shaders in the SDL frontend: CRT monitor, scanlines, mask, curvature, phosphor persistence;
- a reworked SDL frontend: new look, media browser, drive panel, tape recorder, virtual keyboard;
- the expansion connector and its peripherals;
- CPC+ fixes (Sonic GX), faster core.

**2.2.0**: SDL3 frontend, CRTC reworked for the five types, CTM644 monitor model, GX4000, G-Sync mode.

Every change, version by version: [CHANGELOG.md](CHANGELOG.md).

---

## Documentation

| | |
|---|---|
| [Usage](docs/USAGE.md) | Menus, keys, command line |
| [Steam](docs/STEAM.md) | Steam, Steam Deck, gamescope, gamepad menu |
| [Original dumps](docs/DUMPS.md) | Disk and tape formats, protections |
| [Accuracy](docs/ACCURACY.md) | Emulated chips, tests, known differences |
| [Display](docs/DISPLAY.md) | G-Sync, CRT shaders |
| [Peripherals](docs/DEVICES.md) | Supported devices and their limits |
| [Debugging](docs/DEBUGGING.md) | Debugger, debug server, VS Code |
| [Build](docs/BUILD.md) | Windows, Linux, macOS |
| [Peripherals: design](docs/PERIPHERALS.md) | How the connectors are modelled |

---

## Credits

- **Longshot (Serge Querné)** / [Logon System](http://www.logonsystem.eu): *Amstrad CPC CRTC Compendium*
  (CC BY-NC-ND 4.0) and [SHAKER](https://shaker.logonsystem.eu)
- **LambdaMikel** and Claude: [CRTC LAB](https://github.com/lambdamikel/cpc-crtc-lab) (GPL-3.0), measures of CRTC
  0, 1 and 2 on six real CPCs (skew of R8 and R6 = 0, interlace, R9, R4 and R5 written around the end of a line) and
  its test ROM, used by the CPCCore tests
- **breiztiger**: `FDCTOUT` and `FDCTEMPS`, 251 disk controller tests and timing measures checked on a real 6128,
  used by the CPCCore tests
- Sugarbox logo by **Barjack**
- **Romain Tisserand** ([rtissera](https://github.com/rtissera)): GX4000 console, engine save states, snapshot
  fixes (real CPC type, CRTC and PSG state, .SNA in memory), cartridge loading checks, parallel tests, tape recording
  and PlayCity / Z84C30 fixes in CPCCore
