// NEXTMSX: the disk interface.  A WD2793 (NEXTOric's wd1793.sv, sectors
// through the firmware) with the drive, side and motor registers of either
//   style 1  Sony and Philips: 7FFC side, 7FFD motor and drive, 7FFF DRQ and INTRQ
//   style 0  National, Panasonic: 7FBC all of it
module msx_fdc
(
	input             clk, reset,
	input             style,
	input             sel,            // its eight addresses are on the bus
	input             rd, wr,         // levels
	input             req,            // one clock, at the access's start
	input       [2:0] a,
	input       [7:0] d,
	output reg  [7:0] q,

	input       [1:0] disk_in,        // drives A, B have a disk
	input       [1:0] disk_wp,        // write protected
	input       [1:0] disk_new,       // toggles when the disk is changed
	output            drive,          // the drive selected
	output            busy,

	output     [31:0] sd_lba,         // as wd1793.sv: {1, .., address only, block, side, track[7:0], sector[7:0]}
	output            sd_rd, sd_wr,
	input             sd_ack,
	input      [31:0] sd_res,
	input       [8:0] sd_buff_addr,
	input       [7:0] sd_buff_dout,
	output      [7:0] sd_buff_din,
	input             sd_buff_wr
);
reg        side = 0, motor = 0, drv = 0, none = 0;
reg  [7:0] r_side = 0, r_drive = 0;
reg  [1:0] new_q = 0, changed = 2'b11;
reg        rd_chg = 0;
wire       regs = sel & a[2];
assign     drive = drv;

wire       chg_rd = regs & rd & style & a[1:0] == 2'd1;
always @(posedge clk) begin
	new_q  <= disk_new;
	rd_chg <= chg_rd;
	if (rd_chg & ~chg_rd & ~none) changed[drv] <= 0;       // read: seen
	if (new_q[0] != disk_new[0]) changed[0] <= 1;
	if (new_q[1] != disk_new[1]) changed[1] <= 1;
	if (reset) begin side <= 0; motor <= 0; drv <= 0; none <= 0; r_side <= 0; r_drive <= 0; end
	else if (regs & req & wr) begin
		if (style) case (a[1:0])
			0: begin r_side <= d; side <= d[0]; end
			1: begin r_drive <= d; motor <= d[7]; drv <= d[1:0] == 2'd1; none <= &d[1:0]; end
			default: ;
		endcase
		else if (a[1:0] == 0) begin
			none <= d[1:0] == 0 || d[1:0] == 3; if (^d[1:0]) drv <= d[1];
			side <= d[2]; motor <= d[3];
		end
	end
end

wire [7:0] wq;
wire       drq, intrq;
always @* begin
	q = wq;
	if (a[2]) begin
		if (style) case (a[1:0])
			0: q = r_side;
			1: q = {r_drive[7:3], none | ~changed[drv], r_drive[1:0]};
			2: q = 8'hFF;
			3: q = {~drq, ~intrq, 6'h3F};
		endcase
		else q = {intrq, ~drq, 6'h3F};
	end
end

// half the clock: the CPU's shortest read, at 10.7 MHz, is still seen
reg ce = 0;
always @(posedge clk) ce <= ~ce;
wd1793 wd (
	.clk_sys(clk), .ce(ce), .reset(reset), .io_en(sel & ~a[2]), .rd(rd), .wr(wr), .addr(a[1:0]), .din(d), .dout(wq),
	.drq(drq), .intrq(intrq), .busy(busy), .wp(disk_wp[drv]), .side(side), .drive(drv), .ready(motor & ~none & disk_in[drv]),
	.prepare(), .sd_lba(sd_lba), .sd_rd(sd_rd), .sd_wr(sd_wr), .sd_ack(sd_ack), .sd_res(sd_res),
	.sd_buff_addr(sd_buff_addr), .sd_buff_dout(sd_buff_dout), .sd_buff_din(sd_buff_din), .sd_buff_wr(sd_buff_wr));
endmodule
