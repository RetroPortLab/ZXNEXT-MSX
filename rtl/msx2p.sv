// NEXTMSX: the MSX2+.  T80, MiSTer's V9958 (ESE-VDP), PSGs, MSX-MUSIC, SCCs,
// RP5C01, memory mapper, two cartridge slots and a disk interface, all on one
// 21.48 MHz clock.  ROMs, RAM and video RAM are in the board's SRAM behind
// two ports that answer like block RAM (the address in one clock, the data in
// the next): NEXTOric's sequencer.
//
// SRAM, in bytes:
//   000000 video RAM 128K   020000 main ROM 32K    028000 logo 16K  02C000 MSX-MUSIC 16K
//   030000 sub ROM 16K, 034000 Kanji driver 32K    03C000 disk ROM 16K
//   040000 Kanji ROM 256K   080000 RAM 512K        100000 cartridge 1, 2 MB   300000 cartridge 2, 1 MB
//   (its last 16K: 3FC000 cartridge 1's SRAM 8K, 3FE000 cartridge 2's)
//
// Slots: 0 main ROM and logo; 1, 2 the cartridges; 3-0 sub ROM and
// Kanji driver (an MSX2+'s logo is in it), 3-1 MSX-MUSIC, 3-2 RAM, 3-3 disk.
module msx2p
(
	input             clk,            // 21.477 MHz
	input             reset,
	input             cold,           // power on: the F4 flag says so
	input             pause,
	output reg        ce_3m58,
	output            cpu_ce,         // a CPU clock (for the tape)

	// options
	input       [1:0] speed,          // 0 3.58, 1 5.37, 2 7.16, 3 10.74 MHz
	input             force_hz,       // use hz50 whatever the program asks for
	input             hz50,
	input       [4:0] rom_on,         // {Kanji driver, disk, MSX-MUSIC, sub, logo} ROM is loaded
	input             f4_inv,         // port F4 reads inverted: as the main ROM expects (IN A,(F4) / CPL there, or / NOP)
	input             kanji_on,
	input       [4:0] ram_mask,       // the mapper's last 16 KB segment
	input       [3:0] c1_kind, c2_kind,
	input       [7:0] c1_mask, c2_mask,
	input       [1:0] c1_base, c2_base,
	input             opll_on, psg2_on, border,
	input             disk_style,     // the disk registers: 0 at 7FB8 (National), 1 at 7FF8 (Philips, Sony)

	// the CPU's memory port (bytes) and the VDP's (16 bits: both banks at once)
	output reg [21:0] mem_a,
	output      [7:0] mem_d,
	output            mem_we,
	input       [7:0] mem_q,
	output            mem_act,        // the CPU has an access open (memory or I/O)
	output     [15:0] vram_a,
	output      [7:0] vram_d,
	output      [1:0] vram_we,
	input      [15:0] vram_q,

	// keyboard rows, joysticks {b, a, right, left, down, up} (1 pressed), tape, lamps
	output      [3:0] kb_row,
	input       [7:0] kb_col,         // 0 pressed
	input       [5:0] joy1, joy2,     // as the port's pins read (0 pressed)
	output      [1:0] joy_strobe,     // pin 8 of each port
	output      [1:0] joy_pin6,       // pin 6 of each port, as an output
	input             tape_in,
	output            motor_on, caps, kana,
	output            key_click,

	// disks: the firmware brings and takes the sectors (msx_fdc.sv)
	input       [1:0] disk_in, disk_wp, disk_new,
	output            disk_drive, disk_busy,
	output     [31:0] sd_lba,
	output            sd_rd, sd_wr,
	input             sd_ack,
	input      [31:0] sd_res,
	input       [8:0] sd_buff_addr,
	input       [7:0] sd_buff_dout,
	output      [7:0] sd_buff_din,
	input             sd_buff_wr,

	// the hard disk (msx_ide.sv: slot 2, when c2_kind is 10), its sectors through the firmware too
	input             ide_present,
	output     [28:0] ide_regs,
	output      [7:0] ide_idx,
	output            ide_rq_rd, ide_rq_wr, ide_rq_id,
	input             ide_ack, ide_ok,
	output      [7:0] ide_bq,

	// RTC
	input      [64:0] rtc,

	// picture
	output      [5:0] r, g, b,
	output            hs, vs, hblank, vblank, de, dhclk, dlclk, interlace, field,

	// sound
	output      [9:0] snd_psg1, snd_psg2,
	output signed [15:0] snd_opll,
	output signed [14:0] snd_scc1, snd_scc2,

	output     [15:0] dbg_a,
	output            dbg_m1
);

