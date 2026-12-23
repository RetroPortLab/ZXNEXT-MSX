module tb_top(input clk, input reset, input cold,
	input [1:0] speed, input [4:0] rom_on, input f4_inv, input [3:0] k1,k2, input [7:0] m1,m2, input [1:0] bs1,bs2, input force_hz,hz50, input kanji_on,
	input [7:0] kb_col, output [3:0] kb_row, input [5:0] joy1,
	output [5:0] r,g,b, output hs,vs,hblank,vblank,de,dhclk,dlclk, output [15:0] dbg_a, output dbg_m1,
	input disk_style, input [1:0] disk_in, output disk_drive, output [31:0] sd_lba, output sd_rd, sd_wr, input sd_ack, input [31:0] sd_res, input [8:0] sba, input [7:0] sbd, output [7:0] sbq, input sbw,
	output [15:0] audio, output [15:0] opll, output [15:0] scc);
reg [7:0] sram [0:4194303] /*verilator public_flat_rw*/;
wire [21:0] ma; wire [7:0] md; wire mwe; reg [7:0] mq;
wire [15:0] va; wire [7:0] vd; wire [1:0] vwe; reg [15:0] vq;
always @(posedge clk) begin
	mq <= sram[ma]; if (mwe) sram[ma] <= md;
	vq <= {sram[{5'd0,va,1'b1}], sram[{5'd0,va,1'b0}]};
	if (vwe[0]) sram[{5'd0,va,1'b0}] <= vd;
	if (vwe[1]) sram[{5'd0,va,1'b1}] <= vd;
