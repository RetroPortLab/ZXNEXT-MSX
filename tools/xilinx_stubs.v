// Empty stand-ins for the Xilinx primitives, for tools/elab_check.py only
// (never synthesised: Vivado has the real ones).
module BUFG (input I, output O); assign O = I; endmodule
module BUFGCE (input I, input CE, output O); assign O = I & CE; endmodule
module BUFGMUX_CTRL (input I0, input I1, input S, output O); assign O = S ? I1 : I0; endmodule
module PLLE2_BASE #(parameter BANDWIDTH = "", parameter real CLKIN1_PERIOD = 0.0, parameter DIVCLK_DIVIDE = 1,
	parameter CLKFBOUT_MULT = 1, parameter CLKOUT0_DIVIDE = 1, parameter CLKOUT1_DIVIDE = 1, parameter CLKOUT2_DIVIDE = 1,
	parameter real CLKOUT2_PHASE = 0.0, parameter STARTUP_WAIT = "")
	(input CLKIN1, input CLKFBIN, output CLKFBOUT, output CLKOUT0, output CLKOUT1, output CLKOUT2,
	 output CLKOUT3, output CLKOUT4, output CLKOUT5, output LOCKED, input PWRDWN, input RST);
endmodule
module MMCME2_BASE #(parameter BANDWIDTH = "", parameter real CLKIN1_PERIOD = 0.0, parameter DIVCLK_DIVIDE = 1,
	parameter real CLKFBOUT_MULT_F = 1.0, parameter real CLKFBOUT_PHASE = 0.0, parameter real CLKOUT0_DIVIDE_F = 1.0,
	parameter real CLKOUT0_PHASE = 0.0, parameter CLKOUT1_DIVIDE = 1, parameter STARTUP_WAIT = "")
	(input CLKIN1, input CLKFBIN, output CLKFBOUT, output CLKFBOUTB, output CLKOUT0, output CLKOUT0B,
	 output CLKOUT1, output CLKOUT1B, output CLKOUT2, output CLKOUT2B, output CLKOUT3, output CLKOUT3B,
	 output CLKOUT4, output CLKOUT5, output CLKOUT6, output LOCKED, input PWRDWN, input RST);
endmodule
module ODDR #(parameter DDR_CLK_EDGE = "", parameter INIT = 1'b0, parameter SRTYPE = "")
	(output Q, input C, input CE, input D1, input D2, input R, input S);
endmodule
module OBUFDS #(parameter IOSTANDARD = "") (input I, output O, output OB); endmodule
module ICAPE2 #(parameter ICAP_WIDTH = "") (input CLK, input CSIB, input RDWRB, input [31:0] I, output [31:0] O); endmodule
