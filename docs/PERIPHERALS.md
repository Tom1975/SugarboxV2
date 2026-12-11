# Peripherals: design

Status: **draft, to validate**. Backlog: `BACKLOG.md`, section 2.

## 1. Today

- `IExpansion` (Tick, In, Out, Set, CanWrite, M1, Reset, GetROM) and `CSig::exp_list_[8]` exist, but nothing is
  plugged: `nb_expansion_` stays at 0, the code that plugged PlayCity and the Multiface II is commented out
  (`Motherboard::UpdateExternalDevices`, `Machine.cpp`).
- PlayCity is wired by hand: CURSOR from the CRTC (`CursorLine`), INT/NMI through `netlist_int_` / `netlist_nmi_`, its
  own chunk in `MachineState`.
- The Multiface II reaches memory through a single `Memory::expansion_` pointer (ROMDIS/RAMDIS remap the 16 KB pages).
- Printer port: `IPrinterPort` (Out, Busy), BUSY read on PPI port B bit 6.
- Joysticks: `IKeyboard::JoystickAction` writes the keyboard matrix lines 6 and 9; the SDL frontend feeds it from
  gamepads (`GamepadInput`).

## 2. Principle

Model the **connectors** of the CPC and the signals on their pins, as the rest of CPCCore models the chips. A device
sees what a real card sees on the connector and acts only through its pins. No device-specific code outside the
device.

Three connectors: **expansion** (50 pins), **printer** (Centronics subset), **joystick** (9 pins). Disk drive B and
tape stay where they are.

## 3. Expansion connector

### Signals

| Direction | Signals |
|---|---|
| CPC → cards | A0-A15, D0-D7 (writes), /MREQ, /IORQ, /RD, /WR, /M1, /RFSH, /RESET, 4 MHz clock, CURSOR, /ROMEN, /RAMRD |
| cards → CPC | D0-D7 (reads, interrupt vector), ROMDIS, RAMDIS, /INT, /NMI, /WAIT (READY), LPEN, SOUND, /EXP |

/BUSRQ, /BUSAK, /HALT, /BRST: not modelled until a device needs them (the M4 Board holds the CPC by /BUSRQ during a
command : /WAIT stands for it).

### Chain

Cards are daisy-chained (each card passes the bus through): the order is part of the configuration and is kept.
Several cards driving D0-D7 on the same read: same rule as the internal chips in `Sig.cpp` (to be written as one
function used by both). /INT, /NMI, ROMDIS, RAMDIS, /WAIT, /EXP are open-collector: OR of the cards (active level
wins).

### Device interface (replaces `IExpansion`)

```cpp
class IExpansionDevice
{
public:
   virtual const DeviceInfo& Info() const = 0;    // id, name, category, connector, machines, settings schema
   virtual void PowerOn() = 0;                    // power-on state (also used for hot plug)
   virtual void Reset() {}                        // /RESET pin
   virtual unsigned int Tick() { return kNever; } // own clock, scheduled like the other components

   // Bus cycles. Called only for the address ranges the device declared (decode table, see 3.4).
   virtual void IoWrite(unsigned short address, unsigned char data) {}
   virtual bool IoRead(unsigned short address, unsigned char& data) { return false; }   // true = drives the bus
   virtual void M1(unsigned short address) {}
   virtual bool InterruptAcknowledge(unsigned char& vector) { return false; }          // IM 2 daisy chain

   // Memory (ROMDIS / RAMDIS), 16 KB pages: what the device drives on a page while it asserts them
   // (read bank, write bank, offset below which /WR is ignored). Re-read on ExpansionPort::UpdateMemory().
   virtual bool GetMemoryWindow(int page, MemoryWindow& window) const { return false; }
   virtual void NmiAcknowledge() {}               // /M1 of the NMI response (Multiface II paging)

   // State and debug
   virtual void Save(StateWriter&) const = 0;
   virtual bool Load(StateReader&) = 0;
   virtual void Describe(DebugState&) const {}    // generic debug panel / DebugServer getDevice
};
```

The device asserts its output pins through the `ExpansionPort` it is plugged into (`port.SetInt(this, true)`,
`port.SetRomDis(this, true)`...), never by touching `CSig` or `Memory` directly.

### Decode table

Built when the chain changes (plug, unplug, load). For I/O: 256 entries on A15-A8, each giving the devices to call
(most entries are empty). A machine without any card keeps today's path: one test on an empty table. Memory override:
the existing page tables (`ram_read_` / `ram_write_`); `ExpansionPort` recomputes them when ROMDIS/RAMDIS change,
replacing the single `Memory::expansion_` pointer.

Granularity: 16 KB pages. Enough for PlayCity, Multiface II (0000-1FFF ROM, 2000-3FFF RAM: one page with a write
mask), ROM boards, X-Mem. A device that decodes a smaller window will need a finer mechanism: decided when it comes.

### Light pen (done)

