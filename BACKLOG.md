# SugarboxV2 / CPCCore backlog

Planned features and fixes. Functional items only: what the emulator, the application and the debugger do.

Items marked *(measurement)* wait for a measurement on a real CPC; the test programs, the expected values and the
current Sugarbox values are in [`CPCCore/UnitTests/RealCpc/README.md`](CPCCore/UnitTests/RealCpc/README.md).

---

## 1. Emulation accuracy

### CRTC

- [ ] CRTC 1: the VSYNC lasts 32 µs with R0=0, 33 µs on the real chip
  (`Compendium_16.DISABLED_Crtc1VsyncLastsThirtyThreeMicrosecondsWithR0Zero`). *(measurement: P8 ter)*
- [ ] CRTC 1: VSYNC timing with R8=1 (interlace), acid CRTCTEST "vsync r8 test" and "R8 - count lines". *(measurement)*
- [ ] CRTC 3: mode splitting (the compendium says nothing; Plus rendering to redo). Without information, CRTC 3 behaves
  like CRTC 4.
- [ ] Documented divergences, each with a `DISABLED_` test:
  - `Compendium_10.Crtc0Table79Case8WrittenOnC0Below2`
  - `Compendium_19.Crtc0ComboBorder`
  - `Compendium_27.Crtc1LdANnMissesTheInterruptAtOneAlignment`
  - `CRTC_Compendium.Crtc2GhostVSyncWithR3l13`
  - `CRTC_Compendium.Crtc0R6ZeroOnTheFirstLineDisplaysTheWholeLine`

### Gate Array and monitor

- [ ] Mode change pixels with R3.JIT on CRTC 2 (`Compendium_9.ModeSplittingR3JitShowsAnExtraPixelOnCrtc2`).
- [ ] GA T3 (mode change at the start of the rows). *(measurement)*
- [ ] Monitor: band position when R2 is written twice during the HSYNC
  (`Monitor.R2UpdatedTwiceDuringHsyncMovesTheBandRightAsOnTheRealCpc`).
- [ ] CTM644 monitor model (AFC). *(measurement: oscilloscope)*

### CPC+ (ASIC)

- [x] DMA sequencer: pauses with 1/2/3 channels (P12 matches), interrupt vector read with the vector on T3 of the
  acknowledge (P13, P42 match; PROVISIONAL, CPCCore `fix/halt-snapshot-and-includes`).
- [ ] DMA interrupt acknowledge about 1 µs later on the real Plus when several channels run (P43). *(measurement)*
- [ ] PLUSDMA2: the yellow rectangle (channel 2 INT with 3 channels) is not on the real Plus, Sugarbox draws it.
- [ ] DMA writes to the PSG make the Z80 wait up to 6 µs on an `OUT` to the PPI (P31, one window per channel, 8 µs
  apart); Sugarbox never waits.
- [x] 6128 Plus PPI port B bit 7 reads 1 without tape (`DE`, PROVISIONAL).
- [x] Disabled Plus tests, all enabled: `andy` and `asicppi` (Plus PPI control port read), `asicraster` (the blue of
  the photo is the monitor), `asic_after_lock` (photo P39-P41: the ASIC takes an ink written by OUT on the Mode 2
  pixel 5 of the µs, §9.2.2).
- [x] Sonic GX (cartridge): the bonus stage after act 1 was displayed corrupted, then the game crashed (DCSR sampled
  2 µs after the HSYNC rise, measurement P35).

### Validation with test programs and demos

- [ ] Emulator test suite driven by CSL: every screenshot test (Dumps, Plus, RealCpc cartridges, SHAKER, demos) as a
  CSL script with its media and reference pictures, one generic runner, screenshot comparison with an edge margin
  (no false failure for a border pixel), report with difference pictures, `--accept` to record references.

- [ ] SHAKER pages to compare again with new photos; B1 #01D4 and D1 references to validate. *(measurement)*
- [ ] HBL.DSK ("17 - Demos test"): check that it runs as on a real CPC, then make it a test (Dumps_Disk).
- [ ] Demos from "17 - Demos test" (5KB 3, ovl4 on CRTC 2, Highway To Hell, Maxi Micro Meeting): on hold until the way
  to start them from DSK and their real behaviour per CRTC type are known.

### Tape

- [x] WAV input stage: one input stage, the 6128 EAR input, for every machine. The aim is to read everything a real
  CPC reads; no protection is known to load on a 464 and not on a 6128 because of the read itself, so the 464 head
  chain (Q301, C317 high-pass near 500 Hz, IC302 Schmitt trigger) is not modelled. The input level of the analogue
  WAV files (1 V peak) stays PROVISIONAL: 0.3 to 3 V read the corpus alike.

### Disk

- [x] Disk dumps that did not run: Contamination, DespotikDesign, Dogfight, OperationThunderbolt, Zaxx (UK 6128
  configuration, SHIFT pressed before a pasted shifted character).
- [x] Autorun not working: BaladeOutreRhin, Basun, LaBosseDesMath, UniqueMegademo, Zombi (CP/M boot disks, empty or
  unreadable files, decoy catalogues).
- [x] Disk and tape loaders: the memory of a loaded image is freed (AddressSanitizer, no leak left in the core).

### Expansions

- [ ] HackIt: the bits of the ROM number its comparator decodes and its default number (modelled: 8 bits, ROM 0).
  *(information: the schematic of Jose Leandro on CPCWiki, or the board; RealCpc README P28)*

