// NEXTMSX: a Sunrise IDE interface with one hard disk, for cartridge slot 2.
// (For Nextor's Sunrise IDE kernel ROM, which the user supplies.)
//
// The cartridge: its ROM in 16 KB banks at 4000-7FFF.  A write to 4104h
// (any address with bits 15, 13-8 and 2 as 0104h) sets bit 0: the IDE
// registers are there, and bits 7-3, turned end for end: the ROM's bank.
// With the registers on, 7C00-7DFF is the data register (even addresses the
// low byte, odd the high: a block is moved with LDIR) and 7E00-7EFF the
// drive's registers 0-15.
//
// The drive: ATA's registers and its READ SECTORS (20h), WRITE SECTORS
// (30h) and IDENTIFY (ECh); a few others answer that they are done, the
// rest are refused.  A sector at a time is asked of the menu firmware, which
// has the .vhd file: rq_rd / rq_wr with `regs` (the drive's address
// registers as the command found them, [28] LBA mode) and `idx` (which
// sector of the command), rq_id for IDENTIFY's block; it fills or empties
// the buffer while `ack` is high, and `ok` says how it went when ack falls.
// Drive 1 is not there (its registers read 7Fh, as openMSX's).
//
// GPL-3.0 (Tyke / Retro Port Lab)
module msx_ide
(
	input             clk, reset,
	input             on,             // the interface is in the slot
	input             present,        // a disk is in the drive
	input             sel,            // the slot is on the bus (a memory access)
	input      [15:0] a,
	input       [7:0] d,
	input             req,            // one clock, at an access's start
	input             rd, wr,         // levels
	input       [4:0] bank_mask,
	output     [18:0] rom_a,
	output            rom_hit,
	output            reg_sel,        // q is the answer
	output reg  [7:0] q,

	output     [28:0] regs,
	output reg  [7:0] idx = 0,
	output reg        rq_rd = 0, rq_wr = 0, rq_id = 0,
	input             ack,
	input             ok,
	input       [8:0] b_addr,
	input       [7:0] b_d,
	input             b_wr,
	output      [7:0] b_q
);
// ---- the cartridge
reg        en = 0;
reg  [4:0] bank = 0;
wire       in4  = a[15:14] == 2'b01;
wire       act  = on & sel;
always @(posedge clk)
	if (reset) begin en <= 0; bank <= 0; end
	else if (act && req && wr && (a & 16'hBF04) == 16'h0104) begin en <= d[0]; bank <= {d[3], d[4], d[5], d[6], d[7]}; end
wire dat_sel = act & en & in4 & a[13:9] == 5'b11110;
wire tf_sel  = act & en & in4 & a[13:8] == 6'b111110;
assign reg_sel = dat_sel | tf_sel;
assign rom_hit = act & in4 & ~reg_sel;
assign rom_a   = {bank & bank_mask, a[13:0]};

// ---- the buffer: 256 words, the CPU's or (while ack) the firmware's
reg  [7:0] blo [0:255], bhi [0:255];
reg  [7:0] qlo = 0, qhi = 0;
reg  [8:0] ptr = 0;                       // the CPU's word
reg  [7:0] wlatch = 0, rlo = 0, rhi = 0;
wire [7:0] ba = ack ? b_addr[8:1] : ptr[7:0];
wire       cpu_ww;                        // the CPU writes a word
always @(posedge clk) begin
	if (ack ? (b_wr & ~b_addr[0]) : cpu_ww) blo[ba] <= ack ? b_d : wlatch;
	if (ack ? (b_wr &  b_addr[0]) : cpu_ww) bhi[ba] <= ack ? b_d : d;
	qlo <= blo[ba]; qhi <= bhi[ba];
end
assign b_q = b_addr[0] ? qhi : qlo;

// ---- the drive
reg  [7:0] feat = 0, cnt = 8'd1, l0 = 8'd1, l1 = 0, l2 = 0, dh = 0, err = 8'd1;
reg        bsy = 0, drq = 0, errf = 0, ack_q = 0;
reg  [1:0] mode = 0;                      // 0 idle, 1 reading, 2 writing, 3 identify
reg  [7:0] left = 0;                      // sectors left of the command (0: 256)
wire       dev1  = dh[4] | ~present;
wire [7:0] stat  = {bsy, 2'b10, 1'b1, drq, 2'b00, errf};
wire       rd_go = req & rd, wr_go = req & wr;
wire       last  = ptr[7:0] == 8'd255;
assign cpu_ww = dat_sel & wr_go & a[0] & drq & mode == 2'd2 & ~dev1;
assign regs = {dh[6], dh[3:0], l2, l1, l0};

always @* begin
	q = 8'h7F;
	if (dat_sel) q = dev1 ? 8'h7F : a[0] ? rhi : rlo;
	else if (!dev1) case (a[3:0])
		4'd0: q = rlo;
		4'd1: q = err;
		4'd2: q = cnt;
		4'd3: q = l0;
		4'd4: q = l1;
		4'd5: q = l2;
		4'd6: q = dh | 8'hA0;
		4'd7, 4'd14: q = stat;
		default: q = 8'hFF;
	endcase
end

always @(posedge clk) begin
	ack_q <= ack;
	if (ack) begin rq_rd <= 0; rq_wr <= 0; rq_id <= 0; end
	// the firmware has done its part
	if (ack_q & ~ack) begin
		bsy <= 0; ptr <= 0;
		if (!ok) begin errf <= 1; err <= 8'h14; drq <= 0; mode <= 0; end
		else if (mode == 2'd2) begin
			if (left == 8'd1) mode <= 0;
			else begin left <= left - 1'd1; idx <= idx + 1'd1; drq <= 1; end
		end
		else drq <= 1;
	end
	// the data register
	if (dat_sel && !dev1 && drq) begin
		if (rd_go && !a[0] && mode != 2'd2) begin
			rlo <= qlo; rhi <= qhi; ptr <= ptr + 1'd1;
			if (last) begin
				drq <= 0;
				if (mode == 2'd3 || left == 8'd1) mode <= 0;
				else begin left <= left - 1'd1; idx <= idx + 1'd1; bsy <= 1; rq_rd <= 1; end
			end
		end
		if (wr_go && !a[0]) wlatch <= d;
		if (cpu_ww) begin
			ptr <= ptr + 1'd1;
			if (last) begin drq <= 0; bsy <= 1; rq_wr <= 1; end
		end
	end
	// the registers
	if (tf_sel && wr_go) case (a[3:0])
		4'd1: feat <= d;
		4'd2: cnt <= d;
		4'd3: l0 <= d;
		4'd4: l1 <= d;
		4'd5: l2 <= d;
		4'd6: dh <= d;
		4'd7: if (!dev1 && !bsy) begin
			errf <= 0; err <= 0; drq <= 0; idx <= 0; ptr <= 0; left <= cnt; mode <= 0;
			casez (d)
				8'h20, 8'h21: begin mode <= 2'd1; bsy <= 1; rq_rd <= 1; end
				8'h30, 8'h31: begin mode <= 2'd2; drq <= 1; end
				8'hEC:        begin mode <= 2'd3; bsy <= 1; rq_id <= 1; end
				8'h90:        err <= 8'd1;                        // diagnostics: all well
				8'h1?, 8'h40, 8'h41, 8'h70, 8'h91, 8'hE0, 8'hE1, 8'hE2, 8'hE3, 8'hE5, 8'hE6, 8'hE7, 8'hEF: ;   // done
				default:      begin errf <= 1; err <= 8'h04; end  // refused
			endcase
		end
		4'd14: if (d[2]) begin bsy <= 0; drq <= 0; errf <= 0; err <= 8'd1; cnt <= 8'd1; l0 <= 8'd1; l1 <= 0; l2 <= 0; dh <= 0; mode <= 0; end
		default: ;
	endcase
	if (reset) begin
		bsy <= 0; drq <= 0; errf <= 0; err <= 8'd1; cnt <= 8'd1; l0 <= 8'd1; l1 <= 0; l2 <= 0; dh <= 0; mode <= 0;
		rq_rd <= 0; rq_wr <= 0; rq_id <= 0; ptr <= 0;
	end
end
endmodule