LPEN (pin 47) is wired: `ExpansionPort::PulseLpen` -> `CRTC::LightPenStrobe` (LPSTB rising edge: MA in R16 / R17,
CRTC 1 status bit 6). `LightPen` (DK'tronics) is also an `ILightSensor` of the `Monitor`: on each microsecond the
monitor looks at the 16 pixels the GATE ARRAY just drew at the beam position; when the point the pen is held against
is lit above a threshold, the pen pulses LPEN. Host side: a crosshair over the CPC screen while the pen is plugged (drawn by
the SDL interface, Qt cross cursor); the left button presses the pen against the screen, it only sees the light
then (hold to draw); monitor point 145 + 768 u, 25 + 272 v in SDL and Qt. The clicks go to the pen, not to the
AMX Mouse capture. PROVISIONAL P19 (no CRTC delay, one pixel, button not modelled). The old
"lightgun" code that copied MA into R16 / R17 on every character is gone.

### Light guns (done)

`ILightSensor` (monitor coordinates, `HostAim`, `HostTrigger`) is shared: the `Monitor` tells every sensor plugged.
West Phaser (light on Up, trigger on Fire 1) and Gunstick (light on Down, trigger on Fire 2) are `JoystickLightGun`
on COM1, clocked: the light switch stays closed about one line (64 us) after the beam. Magnum Phaser (expansion):
LPEN while the trigger is held. PROVISIONAL P20. Host side: a gun always looks at the screen (crosshair), the click
is the trigger.

AUX socket of the CPC Plus / GX4000 (`AuxPort`, present on the Plus only): pin 3 LPEN (the same signal as the
expansion connector), pins 4 / 5 Fire 2 / Fire 1 in parallel with the first joystick (row 9, through
`JoystickPort::Switches`), pin 2 "joystick 1" in doubt. Trojan Light Phazer: light on LPEN (not gated), trigger on
Fire 2. Settings `[Peripherals] Aux=trojan_phazer`, PERI connector 3, DebugServer connector `aux`.

### ROM board (done)

`RomBoard` (expansion, 16 sockets): latch on every OUT with A13 = 0, ROMDIS on #C000-#FFFF while the upper ROM is
enabled and the latched number is a filled socket (8 bits compared, PROVISIONAL P21). Sockets = 16 File settings
the board declares (`Socket_0` .. `Socket_15`, see "Device description" in section 7), relative to the ROM directory
or absolute; the note of a socket is the name from the ROM header. The state keeps the latch. DebugServer
`getDevice rom_board`, `setDeviceSetting`; `setRomBoardSocket {socket, path}` is kept.

### /WAIT and SOUND (done)

/WAIT (READY): `ExpansionPort::SetWait(device, bool)`; a card holds it from T2 of an access it decodes (`IoWrite`, or
`IoReadStart` for an IN, then `IoRead` once released); the Z80 I/O cycle stays in Tw one microsecond more while it
is held (`Z80_Opcodes.hpp`, M_IO_W / M_IO_R + 4). Memory cycles and the fetch are not stretched yet. SOUND:
`IExpansionDevice::HasSound` / `SoundLevel`; the port is an external source of the `SoundMixer` while such a card is
plugged, the sum of the cards on both channels. PROVISIONAL P22.

### Hot plug

Allowed. Plugging: `PowerOn()` on the device, decode table rebuilt, the device added to the scheduler. Unplugging:
its pins released (INT, NMI, ROMDIS... back to inactive), table rebuilt. Done between two emulation slices, under the
command lock.

## 4. Printer connector

Signals: D0-D6, /STROBE, BUSY (PPI port B bit 6). The CPC side is a 74LS273 latch clocked by an OUT with A12 = 0:
bits 0-6 on D0-D6, bit 7 on /STROBE through an inverter (bit 7 = 1: /STROBE low); the data pin D7 is grounded (the
8 bits port of the Plus is not modelled yet). `PrinterPort` holds one `IPrinterDevice` (`Pins(data, strobe)`,
`Busy()`); nothing plugged: BUSY pulled high. Devices: `IdlePrinter` (default: ready, output discarded, the former
behaviour), `Dmp2000`, `Digiblaster` (DAC on D0-D6 + /STROBE, mixed as an external source of the `SoundMixer`; the v3 schematic:
R-2R ladder with R16 = 10K, C1 100 nF as a high pass, setting `Volume` for the variable resistor RV1).

Printer output, user's choice:
- **text**: decoded content (characters, line feeds, form feeds), control codes dropped;
- **PDF**: rendering of the printed page (dot matrix, ESC/P graphic modes of the DMP).

Done in the core (`Dmp2000::Text()`, `Dmp2000::Pdf()`: Courier for the characters, dots for the bit images);
saving the files is the frontend's (step 6). The printing time is not modelled: BUSY stays low.

## 5. Joystick connector

Pins: up, down, left, right, fire 1, fire 2, COM1 (selected with keyboard line 9), COM2 (line 6, second joystick
through the splitter). A device answers "which column bits do you pull low when line N is scanned". Default device:
standard joystick. Others: two-button joystick, AMX mouse, light guns (with LPEN on the expansion connector when
needed).

Host input mapping stays outside the core: a real gamepad (SDL `GamepadInput`), PC keys or the mouse feed whatever
device is plugged. The `IKeyboard::JoystickAction` path becomes the input of the standard joystick device.

Done: `JoystickPort` (two commons: COM1 = row 9, COM2 = row 6), `IJoystickDevice` (`Switches()`, `HostInput()`),
`StandardJoystick` (one on COM1 by default, the second plugged on demand). `KeyboardHandler::ValidateKeyboardMap`
latches the switches with the keys, once a frame; `JoystickAction(joy, bits)` feeds the device on COM1 / COM2. The
host button mapping is unchanged (kept on purpose).

AMX Mouse (`AmxMouse`, COM1): a device with its own clock, scheduled by the run loops with the expansion cards
(`Motherboard::HasClockedDevices` / `TickDevices`). Every 1/300 s it closes the direction pin of each axis while a
step waits, one step a period (64 at most waiting); buttons on bits 4-6 (PROVISIONAL P18, after MAME). Rows 9 and 6
are therefore read with the switches as they are (`KeyboardHandler::GetKeyboardMap`); the standard joystick still
takes its host input once a frame (`IJoystickDevice::Latch`). Host side: a click on the CPC screen captures the mouse
(SDL relative mode, Qt grab), Ctrl+Alt or losing the focus releases it; 2 host pixels a step.

## 6. Host interfaces

For what leaves the machine, injected by the frontend:
- sound: one more `SoundMixer` channel per sound device (SOUND pin, Digiblaster, PlayCity);
- pointer: position in CPC screen coordinates + buttons; light pen and light guns compare it with the beam position
  (monitor) to raise LPEN;
- storage: SD card / USB key = a host folder or image (done, below);
- serial line;
- printer output (text / PDF file).

### Host storage (done)

`IHostStorage` (CPCCore `HostStorage.h`): a medium of the host seen by a device, at two levels.
- Files (`HasFiles`): list, stat (name, directory, size, read only, date), open (read, read / write, create, append;
  16 files open at most), read, write, seek, size, close, make directory, remove, rename, free and total space.
  Paths of the medium are relative to its root, '/' separated; a name is found whatever its case, as on FAT. What the
  controllers with their own file system need (CH376 of the Albireo, M4 Board).
- Sectors of 512 bytes (`HasSectors`): count, read, write. For a card that runs its own file system.
- Write protection (`SetReadOnly`), the switch of an SD card.
- `HostFolderStorage`: a host folder at the file level. Nothing outside it can be reached: ".." is refused, an
  absolute path is a path of the medium, a link that leaves the folder is neither listed nor followed.
- `HostImageStorage`: a raw image (`sd.img`) at the sector level, opened and not read into memory; a file without
  write permission is read only.
- `FatImageStorage` (CPCCore `FatImageStorage.h`, the one the engine makes for an `Image` setting): the image and the
  files of its FAT, read and written in its sectors as the firmware of a controller does with a real medium. FAT12,
  FAT16, FAT32 (Microsoft FATGEN 1.03), on the whole image or on the first FAT partition of its MBR; long names read
  and written (a name that is not a valid upper case 8.3 one gets its long name entries and a `NAME~N.EXT` short
  name); dates in local time; the FAT kept in memory, written to every copy at each change; a sector write of the CPC
  over the boot sector or a FAT reads them again (a driver of its own formats or changes the medium). The short name
  of each entry is given to the device (`Entry::short_name`), and the sectors of a file on the medium
  (`FileExtent`). Without a FAT: sectors only. `FatImageStorage::Create` makes a blank image (tests).
- Device settings `Folder` and `Image` (`IDevice::Setting`): relative to the base directory of the emulator or
  absolute. The engine opens the medium and hands it to the device (`SetStorageSetting`); a medium that cannot be
  opened removes the previous one. SDL and Qt: "Choose..." (folder) / "Load..." (image); DebugServer types `folder`
  and `image`. A medium is not in the saved states (as a disc in a drive).

### Albireo (done)

`Albireo` (CPCCore `Albireo.h`), the 2.0 card (CPCWiki "Albireo"): a CH376 (`Ch376.h`) on its 8-bit parallel port,
#FE80 data, #FE81 command / status, full decode; jumpers JP2 / JP3 move it to #FE40 / #FE41 (setting `Address`).
Settings `SdCard` and `UsbKey`: two host folders; the CH376 takes the microSD one in mode 03H, the USB one in modes
04H-07H. `SdImage` / `UsbImage`: an image instead of the folder (the last one set is in the slot / the port):
its FAT for the file commands (UniDOS), its sectors for a driver with its own FAT (SymbOS, USB modes only); the
microSD image needs a FAT (the SD card mode has the file commands only). `ResetWithCpc`: DIP switch S2. CPC side: UniDOS in a ROM socket (7 replaces AMSDOS) and its `ALBIREO` node
in another; drives `SD:` and `UMS:` (`RUN"SD:HELLO"`, `|DIR,"SD:"`). UniDOS keeps its settings in `!UNIDOS!.NVM` at
the root of the card.

CH376 (WCH datasheets I and II): status port bit 7 = INT# latch, bit 4 = busy; commands with an interrupt run, then
set their status (GET_STATUS reads it and releases INT#). Modelled: GET_IC_VER, RESET_ALL, CHECK_EXIST, READ / WRITE
VAR (file length 68H), SET_USB_MODE, TEST_CONNECT, GET_STATUS, RD_USB_DATA0, WR_REQ_DATA, WR_OFS_DATA,
SET_FILE_NAME, DISK_CONNECT, DISK_MOUNT, FILE_OPEN (files, directories, '*' enumeration), FILE_ENUM_GO,
FILE_CREATE, FILE_ERASE, FILE_CLOSE (length update), DIR_INFO_READ / SAVE (rename, read-only, date, length),
BYTE_LOCATE, BYTE_READ / RD_GO, BYTE_WRITE / WR_GO, DISK_CAPACITY, DISK_QUERY, DIR_CREATE. A USB key plugged or
removed in an enabled host mode raises USB_INT_CONNECT / DISCONNECT.

Sectors (USB host modes only: "does not support SD card", DS1 §5.33-5.40): DISK_READ / DISK_RD_GO and DISK_WRITE /
DISK_WR_GO move 512-byte sectors in 64-byte blocks, one interrupt per block (USB_INT_DISK_READ / USB_INT_DISK_WRITE,
WR_HOST_DATA for a block to write), USB_INT_SUCCESS at the end. On an image the LBA is the sector of the image;
SEC_LOCATE / SEC_READ give the sector of the open file in the image and the sectors that follow it there, SEC_WRITE
allocates the clusters first (an image without a FAT mounts, its file commands answer ERR_DISK_DISCON). On a folder
the sectors are those of the open file, at the LBAs SEC_LOCATE / SEC_READ / SEC_WRITE give (SEC_WRITE 0 refreshes
the length).

USB mouse (setting `UsbPort` = `Mouse`, `Storage` by default): a HID mouse (`UsbMouse.h`, on `UsbDevice.h`, a USB
1.1 device: address, configuration, control pipe with its standard requests, data toggles, NAK / STALL) is in the USB
port instead of the key (the key settings stay, not used). The CH376 drives it with ISSUE_TKN_X (SETUP / OUT / IN to
the address of SET_USB_ADDR, WR_HOST_DATA and RD_USB_DATA0 for the data, status 14H or 2xH with the answer of the
device), the control transfers of its firmware (SET_ADDRESS, GET_DESCR, SET_CONFIG, CLR_STALL, AUTO_SETUP),
SET_RETRY / ABORT_NAK for the NAKs (default: retried at each frame until the mouse has something), GET_DEV_RATE (low
speed). The mouse: boot protocol (3 bytes, what the drivers ask) or report protocol (4 bytes, with the wheel), NAK
while nothing changed, SET_IDLE. Mode 07H resets it. It is the mouse of SymbOS and FutureOS on the Albireo, and of
the BASIC driver of the Albireo programmer's manual. The frontends give it the host mouse as for the AMX Mouse
(`Motherboard::PluggedMouse`, `IHostMouse`: click on the CPC screen, Ctrl+Alt to release; the wheel too).

Saved states: the whole CH376 (interface, mode, buffer, directory, enumeration, byte and sector operations, USB host
and the state of the mouse); the open file is opened again by its path at its position.

On an image the FAT is the one of the image (its short names, its clusters). On a folder the FAT seen by the CPC is
made from the host folder:
- short names: a valid 8.3 name in upper case is its own short name (`readme.txt` -> `README.TXT`), the others get an
  alias `BASIS~N.EXT` as a FAT driver makes it (`Long name file.txt` -> `LONGNA~1.TXT`); names given by the CPC are
  compared to the short names (upper case, as the CH376 wants them). A new file takes the name the CPC gave.
- a subdirectory starts with its `.` and `..` entries; the clusters and LBAs given are numbers of their own per
  entry, there is no FAT behind;
- dates: the host modification time as FAT local time, and back (DIR_INFO_SAVE);
- the directory keeps the length it was given: a file appended and closed without the update is cut back to it;
- attributes: read-only is the host write permission; hidden, system and archive have no place on the host (read:
  archive on files);
- a protected host file cannot be written (a FAT driver would write it).

Not modelled: the USB transactions to a key (only its file and sector commands), devices other than the mouse, hubs,
DISK_BOC_CMD and the other USB storage commands of DS2
(DISK_INIT, DISK_SIZE...), the UART of the 1.x cards, INT# to the CPC (its routing on the 2.0 is not known: the
drivers poll), the real cluster numbers of DIR_INFO_READ on an image. Values the datasheets do not give:
PROVISIONAL, RealCpc README P24 (P26 for the USB transactions).

### M4 Board (done)

`M4Board` (CPCCore `M4Board.h`), Duke's card (www.spinpoint.org; m4info.txt "Developer information"; source of the
Z80 ROM: github M4Duke/m4rom). The card serves its own 16 KB upper ROM, "M4 BOARD", from the RAM of its
microcontroller at the ROM number of setting `RomSlot` (6 by default, 7 replaces AMSDOS): it compares the ROM select
latch (OUT with A13 = 0) with it and drives ROMDIS. Commands: bytes on #FE00 (a size byte the card does not use, the
command #43xx low then high, the parameters), run by any OUT to #FC00; the response is written into the ROM page, in
the buffer the ROM points to at #FF02 (#E800 : size, command, data). C_CONFIG (#FF04 -> #F400) and C_ROMWRITE /
C_ROMCP write the page: the ROM keeps its variables there, kept across a reset of the CPC, not a power cycle.