## 2. Peripherals

Connectors, devices, configuration and UI: see `docs/PERIPHERALS.md`.

### Generic system (CPCCore)

- [ ] Expansion connector, not modelled yet: /WAIT on memory cycles and the fetch (I/O cycles only), /RFSH,
  /BUSRQ, memory write and every /M1 seen by the cards (only the /M1 of the NMI response is forwarded), memory
  windows finer than 16 KB.
- [ ] 6128 Plus: its 8 bits printer port (D7 on the connector).
- [ ] Host interfaces still to define: serial line.
- [ ] M4 Board: web interface of the card (cpcxfer, remote control), incoming connections from the network of the host (not only 127.0.0.1), C_NMI, cartridges (|CTR), C_SDREAD / C_SDWRITE, ROMDOS / PARADOS DSK images, commands of the UniDOS M4 node
- [ ] SYMBiFACE II: its 512 KB of rewritable ROM (#FD17 window at #4000, #FD11, the ROMs shown by default) once its
  documentation is read; the battery RAM of the clock and the ROMs kept between sessions; RS-IDE (.hdf) images.
  *(information: the CPCWiki pages of the board)*
- [ ] Albireo: UART of the 1.x cards; check the PROVISIONAL values (P24, P26) on a real card.
- [ ] Saved states: the DMP 2000 page in progress.
- [ ] VS Code: a generic peripherals panel fed by `listDevices` / `getDevice`.

### Peripheral UI (SDL and Qt)

- [ ] "Back of the CPC" view: drawing of the rear of the selected machine (464, 6128, Plus) with its connectors
  (expansion, printer, joystick, tape, drive B); plugged devices shown as a chain.
- [ ] Catalogue by category (sound, storage, memory, input, communication), our own illustration, compatibility.
- [ ] Warnings: two devices decoding the same addresses, device not available on the selected machine.
- [ ] Status bar: activity LEDs of the next devices (SD access, sound), light gun crosshair.
- [ ] Profiles ("Demos: PlayCity + Digiblaster"), possibly associated with a medium (a DSK asks for a device).

### Other devices (candidates, to sort)

- Sound: AmDrum, MIDI interfaces.
- Storage / modern: USIfAC,
  Dobbertin HD20, 3.5" drive as drive B.
- Memory: RAM expansions and ROM boards (8 or 4 bits decoded) are definition files (`DEVICES/*.json`, see
  `docs/PERIPHERALS.md`): one per real card to write, with its banks / sockets checked against its manual. Still to
  model: X-Mem (RAM and ROM on one card), DK'tronics Silicon Disc (battery), Vortex RAM (non-standard mapping).
- Input: light pen button (wiring to find), Kempston mouse, Multiplay,
  two-button joystick.
- Communication / misc: RS232 interfaces (Amstrad, Pace), real-time clocks (Dobbertin Smart Watch, Nova), digitisers
  (Dart Scanner, VidiCPC).

## 3. Sugarbox (application)

- [x] After a `-s` script, emulation stayed in debug break: it now goes back to what it was doing (running, or
  stopped in the debugger). Fixed with it: `snapshot` written at once (and under its `snapshot_name`), `key_output`
  (press delay never set, delays in µs, escapes such as `\(RET)` typed on the CPC matrix), file names joined to
  `disk_dir` / `tape_dir` / `snapshot_dir`, `screenshot` with no extension saved as PNG, a line with only a comment.
- [x] In debug mode, the wait for a command grew at each pause (100 → 350 ms): fixed by the custom speed fix
  (CPCCore #54); measured again: about 1 ms, the same after 6 pauses.
- [x] Two CSL interpreters: the application one (`Sugarbox/Script.cpp`, partial: no `\(KOF)`, no `{...}` groups,
  no `wait_ssm`, `vsync` option...) and the CPCCore one (`CslScript`, CSL 1.5, used by the tests): the application
  should use `CslScript`.
- [ ] Qt screenshot (`CDisplay::Screenshot`): a white band at the top, the picture is cut.
- [ ] Sound: broken reset / looping sound fix to confirm on a real setup.
- [ ] Implement a libretro interface so that CPCCore can be added as a libretro core (RetroArch and other
  frontends): video, audio, input, media loading, saved states.

- [ ] Speed of the core (tests): exact optimisations only, checked by the `PerfBench` fingerprints. Left: the monitor
  pixel loop during C-HSYNC, the main loop (indirect Z80 call), the CRTC, the Plus video path.
- [x] Display shaders the user can choose and tune (CRT, scanlines...): built-in shaders and presets (SDL).
- [ ] Display shaders written by the user (libretro .slang presets?): needs a shader compiler at run time
  (SDL_shadercross).
- [ ] New user interface in SDL / Dear ImGui: pleasant, intuitive, fast.

## 4. Debugger and UI

- [ ] Execution history: last 4,096 executed instructions in debug. Open questions: read-only view or real step back,
  PC only or registers too, ROM/interrupt filtering, where to show it (VS Code, Qt debugger).
- [ ] `rombrk` (REMU symbols): ROM execution breakpoints, parsed but not used.
- [ ] RASM snapshots: the firmware RAM is not initialised (#BB00 reads as NOP), so firmware calls fail.
- [ ] CRTC panel (Qt CRTCDialog): CRTC 1 line display, check on screen.
- [ ] VS Code extension: docs and default emulator path after the binaries were renamed (`SugarboxV2Qt` /
  `SugarboxV2SDL`).
