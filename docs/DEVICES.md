[← SugarboxV2](../README.md)

# Peripherals

Devices are plugged from **Peripherals** (Qt) or **Machine > Peripherals** (SDL), hot plug included, or through the
debug server (`listDevices`, `plugDevice`). Each device shows its own settings and buttons. Design notes:
[PERIPHERALS.md](PERIPHERALS.md).

Status: ✅ works (the remarks list details still to confirm on real hardware; they rarely change what software
sees) · ⚠️ partly emulated: some features of the device are missing · ❌ not emulated.
The `Pnn` references are the open questions of
[the real CPC test list](https://github.com/Tom1975/CPCCore/blob/master/UnitTests/RealCpc/README.md) (section 1 bis).

## Expansion connector

| Device | Status | Remarks |
|--------|--------|--------|
| Connector (chain of cards, ROMDIS / RAMDIS, /INT, /NMI, /RESET, LPEN, SOUND) | ✅ | /WAIT stretches I/O cycles only; /BUSRQ, /RFSH and the /M1 of every instruction not seen by the cards; memory windows of 16 KB (P22) |
| PlayCity | ✅ | Z84C30: the "in service" state of a channel until RETI not modelled (P14) |
| Multiface II | ✅ | RAMDIS on writes, "invisible" mode and decoding not confirmed (P15) |
| ROM board (16 sockets) and ROM boards from definition files | ✅ | Bits of the ROM number decoded not confirmed (P21); one definition per real board still to write |
| RAM expansions from definition files (dk'tronics style) | ✅ | Pages per configuration, c3 on a 464, 4 MB schemes not confirmed (P23); X-Mem, Silicon Disc, Vortex not modelled |
| Albireo 2.0 (CH376: microSD, USB key, USB mouse) | ✅ | Values the WCH data sheets do not give (P24, P26); UART of the 1.x boards not modelled |
| M4 Board (microSD, ROM slots, DSK as folders, hack menu, WiFi) | ⚠️ | No web interface, network on 127.0.0.1 only, no cartridges or C_NMI; holds /WAIT where the board uses /BUSRQ (P25) |
| Amstrad SSA-1 / DK'tronics speech synthesiser (SP0256-AL2) | ⚠️ | Needs the SP0256-AL2 ROM (not supplied); the wait before an allophone in standby, the 7-bit output and the board filter not modelled (P27) |
| HackIt / Le Hackeur | ✅ | ROM number decoding and default number not confirmed (P28) |
| SYMBiFACE II (IDE, DS12885 clock, PS/2 mouse, 512 KB RAM) | ⚠️ | Rewritable ROM not modelled; raw disk images only (no .hdf); clock RAM not kept between sessions; board documentation not read yet (P29) |
| DK'tronics light pen | ⚠️ | Pen button not modelled; latch timing per CRTC type not confirmed (P19) |
| Magnum Phaser | ✅ | Trigger and sensor combination not confirmed (P20) |

## Printer port

| Device | Status | Remarks |
|--------|--------|--------|
| Printer port (7 bits, /STROBE, BUSY) | ✅ | Latch at reset not confirmed (P16); the 8-bit port of the 6128 Plus not modelled |
| DMP 2000 (text or PDF output) | ✅ | No top needle in graphics (7-bit port); the page in progress is not kept in saved states |
| Digiblaster (v3) | ✅ | Absolute level against the PSG not confirmed (P16); the v1 board (diodes) not modelled |

## Joystick port and AUX socket

| Device | Status | Remarks |
|--------|--------|--------|
| Joysticks (COM1, COM2), host gamepads | ✅ | |
| AMX Mouse | ✅ | Pulse rate and button bits from MAME, not confirmed (P18) |
| West Phaser, Gunstick | ✅ | Sensor pulse length not confirmed (P20) |
| Trojan Light Phazer (AUX socket of the Plus) | ✅ | AUX pin 2 uncertain (P20) |

## Not emulated

Sound: AmDrum, MIDI interfaces. Storage: USIfAC, Dobbertin HD20, 3.5" drive as drive B. Memory: X-Mem, DK'tronics
Silicon Disc, Vortex RAM. Input: Kempston mouse, Multiplay, light pen button. Communication and others: RS232
interfaces (Amstrad, Pace), real-time clocks (Dobbertin Smart Watch, Nova), digitisers (Dart Scanner, VidiCPC).
