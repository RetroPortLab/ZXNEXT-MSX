// NEXTMSX: both cartridge slots' Konami SCCs (or SCC+) in one unit.
//
// MiSTer's scc_wave.sv has each chip's five channels side by side, and two
// of those were 2,300 to 3,400 LUTs.  Here one channel is worked on at a
// time: the ten channels' counters are in a small RAM, the two chips' wave
// tables in one block RAM.  A channel has its turn every twelfth clock of
// the 21.477 MHz, two of the SCC's 3.58 MHz steps, so its counter is taken
// down by two (and its wave stepped at 0 or 1, the remainder kept: the note
// is exact, a step is at most 280 ns late).
//
// As the chip: a channel whose period is 8 or less stands still; writing a
// frequency restarts the count (and with the deform register's bit 5, the
// wave); the SCC's fifth channel plays the fourth's wave, the SCC+'s its
// own; bits 0 and 1 of the deform register cut the period down; bit 6 or 7
// keeps the waves from being written.  Not here: reading a wave back while
// it is rotating (deform bit 6 or 7) gives it unturned.
//
// GPL-3.0 (Tyke / Retro Port Lab)
module scc_dual
(
	input                clk, reset,
	input                chip,          // which slot's is on the bus
	input                req,           // its registers are addressed (level)
	input                wr,            // one clock: a write
	input          [7:0] adr,
	input          [7:0] d,
	output         [7:0] q,
	input          [1:0] plus_chip,     // per slot: it is an SCC+ ...
	input          [1:0] plus_mode,     // ... in its SCC+ mode
	output reg signed [14:0] wave1, wave2
);
// ---- the registers
reg  [7:0] f_lo [0:15];
reg  [3:0] f_hi [0:15];
reg  [3:0] vol  [0:15];
reg  [4:0] ch_on [0:1];
reg  [7:0] deform [0:1];
reg [15:0] fw = 0;                      // a frequency was written
reg        req_q = 0;
integer i;
initial begin for (i = 0; i < 16; i = i + 1) begin f_lo[i] = 0; f_hi[i] = 0; vol[i] = 0; end ch_on[0] = 0; ch_on[1] = 0; deform[0] = 0; deform[1] = 0; end

