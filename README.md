# NEXTMSX 0.4

An MSX2+ for the ZX Spectrum Next (KS3, board Issue 5): a core by Tyke (Retro Port Lab).

**This is a first test build.** It has been checked in simulation only, not yet on a Next.

## What's new

**0.4** (first build)
- An MSX2+ with a V9958, 512 KB of RAM, PSG, MSX-MUSIC (FM), two cartridge slots and two disk drives.
- Runs from your own system ROMs, or the free C-BIOS. No ROMs come with the core.
- Cartridges (.rom), with the mapper found automatically, and Konami SCC sound in either slot.
- Disks (.dsk, 720 KB and 360 KB), read and written.
- Processor speeds from 3.58 MHz to 10.74 MHz (turbo).
- 720p, 480p and 576p on HDMI, VGA and 15 kHz RGB; the picture can be moved.
- Mega Drive pads or Atari sticks, the Next's keyboard, a PS/2 keyboard and mouse.

Not in this build yet: tapes (.cas), save states, the paddle, the real-time clock, and a blank-disk maker.

## Installing

1. Copy the `machines` and `msx` folders to the root of your Next's SD card.
2. Put your system ROMs in a folder of their own in `\msx\system` (for example `\msx\system\hb-f1xdj`). The readme there says how the files are recognised.
3. Put cartridges and disks anywhere in `\msx`.
4. Start the Next, hold **C** for the cores list, and choose **MSX2+**.

The free C-BIOS is at cbios.sourceforge.net. It starts cartridges; it has no BASIC and no disk drives.

## Using it

**The menu** opens with **F12**, the Next's **Drive** button, or **Start + Z** on a Mega Drive pad. Move with the cursor keys or a pad; Enter (or the fire button) chooses, Esc goes back.

- **Cartridge 1 / 2, Disk A / B**: Enter chooses a file, left takes it out. Changing a cartridge restarts the MSX. Disks can be changed while it runs.
- **Reset the MSX**. The Next's Reset button does the same; held for two seconds it goes back to the Next.
- **Machine**: the system ROMs, processor speed, 50 or 60 Hz, MSX-MUSIC, an SCC or SCC+ in slot 2 when it is empty, a second PSG, each slot's mapper (if a game doesn't start, choose it here), the mouse, the border, pause with the menu.
- **Controls**: Mega Drive pads or Atari sticks, which port is player 1, and which pad button does what (choose a job, then press the button).
- **Keyboard**: keys that work as a joystick, and how the symbol keys are read.
- **Picture** and **Sound**.

**Keyboard.** F1 to F5 are the MSX's; F7 is SELECT, F8 (or End) is STOP, left Alt is GRAPH, right Alt is CODE / KANA, Home, Insert and Delete are themselves. With "Symbol keys: as printed", a symbol key types what is printed on your PC keyboard (UK or US), whichever MSX keyboard the ROMs expect. The Next's own keyboard works too, with Symbol Shift for the symbols.

**Games with battery memory** (for example some ASCII mapper games) need "ASCII 8K + SRAM" or "ASCII 16K + SRAM" chosen for their slot on the Machine page. Their saves are written beside the ROM as a `.sav` file when the menu is opened.

Settings are kept in `\msx\nextmsx.cfg`.

## Credits

- NEXTMSX: Tyke (Retro Port Lab).
- V9958: the ESE-VDP by the ESE Artists' Factory and KdL, with the changes made for MiSTer's MSX core (GPL; not to be sold or used commercially, so this core is a free download only).
- Z80: T80 by Daniel Wallner and others. MSX-MUSIC: IKAOPLL by Sehyeon Kim (Raki). PSG: JT49 by Jose Tejada. 8255: JT8255 by Jose Tejada. Disk controller: from MiSTer's WD1793. Clock chip: from MiSTer's MSX core.
- Control processor: PicoRV32 by Claire Wolf. Files: FatFs by ChaN. HDMI: hdl-util's HDMI by Sameer Puri.
- The picture of the Sony HB-F1 on the cores screen: Tyke.

Licence: GPL v3.
