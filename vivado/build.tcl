# NEXTMSX Vivado build (non-project mode)
#
#   Vivado Tcl Shell:   cd C:/RetroPortLab/NextCores/NEXTMSX/nextmsx/vivado
#                       source build.tcl
#   Command Prompt:     vivado -mode batch -source build.tcl
#
# Output: build/nextmsx.bit.  The menu firmware comes ready-built
# (fw/hex/fw_?.hex); a newer fw/build/fw_?.hex from your own build is used
# instead.
#
# The version: VERSION (one line, e.g. 0.1) is the only place it is kept.
# From it: the .bit's UserID (corever 1.1: 0.1 -> 0x00010000, decimal digit
# pairs), core.cfg's name, and the firmware's VERSION (fw/version.h, made by
# the firmware build; the hex files are checked here).  (0.8) The Tcl for it
# is the Next cores' shared one, NextCores/tools_misc/corever, or this
# repository's copy, tools/make_version.tcl.

set start_dir [pwd]
catch {close_design -quiet}
catch {close_project -quiet}
set part xc7a35tcsg324-2
set root [file normalize [file dirname [info script]]/..]
set out  [file normalize [file dirname [info script]]/build]
set name nextmsx
puts "NEXTMSX: MSX2+ build"
file mkdir $out

# ---- the version (and no lower than release/last_version.txt)
set mvtcl [file normalize $root/../../tools_misc/corever/make_version.tcl]
if {![file exists $mvtcl]} { set mvtcl $root/tools/make_version.tcl }
source $mvtcl
set ver [nextcore_version $root]
set cfgfile $root/sdcard/machines/msx/core.cfg
set fh [open $cfgfile r]; fconfigure $fh -translation binary; set cfgtxt [read $fh]; close $fh
regsub -line {^name=[^\r\n]*} $cfgtxt "name=MSX2+ $ver" newtxt
if {$newtxt ne $cfgtxt} {
	set fh [open $cfgfile w]; fconfigure $fh -translation binary; puts -nonewline $fh $newtxt; close $fh
}

# ---- sources: the MSX (rtl/) and the shell (next/)
set rtl $root/rtl
read_vhdl [list $rtl/T80/T80_Pack.vhd $rtl/T80/T80_ALU.vhd $rtl/T80/T80_MCode.vhd $rtl/T80/T80_Reg.vhd $rtl/T80/T80.vhd $rtl/T80/T80pa.vhd]
read_verilog -sv [concat [list $rtl/vdp/vdp_package.sv] [lsearch -all -inline -not [lsort [glob $rtl/vdp/*.sv]] *vdp_package.sv]]
read_verilog [concat [list $rtl/opll/src/IKAOPLL.v] [lsort [glob $rtl/opll/src/IKAOPLL_modules/*.v]]]
read_verilog [list $rtl/jt49/jt49.v $rtl/jt49/jt49_cen.v $rtl/jt49/jt49_div.v $rtl/jt49/jt49_eg.v $rtl/jt49/jt49_exp.v $rtl/jt49/jt49_noise.v $rtl/jt8255.v]
read_verilog -sv [list $rtl/rtc.sv $rtl/scc_dual.sv $rtl/wd1793.sv $rtl/msx_fdc.sv $rtl/msx_tape.sv $rtl/msx_ide.sv $rtl/msx_cart.sv $rtl/msx2p.sv]
read_verilog -sv [list $root/next/msxnext_core.sv]
read_verilog [list \
	$root/next/msxnext_top.v \
	$root/next/clocks_msx.v \
	$root/next/video_msx.v \
	$root/next/next_io.v \
	$root/next/host_soc.v \
	$root/next/picorv32.v \
	$root/next/osd.v ]
read_verilog -sv [glob $root/next/hdmi/*.sv]
# the firmware: 18 block RAMs of 1K words, fw_a.hex ... (the newer of a
# local fw/build and the committed fw/hex copy)
set fwdir $root/fw/hex
if {[file exists $root/fw/build/fw_a.hex] && [file mtime $root/fw/build/fw_a.hex] > [file mtime $fwdir/fw_a.hex]} {
	set fwdir $root/fw/build
}
puts "firmware: $fwdir/fw_*.hex"
nextcore_check_fw [glob $fwdir/fw_?.hex] "NEXTMSX $ver"
set mems [list]
foreach f [glob $fwdir/fw_?.hex] { file copy -force $f $out/; lappend mems $out/[file tail $f] }
read_mem $mems

read_xdc $root/vivado/nextmsx_ks3.xdc

cd $out

# ---- synthesis
synth_design -top msxnext_top -part $part -flatten_hierarchy rebuilt -directive Default -include_dirs [list $rtl]
write_checkpoint -force $out/post_synth.dcp
report_utilization -file $out/utilization_synth.rpt
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_synth_hier.rpt

# ---- implementation
opt_design
place_design
phys_opt_design
route_design
write_checkpoint -force $out/post_route.dcp
report_utilization    -file $out/utilization.rpt
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_hier.rpt
report_timing_summary -file $out/timing.rpt -max_paths 20
report_drc            -file $out/drc.rpt

set wns [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -setup]]
puts "NEXTMSX: worst setup slack $wns ns"
if {$wns < 0} { puts "WARNING: timing not met, see build/timing.rpt" }

# ---- bitstream (the version in the UserID: corever 1.1)
set_property BITSTREAM.GENERAL.COMPRESS TRUE [current_design]
nextcore_set_userid $ver $out
write_bitstream -force $out/$name.bit
puts "NEXTMSX: wrote $out/$name.bit (version $ver)"
close_design -quiet

cd $start_dir