wire       pc     = plus_chip[chip];
wire       mode   = pc & plus_mode[chip];
wire       access = req & ~req_q;
wire       regs   = adr[7:5] == {2'b10, mode};
wire [2:0] fch    = adr[3:1] > 3'd4 ? 3'd4 : adr[3:1];
wire       f_wr   = access & wr & regs & adr[3:0] < 4'd10;
wire       df_acc = access & adr[7:5] == {2'b11, ~pc};
wire [7:0] df     = deform[chip];
wire [1:0] rot    = {df[7] & ~pc, df[6]};
wire [4:0] wprot  = rot == 2'b01 ? 5'b11111 : rot == 2'b10 ? 5'b11000 : rot == 2'b11 ? 5'b11111 : 5'b00000;

reg  [8:0] clr = 0;                     // the waves are FF after a reset
reg        clring = 1;
reg        rst_q = 0;
reg        cp_wr = 0;                   // an SCC's fourth wave is the fifth's too
reg  [8:0] cp_a = 0;
reg  [7:0] cp_d = 0;

wire       w5_rd  = ~wr & pc & ~plus_mode[chip] & adr[7:5] == 3'b101;
wire [7:0] w_adr  = w5_rd ? {3'b100, adr[4:0]} : adr;
wire [2:0] w_n    = w_adr[7:5] > 3'd4 ? 3'd4 : w_adr[7:5];
wire       w_ce   = req & (w5_rd | w_adr < (mode ? 8'hA0 : 8'h80));
wire       w_we   = w_ce & access & wr & ~wprot[w_n];

reg        eng_clr = 0;                 // the engine has taken the fw bit it saw
reg  [3:0] eng_n = 0;
always @(posedge clk) begin
	req_q <= req;
	rst_q <= reset;
	if (eng_clr) fw[eng_n] <= 0;
	if (f_wr) begin
		if (adr[0]) f_hi[{chip, fch}] <= d[3:0]; else f_lo[{chip, fch}] <= d;
		fw[{chip, fch}] <= 1;
	end
	if (access & wr & regs) begin
		if (adr[3:0] >= 4'd10 && adr[3:0] != 4'd15) vol[{chip, adr[2:0] - 3'd2}] <= d[3:0];
		if (adr[3:0] == 4'd15) ch_on[chip] <= d[4:0];
	end
	if (df_acc) deform[chip] <= wr ? d : 8'hFF;
	cp_wr <= w_we & ~mode & w_adr[7:5] == 3'd3;
	cp_a  <= {chip, 3'b100, w_adr[4:0]};
	cp_d  <= d;
	if (reset & ~rst_q) begin clr <= 0; clring <= 1; end
	else if (clring) begin clr <= clr + 1'd1; if (&clr) clring <= 0; end
	if (reset) begin
		fw <= 0; ch_on[0] <= 0; ch_on[1] <= 0; deform[0] <= 0; deform[1] <= 0;
	end
end

// ---- the waves: 2 x 5 x 32 bytes
(* ram_style = "block" *) reg [7:0] wram [0:511];
reg  [7:0] wq_a, wq_b;
wire [8:0] wa_a = clring ? clr : cp_wr ? cp_a : {chip, w_adr};
wire [8:0] wa_b;
always @(posedge clk) begin
	if (clring | cp_wr | w_we) wram[wa_a] <= clring ? 8'hFF : cp_wr ? cp_d : d;
	wq_a <= wram[wa_a];
	wq_b <= wram[wa_b];
end
reg w_ce_q = 0;
always @(posedge clk) w_ce_q <= w_ce;
assign q = w_ce_q ? wq_a : 8'hFF;

// ---- the channels, one a clock
reg [16:0] st [0:15];                   // {wave position [4:0], count [11:0]}
initial for (i = 0; i < 16; i = i + 1) st[i] = 0;
reg  [3:0] ph = 0;                      // 0-11: slot 0's channels 0-4, slot 1's, two rests
wire       live = ph < 4'd10;
wire       e_chip = ph >= 4'd5;
wire [2:0] e_ch = e_chip ? ph[2:0] - 3'd5 : ph[2:0];
wire [3:0] e_n  = {e_chip, e_ch};
wire [7:0] e_df = deform[e_chip];
wire [11:0] freq = {f_hi[e_n], f_lo[e_n]};
wire [11:0] per  = e_df[1] ? {4'd0, freq[7:0]} : e_df[0] ? {8'd0, freq[11:8]} : freq;
wire [11:0] cnt  = st[e_n][11:0];
wire  [4:0] ptr  = st[e_n][16:12];
reg  [11:0] cnt_n;
reg   [4:0] ptr_n;
always @* begin
	cnt_n = cnt; ptr_n = ptr;
	if (fw[e_n]) begin cnt_n = per; if (e_df[5]) ptr_n = 0; end
	else if (per > 12'd8) begin
		if (cnt >= 12'd2) cnt_n = cnt - 12'd2;
		else begin ptr_n = ptr + 5'd1; cnt_n = cnt[0] ? per : per - 12'd1; end
	end
end
assign wa_b = {e_chip, e_ch, ptr_n};

reg        s1 = 0, s1_chip = 0, s1_first = 0, s1_last = 0, s1_on = 0;
reg  [3:0] s1_vol = 0;
reg        s2 = 0, s2_chip = 0, s2_first = 0, s2_last = 0;
reg signed [11:0] s2_v = 0;
reg signed [14:0] mix = 0;
wire signed [12:0] mul = $signed(wq_b) * $signed({1'b0, s1_vol});
wire signed [14:0] sum = (s2_first ? 15'sd0 : mix) + s2_v;
always @(posedge clk) begin
	ph <= ph == 4'd11 ? 4'd0 : ph + 1'd1;
	eng_clr <= 0;
	if (reset) begin
		// (the counters are left: the chip's reset doesn't clear its waves' positions either)
		s1 <= 0; s2 <= 0; wave1 <= 0; wave2 <= 0;
	end
	else begin
		if (live) begin
			st[e_n] <= {ptr_n, cnt_n};
			if (fw[e_n] && !(f_wr && {chip, fch} == e_n)) begin eng_clr <= 1; eng_n <= e_n; end
		end
		s1 <= live; s1_chip <= e_chip; s1_first <= e_ch == 0; s1_last <= e_ch == 3'd4;
		s1_on <= ch_on[e_chip][e_ch]; s1_vol <= vol[e_n];
		s2 <= s1; s2_chip <= s1_chip; s2_first <= s1_first; s2_last <= s1_last;
		s2_v <= s1_on ? {mul[11:4], 4'b0000} : 12'sd0;
		if (s2) begin
			mix <= sum;
			if (s2_last) begin if (s2_chip) wave2 <= sum; else wave1 <= sum; end
		end
	end
end
endmodule