// ---------------------------------------------------------------- clocks
reg [2:0] c6 = 0;
reg [1:0] c4 = 0;
always @(posedge clk) begin
	c6 <= c6 == 3'd5 ? 3'd0 : c6 + 1'd1;
	c4 <= c4 + 1'd1;
	ce_3m58 <= c6 == 3'd4;
end
// the CPU's: a rising edge as the speed says, the falling one the clock after
// (its bus then settles a clock sooner: MiSTer's phases)
reg  en_n = 0;
reg  sel_p;
always @* case (speed)
	2'd1: sel_p = &c4;
	2'd2: sel_p = c6 == 3'd2 || c6 == 3'd5;
	2'd3: sel_p = c4[0];
	default: sel_p = c6 == 3'd5;
endcase
wire en_p = sel_p & ~en_n & ~pause;
always @(posedge clk) en_n <= en_p;
assign cpu_ce = en_p;

// ---------------------------------------------------------------- the CPU
wire [15:0] A;
wire  [7:0] D;
wire        m1_n, mreq_n, iorq_n, rd_n, wr_n, rfsh_n, vdp_int_n;
reg   [7:0] din;
reg         m1_q = 0, m1_wait = 0;
reg   [6:0] opll_busy = 0;
always @(posedge clk) if (en_n) begin             // one wait state in every M1, as every MSX has
	m1_q    <= ~m1_n;
	m1_wait <= ~m1_n & ~m1_q;
end
T80pa cpu (
	.RESET_n(~reset), .CLK(clk), .CEN_p(en_p), .CEN_n(en_n), .WAIT_n(~m1_wait), .INT_n(vdp_int_n), .NMI_n(1'b1), .BUSRQ_n(1'b1),
	.M1_n(m1_n), .MREQ_n(mreq_n), .IORQ_n(iorq_n), .RD_n(rd_n), .WR_n(wr_n), .RFSH_n(rfsh_n), .HALT_n(), .BUSAK_n(),
	.OUT0(1'b0), .A(A), .DI(din), .DO(D), .R800_mode(1'b0), .REG(), .DIRSet(1'b0), .DIR(212'd0));
assign dbg_a = A; assign dbg_m1 = ~m1_n & ~mreq_n;

wire io   = ~iorq_n & m1_n & mreq_n;       // (T80's first fetch after a reset has IORQ low too)
wire mem  = ~mreq_n & rfsh_n;
wire act  = (io | mem) & ~(rd_n & wr_n);
reg  act_q = 0;
always @(posedge clk) act_q <= act;
wire req  = act & ~act_q;                         // one clock, at an access's start
wire mwr  = req & mem & ~wr_n;
assign mem_act = act;
wire iow  = req & io & ~wr_n;
wire ior  = req & io & ~rd_n;

// ---------------------------------------------------------------- slots
wire [7:0] ppi_a, ppi_c;
reg  [7:0] sub3 = 0;                              // only slot 3 is expanded (C-BIOS can't run from an expanded slot 0)
wire [1:0] pri = A[15:14] == 0 ? ppi_a[1:0] : A[15:14] == 1 ? ppi_a[3:2] : A[15:14] == 2 ? ppi_a[5:4] : ppi_a[7:6];
wire [7:0] subr = sub3;
wire [1:0] sec = A[15:14] == 0 ? subr[1:0] : A[15:14] == 1 ? subr[3:2] : A[15:14] == 2 ? subr[5:4] : subr[7:6];
wire ffff = &A && pri == 2'd3;
always @(posedge clk)
	if (reset) sub3 <= 0;
	else if (mwr && ffff) sub3 <= D;