Settings: `SdCard` (host folder) or `SdImage` (a raw image of the card with its FAT, `FatImageStorage`: the last one
set is in the slot), `Rom` (the ROM file, `M4ROM.BIN` in the ROM folder: the ROM embedded in the firmware
M4FIRM.BIN v2.0.8; a `M4ROM.BIN` at the root of the card replaces it at power on, as on the card), `RomSlot`,
`NmiRom` (the hack menu, below), `Network` (the WiFi, below; off by default).
The M4 ROM puts itself in place of the cassette routines: `RUN"HELLO"` (a name without type also tries .BAS then
.BIN), `SAVE"OUT"`, `CAT`, `|DIR`, `|LS`, `|CD,"games"`, `|ERA`, `|REN`, `|MKDIR`, `|COPYF`, `|DISC` (back to AMSDOS
when the M4 is in ROM 6).

Modelled: C_OPEN (descriptors 1 / 2 as AMSDOS, 3-12 in "real mode", FatFs modes and results), C_READ, C_READ2
(result 20 at the end of the file), C_WRITE / C_WRITE2, C_CLOSE (255 when not open: the ROM counts them at start
up), C_SEEK, C_EOF, C_FTELL, C_FSIZE, C_DIRSETARGS (directory and '*' '?' pattern) and C_READDIR (short form for
CAT / |DIR: "NAME    .EXT" + size, read only in bit 7 of the type, '>' + 16 characters for a directory; long form for
|LS), C_CD (".." and paths, 255 for an unknown directory), C_GETPATH, C_FREE, C_ERASEFILE (wildcards), C_RENAME,
C_MAKEDIR, C_COPYFILE, C_COPYFILE2 (destination first), C_FSTAT, C_TIME (host clock), C_VERSION, C_CONFIG, C_ROMWRITE
(address A0-A13, bank 0 the M4 ROM, 255 the NMI ROM), C_ROMCP, C_M4OFF. C_WRITE2 takes its 2 size bytes after the
descriptor (C_WRITE: the data right after it). Names: long names or their 8.3 aliases (as the Albireo), whatever the
case.

