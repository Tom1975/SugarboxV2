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

- [ ] DMA sequencer: pauses with 1/2/3 channels, channel 2 interrupt (current model PROVISIONAL). *(measurement:
  P12, P13, PLUSDMA2)*
- [ ] The border still uses the GA colour table, not the ASIC palette.
- [ ] Disabled Plus tests: `andy`, `asic_after_lock`, `asicppi`, `asicraster`.

### Validation with test programs and demos

- [ ] SHAKER pages to compare again with new photos; B1 #01D4 and D1 references to validate. *(measurement)*
- [ ] Demos from "17 - Demos test" (5KB 3, ovl4 on CRTC 2, Highway To Hell, Maxi Micro Meeting): on hold until the way
  to start them from DSK and their real behaviour per CRTC type are known.

### Tape

- [ ] WAV files that no longer load since the TCN filter: `SpeedlockV1_10thFrame_wav`, `SpecVar_Gryzor_wav`,
  `SpeedlockV2ChaineType1_CombatSchool_wav`.
- [ ] Unsupported protections: Ariolasoft, Digital Integration, The Red Arrow (custom musical), Lenslok (Tomahawk).

### Disk

- [ ] Disk dumps that do not run yet: Contamination, DespotikDesign, Dogfight, OperationThunderbolt, Zaxx.
- [ ] Autorun not working: BaladeOutreRhin, Basun, LaBosseDesMath, UniqueMegademo, Zombi.
- [ ] DSK loader: memory used by a loaded image is never freed.

### Expansions

- [ ] Multiface and HackIt: bring them back (their ROMs are kept).

## 2. Peripherals

Today no expansion is connected: the code that plugged PlayCity and the Multiface II into `Sig` is commented out
(`Motherboard::UpdateExternalDevices`, `Machine.cpp`), so neither answers on the bus.

### Generic system (CPCCore)

- [ ] Model the **expansion connector** (50 pins), not a list of callbacks. Signals to the cards: A0-A15, D0-D7,
  /IORQ, /MREQ, /RD, /WR, /M1, /RFSH, /RESET, 4 MHz clock, CURSOR. Signals from the cards: ROMDIS, RAMDIS, /INT,
  /NMI, /WAIT, LPEN, SOUND, data bus drive on reads. Cards are **daisy-chained**, order matters; several cards
  driving the bus resolve like the internal chips in `Sig.cpp`.
- [ ] Same model for the **printer port** and the **joystick port**. The joystick port gets a "standard joystick"
  device by default (COM pin and keyboard matrix lines as on the real machine); AMX mouse, light guns or a two-button
  joystick replace it.
- [ ] `IExpansionDevice` replaces `IExpansion`: description (id, name, category, compatible machines 464/6128/Plus,
  decoded I/O ranges, settings), bus cycle hooks (I/O write/read, memory read with ROMDIS/RAMDIS, memory write, M1,
  interrupt acknowledge), `Reset` (RESET pin), `PowerOn`, own block in `MachineState`.
- [ ] Device registry: devices register by id; the machine configuration lists the chain in order with each device's
  settings (ROM file, switches, SD folder...).
- [ ] **Hot plug** allowed (no reset needed); the device starts from its power-on state.
- [ ] Host interfaces for what leaves the machine: sound (one more `SoundMixer` channel), pointer (mouse, light gun,
  light pen) in CPC screen coordinates and tied to the beam position for LPEN, storage (SD card, USB key), serial
  line, printer output.
- [ ] Host input mapping stays outside the core: a real gamepad (SDL `GamepadInput`), the PC keyboard or the mouse
  feed whatever device is plugged into the joystick port.
- [ ] Performance: decode table built when a device is plugged; a machine without expansion keeps today's fast path.
- [ ] Debug: each device describes its state; one generic DebugServer request (`getDevice`) feeds one generic panel
  in VS Code and in the application.

### Peripheral UI (SDL first, Qt too)

- [ ] SDL: a **detachable** "Peripherals" window (Dear ImGui docking / multi-viewports). Qt: the same view.
- [ ] "Back of the CPC" view: drawing of the rear of the selected machine (464, 6128, Plus) with its connectors
  (expansion, printer, joystick, tape, drive B); plugged devices shown as a chain.
- [ ] Catalogue of devices as cards, by category (sound, storage, memory, input, communication): our own
  illustration, short description, compatibility; drag and drop onto a connector.
- [ ] Warnings: two devices decoding the same addresses, device not available on the selected machine.
- [ ] Device settings generated from the settings each device declares (no hand-written dialog per device).
- [ ] Status bar feedback: activity LEDs (SD access, sound), clickable Multiface STOP button, light gun crosshair.
- [ ] Profiles ("Demos: PlayCity + Digiblaster"), possibly associated with a medium (a DSK asks for a device).

### Pilot devices (validate the system)

- [ ] **PlayCity** (expansion port): I/O, sound, CURSOR, interrupts. Code exists, to reconnect.
- [ ] **Multiface II** (expansion port): NMI, ROM/RAM override, STOP button. Code exists, to reconnect.
- [ ] **Digiblaster** (printer port): 8-bit DAC.
- [ ] **Printer**, e.g. Amstrad DMP 2000 (printer port): output as **text** (content) or **PDF** (rendering, dot
  matrix look), user's choice.

### Other devices (candidates, to sort)

- Sound: Amstrad SSA-1 and DK'tronics speech synthesisers (SP0256), AmDrum, MIDI interfaces.
- Storage / modern: M4 Board (SD, Wi-Fi, ROMs), Albireo (USB, CH376), USIfAC, Symbiface II (IDE, RTC, PS/2 mouse),
  Dobbertin HD20, 3.5" drive as drive B.
- Memory: X-Mem, DK'tronics Silicon Disc, Vortex RAM (non-standard mapping), RAM/ROM boards.
- Input: DK'tronics light pen (CRTC R16/R17), light guns (Amstrad Magnum Phaser, Trojan Light Phazer, Gunstick,
  Westphaser), AMX and Kempston mice, Multiplay, two-button joystick.
- Communication / misc: RS232 interfaces (Amstrad, Pace), real-time clocks (Dobbertin Smart Watch, Nova), digitisers
  (Dart Scanner, VidiCPC).

## 3. Sugarbox (application)

- [ ] After a `-s` script, emulation stays in debug break: a CSL `snapshot` is never written, CSL `disk_insert` has
  no visible effect. *(to check)*
- [ ] In debug mode, the wait for a command grows at each pause (100 → 350 ms). *(to check)*
- [ ] Sound: broken reset / looping sound fix to confirm on a real setup.
- [ ] Implement a libretro interface so that CPCCore can be added as a libretro core (RetroArch and other
  frontends): video, audio, input, media loading, saved states.

## 4. Debugger and UI

- [ ] Execution history: last 4,096 executed instructions in debug. Open questions: read-only view or real step back,
  PC only or registers too, ROM/interrupt filtering, where to show it (VS Code, Qt debugger).
- [ ] `rombrk` (REMU symbols): ROM execution breakpoints, parsed but not used.
- [ ] RASM snapshots: the firmware RAM is not initialised (#BB00 reads as NOP), so firmware calls fail.
- [ ] CRTC panel (Qt CRTCDialog): CRTC 1 line display, check on screen.
- [ ] VS Code extension: docs and default emulator path after the binaries were renamed (`SugarboxV2Qt` /
  `SugarboxV2SDL`).
