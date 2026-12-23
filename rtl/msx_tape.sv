// NEXTMSX: the cassette.  The menu firmware reads the .cas file and sends it
// here an item at a time (a byte, or a block's pilot tone); this turns the
// items into the tape's signal, as the MSX's own SAVE writes it at 2400
// baud: a 0 is one cycle of 2400 Hz, a 1 two cycles of 4800 Hz, a byte a 0,
// its eight bits from the lowest, and two 1s.
//
// The tape's clock is the CPU's, so it stands still while the MSX is paused,
// and with a faster processor (Machine > Processor) the tape runs as much
// faster: the ROM's timing loops see the same thing at every speed.  It
// only moves while the MSX has the motor on.  If the firmware is late with
// the next item (it was busy with the SD card or the menu), `starved` holds
// the CPU, and so the tape, until it comes: nothing is lost.
//
// GPL-3.0 (Tyke / Retro Port Lab)
module msx_tape
(
	input            clk,
	input            tick,        // a CPU clock
	input            motor,
	input            wr,          // one clock: an item
	input      [9:0] item,        // [9:8] 0: a byte [7:0];  1: a pilot tone, [0] the long one;
	                              //       3: control: [0] forget everything, [1] set `more` to [2]
	output reg       out = 0,
	output     [5:0] free,        // room for this many items
	output           starved
);
localparam [9:0] H = 10'd372;     // half a cycle of 4800 Hz: 373 clocks of 3.58 MHz
reg  [8:0] fifo [0:31];
reg  [4:0] wp = 0, rp = 0;
reg  [5:0] n = 0;
reg        more = 0;              // the firmware has more of the tape to send
wire       ctl   = wr && item[9:8] == 2'd3;
wire       flush = ctl && item[0];
wire       push  = wr && !item[9] && n != 6'd32;
assign free = 6'd32 - n;

reg  [9:0] hp = 0, len = 0;       // clocks left in this half cycle; a half cycle's length
reg [15:0] left = 0;              // half cycles left of this bit or tone
reg [10:0] shift = 0;
reg  [3:0] nbits = 0;
wire       busy = hp != 0 || left != 0 || nbits != 0;
wire       pop  = tick && motor && !busy && n != 0 && !flush;
wire [8:0] head = fifo[rp];
assign starved = motor && more && !busy && n == 0;

always @(posedge clk) begin
	if (push) begin fifo[wp] <= {item[8], item[7:0]}; wp <= wp + 1'd1; end
	if (pop) rp <= rp + 1'd1;
	n <= n + {5'd0, push} - {5'd0, pop};
	if (ctl && item[1]) more <= item[2];
	if (tick && motor) begin
		if (hp != 0) hp <= hp - 1'd1;
		else if (left != 0) begin out <= ~out; left <= left - 1'd1; hp <= len; end
		else if (nbits != 0) begin
			// a 1: four half cycles of H; a 0: two of twice that
			out   <= ~out;
			len   <= shift[0] ? H : {H, 1'b1};
			hp    <= shift[0] ? H : {H, 1'b1};
			left  <= shift[0] ? 16'd3 : 16'd1;
			shift <= {1'b0, shift[10:1]};
			nbits <= nbits - 1'd1;
		end
		else if (pop) begin
			if (head[8]) begin
				// the pilot: 4000 cycles of 4800 Hz (0.8 s), or 8000 before a file's first block
				out <= ~out; len <= H; hp <= H;
				left <= head[0] ? 16'd15999 : 16'd7999;
			end
			else begin shift <= {2'b11, head[7:0], 1'b0}; nbits <= 4'd11; end
		end
	end
	if (flush) begin wp <= 0; rp <= 0; n <= 0; hp <= 0; left <= 0; nbits <= 0; out <= 0; end
end
endmodule
