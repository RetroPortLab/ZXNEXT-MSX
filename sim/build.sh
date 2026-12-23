#!/bin/bash
# The machine in Verilator (needs verilator and ghdl).  Then, for example:
#   ./obj/Vtb_top out/a 361 60 main=cbios_main_msx2+.rom logo=cbios_logo_msx2+.rom sub=cbios_sub.rom music=cbios_music.rom c1=game.rom k1=5 speed=0
# frames, a picture every so many; k1/k2 the cartridge's kind (rtl/msx_cart.sv), @frame:row.bit+hold presses a key.  C-BIOS: cbios.github.io
cd "$(dirname "$0")"; R=../rtl; T=$R/T80; mkdir -p out
ghdl synth --std=08 -fsynopsys --out=verilog $T/T80_Pack.vhd $T/T80_ALU.vhd $T/T80_MCode.vhd $T/T80_Reg.vhd $T/T80.vhd $T/T80pa.vhd -e T80pa > t80_v.v 2> t80.err
sed -i 's/\bdo\b/do_x/g; s/u0_\\reg /u0_regx/g; s/\\reg /regx /g' t80_v.v
# (GHDL gives the ALU's output wire the name of a signal: rename the second of the two, and its uses)
python3 - <<'P'
l=open('t80_v.v').read().split('\n'); d=[i for i,x in enumerate(l) if x.strip()=='wire [7:0] alu_q;']
if len(d)==2:
    l[d[1]]=l[d[1]].replace('alu_q','alu_qi')
    for i,x in enumerate(l):
        if x.strip().startswith('.q(alu_q)'): l[i]=x.replace('alu_q','alu_qi')
        if 'assign alu_n' in x and '= alu_q;' in x: l[i]=x.replace('= alu_q;','= alu_qi;')
open('t80_v.v','w').write('\n'.join(l))
P
sed 's/wire \[7:0\] volTable\[64\]/localparam logic [7:0] volTable [0:63]/' $R/YM2149.sv > ym_sim.sv
verilator --cc --exe --build -O3 --x-assign fast --x-initial fast -CFLAGS "-O3 -march=native" -Wno-fatal -Wno-lint -Wno-style -Wno-MULTIDRIVEN --top-module tb_top -Mdir obj tb_top.sv $R/msx2p.sv $R/msx_cart.sv $R/msx_fdc.sv $R/wd1793.sv $R/vdp/vdp_package.sv $(ls $R/vdp/*.sv | grep -v package) $R/scc_dual.sv $R/rtc.sv $R/jt8255.v $(ls $R/jt49/*.v) t80_v.v $(find $R/opll -name "*.v" | grep -v _tb) tb.cpp
