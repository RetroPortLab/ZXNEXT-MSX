NEXTMSX: system ROMs.  No ROMs come with the core.

Make a folder here for each machine, with any name (it is the name the
menu shows), and put that machine's ROM files in it.  The core tells
them apart by words in their names:

  bios or main    the main ROM (32 KB)             needed
  sub             the sub ROM (16 KB)              needed for MSX2 / MSX2+
  logo            C-BIOS's logo ROM
  kanji           the Kanji driver of an MSX2+ (32 KB: its logo is in it)
  font            the Kanji font (128 or 256 KB)
  disk            the disk ROM (16 KB): without it there are no drives
  fmbasic, music  MSX-MUSIC (16 KB)

Example, the free C-BIOS (from the C-BIOS project, cbios.sourceforge.net):
  \msx\system\cbios\cbios_main_msx2+.rom
  \msx\system\cbios\cbios_sub.rom
  \msx\system\cbios\cbios_logo_msx2+.rom
  \msx\system\cbios\cbios_music.rom
(C-BIOS starts cartridges; it has no BASIC and no disk drives.)

A real machine's ROMs must be your own.

For a hard disk (.vhd): put Nextor's kernel ROM for the Sunrise IDE
interface here, in this folder itself (a .rom with "nextor" in its name).
Nextor is free: github.com/Konamiman/Nextor, under Releases.
