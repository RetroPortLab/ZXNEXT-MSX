# NEXTMSX simulations (Verilator)

- `build.sh`, `tb_top.sv`, `tb.cpp`: the MSX alone (rtl/msx2p.sv) with memory as block RAM; ROMs, a cartridge and disks from files, keys by frame.
- `scc/`: rtl/scc_dual.sv against MiSTer's scc_wave.sv (not kept in rtl: fetch it from MiSTer-devel/MSX1_MiSTer to run this).
- `pins/`: next/msxnext_core.sv at its pins, the SRAM as a chip, the control CPU replaced by a stand-in that loads the ROMs through the host port.
- `video/`: next/video_msx.v alone, with a V9958-shaped picture; measures the output's frame.
- `system/`: the whole core with the real firmware (fw/build/fw_?.hex in the folder it runs in) and an SD card image on SPI; `-DSIM_FAST` makes the firmware's milliseconds a hundred times shorter.

The T80 is VHDL: `ghdl --synth --out=verilog` makes `t80_v.v` from rtl/T80 for these.  ROMs, disks and card images are not kept here.
