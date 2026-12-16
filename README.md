![Sugarbox V2](https://raw.githubusercontent.com/Tom1975/SugarboxV2/master/SplashScreen.bmp)

[![Windows](https://github.com/Tom1975/SugarboxV2/actions/workflows/windows.yml/badge.svg)](https://github.com/Tom1975/SugarboxV2/actions/workflows/windows.yml)
[![Ubuntu](https://github.com/Tom1975/SugarboxV2/actions/workflows/ubuntu.yml/badge.svg)](https://github.com/Tom1975/SugarboxV2/actions/workflows/ubuntu.yml)
[![MacOS](https://github.com/Tom1975/SugarboxV2/actions/workflows/macos.yml/badge.svg)](https://github.com/Tom1975/SugarboxV2/actions/workflows/macos.yml)

# SugarboxV2

Amstrad CPC emulator — CPC 464, CPC 664, CPC 6128 and CPC+. Two frontends share the same emulation:

| Package | Interface | Platforms |
|--------|-----------|-----------|
| **SugarboxV2Qt** | Qt 6 | Windows, Linux, macOS |
| **SugarboxV2SDL** | SDL3 and Dear ImGui | Windows, Linux |

The binary is named `Sugarbox` in both packages.

## Table of contents

- [Changes since 2.2](#changes-since-22)
- [What's new in 2.2](#whats-new-in-22)
- [Install](#install)
- [Build](#build)
- [Usage](#usage)
- [Debug server](#debug-server)
- [VS Code debug extension](#vs-code-debug-extension)
- [Peripherals](#peripherals)
- [Accuracy](#accuracy)
- [Credits](#credits)

---

## Changes since 2.2

Not released yet (`develop` branch).

- **Peripherals**: the 50 pin expansion connector is modelled; devices are described with their own settings
  (see [Peripherals](#peripherals)). MF2 button.
- **Display shaders** (SDL frontend): CRT monitor, scanlines, shadow mask, curvature and phosphor persistence, with
  presets (Sharp, Scanlines, CTM644, GT65, Custom) and a live preview; Shift+F12 saves the picture as shown.
- **SDL frontend**: new look, access to the media, the features of the Qt frontend.
- **CPC+**: the interrupt controller keeps one request per source (Sonic GX no longer freezes); the DMA reads DCSR
  2 µs after the HSYNC (Sonic GX bonus stage); an ink written by OUT is taken on the Mode 2 pixel 5 of the µs, as on
  a real 6128 Plus; PPI control port read and port A in input; fixes found with Roudoudou's cartridges.
- **Gate Array**: with a CRTC 1, the interrupt reaches the Z80 3 pixels after the HSYNC pin.
- **Tape**: input stage of the WAV files.
- **Disk**: the loaders (DSK, HFE, .tap) stay inside the buffer they load; the autorun picks the right program on more
  disks (CP/M boot disks, empty or unreadable files, decoy catalogues).
- **Keyboard**: a pasted upper case or shifted character is typed with SHIFT pressed first, as the firmware expects.
- **Speed**: the video and monitor code of the core run faster, with the same output.
- **Debugger**: joystick command in the debug server.
- **Tests**: real machine test disks with their photos; every old game test runs again.

---

## What's new in 2.2

- **SugarboxV2SDL**: a new SDL3 frontend (settings window, gamepads, scaling, display shaders, debugger windows).
  Each frontend has its own package.
- **CRTC emulation reworked** for the five types (0 to 4), following the *Amstrad CPC CRTC Compendium* and checked
  against SHAKER screens photographed on real machines.
- **Gate Array, interrupts and I/O**: inks, mode changes, VSYNC and INT timings, PAL and bus conflicts.
- **CPC+ / GX4000**: GX4000 console support in the core, ASIC DMA sequencer, stricter cartridge loading.
- **CTM644 monitor model**: the horizontal AFC follows the sync pulses.
- **Tape**: new input model and drive start-up; Speedlock loaders fixed.
- **Disk**: FDC status and FORMAT fixes.
- **G-Sync mode**: frames paced on the display, sound resampled to follow.
- **Snapshots**: the real CPC type is saved, CRTC and PSG states fixed.
- **Reliability**: invalid debug requests no longer close the emulator; CSL escape keys, `reset soft` and freezes fixed;
  power on no longer leaves the previous picture or colours; sound no longer blocks the emulation.

Some behaviours are deduced from measures and not proven yet: see
[the real CPC test list](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/RealCpc/README.md).

---

## Install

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

### macOS

Extract the `.tar.gz` archive and open `Sugarbox.app`.

---

## Build

**Requirements:** CMake ≥ 3.16, Qt 6.5+ (Core, Widgets, WebSockets, OpenGLWidgets), a C++17 compiler.

The SDL frontend is off by default. Add `-DSUGARBOX_BUILD_SDL=ON` to build it: SDL3 and Dear ImGui are downloaded when
CMake configures. `-DSUGARBOX_BUILD_QT=OFF` leaves the Qt one out (Qt is then not needed). With
both, only the Qt one is installed and packaged. On Linux, SDL3 needs the
development packages listed in [`.github/workflows/ubuntu.yml`](.github/workflows/ubuntu.yml).

### Clone

```bash
git clone https://github.com/Tom1975/SugarboxV2.git
cd SugarboxV2
git submodule update --init --recursive
```

### Linux

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install qt6-base-dev libqt6websockets6-dev \
    libgl1-mesa-dev libx11-dev libxrandr-dev libfreetype6-dev \
    libglew-dev libjpeg-dev libudev-dev freeglut3-dev xvfb libopenal1

mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

Binaries: `build/Sugarbox/Sugarbox` (Qt), `build/SugarboxSDL/Sugarbox` (SDL)

### Windows

Install Qt 6.6+ via the [Qt Online Installer](https://www.qt.io/download) (select MSVC 2019 64-bit + WebSockets module).

```powershell
cmake -DCMAKE_BUILD_TYPE=Release -B build
cmake --build build --config Release
cmake --install build
```

Binaries: `build\Sugarbox\Release\Sugarbox.exe` (Qt), `build\SugarboxSDL\Release\Sugarbox.exe` (SDL)

### macOS

```bash
brew install openal-soft
# Install Qt 6 via Qt Online Installer or: brew install qt@6

mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(sysctl -n hw.logicalcpu)
```

---

## Usage

Double-click the binary to launch with a default CPC 6128 FR configuration. Files can be dropped on the window.

### Qt frontend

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

### SDL frontend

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

Extra options: `--speed <gsync|vsync|sound|full|percentage>`, and the media to load (disk, tape, snapshot…).

**Display shaders** (Settings, Display tab): a preset (sharp, scanlines, CTM644 colour monitor, GT65 green monitor)
and its values, previewed at once: the beam (pixel lines, or a gaussian spot wider when it is brighter), the
convergence, the mask (aperture grille, shadow mask, slot mask), the curvature, the corners and the vignetting,
the persistence of the phosphor, a monochrome green screen, the gamma of the tube and of the screen. Vulkan and
Direct3D 12; the shaders are in `SugarboxSDL/shaders` (HLSL, compiled by `compile_shaders.py`).

### Command-line options

```
Sugarbox [options]

  -cfg, --config <name>    Load a machine configuration by name
  -cart, --cartridge <path> Insert a cartridge (.cpr)
  -s, --csl <script>       Run a CSL script on start
  -d, --debug              Start with debugger open and emulator paused
  --ds, --debug_server <port>  Start the TCP debug server on <port>
  --hide                   Run headless (no window — for CI / scripting)
```

Example — headless with debug server:

```bash
./Sugarbox --hide -d --ds 1234
```

---

## Debug server

When started with `--ds <port>`, Sugarbox exposes a JSON-over-TCP protocol that lets external tools control the emulator:

- read/write registers and memory
- step / step-over / step-out / continue / pause
- set and clear breakpoints (address or label)
- read hardware state (CRTC, Gate Array, PSG, PPI, FDC, Tape)
- load snapshots and insert media
- send keyboard scancodes

The protocol is documented in [`Sugarbox/debugers/z80-debug-adapter/`](Sugarbox/debugers/z80-debug-adapter/).

### Protocol conformance tests

```bash
# Install pytest
pip install pytest

# Run against a running emulator
cd Sugarbox/debugers
SUGARBOX_BINARY=../../build/Sugarbox/Sugarbox \
pytest test_protocol.py z80-debug-adapter/test_conformance.py -v
```

---

## VS Code debug extension

The [amstrad-cpc-debug](https://github.com/Tom1975/amstrad-cpc-debug) extension implements the Debug Adapter Protocol (DAP) on top of the debug server.

Features: source-level Z80 debugging, hardware panels (CRTC/ASIC, Gate Array, PSG, PPI, FDC, Tape), virtual keyboard, hex editor, label and address breakpoints.

See the [extension repository](https://github.com/Tom1975/amstrad-cpc-debug) for installation and usage.

---

## Peripherals

Devices are plugged from **Peripherals** (Qt) or **Machine > Peripherals** (SDL), hot plug included, or through the
debug server (`listDevices`, `plugDevice`). Each device shows its own settings and buttons. Design notes:
[docs/PERIPHERALS.md](docs/PERIPHERALS.md).

Status: ✅ emulated · ⚠️ emulated, with limits or with a behaviour not yet confirmed on real hardware · ❌ not emulated.
The `Pnn` references are the open questions of
[the real CPC test list](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/RealCpc/README.md) (section 1 bis).

### Expansion connector

| Device | Status | Limits |
|--------|--------|--------|
| Connector (chain of cards, ROMDIS / RAMDIS, /INT, /NMI, /RESET, LPEN, SOUND) | ⚠️ | /WAIT stretches I/O cycles only; /BUSRQ, /RFSH and the /M1 of every instruction not seen by the cards; memory windows of 16 KB (P22) |
| PlayCity | ⚠️ | Z84C30: the "in service" state of a channel until RETI not modelled (P14) |
| Multiface II | ⚠️ | RAMDIS on writes, "invisible" mode and decoding not confirmed (P15) |
| ROM board (16 sockets) and ROM boards from definition files | ⚠️ | Bits of the ROM number decoded not confirmed (P21); one definition per real board still to write |
| RAM expansions from definition files (dk'tronics style) | ⚠️ | Pages per configuration, c3 on a 464, 4 MB schemes not confirmed (P23); X-Mem, Silicon Disc, Vortex not modelled |
| Albireo 2.0 (CH376: microSD, USB key, USB mouse) | ⚠️ | Values the WCH data sheets do not give (P24, P26); UART of the 1.x boards not modelled |
| M4 Board (microSD, ROM slots, DSK as folders, hack menu, WiFi) | ⚠️ | No web interface, network on 127.0.0.1 only, no cartridges or C_NMI; holds /WAIT where the board uses /BUSRQ (P25) |
| Amstrad SSA-1 / DK'tronics speech synthesiser (SP0256-AL2) | ⚠️ | Needs the SP0256-AL2 ROM (not supplied); the wait before an allophone in standby, the 7-bit output and the board filter not modelled (P27) |
| HackIt / Le Hackeur | ⚠️ | ROM number decoding and default number not confirmed (P28) |
| SYMBiFACE II (IDE, DS12885 clock, PS/2 mouse, 512 KB RAM) | ⚠️ | Rewritable ROM not modelled; raw disk images only (no .hdf); clock RAM not kept between sessions; board documentation not read yet (P29) |
| DK'tronics light pen | ⚠️ | Pen button not modelled; latch timing per CRTC type not confirmed (P19) |
| Magnum Phaser | ⚠️ | Trigger and sensor combination not confirmed (P20) |

### Printer port

| Device | Status | Limits |
|--------|--------|--------|
| Printer port (7 bits, /STROBE, BUSY) | ⚠️ | Latch at reset not confirmed (P16); the 8-bit port of the 6128 Plus not modelled |
| DMP 2000 (text or PDF output) | ⚠️ | No top needle in graphics (7-bit port); the page in progress is not kept in saved states |
| Digiblaster (v3) | ⚠️ | Absolute level against the PSG not confirmed (P16); the v1 board (diodes) not modelled |

### Joystick port and AUX socket

| Device | Status | Limits |
|--------|--------|--------|
| Joysticks (COM1, COM2), host gamepads | ✅ | |
| AMX Mouse | ⚠️ | Pulse rate and button bits from MAME, not confirmed (P18) |
| West Phaser, Gunstick | ⚠️ | Sensor pulse length not confirmed (P20) |
| Trojan Light Phazer (AUX socket of the Plus) | ⚠️ | AUX pin 2 uncertain (P20) |

### Not emulated

Sound: AmDrum, MIDI interfaces. Storage: USIfAC, Dobbertin HD20, 3.5" drive as drive B. Memory: X-Mem, DK'tronics
Silicon Disc, Vortex RAM. Input: Kempston mouse, Multiplay, light pen button. Communication and others: RS232
interfaces (Amstrad, Pace), real-time clocks (Dobbertin Smart Watch, Nova), digitisers (Dart Scanner, VidiCPC).

---

## Accuracy

The emulation core is [CPCCore](https://github.com/Tom1975/CPCCore). Its tests cover the CRTC Compendium chapter by
chapter, 163 disk and tape images, and the SHAKER 2.7 modules on CRTC 0 to 4. Remaining differences are listed in
[COMPENDIUM_TESTS.md](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/COMPENDIUM_TESTS.md).

---

## Credits

- **Longshot (Serge Querné)** / [Logon System](http://www.logonsystem.eu): *Amstrad CPC CRTC Compendium*
  (CC BY-NC-ND 4.0) and [SHAKER](https://shaker.logonsystem.eu)
- Sugarbox logo by **Barjack**
- **Romain Tisserand** ([rtissera](https://github.com/rtissera)): GX4000 console, engine save states, snapshot
  fixes (real CPC type, CRTC and PSG state, .SNA in memory), cartridge loading checks, parallel tests, tape recording
  and PlayCity / Z84C30 fixes in CPCCore