ROM board of the card (`/M4/romconfig.bin`, `/M4/romslots.bin`, format of the M4 Extended User Manual): 32 slots of
16 KB in the flash of the card, read at power on and by C_ROMSUPDATE (`|ROMUPD` after `|ROMUP` / `|ROMSET`); flag 2
(new ROM) and 3 (removed) written back to 1 and 0 as the card does. When `/M4` exists without these files, the card
creates them (no ROM). With a `romconfig.bin`, its M4 ROM number wins over the `RomSlot` setting (the setting note
says so). The slots answer to "first ROM number" + slot on the same latch, the M4 ROM wins over a slot of its number;
the lower ROM replacement (enabled, slot) drives ROMDIS on #0000-#3FFF while the lower ROM is enabled; C_ROMLOW
switches it (2: no ROM); C_ROMSOFF (`|ROMSOFF[,rom,reset]`) switches every ROM of the card off but one
until the power is cut.

DSK images are directories: `|CD,"GAME.DSK"` (and paths to it), `|CD,".."` or `|CD,"/"` to leave; `CAT`, `|DIR`,
`|LS`, `RUN"PROG"` (AMSDOS types tried), C_FSTAT, C_FREE, `|COPYF` out of the image, on the AMSDOS formats DATA,
SYSTEM and IBM (user 0, system files hidden); the image is read only at the file level (as on the card); C_READSECTOR
/ C_WRITESECTOR (the BIOS sector calls of the M4 ROM) read and write its sectors, written back to the image file;
C_DSKEXT (`|DSKX,"GAME.DSK","DEST"`) copies its files to a folder, one file per command.

