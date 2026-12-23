[← SugarboxV2](../README.md)

# Original dumps

Sugarbox runs the dumps of original disks and tapes as they are, copy protection included. The loader is not
patched: the program reads the emulated medium through the emulated hardware.

## Disks

Every image, whatever its format, becomes **tracks of MFM bits** turning under the head of the drive. The FDC (µPD765)
reads them bit after bit, at the speed of the disk. What a protection checks is therefore there to be read:

- sectors with a wrong CRC, deleted data, odd sizes or numbers, overlapping sectors;
- gaps, and data hidden between the sectors;
- weak bits: the revolutions of a flux dump are compared, and the bits that change are kept as weak;
- the position of the sectors on the track, and the time it takes to reach them.

| Format | Load | Save | |
|--------|:----:|:----:|---|
| Kryoflux stream (`.raw`) | ✅ | | Flux, several revolutions |
| CT RAW (`.raw`) | ✅ | | Raw tracks |
| SuperCard Pro (`.scp`) | ✅ | ✅ | Flux, several revolutions |
| IPF (`.ipf`) | ✅ | ✅ | SPS / CAPS preservation images |
| HFE, HFE v3 (`.hfe`) | ✅ | ✅ | Track bits; the format of the floppy emulators |
| DSK, extended DSK (`.dsk`) | ✅ | ✅ | Sectors; the tracks are rebuilt, with their gaps |

## Tapes

The tape goes through a model of the **input circuit of the CPC**, not through a fast loader. A WAV recorded from a real
tape is an analogue signal: it is filtered and squared the way the machine does it. The drive takes its time to reach
its speed when the motor starts, as the loaders expect.

| Format | Load | Save |
|--------|:----:|:----:|
| CDT / TZX | ✅ | ✅ |
| CSW 1.1, CSW 2.0 | ✅ | ✅ |
| WAV | ✅ | ✅ |
| VOC, TAP | ✅ | |

The tape recorder records too: what the CPC writes can be saved as WAV, CDT or CSW.

## Tested

171 tests start a disk or a tape and check the picture the program ends on. They are part of the test suite of
[CPCCore](https://github.com/Tom1975/CPCCore).

- **103 disks**, from DSK, Kryoflux, IPF, SuperCard Pro and HFE images: *Captain Blood*, *Shadow of the Beast*, *Orphée*, *Sram 2*, *Prehistorik*,
  *Fer et Flamme*, *Harricana*, *Le Nécromancien*…
- **68 tapes**, 54 of them for the protections and loaders: Speedlock V1 to V6 with their variants, Alkatraz,
  Bleepload V1 to V3, Hexagon, Ricochet, Poliload, Rubi K7, Microkey, Opera Soft, Gremlin, Laser Load…

A dump that works on a real CPC and not in Sugarbox is a bug:
[open an issue](https://github.com/Tom1975/SugarboxV2/issues), with the CRTC type and the machine used.
