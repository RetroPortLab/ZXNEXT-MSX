# NEXTMSX: plan and state (23 Dec 2026)

An MSX2+ with turbo for the ZX Spectrum Next KS3. By Tyke (Retro Port Lab). **0.4 was the first version built (23 Dec 2026): Vivado met timing with +0.259 ns, 11,543 LUTs (55%), 25 block RAM tiles. 0.5 adds tapes, a hard disk, the clock, blank disks.** Nothing has been reported from a Next yet; the checks below are simulation.

## Tyke's choices (23 Dec 2026)
- MSX2+ with turbo (also runs MSX1 and MSX2 programs). No turbo R.
- Cartridges (.rom, mapper found automatically), disks (.dsk, two drives, writable), tapes (.cas), his own system ROMs as well as the free C-BIOS.
- No ROMs at all in the release, C-BIOS included (23 Dec): the README says where to get C-BIOS.
- PSG, Konami SCC, MSX-MUSIC, a second SCC or PSG.
- Menu: 50/60 Hz, mouse and paddle, keyboard layouts, save states, plus the standard set.

## Parts
- From MiSTer's MSX core (MiSTer-devel/MSX1_MiSTer 0aac8a5, GPL-3): the V9958 (ESE-VDP, SystemVerilog), IKAOPLL, SCC, RP5C01, jt8255. MiSTer's own slot, mapper and memory system isn't used: it builds any of 256 machines at run time and expects SDRAM and DDR3.
- T80 from NEXTGX4000; the PSGs are JT49 (from NEXTVectrex: 0.3's YM2149s were 1,200 LUTs each, these 350); wd1793 from NEXTOric (0.3: a head position for each drive).
- New: rtl/msx2p.sv (the machine), rtl/msx_cart.sv (the cartridge mappers), rtl/msx_fdc.sv (the disk interface: Sony / Philips and National / Panasonic registers).
- The machine is on 21.477 MHz; ROMs, RAM and video RAM go in the 4 MB SRAM through NEXTOric's sequencer (the map is at the top of msx2p.sv).

## Checked, in simulation only
- C-BIOS 0.34 (MSX2+): logo, start-up text, MSX-MUSIC ROM found in slot 3-1, a plain cartridge started.
- MiSTer's vdptest: the V9958 is recognised; the VR times read 277 / 780 against the model's 281 / 786 (not explained yet). Its sprite collision page matches the model.
- MiSTer's joytest at 3.58, 5.37, 7.16 and 10.74 MHz.

- 0.2, Tyke's own Sony ROMs: the HB-F1 and HB-F1 II start to BASIC 2.0 and the HB-F1XDJ (MSX2+) to BASIC 3.0, with their logos; typing in BASIC works (HB-F1XDJ).

- 0.3, disks: the HB-F1XDJ with its disk ROM starts a 720K disk's AUTOEXEC.BAS, writes a file, reads it back and lists it, and the image is right afterwards (mtools reads it).

- 0.4, the two SCCs as one unit (rtl/scc_dual.sv: a channel at a time, the waves in a block RAM): against MiSTer's scc_wave in a test bench the levels and step counts agree (five channels each, period 9 and 8, frequency writes with wave restart, channels off, the SCC+'s own mode, write protect); in the MSX a 440 Hz PSG tone and an 867 Hz SCC tone come out of a Konami SCC cartridge.
- 0.4, at the pins (next/msxnext_core.sv with the SRAM as a chip whose data comes 10 ns after the address, clk_mem and clk_sys): C-BIOS shows its logo; the HB-F1XDJ reaches Disk BASIC at 10.74 MHz; no SRAM rule broken (address steady under WE, no OE under WE); 3.6 million host port writes and reads in the CPU's gaps while it ran, none wrong.
- 0.4, video_msx.v alone with a V9958-shaped picture: 720p locks (786 lines, one line a frame 30 clocks short in the blanking, the frame 16.6512 ms as the MSX's), 480p (524 lines), 576p and 720p at 50 Hz with 313 lines; the picture with and without the border, wide and 4:3, is where it should be.
- 0.4, the whole core with the real firmware and an SD card (FAT32 image, the card on SPI with its CRCs): the firmware finds the HB-F1XDJ's ROMs by their names, starts it at 10.74 MHz, puts the disk in; the MSX runs the disk's AUTOEXEC.BAS, writes a file and the .dsk on the card has it afterwards.  A 128 KB cartridge is found to be a Konami SCC and plays both tones.  Keys from the Next's keyboard come out as the right characters on the Japanese MSX.

- 0.4 in Vivado 2026.2: timing met (worst slack +0.259 ns; the SRAM's two-clock paths: clk_sys to clk_mem 6.9 ns to spare, back 8.3 ns), 11,543 LUTs, 25 BRAM tiles, DRC clean.
- 0.5, tape (rtl/msx_tape.sv, whole core with the firmware): RUN"CAS:" typed on the Next's keyboard finds and loads an ASCII BASIC program from a .cas at 10.74 MHz and runs it.
- 0.5, hard disk (rtl/msx_ide.sv): Nextor 2.1.2's Sunrise IDE kernel (downloaded for the test only, not kept in the repository) finds the drive, starts from a 20 MB .vhd's FAT16 partition, runs its AUTOEXEC.BAS, writes and reads a file.
- 0.5, the menus: the firmware built for a PC (sim/menu) with an SD card image: every page drawn as text and walked through (file lists, a cartridge, hard disk, tape, rewinding, taking out, the Machine page, a blank disk made and read by mtools).

- 0.6, Arkanoid's paddle from the mouse (msx_vaus in next/msxnext_core.sv, openMSX's ArkanoidPad as the model: dial 55-325, 236 the middle, pin 8 loads, pin 6 shifts, pin 1 the bit, pin 2 the button): in a test bench the nine bits read back the dial at the middle, both ends and after moves.  Not tried with the game.

## Learnt from the real ROMs (0.2)
- An MSX2+'s logo is in its Kanji driver ROM, which must be in the sub ROM's slot, pages 1 and 2 (3-0 here). Without it the machine restarts for ever.
- Port F4 (started before) reads inverted on some machines. The main ROM shows which: IN A,(F4) is followed by CPL (DB F4 2F: inverted, C-BIOS) or not (DB F4 00: the HB-F1XDJ). The firmware must look and set f4_inv.

## Not checked
- On a Next: nothing yet.
- ASCII and Konami (no SCC) mappers with a real game, battery RAM saves, MSX-MUSIC with a game, the Kanji font, 50 Hz games, drive B, 360K disks, changing disks while running, the National disk registers, the mouse, PS/2 keys, the Next's clock (I2C), binary and tokenised tapes, tapes with their own loaders, hard disks over 20 MB and Nextor's own DOS.

## Size (Yosys, before Vivado; Vivado has come out about 10% lower on past cores)
| Part | LUTs |
|---|---|
| The core (msxnext_core: the MSX, control CPU, SD, pads, sound) | 10,400 |
| Video (video_msx: scaler, menu, HDMI) | 2,000 |
| **Total** | **about 12,400 of 20,800 (60%)** |

Of the MSX: T80 1,440, V9958 2,300, MSX-MUSIC 800, the two PSGs 700, both SCCs 260, disk 440, RTC 230.  Block RAM: 24.5 tiles of 50 (the firmware 16).  0.3 measured about 18,000 for the lot: the SCCs and PSGs were 5,000 of that.  There is room for save states.

## Cores-screen picture
sdcard/machines/msx/core.nxi: Tyke's photo of his Sony HB-F1, approved 23 Dec. Credit it to Tyke in the README.

## How it is put together (0.4)
- clocks_msx.v: clk_sys 21.52448 MHz (0.7: 27 x 114 / 143, so an MSX line is exactly two 480p or three 720p lines and no output line is short; to 0.6 it was 27 x 287 / 360, 24 parts in a million out, with one line 30 clocks short every frame: Tyke's monitor showed the menu, then lost HDMI once the MSX ran); clk_mem 86.1 MHz, four times it, from a second PLL so that both are whole dividers of one VCO.
- msxnext_core.sv: NEXTGX4000's shell.  The SRAM sequencer is NEXTOric's: slot A the VDP's memory, slot B the CPU's, both with a block RAM's timing; the control CPU's host port takes slot B in clocks where the CPU has no access.
- The keyboard is the firmware's (fw/msxkeys.c): the PC's and the Next's keys to the MSX's matrix, the symbol keys by the character printed on them (UK or US PC keyboard, international or Japanese MSX).
- video_msx.v: NEXTGX4000's, 583 high-resolution pixels a line into a 4 x 1024 line buffer; no frame buffer (the SRAM is all the MSX's).
- Firmware: system ROM sets are folders in /msx/system, files told apart by their names; cartridges' mappers guessed as openMSX does; disks a sector at a time for wd1793.

## 0.5's additions
- Items from the firmware to the core go through host register 0x20 (ten bits and a strobe): tape bytes and pilots, the time's bytes, the tape's control.
- Tape: the firmware reads the .cas and queues items; msx_tape.sv plays them on the CPU's clock (so a faster processor loads faster, and pause holds the tape) while the motor is on; if the queue runs dry the CPU is held, so nothing is lost.
- Hard disk: msx_ide.sv is a Sunrise IDE interface in slot 2 (cart 2's mapper 10), its ROM (the user's Nextor kernel, from /msx/system) in cartridge 2's place; the firmware serves sectors of the .vhd (disk drives 2 and 3 of host_soc's block interface).  FatFs's fast seek is on for it.
- The clock: fw/rtc.c reads the Next's DS1307 (I2C pins V10, V11, as NEXTMacPlus) and the MSX's RP5C01 takes the time at a cold start.
- The firmware is 72 KB (18 block RAMs).  sim/menu builds it for a PC to try the menus.

## Next steps
1. Tyke tries 0.4 / 0.5 on the Next.
2. A tape counter; tokenised and binary tape tests with real files; the standard MSX paddles (PDL), if wanted.
3. Save states, last: the V9958, IKAOPLL and T80 all need their insides read and written.

## To settle with Tyke
- The ESE-VDP's licence forbids selling it or using it in a commercial product without permission. A free download is fine; the core shouldn't be sold or kept for paying supporters.
- His system ROMs are in local_sd/msx/system (never in git or a release): HB-F1, HB-F1 II, HB-F1XDJ (all it needs, disk ROM too).