end
wire [9:0] p1,p2; wire signed [14:0] s1,s2; wire signed [15:0] op;
assign audio = {6'd0,p1}; assign opll = op; assign scc = {s1[14],s1};
msx2p m(.clk(clk),.reset(reset),.cold(cold),.pause(1'b0),.ce_3m58(),.cpu_ce(),.speed(speed),.force_hz(force_hz),.hz50(hz50),.rom_on(rom_on),.f4_inv(f4_inv),.kanji_on(kanji_on),.ram_mask(5'd31),
	.c1_kind(k1),.c2_kind(k2),.c1_mask(m1),.c2_mask(m2),.c1_base(bs1),.c2_base(bs2),.opll_on(1'b1),.psg2_on(1'b1),.border(1'b1),.disk_style(disk_style),
	.mem_a(ma),.mem_d(md),.mem_we(mwe),.mem_q(mq),.mem_act(),.vram_a(va),.vram_d(vd),.vram_we(vwe),.vram_q(vq),
	.kb_row(kb_row),.kb_col(kb_col),.joy1(joy1),.joy2(6'h3F),.joy_pin6(),.joy_strobe(),.tape_in(1'b0),.motor_on(),.caps(),.kana(),.key_click(),
	.disk_in(disk_in),.disk_wp(2'b00),.disk_new(2'b00),.disk_drive(disk_drive),.disk_busy(),.sd_lba(sd_lba),.sd_rd(sd_rd),.sd_wr(sd_wr),.sd_ack(sd_ack),.sd_res(sd_res),.sd_buff_addr(sba),.sd_buff_dout(sbd),.sd_buff_din(sbq),.sd_buff_wr(sbw),.ide_present(1'b0),.ide_regs(),.ide_idx(),.ide_rq_rd(),.ide_rq_wr(),.ide_rq_id(),.ide_ack(1'b0),.ide_ok(1'b0),.ide_bq(),.rtc(65'd0),.r(r),.g(g),.b(b),.hs(hs),.vs(vs),.hblank(hblank),.vblank(vblank),.de(de),.dhclk(dhclk),.dlclk(dlclk),
	.interlace(),.field(),.snd_psg1(p1),.snd_psg2(p2),.snd_opll(op),.snd_scc1(s1),.snd_scc2(s2),.dbg_a(dbg_a),.dbg_m1(dbg_m1));
integer fr=0, vw=0, vr=0, nz=0, den=0; reg vsq=0; always @(posedge clk) begin vsq<=vs; if (m.cs_vdp&&m.req&&!m.wr_n&&m.A[0]) begin if(fr>2&&fr<400&&vw<4000) $display("VR %02x f%0d",m.D,fr); vw<=vw+1; end if(|{r,g,b}) nz<=nz+1; if(de) den<=den+1;
 if(vs&&!vsq) begin fr<=fr+1; if(fr%20==0) $display("F%0d vdpw %0d nz %0d de %0d disp %b mode g%b bwin %b pal7 %h", fr,vw,nz,den,m.vdp.REG_R1_DISP_ON,{m.vdp.VDPMODEGRAPHIC7,m.vdp.VDPMODEGRAPHIC4,m.vdp.VDPMODEGRAPHIC1,m.vdp.VDPMODETEXT1},m.vdp.BWINDOW,m.vdp.REG_R7_FRAME_COL); nz<=0; den<=0; end end
integer cyc=0; always @(posedge clk) cyc<=cyc+1;
always @(posedge clk) if (vs&&!vsq&&(fr==100||fr==120)) $display("REGS f%0d G1%b G2%b G3%b G4%b G5%b G6%b G7%b r2 %h r4 %h yjk %b yae %b sp %b",fr,m.vdp.VDPMODEGRAPHIC1,m.vdp.VDPMODEGRAPHIC2,m.vdp.VDPMODEGRAPHIC3,m.vdp.VDPMODEGRAPHIC4,m.vdp.VDPMODEGRAPHIC5,m.vdp.VDPMODEGRAPHIC6,m.vdp.VDPMODEGRAPHIC7,m.vdp.REG_R2_PT_NAM_ADDR,m.vdp.REG_R4_PT_GEN_ADDR,m.vdp.REG_R25_YJK,m.vdp.REG_R25_YAE,m.vdp.REG_R8_SP_OFF);
reg [8*20:1] dn; always @(posedge clk) if (vs&&!vsq&&fr==120) $writememh("vram120.hex",sram,0,131071);
integer io98=0; always @(posedge clk) if (m.iow&&m.A[7:0]==8'h98) io98<=io98+1; always @(posedge clk) if (vs&&!vsq&&fr<140&&fr%10==0) $display("IO98 f%0d %0d",fr,io98);
integer n=0, nw=0, tf=0; initial if (!$value$plusargs("from=%d",tf)) tf=0; initial if (!$value$plusargs("trace=%d",n)) n=0;
reg m1p=0; always @(posedge clk) begin m1p <= dbg_m1; if (n>0 && !reset && fr>=tf) begin
 if (m.iow) begin $display("OUT %02x %02x",m.A[7:0],m.D); n<=n-1; end
 else if (m.mwr && m.ffff) begin $display("SUB %02x pri %d",m.D,m.pri); n<=n-1; end
 else if (m.mwr && m.A>=16'hC000 && nw<60) begin nw<=nw+1; $display("MW %04x %02x we%b s%0d-%0d ma %06x hit%b can%b",m.A,m.D,m.mem_we,m.pri,m.sec,m.mem_a,m.hit,m.can_wr); end
 else if (dbg_m1 && !m1p) begin $display("M1 %04x s%0d-%0d t%0d",dbg_a,m.pri,m.sec,cyc); n<=n-1; end
 else if (m.en_p && m.mreq_n==0 && m.m1_n==0 && m.rfsh_n && m.rd_n==0) $display("  din %02x hit %d q %02x",m.din,m.hit,mq); end end
integer hc=0, hmax=0, hmin=9999, vl=0, dc=0, dmax=0, hsp=0, hspos=0, lc=0, lmax=0; reg hbq=0, hsq=0;
always @(posedge clk) begin hbq<=hblank; hsq<=hs; lc<=lc+1;
 if(!hblank) hc<=hc+1; if(de) dc<=dc+1;
 if(hs&&!hsq) begin lmax<=lc; lc<=0; end
 if(!hblank&&hbq) hspos<=lc;
 if(hblank&&!hbq) begin if(!vblank) begin vl<=vl+1; if(hc>hmax) hmax<=hc; if(hc<hmin) hmin<=hc; if(dc>dmax) dmax<=dc; end hc<=0; dc<=0; end
 if(vs&&!vsq) begin if(fr%10==5) $display("GEO f%0d hbl-low clocks %0d..%0d de %0d lines %0d line %0d clocks, picture starts %0d after hs", fr,hmin,hmax,dmax,vl,lmax,hspos); vl<=0; hmax<=0; hmin<=9999; dmax<=0; end end
endmodule
