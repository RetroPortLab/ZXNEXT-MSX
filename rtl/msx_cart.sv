// NEXTMSX: one cartridge slot's mapper.  Finds the byte in the cartridge's
// image for the address on the bus, keeps the bank registers, and says when
// the SCC or the cartridge's own memory is addressed instead.
//
// kind  0 none                       1 plain, up to 64 KB, starting at page `base`
//       2 ASCII 8K   3 ASCII 16K     4 Konami (no SCC)   5 Konami SCC
//       6 ASCII 8K with 8 KB SRAM    7 ASCII 16K with 2 KB SRAM
//       8 SCC+ sound cartridge (128 KB RAM)              9 generic 8K banks
//       10 the hard disk interface (msx_ide.sv has the slot: nothing here)
module msx_cart
(
	input             clk, reset,
	input       [3:0] kind,
	input       [7:0] mask,       // the last 8 KB bank of the image (a power of two less one)
	input       [1:0] base,       // plain: the page (16 KB) the image starts at
	input             sel,        // this slot is on the bus
	input      [15:0] a,
	input       [7:0] d,
	input             wr,         // one clock, at a write's start
	output reg [20:0] addr,       // the byte in the image
	output reg        hit,        // a byte of the image
	output reg        ram_we_ok,  // it may be written (SCC+)
	output reg        sram,       // the SRAM instead (addr[12:0])
	output            scc,        // the SCC's registers
	output            scc_plus,   // ... in SCC+ mode
	input             ss_we, input [31:0] ss_din, output [31:0] ss_q, output [31:0] ss_q2
);
reg [7:0] b0 = 0, b1 = 0, b2 = 0, b3 = 0;      // 4000, 6000, 8000, A000
reg [7:0] mode = 0;                             // SCC+'s BFFE
assign ss_q  = {b3, b2, b1, b0};
assign ss_q2 = {24'd0, mode};

wire konami = kind == 4'd4, kscc = kind == 4'd5, sccp = kind == 4'd8;
wire a8 = kind == 4'd2 || kind == 4'd6, a16 = kind == 4'd3 || kind == 4'd7, g8 = kind == 4'd9;
wire       moderg = sccp && a[15:1] == 15'h5FFF;
wire [3:0] seg_ram = {mode[4], mode[4] | (mode[2] & mode[5]), mode[4] | mode[1], mode[4] | mode[0]};
wire [1:0] seg  = {~a[14], a[13]};              // 4000: 0, 6000: 1, 8000 (and 0000): 2, A000: 3

always @(posedge clk)
	if (reset) begin
		b0 <= 0; b1 <= a16 ? 8'd1 : 8'd1; b2 <= a16 ? 8'd0 : 8'd2; b3 <= a16 ? 8'd1 : 8'd3; mode <= 0;
		if (a8) begin b1 <= 0; b2 <= 0; b3 <= 0; end
	end
	else if (ss_we) {b3, b2, b1, b0} <= ss_din;
	else if (wr && sel) begin
		if (a8 && a[15:13] == 3'b011)
			case (a[12:11]) 0: b0 <= d; 1: b1 <= d; 2: b2 <= d; 3: b3 <= d; endcase
		if (a16 && a[15:12] == 4'h6 && !a[11]) begin b0 <= {d[6:0], 1'b0}; b1 <= {d[6:0], 1'b1}; end
		if (a16 && a[15:12] == 4'h7 && !a[11]) begin b2 <= {d[6:0], 1'b0}; b3 <= {d[6:0], 1'b1}; end
		if (konami || g8) begin
			if (a[15:13] == 3'b010 && g8) b0 <= d;
			if (a[15:13] == 3'b011) b1 <= d;
			if (a[15:13] == 3'b100) b2 <= d;
			if (a[15:13] == 3'b101) b3 <= d;
		end
		if (kscc || sccp) begin
			if (a[15:11] == 5'b01010 && !(sccp && seg_ram[0])) b0 <= d;
			if (a[15:11] == 5'b01110 && !(sccp && seg_ram[1])) b1 <= d;
			if (a[15:11] == 5'b10010 && !(sccp && seg_ram[2])) b2 <= d;
			if (a[15:11] == 5'b10110 && !(sccp && seg_ram[3])) b3 <= d;
			if (moderg) mode <= d;
		end
	end

wire in48  = a[15] ^ a[14];                     // 4000-BFFF
wire scc_n = (kscc || (sccp && !mode[5])) && b2[5:0] == 6'h3F && a[15:11] == 5'b10011;
wire scc_x = sccp && mode[5] && b3[7] && a[15:8] == 8'hB8;
assign scc      = sel && (scc_n || scc_x);
assign scc_plus = sccp && mode[5];

reg [7:0] bank;
always @* begin
	case (seg) 0: bank = b0; 1: bank = b1; 2: bank = b2; default: bank = b3; endcase
	addr = {bank & mask, a[12:0]};
	hit = 0; sram = 0; ram_we_ok = 0;
	case (kind)
		4'd1: begin
			addr = {3'd0, a - {base, 14'd0}} & {mask, 13'h1FFF};
			hit  = sel && a[15:14] >= base && ({6'd0, a[15:14] - base} <= {1'b0, mask[7:1]});
		end
		4'd2, 4'd3, 4'd4, 4'd9: hit = sel && in48;
		4'd5: hit = sel && !scc;                 // (mirrored in the other two pages, as openMSX's)
		4'd6: begin
			sram = sel && in48 && bank[7:0] > mask && |bank[7:5];   // 32, 64 or 128: the bit past the image
			hit  = sel && in48 && !sram;
		end
		4'd7: begin
			sram = sel && in48 && bank[7:1] == 7'h10;
			hit  = sel && in48 && !sram;
		end
		4'd8: begin
			addr = {4'd0, bank[3:0], a[12:0]};
			hit  = sel && in48 && !scc;
			ram_we_ok = seg_ram[seg ^ 2'd0] && !moderg;
		end
		default: ;
	endcase
end
endmodule
