module tb(input clk, input reset, input [1:0] req, input wr, input [7:0] adr, input [7:0] d, input [1:0] pc, pm,
  output [7:0] qo1, qo2, qn, output signed [14:0] o1, o2, n1, n2);
reg [2:0] c6=0; reg ce=0; always @(posedge clk) begin c6 <= c6==5?0:c6+1; ce <= c6==4; end
scc_wave a(.clk(clk),.clkena(ce),.reset(reset),.req(req[0]),.ack(),.wrt(req[0]&wr),.adr(adr),.dbo(d),.dbi(qo1),.wave(o1),.sccPlusChip(pc[0]),.sccPlusMode(pm[0]));
scc_wave b(.clk(clk),.clkena(ce),.reset(reset),.req(req[1]),.ack(),.wrt(req[1]&wr),.adr(adr),.dbo(d),.dbi(qo2),.wave(o2),.sccPlusChip(pc[1]),.sccPlusMode(pm[1]));
scc_dual n(.clk(clk),.reset(reset),.chip(req[1]),.req(|req),.wr(wr),.adr(adr),.d(d),.q(qn),.plus_chip(pc),.plus_mode(pm),.wave1(n1),.wave2(n2));
endmodule
