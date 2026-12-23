// stand-in for next/host_soc.v: its registers are set from the test bench
module host_soc #(parameter RAM_WORDS=1, MS_DIV=1, UART_DIV=1, STACK=0)(
	input clk, input reset, output reg io_osd=0, output reg io_strobe=0, output reg [15:0] io_din=0,
	output reg sd_cs_n=1, output reg sd_card=0, output reg sd_flash=0, output reg sd_sclk=0, output reg sd_mosi=1, input sd_miso,
	input [1:0] i2c_in, output reg [1:0] i2c_low=0, input [1:0] ps2_clk_in, input [1:0] ps2_dat_in, output reg [1:0] ps2_clk_low=0, output reg [1:0] ps2_dat_low=0,
	input [55:0] keyb_matrix, input [5:0] joy_l, input [5:0] joy_r, input [2:0] buttons, input [23:0] joy_raw,
	output reg uart_tx=1, output reg [7:0] post_code=0, output trap, output reg [7:0] misc=0, output reg [15:0] video_cfg=16'h4000,
	output reg [31:0] core_cfg /*verilator public_flat_rw*/ =0, input [31:0] core_status, input [31:0] core_status2, input [31:0] core_status3,
	output reg dl_req_t /*verilator public_flat_rw*/ =0, input dl_ack_t /*verilator public_flat_rd*/, output reg dl_rd /*verilator public_flat_rw*/ =0,
	output reg [20:0] dl_addr /*verilator public_flat_rw*/ =0, output reg [15:0] dl_data /*verilator public_flat_rw*/ =0, input [15:0] dl_q /*verilator public_flat_rd*/,
	output reg [17:0] dl_last /*verilator public_flat_rw*/ =0,
	output reg [31:0] core_cfg2=0, output reg [31:0] core_cfg3 /*verilator public_flat_rw*/ =0, output reg [31:0] core_cfg4 /*verilator public_flat_rw*/ =0,
	output reg [31:0] core_cfg5 /*verilator public_flat_rw*/ =0, output reg [31:0] core_cfg6=0, output reg [31:0] core_cfg7=0, output reg [31:0] core_cfg8 /*verilator public_flat_rw*/ =0,
	output reg [10:0] key=0, input [3:0] blk_rd, input [3:0] blk_wr, input [127:0] blk_lba, output [3:0] blk_ack, output reg [31:0] blk_res=0,
	output reg [8:0] buff_addr=0, output reg [7:0] buff_dout=0, output reg buff_wr=0, input [31:0] buff_din,
	output reg [3:0] img_mounted=0, output reg [31:0] img_size=0, output reg img_readonly=0);
assign trap = 0; assign blk_ack = 0;
endmodule