wire s00 = pri == 0;
wire s1  = pri == 1, s2 = pri == 2;
wire s30 = pri == 3 && sec == 0, s31 = pri == 3 && sec == 1, s32 = pri == 3 && sec == 2, s33 = pri == 3 && sec == 3;

// the memory mapper
reg [4:0] seg [0:3];
always @(posedge clk)
	if (reset) begin seg[0] <= 5'd3; seg[1] <= 5'd2; seg[2] <= 5'd1; seg[3] <= 5'd0; end
	else if (iow && A[7:2] == 6'b111111) seg[A[1:0]] <= D[4:0];
wire [4:0] cseg = seg[A[15:14]] & ram_mask;

// the cartridges
wire [20:0] c1_a, c2_a;
wire c1_hit, c2_hit, c1_ram, c2_ram, c1_sram, c2_sram, c1_scc, c2_scc, c1_plus, c2_plus;
msx_cart cart1 (.clk(clk), .reset(reset), .kind(c1_kind), .mask(c1_mask), .base(c1_base), .sel(s1 & mem), .a(A), .d(D), .wr(mwr),
	.addr(c1_a), .hit(c1_hit), .ram_we_ok(c1_ram), .sram(c1_sram), .scc(c1_scc), .scc_plus(c1_plus),
	.ss_we(1'b0), .ss_din(32'd0), .ss_q(), .ss_q2());
msx_cart cart2 (.clk(clk), .reset(reset), .kind(c2_kind), .mask(c2_mask), .base(c2_base), .sel(s2 & mem), .a(A), .d(D), .wr(mwr),
	.addr(c2_a), .hit(c2_hit), .ram_we_ok(c2_ram), .sram(c2_sram), .scc(c2_scc), .scc_plus(c2_plus),
	.ss_we(1'b0), .ss_din(32'd0), .ss_q(), .ss_q2());

// the disk interface's registers, in the ROM's page
wire fdc_r = disk_style ? A[13:3] == 11'h7FF : A[13:3] == 11'h7F7;
wire fdc_sel = s33 & mem & rom_on[3] & (A[15] ^ A[14]) & fdc_r;
wire [7:0] fdc_q;
msx_fdc fdc (.clk(clk), .reset(reset), .style(disk_style), .sel(fdc_sel), .rd(~rd_n), .wr(~wr_n), .req(req), .a(A[2:0]), .d(D), .q(fdc_q),
	.disk_in(disk_in), .disk_wp(disk_wp), .disk_new(disk_new), .drive(disk_drive), .busy(disk_busy),
	.sd_lba(sd_lba), .sd_rd(sd_rd), .sd_wr(sd_wr), .sd_ack(sd_ack), .sd_res(sd_res),
	.sd_buff_addr(sd_buff_addr), .sd_buff_dout(sd_buff_dout), .sd_buff_din(sd_buff_din), .sd_buff_wr(sd_buff_wr));

// the hard disk interface, in slot 2
wire [18:0] ide_a;
wire        ide_hit, ide_reg;
wire  [7:0] ide_q;
wire        ide_on = c2_kind == 4'd10;
msx_ide ide (.clk(clk), .reset(reset), .on(ide_on), .present(ide_present), .sel(s2 & mem), .a(A), .d(D), .req(req), .rd(~rd_n), .wr(~wr_n),
	.bank_mask(c2_mask[5:1]), .rom_a(ide_a), .rom_hit(ide_hit), .reg_sel(ide_reg), .q(ide_q),
	.regs(ide_regs), .idx(ide_idx), .rq_rd(ide_rq_rd), .rq_wr(ide_rq_wr), .rq_id(ide_rq_id), .ack(ide_ack), .ok(ide_ok),
	.b_addr(sd_buff_addr), .b_d(sd_buff_dout), .b_wr(sd_buff_wr), .b_q(ide_bq));

reg hit, can_wr;
reg kanji_rd;
always @* begin
	mem_a = {3'b001, 1'b0, 3'd0, A[14:0]}; hit = 0; can_wr = 0;
	if (kanji_rd)               begin mem_a = {4'b0001, kanji_a}; end
	else if (s00) begin
		if (!A[15])             begin mem_a = 22'h020000 | {7'd0, A[14:0]}; hit = 1; end
		else if (!A[14])        begin mem_a = 22'h028000 | {8'd0, A[13:0]}; hit = rom_on[0]; end
	end
	else if (s1)                begin mem_a = c1_sram ? 22'h3FC000 | {9'd0, A[12:0]} : 22'h100000 + {1'b0, c1_a}; hit = c1_hit | c1_sram; can_wr = c1_sram | (c1_hit & c1_ram); end
	else if (s2 && ide_on)      begin mem_a = {3'b110, ide_a}; hit = ide_hit; end
	else if (s2)                begin mem_a = c2_sram ? 22'h3FE000 | {9'd0, A[12:0]} : {2'b11, c2_a[19:0]}; hit = c2_hit | c2_sram; can_wr = c2_sram | (c2_hit & c2_ram); end
	else if (s30)               begin mem_a = 22'h030000 | {6'd0, A[15:0]}; hit = A[15:14] == 0 ? rom_on[1] : A[15:14] != 2'd3 && rom_on[4]; end
	else if (s31)               begin mem_a = 22'h02C000 | {8'd0, A[13:0]}; hit = rom_on[2] & A[15:14] == 2'd1; end
	else if (s32)               begin mem_a = {3'b001, cseg, A[13:0]}; hit = 1; can_wr = 1; end
	else if (s33)               begin mem_a = 22'h03C000 | {8'd0, A[13:0]}; hit = rom_on[3] & (A[15:14] == 2'd1); end
end
assign mem_d  = D;
assign mem_we = mwr & hit & can_wr & ~ffff;

// ---------------------------------------------------------------- chips
wire cs_vdp  = io && A[7:2] == 6'b100110;         // 98-9B
wire cs_psg  = io && A[7:2] == 6'b101000;         // A0-A3
wire cs_ppi  = io && A[7:2] == 6'b101010;         // A8-AB
wire cs_rtc  = io && A[7:1] == 7'b1011010;        // B4-B5
wire cs_kan  = io && A[7:2] == 6'b110110;         // D8-DB
wire cs_map  = io && A[7:2] == 6'b111111;         // FC-FF
wire cs_f4   = io && A[7:0] == 8'hF4;
wire cs_opl  = io && A[7:1] == 7'b0111110;        // 7C-7D
wire cs_psg2 = io && A[7:2] == 6'b000100;         // 10-13: the second PSG

// the VDP
wire [7:0] vdp_q;
wire [16:0] va;
wire        vwe_n, hs_n, vs_n;
VDP vdp (
	.CLK21M(clk), .RESET(reset), .REQ(cs_vdp & req), .ACK(), .WRT(~wr_n), .ADR(A), .DBI(vdp_q), .DBO(D), .INT_N(vdp_int_n),
	.PRAMOE_N(), .PRAMWE_N(vwe_n), .PRAMADR(va), .PRAMDBI(vram_q), .PRAMDBO(vram_d),
	.VDPSPEEDMODE(1'b0), .CENTERYJK_R25_N(1'b0),
	.PVIDEOR(r), .PVIDEOG(g), .PVIDEOB(b), .PVIDEODE(de), .PVIDEOHS_N(hs_n), .PVIDEOVS_N(vs_n), .PVIDEOCS_N(),
	.PVIDEODHCLK(dhclk), .PVIDEODLCLK(dlclk), .HBLANK(hblank), .VBLANK(vblank), .PVIDEOIL(interlace), .PVIDEOF1(field),
	.NTSC_PAL_TYPE(~force_hz), .FORCED_V_MODE(hz50), .BORDER(border), .VDP_ID(5'b00010), .OFFSET_Y(7'd0), .VR_MODE());
assign hs = ~hs_n; assign vs = ~vs_n;
assign vram_a  = va[15:0];
assign vram_we = {va[16], ~va[16]} & {2{~vwe_n & dlclk}};

// PPI: slots, keyboard, motor, lamp, click
wire [7:0] ppi_q;
jt8255 ppi (
	.rst(reset), .clk(clk), .addr(A[1:0]), .din(D), .dout(ppi_q), .rdn(rd_n), .wrn(wr_n), .csn(~cs_ppi),
	.porta_din(8'h00), .portb_din(kb_col), .portc_din(8'h00), .porta_dout(ppi_a), .portb_dout(), .portc_dout(ppi_c),
	.porta_reset_default(8'h00), .control_reset_default(7'h1b));
assign kb_row    = ppi_c[3:0];
assign motor_on  = ~ppi_c[4];
assign caps      = ~ppi_c[6];
assign key_click = ppi_c[7];

// PSG, with the joystick ports
wire [7:0] psg_q, psg2_q, psg_ob;
wire [7:0] psg_oa;
wire [5:0] jp = psg_ob[6] ? joy2 & {psg_ob[3:2], 4'hF} : joy1 & {psg_ob[1:0], 4'hF};
psg_ay psg1 (.clk(clk), .ce(ce_3m58), .reset(reset), .wr_a(cs_psg & req & ~wr_n & A[1:0] == 0), .wr_d(cs_psg & req & ~wr_n & A[1:0] == 1),
	.d(D), .q(psg_q), .snd(snd_psg1), .ia({tape_in, 1'b0, jp}), .ob(psg_ob));
psg_ay psg2 (.clk(clk), .ce(ce_3m58), .reset(reset | ~psg2_on), .wr_a(cs_psg2 & req & ~wr_n & A[1:0] == 0), .wr_d(cs_psg2 & req & ~wr_n & A[1:0] == 1),
	.d(D), .q(psg2_q), .snd(snd_psg2), .ia(8'hFF), .ob());
assign joy_strobe = psg_ob[5:4];
assign joy_pin6   = {psg_ob[2], psg_ob[0]};
assign kana       = ~psg_ob[7];

// clock and its battery memory
wire [7:0] rtc_q;
reg [21:0] tenth = 0;
reg        ce_10hz = 0;
always @(posedge clk) begin
	ce_10hz <= tenth == 0;
	tenth <= tenth == 0 ? 22'd2147726 : tenth - 1'd1;
end
rtc rtc_i (.clk21m(clk), .reset(reset), .setup(cold), .rt(rtc), .clkena(ce_10hz), .req(cs_rtc & req), .ack(), .wrt(~wr_n), .adr(A),
	.dbi(rtc_q), .dbo(D), .mem_init(1'b0), .nv_addr(6'd0), .nv_we(1'b0), .nv_din(8'd0), .nv_q(), .mem_wr());

// Kanji ROM: two levels of 128 KB, an address of 12 bits and a 32 byte count
reg [16:0] ka1 = 0, ka2 = 0;
reg        kan_q = 0, kan_hi = 0;
wire [17:0] kanji_a = A[1] ? {1'b1, ka2} : {1'b0, ka1};
always @* kanji_rd = cs_kan & ~rd_n;
always @(posedge clk) begin
	kan_q <= cs_kan & ~rd_n & A[0];
	if (reset) begin ka1 <= 0; ka2 <= 0; end
	else if (iow && cs_kan) case (A[1:0])
		0: begin ka1[10:5]  <= D[5:0]; ka1[4:0] <= 0; end
		1: begin ka1[16:11] <= D[5:0]; ka1[4:0] <= 0; end
		2: begin ka2[10:5]  <= D[5:0]; ka2[4:0] <= 0; end
		3: begin ka2[16:11] <= D[5:0]; ka2[4:0] <= 0; end
	endcase
	else if (kan_q && !(cs_kan & ~rd_n)) begin    // the read is over: the next byte
		if (kan_hi) ka2[4:0] <= ka2[4:0] + 1'd1; else ka1[4:0] <= ka1[4:0] + 1'd1;
	end
	if (cs_kan) kan_hi <= A[1];
end

// F4: the main ROM keeps "started before" here (MSX2+)
reg [7:0] f4 = 0;
always @(posedge clk) if (cold) f4 <= 0; else if (iow && cs_f4) f4 <= D;

// MSX-MUSIC: the write is held long enough for IKAOPLL's clock
reg [7:0] op_d = 0; reg op_a = 0; reg [3:0] op_w = 0;
wire signed [15:0] opl;
always @(posedge clk)
	if (iow && cs_opl) begin op_d <= D; op_a <= A[0]; op_w <= 4'd12; end
	else if (mwr && s31 && rom_on[2] && A[15:1] == 15'h3FFA) begin op_d <= D; op_a <= A[0]; op_w <= 4'd12; end   // (7FF4-7FF5)
	else if (op_w != 0) op_w <= op_w - 1'd1;
IKAOPLL #(.FULLY_SYNCHRONOUS(1), .FAST_RESET(1), .ALTPATCH_CONFIG_MODE(0), .USE_PIPELINED_MULTIPLIER(1)) opll (
	.i_XIN_EMUCLK(clk), .o_XOUT(), .i_phiM_PCEN_n(~ce_3m58), .i_IC_n(~(reset | ~opll_on)), .i_ALTPATCH_EN(1'b0),
	.i_CS_n(op_w == 0), .i_WR_n(op_w == 0), .i_A0(op_a), .i_D(op_d), .o_D(), .o_D_OE(), .o_DAC_EN_MO(), .o_DAC_EN_RO(),
	.o_IMP_NOFLUC_SIGN(), .o_IMP_NOFLUC_MAG(), .o_IMP_FLUC_SIGNED_MO(), .o_IMP_FLUC_SIGNED_RO(),
	.i_ACC_SIGNED_MOVOL(5'sd9), .i_ACC_SIGNED_ROVOL(5'sd15), .o_ACC_SIGNED_STRB(), .o_ACC_SIGNED(opl));
assign snd_opll = opll_on ? opl : 16'sd0;

// the SCCs
wire [7:0] scc_q;
scc_dual scc (.clk(clk), .reset(reset), .chip(c2_scc), .req((c1_scc | c2_scc) & act), .wr(mwr), .adr(A[7:0]), .d(D), .q(scc_q),
	.plus_chip({c2_kind == 4'd8, c1_kind == 4'd8}), .plus_mode({c2_plus, c1_plus}), .wave1(snd_scc1), .wave2(snd_scc2));

// ---------------------------------------------------------------- the CPU reads
always @(posedge clk)
	if (~m1_n & ~iorq_n & mreq_n) din <= 8'hFF;
	else if (io) casez (1'b1)
		cs_vdp: din <= vdp_q;
		cs_ppi: din <= ppi_q;
		cs_psg: din <= A[1:0] == 2 ? psg_q : 8'hFF;
		cs_psg2: din <= psg2_on && A[1:0] == 2 ? psg2_q : 8'hFF;
		cs_rtc: din <= rtc_q;
		cs_kan: din <= kanji_on && A[0] ? mem_q : 8'hFF;
		cs_map: din <= {3'b111, seg[A[1:0]]};
		cs_f4:  din <= f4 ^ {8{f4_inv}};
		default: din <= 8'hFF;
	endcase
	else if (ffff)            din <= ~subr;
	else if (c1_scc | c2_scc) din <= scc_q;
	else if (ide_reg)         din <= ide_q;
	else if (fdc_sel)         din <= fdc_q;
	else                      din <= hit ? mem_q : 8'hFF;
endmodule

// a PSG on jt49 (the YM2149 it was first was 1,200 LUTs, this 350), written
// the MSX way: register 7 keeps port A an input and port B an output
// whatever is written
module psg_ay
(
	input            clk, ce, reset, wr_a, wr_d,
	input      [7:0] d,
	output     [7:0] q,
	output     [9:0] snd,
	input      [7:0] ia,
	output     [7:0] ob
);
reg  [3:0] ra = 0;
always @(posedge clk) if (reset) ra <= 0; else if (wr_a) ra <= d[3:0];
wire [7:0] di = ra == 4'd7 ? {2'b10, d[5:0]} : d;
jt49 #(.COMP(3'b000), .MUTE_NULL_PERIOD(0)) ay (.rst_n(~reset), .clk(clk), .clk_en(ce), .addr(ra), .cs_n(~wr_d), .wr_n(~wr_d), .din(di), .sel(1'b0),
	.dout(q), .sound(snd), .A(), .B(), .C(), .sample(), .IOA_in(ia), .IOA_out(), .IOA_oe(), .IOB_in(ob), .IOB_out(ob), .IOB_oe());
endmodule