Hack menu (button `Hack` of the device: the HACK button of the card, or its web page; setting `NmiRom`, `M4NMI.BIN`
in the ROM folder: nmirom.s of github M4Duke/m4hackmenu, embedded in M4FIRM.BIN v2.0.8). While its NMI ROM is not
mapped, the card snoops the OUTs to the write-only registers (Gate Array pen, inks, RMR; RAM configuration; CRTC;
ROM select; PPI ports and the PSG registers they write), decoded as the chips decode them, into the SNA header of the
NMI ROM (#0100). The button pulls /NMI; on the /M1 of the NMI response the card maps the NMI ROM on #0000-#3FFF with
ROMDIS and RAMDIS on the reads only (`MemoryWindow::ram_dis_on_writes` false: the pushes go to the RAM); C_RAMDISOFF
releases RAMDIS, C_NMIOFF unmaps it at the next RMR write. The menu (Save / Load snapshot, dump size, pokes, memory,
Resume) keeps the RAM in `/m4/tmp1.bin`: the card makes `/M4` when it is missing (refused without a card or on a
write protected one). The menu resumes through a jumper at #FFF0 of the M4 ROM that selects the ROM of the program:
a program with the upper ROM enabled (BASIC) resumes in that ROM and crashes (nmirom.s; a game with its ROMs off
resumes from the copy of the jumper in RAM). PROVISIONAL (RealCpc README P25 bis): the mapping on the NMI response,
RAMDIS on the reads only, the decode of the snooped OUTs, the PPI mode word not clearing the snooped ports, /RESET
unmapping the NMI ROM, the button ignored while the menu runs.

/RESET: C_M4OFF (`|M4ROMOFF`) and C_ROMSOFF with its reset flag reset the CPC through the connector
(`ExpansionPort::PulseReset`, applied by the run loop after the current Z80 cycle; `Z80::Reset` drops a prefix being
decoded). Saved states: the ROM page, the latch, the switches, the directory and the image, the open files (path and
position, opened again), the flash of the slots, the NMI ROM with its snooped registers and its mapping (chunk DEVC,
version 2; version 1 is read).

WiFi (setting `Network`, off by default: with it on, the programs of the CPC reach the network of the host;
`HostNetwork`, CPCCore: non-blocking TCP sockets, host name lookup, HTTP/1.0 GET, POSIX and Winsock). The NETAPI of
m4info.txt (samples: github M4Duke/M4examples tcp.s, tcpserv.s): C_NETSOCKET (TCP sockets 1-4), C_NETCONNECT,
C_NETSEND, C_NETRECV, C_NETCLOSE, C_NETBIND / C_NETLISTEN / C_NETACCEPT (the accepted connection takes the place of the
listening socket; the host listens on 127.0.0.1 only, on the port asked), C_NETHOSTIP (socket 0). Their status is the
socket structure the ROM points to at #FF06 (status, last command, bytes received waiting, IP and port of the peer),
updated by the clock of the card every millisecond, as the microcontroller does. `|HTTPGET` (`@` silent, `>name`,
the attachment name, `http://` removed; into the current directory) and `|HTTPMEM` (C_HTTPGETMEM, `offset=` as an HTTP
Range, then C_COPYBUF): the ROM reads their response right after the command, so the card holds the CPC while a thread of
the host downloads (the firmware by /BUSRQ, the emulator by /WAIT on the OUT to #FC00) (the emulation goes on, the CPC waits). `|NETSTAT` (connected while the
setting and the WiFi power are on: the IP of the host), C_NETRSSI (20), `|NETSET` / C_GETNETWORK (kept in
`/M4/config.txt` with the lines and defaults of the firmware, read at power on), `|WIFI` (C_WIFIPOW). Saved states keep the WiFi power, the configuration and the
`|HTTPMEM` buffer; the sockets of the host are closed by a load. From the firmware v2.0.8 (strings of M4FIRM.BIN,
request of ESPFIRM.BIN, |NETSTAT of M4ROM.s): the texts of |NETSTAT ("Idle.", ..., "Got IP a.b.c.d") and |HTTPGET ("Downloaded in
n s", "Error occurred."), status 3 as soon as the peer closed, the 4 KB receive buffer, the HTTP request (HTTP/1.0, `User-Agent: m4`, no Range, no redirection), the address order of C_GETNETWORK.
PROVISIONAL (RealCpc README P25 ter): the failure texts of |HTTPGET, a status other than 200, the RSSI, the error status (240), status 3 once the data received is read, the accepted socket,
the incoming connections on 127.0.0.1, /WAIT during the HTTP commands, the byte order of the addresses, the
configuration file.

Not modelled: the web interface of the card (cpcxfer, the remote control), C_UPGRADE, HTTPS, C_SDREAD /
C_SDWRITE (sector level of the card), C_NMI, cartridges (|CTR / |CTRUP), DSK formats
other than the AMSDOS ones (ROMDOS, PARADOS 80), the commands of the UniDOS M4 node it alone uses (#431B is there,
#4344 and #4357 are not documented). PROVISIONAL (RealCpc README P25): the decoding of #FE00 / #FC00 on A15-A8 only
(with an Albireo also plugged, its #FE80-#FE81 would add bytes to an M4 command), the response in place before the
next instruction (no /WAIT), the real mode descriptors, the bytes 6-7 of the C_READ2 response, the size text of the
directory entries, the error texts, the slot numbering, the DSK listing rules, the C_DSKEXT protocol.

### SYMBiFACE II (done, ROM to come)

`Symbiface2.h`: IDE master and slave (`AtaDrive.h`, ATA task file over a sector image: settings `Master`, `Slave`),
the DS12885 clock (`Ds12885.h`: 32.768 kHz chain, update cycle, UIP, alarm, periodic flag, 114 bytes of RAM; set from
the host clock when the board is plugged), the PS/2 mouse (#FD10: X, Y, buttons, wheel bytes, then 0; the host mouse
goes to it) and 512 KB of RAM (dk'tronics register, banks 0-7, setting `Ram`). Ports #FD06-#FD0F (IDE, the data
port through a byte flip-flop), #FD10, #FD14 / #FD15. Sources: MAME `symbfac2.cpp` and the RVM add-on; the board
documentation (CPCWiki) could not be read: PROVISIONAL P29. Its rewritable ROM is not modelled yet (BACKLOG).

### HackIt / Le Hackeur (done)

`HackIt.h`: Siren Software HackIt (Le Hackeur in France): a 16 KB EPROM, an ON / OFF switch and a RESET button, no RAM
and no NMI. A latch on every OUT with A13 = 0 and a comparator with the number of the card (setting `RomNumber`, 0 by
default): ROMDIS and the EPROM on #C000-#FFFF while the switch (setting `Switch`) is ON. As ROM 0 it replaces the
BASIC, so the firmware starts it at reset; the button `Reset` pulls /RESET (the RAM kept). The V7 is built in (setting
`Rom` for another dump). PROVISIONAL P28: the bits decoded (8) and the default number.

### Speech synthesisers (done)

`SpeechSynthesiser.h`: the Amstrad SSA-1 and the DK'tronics speech synthesiser, both an SP0256-AL2 (`Sp0256.h`) the
CPC drives by one port (MAME `cpc_ssa1.cpp`). SSA-1: A10, A4 and A0 decoded, all low (#FBEE, and #FAEE that its
driver writes), the 8 data lines to the allophone address, read bit 7 SBY and bit 6 LRQ; its own 3.12 MHz resonator,
a sample every 100 us. DK'tronics: #FBFE, data lines 0-5, read bit 7 LRQ (SBY not wired); the 4 MHz of the
connector, a sample every 78 us (faster, higher voice). The speech goes to the SOUND pin of the connector.

The SP0256 model (microsequencer, data format table, coefficient table, 12-pole filter, pulse / LFSR excitation) is
the one of Joe Zbiciak (jzIntv, MAME `sp0256.cpp`, BSD-3-Clause, notice in `Sp0256.cpp`). Differences: the 8-bit
output of the chip; a halted sequencer looks at the load buffer at each quarter packet of the PWM and takes the
address 50 clocks later (LRQ high 16 to 41 us, as measured on an SSA-1), the allophone from the next sample (the model
of Zbiciak ran its noise counter first, up to 6.4 ms late: the SSA-1 measures show such a wait, not explained, test
`DISABLED_`), and the filter rings out without excitation. The chip needs its internal ROM
(setting `Rom`, SP0256-AL2.BIN, 2 KB, CRC32 B504AC15, from the al2.bin of Joe Zbiciak with the bits of each byte
reversed; Microchip lets it be distributed with its copyright acknowledged): only the test fixtures have it
(`UnitTests/ROM/SP0256-AL2.txt`); without it the chip says nothing. The
16 KB ROM of the DK'tronics (its software, also on tape) is an ordinary ROM to put in a ROM board. PROVISIONAL
(RealCpc README P27).

## 7. Configuration and state

- Machine configuration: one list per connector, in chain order, each entry = device id + its settings
  (`[Expansion] chain=playcity,multiface2`, then one section per device). Read and written by `MachineSettings`.
- `MachineState`: one chunk per plugged device (`id`, version, payload written by the device). The current PlayCity
  chunk is read once for compatibility, then written in the new form.

Done:
- Machine settings file:
  ```ini
  [Peripherals]
  Expansion=multiface2,playcity   ; chain order, "none" when empty
  Printer=dmp2000                 ; idle_printer by default, "none" for nothing plugged
  Joystick1=joystick              ; default
  Joystick2=none                  ; default
  [dmp2000]
  AutoLineFeed=0
  ```
  Without the section, the former devices (ready printer, one joystick, no card). `EmulatorEngine::ApplyPeripherals`
  applies it when the machine settings change (not on a power cycle: nothing is unplugged by switching off), through
  the device catalogue of the `Motherboard` (`SetExpansionChain`, `SetPrinterDevice`, `SetJoystickDevice`): a
  configuration already in place is left as is, so the devices keep their state.
- Saved states: chunk `PERI` (printer latch, then connector / position / id of each plugged device), always written;
  chunk `DEVC` per device with a state (connector, position, id, version, payload: PlayCity, Multiface II). A state
  without `PERI` (older builds) leaves the connectors as they are; the former `PCIT` chunk is still read. Restoring
  the printer latch is not a /STROBE edge (`IPrinterDevice::SyncPins`). Not in the state: the DMP 2000 page in
  progress, the host input of the joysticks.

### Device description (done)

Every device derives from `IDevice` (CPCCore `IDevice.h`), base of the four connector interfaces:
- `Id()`, `Name()`, `Description()` (one line), `GetCategory()` (sound, storage, memory, input, printer,
  communication, other), `Machines()` (one bit per `MachineSettings::HardwareType`; by default the machines with an
  expansion and a printer connector, every machine for the joystick port, Plus / GX4000 for the AUX socket);
- `Settings()`: the settings it declares, `IDevice::Setting {key, label, type, default, help, min, max, choices,
  filter}`, type Bool ("0" / "1"), Integer (`min`..`max`), Choice (`choices`, separated by '|') or File (a path,
  `filter` = "*.rom;*.bin"); `GetSetting` / `SetSetting`, `SetFileSetting` for a file, `SettingNote` for a note
  shown with the value.
- A value is always a string, the same in the settings file, the debug server and the frontends. A device never
  opens a file: `EmulatorEngine::SetDeviceSetting(id, key, value)` reads it (relative to the ROM directory, or
  absolute, 64 MB at most) and hands the content over; a file that cannot be read empties the setting.
- Machine settings: section `[<device id>]`, key = the setting key (`[dmp2000] AutoLineFeed=1`,
  `[rom_board] Socket_6=MyRom.rom`, the same keys as before the settings were generic).
  `MachineSettings::GetDeviceSetting(id, key, default)` / `SetDeviceSetting`; `ApplyPeripherals` gives every device
  its settings (plugged or not, a file already in place is not read again); `EmulatorEngine::StoreDeviceSettings`
  copies the values of every device into the machine settings ("Keep as the default of this machine").
- `Motherboard::AllDevices()`, `FindDevices(id)` (the two joysticks share "joystick"), `FindDevice(id)`,
  `WorksHere(device)` (works with the machine now).
- A new device: its class with its declaration, and its place in a catalogue of the `Motherboard`. No UI, settings
  or debug server code.

### Device definitions (done)

A device can be added without code by a JSON file in the `DEVICES` folder of the emulator (installed with `ROM`,
`CONF`...). `EmulatorEngine::Init` reads every `*.json` of the folder in name order (`LoadDeviceDefinitions`); a file
that is not taken is logged with its reason, the others are added to the expansion catalogue
(`Motherboard::AddDefinedDevice`) and are then plugged, configured, saved and shown as any other device.
CPCCore reads them with its own small JSON reader (`MiniJson`): it does not depend on the frontends.

The file names a family written once in CPCCore and gives its parameters (`DeviceDefinition.h`):

```json
{
  "format": 1,
  "id": "ram_448k_6128",
  "name": "RAM expansion 448K (6128)",
  "description": "...",
  "machines": ["6128", "6128plus"],
  "type": "ram_expansion",
  "banks": 7,
  "first_bank": 1
}
```

- Common: `format` (1), `id` (lower case letters, digits, `_`; not the id of another device), `name`,
  `description` (optional, made from the parameters otherwise), `machines` (optional: 464 664 6128 464plus 6128plus
  gx4000), `type`. A member not listed for the type is an error: a misspelt parameter does not take its default.
- `rom_board` (`RomBoard`): `sockets` (1-16), `first_number` (ROM number of the socket 0), `decoded_bits` (8, or 4:
  a socket answers to 16 numbers), `roms` (`{"<socket>": "file.rom"}`, the default value of the socket settings).
  The built-in `rom_board` is the same class with 16 sockets from 0, 8 bits.
- `ram_expansion` (`RamExpansion`): `banks` (64 KB each), `first_bank`, `bank_scheme` (`data`: D5-D3, 8 banks;
  `address`: and A10-A8 inverted, 64 banks). The card latches the RAM configuration register (OUT with A15 = 0,
  D7-D6 = 11) and asserts RAMDIS with its RAM on the pages that show a block of one of its banks (c1 / c3: #C000 =
  block 3; c2: the 4 blocks; c4-c7: #4000 = block 0-3). On a 6128 the internal 64 KB are the bank 0: a card for the
  6128 starts at the bank 1. Its state (latch and RAM) is in the saved states. PROVISIONAL P23.
- ROMDIS and RAMDIS are two lines: each comes from the first card of the chain that asserts it
  (`ExpansionPort::UpdateMemory`), so a ROM board keeps the reads of #C000 while a RAM expansion takes the writes.
- Saved states: a device without a chunk of its own saves what `IDevice::SaveState` gives (ROM board: its latch;
  RAM expansion: latch and RAM). A device whose definition file was removed is skipped when the state is loaded.

Examples installed in `DEVICES`: `ram_256k_464` (banks 0-3), `ram_448k_6128` (banks 1-7), `ram_4m_6128` (address
scheme), `rom_board_8_4bits`. They are generic: a file for a real card is written from its manual.

## 8. Debug and UI

- DebugServer: `listDevices`, `getDevice {id}` (generic, from `Describe`), `plugDevice` / `unplugDevice`.
- SDL first: detachable "Peripherals" window (Dear ImGui docking, multi-viewports): rear of the selected machine with
  its connectors, catalogue of devices as cards, drag and drop, settings generated from the device's schema,
  warnings (address conflicts, device not available on this machine), status bar LEDs, Multiface STOP button.
- Qt: same view afterwards.

Done:
- DebugServer: `listDevices`, `getDevice {id}`, `plugDevice {connector, id, position | common}`, `unplugDevice`,
  `multifaceStop` (same as `pressDeviceButton {id: "multiface2", key: "Stop"}`), `savePrinterOutput {format, path}`, `clearPrinterOutput` (protocol tests in `test_protocol.py`).
- SDL: Machine > Peripherals..., a system window of its own: expansion chain as cards (move, unplug, drag and drop
  from the catalogue), Multiface LED (its STOP button is a device button, with its settings); printer device, BUSY, DMP 2000 DIP switch and output (text, PDF);
  Digiblaster level; joysticks COM1 / COM2 and switches; keep as the machine default / back to it. Machine >
  Multiface II STOP; status bar LEDs MF2 and PRN. Joystick 2 configurable in the settings.
- Qt: Peripherals menu and non modal dialog with the same content.
- Generic device description: SDL and Qt show the description, category and machines of each device (greyed out,
  with "Not for this machine", when it does not work with the machine now) and build the settings of the devices
  plugged from their declarations (check box, number, list, file with Load / Remove and its note); the hand-written
  ROM socket table and DMP 2000 DIP switch are gone. DebugServer: `listDevices` / `getDevice` give `description`,
  `category`, `machines`, `worksHere`; `getDevice` adds `settings` (key, label, type, value, default, help, note,
  min / max, choices, filter); `setDeviceSetting {id, key, value}` (value: string, JSON boolean or integer).
- Device buttons (`IDevice::Buttons` / `PressButton`: the HACK button of the M4 Board): SDL and Qt show them on the
  device in the settings of the devices plugged; `EmulatorEngine::PressDeviceButton` queues the press for the
  emulation thread (between two instructions). DebugServer: `getDevice` adds `buttons` (key, label, help),
  `pressDeviceButton {id, key}`.

## 9. Steps

Each step is a PR with its tests; the full suite is replayed after each one.

1. `ExpansionPort`, `IExpansionDevice`, decode table, scheduler, hot plug. **PlayCity** moved onto it (I/O, sound,
   CURSOR, INT/NMI, IM 2 vector). Tests: PlayCity answers on F880-F988, sound on both channels, IM 2 vector, state
   save/restore, hot plug, no card = same images and same speed as before.
2. **Multiface II**: ROMDIS/RAMDIS through the port, NMI, STOP button, I/O snooping. Tests with the MF2 ROM.
3. Printer connector: **DMP 2000** (text output, then PDF), **Digiblaster**.
4. Joystick connector: standard joystick device, SDL gamepad mapping moved onto it.
5. Configuration (ini) and generic `MachineState` chunks.
6. DebugServer requests, SDL Peripherals window, then Qt.

## 10. Open questions

- Several cards driving the data bus on a read: AND (low wins, as measured for the CRTC 1) or last card in the chain?
  Real cards would conflict; the AND is the electrical result with open-drain-like behaviour, but most cards use
  push-pull drivers.
- Plus: the expansion connector of the 6128 Plus has the same signals but a different connector; same model.
- Light pen / light guns: LPEN timing relative to the beam depends on the monitor model (phosphor, AFC delay).
