[← SugarboxV2](../README.md)

# Accuracy

The emulation core, [CPCCore](https://github.com/Tom1975/CPCCore), models the **chips**, not their effects. Each one is
described as electronics of its time: counters, comparators, flip-flops, and the clock edge that samples them. Demo
effects are not special cases, they come out of the model.

## The five CRTCs

| Type | Chip |
|:----:|------|
| 0 | HD6845S / UM6845 |
| 1 | UM6845R |
| 2 | MC6845 |
| 3 | AMS40489, the ASIC of the CPC+ and the GX4000 |
| 4 | AMS40226, the "pre-ASIC" of the last 6128 |

Each has its own logic: vertical and horizontal ruptures, R.V.I., VSYNC and HSYNC cut in the middle, interlace, skew,
border conflicts. The type is chosen in the machine settings, and a demo written for one CRTC misbehaves on another,
as it does on the real machines.

## Around the CRTC

- **Gate Array**: pipeline, inks and mode changes at the pixel; interrupts at the right pixel for each CRTC.
- **Z80**: each I/O falls on its real T-state, so `OUT (C),r` and `OUTI` do not reach a register at the same time.
- **CPC+ ASIC**: hardware sprites, split screen, programmable raster interrupt, DMA sound channels, 4096 colours.
- **FDC and tape**: see [Original dumps](DUMPS.md).
- **CTM644 monitor**: a model of its horizontal AFC follows the sync pulses. The picture shifts or bends when a demo
  moves them, as on the tube.

## How it is checked

| Reference | What is tested |
|-----------|----------------|
| [Amstrad CPC CRTC Compendium](http://www.logonsystem.eu) (Logon System) | Followed paragraph by paragraph: [coverage table](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/COMPENDIUM_TESTS.md) |
| [SHAKER 2.7](https://shaker.logonsystem.eu) (Logon System) | The five modules on the five CRTCs: more than 1,700 screens with a validated reference |
| [CRTC LAB](https://github.com/lambdamikel/cpc-crtc-lab) (LambdaMikel, Claude) | Its test ROM on CRTC 0, 1 and 2 |
| `FDCTOUT` (breiztiger) | 251 disk controller commands, with the results of a real 6128: all pass |
| Real CPCs | Our own test disks and cartridges, with photos: [measures](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/RealCpc/README.md) |
| Original software | 171 [disks and tapes](DUMPS.md) |

## What is not settled

It is not perfect, and the list is public:

- the known differences are kept as disabled tests, listed in the
  [coverage table](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/COMPENDIUM_TESTS.md);
- about twenty SHAKER screens still differ from the photos, and others have no photo to compare with;
- a behaviour deduced from measures, but not proven, is marked `PROVISIONAL` in the code and waits for a
  [measure on a real CPC](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/RealCpc/README.md).

Have a real CPC and some time? These measures are the most useful contribution to the project.
