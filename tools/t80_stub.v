// The T80 (VHDL) as a black box, for tools/elab_check.py only (slang reads
// no VHDL; Vivado reads rtl/T80/*.vhd).  The port names are the VHDL
// entity's, case and all: Vivado matches them by case.
module T80pa (
	input RESET_n, input CLK, input CEN_p, input CEN_n, input WAIT_n, input INT_n, input NMI_n, input BUSRQ_n,
	output M1_n, output MREQ_n, output IORQ_n, output RD_n, output WR_n, output RFSH_n, output HALT_n, output BUSAK_n,
	input OUT0, output [15:0] A, input [7:0] DI, output [7:0] DO, input R800_mode, output [211:0] REG, input DIRSet, input [211:0] DIR
);
endmodule
