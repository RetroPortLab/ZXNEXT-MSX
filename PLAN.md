# NEXTMSX: plan and state (23 Dec 2026)

An MSX2+ with turbo for the ZX Spectrum Next KS3. By Tyke (Retro Port Lab). **0.3 is in progress: the machine runs in simulation; it isn't joined to the Next yet, so there is nothing to build.**

## Tyke's choices (23 Dec 2026)
- MSX2+ with turbo (also runs MSX1 and MSX2 programs). No turbo R.
- Cartridges (.rom, mapper found automatically), disks (.dsk, two drives, writable), tapes (.cas), his own system ROMs as well as the free C-BIOS.
- No ROMs at all in the release, C-BIOS included (23 Dec): the README says where to get C-BIOS.
- PSG, Konami SCC, MSX-MUSIC, a second SCC or PSG.
- Menu: 50/60 Hz, mouse and paddle, keyboard layouts, save states, plus the standard set.

## Parts
- From MiSTer's MSX core (MiSTer-devel/MSX1_MiSTer 0aac8a5, GPL-3): the V9958 (ESE-VDP, SystemVerilog), IKAOPLL, SCC, RP5C01, jt8255. MiSTer's own slot, mapper and memory system isn't used: it builds any of 256 machines at run time and expects SDRAM and DDR3.
- T80 and YM2149 from NEXTGX4000; wd1793 from NEXTOric (0.3: a head position for each drive).
- New: rtl/msx2p.sv (the machine), rtl/msx_cart.sv (the cartridge mappers), rtl/msx_fdc.sv (the disk interface: Sony / Philips and National / Panasonic registers).
- The machine is on 21.477 MHz; ROMs, RAM and video RAM go in the 4 MB SRAM through NEXTOric's sequencer (the map is at the top of msx2p.sv).

## Checked, in simulation only
- C-BIOS 0.34 (MSX2+): logo, start-up text, MSX-MUSIC ROM found in slot 3-1, a plain cartridge started.
- MiSTer's vdptest: the V9958 is recognised; the VR times read 277 / 780 against the model's 281 / 786 (not explained yet). Its sprite collision page matches the model.
- MiSTer's joytest at 3.58, 5.37, 7.16 and 10.74 MHz.

- 0.2, Tyke's own Sony ROMs: the HB-F1 and HB-F1 II start to BASIC 2.0 and the HB-F1XDJ (MSX2+) to BASIC 3.0, with their logos; typing in BASIC works (HB-F1XDJ).

- 0.3, disks: the HB-F1XDJ with its disk ROM starts a 720K disk's AUTOEXEC.BAS, writes a file, reads it back and lists it, and the image is right afterwards (mtools reads it).

## Learnt from the real ROMs (0.2)
- An MSX2+'s logo is in its Kanji driver ROM, which must be in the sub ROM's slot, pages 1 and 2 (3-0 here). Without it the machine restarts for ever.
- Port F4 (started before) reads inverted on some machines. The main ROM shows which: IN A,(F4) is followed by CPL (DB F4 2F: inverted, C-BIOS) or not (DB F4 00: the HB-F1XDJ). The firmware must look and set f4_inv.

## Not checked
- Mapped cartridges, SCC, MSX-MUSIC and PSG sound, SRAM saves, Kanji ROM, 50 Hz, drive B, 360K disks, changing disks, the National registers, disks at turbo speeds, any commercial game.

## Size (Yosys, before Vivado; Vivado has come out about 10% lower on past cores)
| Part | LUTs |
|---|---|
| T80 | 1,770 (Vivado, in NEXTGX4000) |
| V9958 | 2,300-2,700 |
| MSX-MUSIC | 1,000 |
| SCC, each | 1,150-1,700 |
| 2 PSGs | 500 (Vivado, in NEXTGX4000: 244 each) |
| RTC, PPI, slots, mappers | 1,000 |
| **The machine, with two SCCs** | **about 11,000** |
| Shell (HDMI, menu CPU, SD, pads; NEXTGX4000's) | 5,800 |
| Disk, tape, keyboard, mouse | 1,100 |
| **Total** | **about 18,000 of 20,800 (86%)** |

One SCC rewritten to do both chips' ten channels in turn should save about 2,500, for about 15,500 (75%). Do that first: it makes the room for save states. Block RAM: the machine needs 4.5 tiles, the shell about 18, of 50.

## Cores-screen picture
sdcard/machines/msx/core.nxi: Tyke's photo of his Sony HB-F1, approved 23 Dec. Credit it to Tyke in the README.

## Next steps
1. The two SCCs as one shared, time-sliced unit.
2. The Next's shell from NEXTGX4000 / NEXTVectrex: clocks (21.477 and 85.9 MHz in phase, 27 and 74.25 MHz), the SRAM sequencer, video (512 pixels wide, 424 lines interlaced, borders, 720p and 480p, 15 kHz RGB, picture position), sound mixer, keyboard matrix, pads.
3. Firmware: menu, file list, ROM loading, the mapper guess (by the bank-switch addresses the ROM writes to, plus a list of exceptions), settings.
4. Disks: the machine's side is done; the firmware's (sectors from and to the .dsk) is left. Then tapes.
5. Mouse, paddle, keyboard layouts, 50/60 Hz.
6. Save states, last: the V9958, IKAOPLL and T80 all need their insides read and written.

## To settle with Tyke
- The ESE-VDP's licence forbids selling it or using it in a commercial product without permission. A free download is fine; the core shouldn't be sold or kept for paying supporters.
- His system ROMs are in local_sd/msx/system (never in git or a release): HB-F1, HB-F1 II, HB-F1XDJ (all it needs, disk ROM too).
