// NEXTMSX video: the V9958's picture to 1280x720p, 720x480p or 720x576p for
// HDMI and VGA, or 15 kHz RGB for SCART, with the OSD.  (NEXTGX4000's
// video_gx.v, which is NEXT7800's and NEXTMegaCD's, with the MSX's line on
// its input.)
//
// The MSX's line is 1368 clocks of clk_sys; clocks_msx.v makes clk_sys so
// that it is two 858-clock 480p lines, or three 1573-clock 720p lines.  The
// picture comes at the VDP's high-resolution rate (a pixel every two
// clocks; a 256-pixel mode's pixels twice): 583 pixels a line with the
// border (512 without: the middle of them), into a 4-line buffer of 18-bit
// colour.
//
// The output frame is re-aligned to the MSX's once a frame.  The picture
// is centred: the picture lines (those between the end of its vertical
// blanking and the start of the next) are counted each frame, and as many
// lines above and below are left out or added.
//
// There is no frame buffer here (the SRAM is all the MSX's): fb_mode is 0,
// and NEXTGX4000's frame buffer parts are left as they were, unused.
//
// GPL-3.0

module video_msx
(
	// console side (clk_sys, the master clock)
	input         clk_sys,
	input   [5:0] r_in, g_in, b_in,
	input         ce_pix,
	input         hbl_in,       // horizontal blanking (1 = no picture)
	input         vbl_in,       // vertical blanking
	input         hs_in, vs_in, // the console's own syncs (active high), for 15 kHz RGB
	input         blank,        // the console paused: no picture (its video stands still)
	input         rgb15k,
	input  [15:0] pcm_l,
	input  [15:0] pcm_r,
	input         pcm_ce,

	// options (any clock, quasi-static)
	input   [1:0] scanlines,    // 0 off, 1 25 %, 2 50 %, 3 75 %
	input         dvi_mode,
	input         aspect43,     // 720p: 896 pixels wide (4:3) instead of 1024
	input         mode720,      // HDMI as 1280x720p (clk_vid then 74.25 MHz) instead of 720x480p
	input         pal576,       // 0.34: PAL frames as 720x576p 50 Hz (not 720p, not 15 kHz)
	input         sharp,        // 720p: whole pixels (H40 4x, H32 5x, or 4x narrow)
	input         narrow,       // H32 at H40's pixel width (as a TV shows it), not stretched
	input         blend,        // each pixel mixed with the one before (composite-like)
	input         border,       // the VDP shows its border: frame the picture as a TV does
	// NEXT7800 0.6: the picture's position, -50..+50 each (two's complement):
	// [6:0] HDMI / VGA left-right, [13:7] up-down, [20:14] 15 kHz RGB
	// left-right, [27:21] up-down (+ right, + down)
	input  [27:0] pos,
	// (0.4) the frame buffer: the output at a standard 60 Hz (480p 858 x 525,
	// 720p 1650 x 750) from a copy of the console's frames in the SRAM,
	// instead of keeping step with the console (50 Hz)
	input         fb_mode,      // the frame buffer: the output reads the console's frames from SRAM
	input         hz60,         // (0.14) with it, standard 60 Hz timing (else 50 Hz, locked to the console)
	input         fit,          // (0.12) 720p through the frame buffer: the whole picture scaled to fit, its shape kept
	output        fb_req,       // (clk_sys) a word to write or read, held until fb_ack
	output        fb_we,
	output [20:0] fb_addr,
	output [15:0] fb_wd,
	input         fb_ack,
	input         fb_rvalid,    // a read's word, in order
	input  [15:0] fb_rdata,

	// OSD (clk_sys port, from the control CPU)
	input         io_osd,
	input         io_strobe,
	input  [15:0] io_din,

	// clk_pix: 27.000 MHz, the 15 kHz RGB path; clk_vid: the output pixel
	// clock, clk_pix or 74.25 MHz (720p), clk_x5 five times it
	input         clk_pix,
	input         clk_vid,
	input         clk_x5,
	input         rst,

	output reg [7:0] vga_r, vga_g, vga_b,
	output reg    vga_hs, vga_vs,

	output  [3:0] tmds_p,
	output  [3:0] tmds_n,

	// measurements for the menu's info line (quasi-static)
	output reg [9:0]  dbg_md_lines = 0,     // console lines per frame
	output reg [20:0] dbg_frame_clks = 0,   // master clocks per frame
	output reg [9:0]  dbg_lock_v = 0,       // output line counter when the frame lock hits
	output reg [10:0] dbg_out_lines = 0     // output lines between two locks
);

function [7:0] x8(input [5:0] c); x8 = {c, c[5:4]}; endfunction

// ------------------------------------------------------------------ input side (clk_sys)
// 4 lines x 512 pixels (320 used), 18-bit colour, one block RAM
reg  [17:0] lbuf [0:4095];
reg         hbl_d = 1, vbl_d = 1, hs_d = 0;
reg  [10:0] xin = 0;
reg   [1:0] lin = 0;
reg   [3:0] h40_l = 0;           // per buffer line: H40
reg         sync_t = 0;
reg  [20:0] fclk = 0;
reg   [9:0] flines = 0;
reg  [20:0] f_prev = 0;        // the frame that just ended: master clocks
reg   [9:0] n_prev = 0;        //                            lines
reg         fld_prev = 0, fld_cur = 0;
reg   [9:0] pic_n = 0, pic_l = 10'd240;   // picture lines: this frame so far, the last one
reg   [9:0] pw_n = 0, pw_l = 10'd320;     // (0.12) the widest line: this frame so far, the last one
reg         first = 1;
reg  [17:0] pix_hold = 0;      // the colour shown now, for 15 kHz
// lines: the clocks / 1368, rounded (x 3066 / 2^22)
wire [31:0] fl_n = ({11'd0, fclk} + 32'd684) * 32'd3066;      // (2^22 / 1368)
// Lines start only where the horizontal blanking ends.  Without the border
// the VDP's VBL changes where its line counter steps, near the end of the
// picture (H40: after pixel 305), so the frame's VBL falls mid-line: 0.15
// and before started line 0 there, with 15 pixels of the line before, and
// showed it as a line of rubbish at the top.  Now the frame's first line is
// the first whole line after VBL falls, and a line runs to its HBL whatever
// VBL does (the last line's end).
reg         vseen = 1;         // VBL seen since the last frame start
reg         inl = 0;           // in a line's picture
wire        lstart  = ce_pix && !hbl_in && hbl_d && !vbl_in;
wire        vstart  = lstart && vseen;
wire  [1:0] lin_new = vstart ? 2'd0 : lin + 2'd1;
// (one write port, so the buffer is a block RAM: 0.7 wrote it from two
// places and Vivado made it of 1,000 LUTs)
wire        lb_we = lstart || (ce_pix && inl && !hbl_in && xin != 11'd1024);
wire [11:0] lb_wa = lstart ? {lin_new, 10'd0} : {lin, xin[9:0]};
reg         fbm_s = 0;                 // fb_mode, in clk_sys
wire        lbw;
wire [11:0] lbwa;
wire [17:0] lbwd;
always @(posedge clk_sys) if (lbw) lbuf[lbwa] <= lbwd;
always @(posedge clk_sys) begin
	hs_d  <= hs_in;
	fclk  <= fclk + 1'd1;
	if (hs_in & ~hs_d) flines <= flines + 1'd1;
	if (ce_pix) begin
		hbl_d <= hbl_in;
		vbl_d <= vbl_in;
		pix_hold <= (hbl_in | vbl_in) ? 18'd0 : {r_in, g_in, b_in};
	end
	if (lstart) begin                          // a line's first pixel
		lin    <= lin_new;
		h40_l[lin_new] <= 1'b1;
		pic_n  <= vstart ? 10'd1 : pic_n + 1'd1;
		if (!vstart && xin[9:0] > pw_n) pw_n <= xin[9:0];
		xin    <= 11'd1;
		inl    <= 1;
	end
	else if (ce_pix && inl && !hbl_in && xin != 11'd1024) xin <= xin + 1'd1;
	if (ce_pix && hbl_in) inl <= 0;
	if (ce_pix && vbl_in) vseen <= 1;
	if (vstart) begin                          // the frame's picture starts
		vseen <= 0;
		f_prev <= fclk; n_prev <= fl_n[31:22];
		fld_prev <= fld_cur; fld_cur <= ~fld_cur;
		pic_l  <= pic_n;
		pw_l   <= pw_n > 10'd100 ? pw_n : 10'd583;
		pw_n   <= 0;
		dbg_frame_clks <= fclk; dbg_md_lines <= flines;
		fclk <= 21'd1; flines <= 0;
		// (NEXTGX4000 0.2) the output locks only to a frame of a sensible
		// length (250-330 lines): a console whose CRTC is not set up yet,
		// or set up oddly, gives frames of any length, and locking to those
		// moved the output's timing every frame: no signal
		if (!first && fl_n[31:22] > 10'd250 && fl_n[31:22] < 10'd330) sync_t <= ~sync_t;
		first <= 0;
	end
end

// ------------------------------------------------------------------ the frame buffer (clk_sys; 0.4)
// Three frames in the SRAM, each 512 lines of 512 words (RGB 5-6-5), from
// word 0x080000 (byte 1 MB; the cartridge is below it).  The console's
// picture is written into one while the output reads another: at each of
// the console's frames the one just written becomes the latest, and the
// output takes the latest at the start of each of its own frames (so a
// frame is shown once or twice: 50 Hz on 60).  The output asks for the
// picture lines a little ahead of where it is (fb_cur from clk_vid); each
// is read into the line buffer (lbuf, its slot the line's number mod 4) in
// place of the console's own lines, and the output side reads it as before.
localparam [20:0] FB0 = 21'h080000;
// words read a line: 352 (the picture is at most 347), or (0.12) the
// widest line of an overscan picture, up to 448
reg  [9:0] FB_W = 10'd352;
always @(posedge clk_sys) FB_W <= pw_l + 10'd2 > 10'd448 ? 10'd448 : pw_l + 10'd2 < 10'd352 ? 10'd352 : pw_l + 10'd2;
reg  [1:0] fb_wb = 0, fb_lb = 1, fb_rb = 2; // written, latest, read
wire [1:0] fb_third = 2'd3 - fb_wb - fb_rb;  // (the three are always 0, 1, 2 between them)
function [20:0] fb_base(input [1:0] b); fb_base = FB0 + {1'b0, b, 18'd0}; endfunction
// the console's pixels, as they go into lbuf in the ordinary mode
wire [8:0] px_line = lstart ? (vstart ? 9'd0 : pic_n[8:0]) : pic_n[8:0] - 1'd1;
wire [8:0] px_x    = lstart ? 9'd0 : xin[8:0];
wire [1:0] px_buf  = vstart ? fb_third : fb_wb;
wire       px_we   = fbm_s && lb_we && px_line < 9'd300;
// a little FIFO of writes (16)
reg [36:0] wq [0:15];
reg  [3:0] wq_w = 0, wq_r = 0;
wire       wq_empty = wq_w == wq_r;
always @(posedge clk_sys) if (px_we) wq[wq_w] <= {fb_base(px_buf) + {3'd0, px_line, px_x}, r_in[5:1], g_in, b_in[5:1]};
// the output's position, from clk_vid: the picture line it is on (held
// steady between toggles), and the start of its frame
reg  [8:0] fb_cur_v = 0;
reg        fb_cur_t = 0, fb_fs_t = 0;
reg  [2:0] cur_ts = 0, fs_ts = 0;
reg  [8:0] cur_s = 0;
reg  [8:0] nf = 0;                          // the next line to fetch
reg  [8:0] fl = 0;                          // the line being fetched
reg  [9:0] fx = 0, rx = 0;                  // words asked for, words come
reg        fetching = 0;
wire       rd_want = fetching && fx != FB_W;
assign fb_req  = !wq_empty || rd_want;
assign fb_we   = !wq_empty;
assign fb_addr = !wq_empty ? wq[wq_r][36:16] : fb_base(fb_rb) + {3'd0, fl, fx[8:0]};
assign fb_wd   = wq[wq_r][15:0];
always @(posedge clk_sys) begin
	fbm_s  <= fb_mode;
	cur_ts <= {cur_ts[1:0], fb_cur_t};
	fs_ts  <= {fs_ts[1:0], fb_fs_t};
	if (cur_ts[2] ^ cur_ts[1]) cur_s <= fb_cur_v;
	if (px_we) wq_w <= wq_w + 1'd1;
	if (vstart && fbm_s) begin fb_lb <= fb_wb; fb_wb <= fb_third; end
	if (fb_ack) begin
		if (!wq_empty) wq_r <= wq_r + 1'd1;
		else fx <= fx + 1'd1;
	end
	if (fb_rvalid) begin
		rx <= rx + 1'd1;
		if (rx == FB_W - 1'd1) fetching <= 0;
	end
	if (fs_ts[2] ^ fs_ts[1]) begin               // the output's frame starts: the latest frame, from its top
		fb_rb <= fb_lb;
		nf <= 0;
	end
	else if (!fetching && nf <= cur_s + 9'd2 && nf < 9'd300) begin
		fl <= nf; nf <= nf + 1'd1;
		fx <= 0; rx <= 0;
		fetching <= 1;
	end
	if (!fbm_s) fetching <= 0;
end
// (5-6-5 back to 6 bits a channel)
assign lbw  = fbm_s ? fb_rvalid : lb_we;
assign lbwa = fbm_s ? {fl[1:0], 1'b0, rx[8:0]} : lb_wa;
assign lbwd = fbm_s ? {fb_rdata[15:11], fb_rdata[15], fb_rdata[10:5], fb_rdata[4:0], fb_rdata[4]} : {r_in, g_in, b_in};

// ------------------------------------------------------------------ output timing (clk_vid)
// (SNESNext 0.16's scheme.)  Every line has one length, 858 clocks at 480p
// (exactly half a console line: clocks_md.v) or 1573 at 720p (a third), and
// a frame has 2 (480p) or 3 (720p) output lines per console line.  The line
// count of the coming frame is the last one of the same field, so the frame
// lock normally finds the counters already right and moves nothing.  A
// frame that is not whole lines (an interlaced one: 262.5) has its
// difference (adj) in one line in the vertical blanking, ADJ_LINE.
reg        m720 = 0;
reg  [1:0] m720_s = 0;
wire [10:0] H_ACT = m720 ? 11'd1280 : 11'd720;
// NEXTMegaCD 0.34 (as NEXTNESLite 0.5): PAL frames (312 / 313 console
// lines, 624 / 626 output lines) can go out as 720x576p 50 Hz: 576 picture
// lines (288 console lines), 858-clock lines (CEA's 864, 0.7 % off: the
// console's line is two of them), syncs at CEA's places.
reg         m576 = 0;
reg         fbm_v = 0;                // (0.4) standard 60 Hz timing (the frame buffer's)
reg         fbp_v = 0;                // (0.14) the frame buffer's read path (also at 50 Hz, for fit)
reg   [1:0] fbp_vs = 0;
reg   [1:0] fbm_vs = 0;
wire [10:0] H_SS  = m720 ? (fbm_v ? 11'd1390 : 11'd1328) : m576 ? 11'd732 : 11'd736;
wire [10:0] H_SE  = m720 ? (fbm_v ? 11'd1430 : 11'd1368) : m576 ? 11'd796 : 11'd798;
wire [10:0] H_TOT = m720 ? (fbm_v ? 11'd1650 : 11'd1573) : 11'd858;
wire [9:0]  V_ACT = m720 ? 10'd720  : m576 ? 10'd576 : 10'd480;
wire [9:0]  V_SS  = m720 ? 10'd725  : m576 ? 10'd581 : 10'd489;
wire [9:0]  V_SE  = m720 ? 10'd730  : m576 ? 10'd586 : 10'd495;
wire [9:0]  ADJ_LINE = m720 ? 10'd722 : m576 ? 10'd578 : 10'd482;
localparam X0_480 = 11'd8;            // 480p: 704 pixels from x = 8

reg [10:0] h = 0;
reg  [9:0] v = 0;
reg  [9:0] n_cur = 10'd262;           // console lines in the coming frame
// (v_tot follows the mode at once: with no game running there is no lock to
// set it, and a 480p count at 720p never reaches the picture's end or the
// vsync: 0.12's first build showed no picture in 720p before a game ran)
wire [9:0] v_tot = fbm_v ? (m720 ? 10'd750 : 10'd525) : m720 ? n_cur + {n_cur[8:0], 1'b0} : {n_cur[8:0], 1'b0};
reg  [2:0] sync_s = 0;
reg [10:0] m_out = 0;
reg [10:0] h_len = 11'd858;           // this line
reg signed [7:0] adj = 0;             // clocks added to the frame (see above)

// per field: the last frame's master clocks and lines
reg [20:0] tf [0:1];
reg  [9:0] tn [0:1];
reg  [1:0] tvalid = 0;
reg [20:0] f_in_s = 0;
reg  [9:0] n_in_s = 0;
reg        fp_s = 0, fc_s = 0, pal_s = 0, bd_s = 0;
reg  [9:0] picl_s = 10'd240;
reg  [9:0] pw_s = 10'd320;              // (0.12) the picture's width, at the lock
initial begin tf[0] = 0; tf[1] = 0; tn[0] = 0; tn[1] = 0; end

// T = (F x NUM + carry) / DEN output clocks for the coming frame (restoring
// division, one bit per clock), then adj = T - v_tot x H_TOT.  NUM / DEN:
// (the ratio clk_vid / clk_sys, below)
reg  [5:0] dv_step = 0;
reg  [1:0] dv_phase = 0;              // 0 idle, 1 dividing, 3 start
reg [32:0] dv_num = 0, dv_rem = 0;
reg [32:0] dv_q = 0;
reg [32:0] dv_den = 0;
reg [12:0] carry = 0;                 // remainder of the division, carried on
reg [20:0] t_nom = 0;                 // v_tot x H_TOT (quasi-static)
// (NEXTGX4000 0.6) the clocks' true ratios: clk_sys is 27 MHz x 287 / 360
// (clocks_msx.v), so 720p's 74.25 MHz (27 x 11 / 4) is 990 / 287 of it and
// 480p's 27 MHz 360 / 287.  0.5 and before used 4719 / 4096 and 429 / 1024
// (a console line exactly 3 x 1573 or 2 x 858 output clocks), which is
// 1.5 in 100,000 out: the frame drifted about 22 clocks a frame, so every
// frame's lock moved h on an output line near the top of the picture, a
// short line there that made the monitor's top lines flicker
wire [12:0] NUM = m720 ? 13'd990 : 13'd360;
wire [12:0] DEN = 13'd287;
wire [33:0] dv_try = {dv_rem[31:0], dv_num[32]} - {1'b0, dv_den};

// output line 0 shows console picture line -top (top = 8 in 224-line mode,
// so it sits in the middle of 240); the lock is when the first picture line
// starts.  That line is complete one console line later; output line 0
// comes 2 output lines after that.  (v is set a clock after the lock,
// with the coming frame's line count and mode: v_tot changes from frame to
// frame in interlace.)
// With the border on, the picture's first line is the border's: top is then
// negative (lines skipped) to show the middle 240 of NTSC 243 / 259 and PAL
// 288 / 294 (V28 / V30).
// (576p: 288 console lines shown: V28 32 down, V30 24; with the border PAL
// V28's 288 all, V30's 294 less 3 at the top)
// (centred: (240 - picture lines) / 2, or 288 at 576p; negative leaves lines
// out at the top)
wire [10:0] top_w  = ({1'b0, m576 ? 10'd288 : 10'd240} - {1'b0, picl_s});
// (0.14: moved down by the menu's up-down, in console lines; back in after
// 0.8 took it out while HDMI's loss in 0.7 was found: that was the 15 kHz
// block, 0.12)
reg  [27:0] pos_v = 0, pos_v1 = 0;
always @(posedge clk_vid) begin pos_v1 <= pos; pos_v <= pos_v1; end
// (0.12) fit: a picture taller than 240 lines fills the 720 (top 0)
reg        fit_s = 0, fitv = 0;
wire       fitm = fit_s & fbp_v & m720;   // (0.14: at 50 Hz too)
always @(posedge clk_vid) begin fit_s <= fit; fitv <= fitm && picl_s > 10'd240; end
wire [9:0] top    = (fitv ? 10'd0 : top_w[10:1]) + {{3{pos_v[13]}}, pos_v[13:7]};
wire [9:0] k      = m720 ? 10'd3 : 10'd2;

always @(posedge clk_vid) begin
	m720_s   <= {m720_s[0], mode720};
	m720     <= m720_s[1];
	fbm_vs   <= {fbm_vs[0], fb_mode & hz60 & ~rgb15k};
	fbm_v    <= fbm_vs[1];
	fbp_vs   <= {fbp_vs[0], fb_mode & ~rgb15k};
	fbp_v    <= fbp_vs[1];
	m576     <= !m720 && !rgb15k && pal576 && n_cur > 10'd280 && !fbm_v;
	sync_s   <= {sync_s[1:0], sync_t};
	t_nom    <= v_tot * H_TOT;

	// the division
	if (dv_phase == 2'd1) begin
		if (!dv_try[33]) begin dv_rem <= dv_try[32:0]; dv_q <= {dv_q[31:0], 1'b1}; end
		else begin dv_rem <= {dv_rem[31:0], dv_num[32]}; dv_q <= {dv_q[31:0], 1'b0}; end
		dv_num  <= {dv_num[31:0], 1'b0};
		dv_step <= dv_step + 1'd1;
		if (dv_step == 6'd32) begin : done
			reg [32:0] q;
			reg [21:0] d;
			q = dv_try[33] ? {dv_q[31:0], 1'b0} : {dv_q[31:0], 1'b1};
			carry <= dv_try[33] ? {dv_rem[11:0], dv_num[32]} : dv_try[12:0];
			d = q[21:0] - {1'b0, t_nom};
			// (a frame within 60 clocks of whole lines; else nothing, and
			// the lock puts it right)
			if (q[32:22] == 0 && ($signed(d) < 22'sd60) && ($signed(d) > -22'sd60)) adj <= d[7:0];
			else begin adj <= 0; carry <= 0; end
			dv_step  <= 0;
			dv_phase <= 0;
		end
	end

	if (h == h_len - 1'd1) begin : line_end
		reg [9:0] nl;
		nl = (v >= v_tot - 1'd1) ? 10'd0 : v + 1'd1;
		h <= 0;
		v <= nl;
		h_len <= (nl == ADJ_LINE && !fbm_v) ? H_TOT + {{3{adj[7]}}, adj} : H_TOT;
	end
	else h <= h + 1'd1;
	if (h == h_len - 1'd1) m_out <= m_out + 1'd1;

	if (sync_s[2] ^ sync_s[1]) begin
		// (the input side's frame values are stable until its next frame)
		f_in_s <= f_prev; n_in_s <= n_prev;
		fp_s <= fld_prev; fc_s <= fld_cur; picl_s <= (pic_l > 10'd300 || pic_l < 10'd100) ? 10'd240 : pic_l; pw_s <= pw_l;
		pal_s <= n_prev > 10'd290; bd_s <= border;
		tf[fld_prev] <= f_prev; tn[fld_prev] <= n_prev;
		tvalid[fld_prev] <= 1'b1;
		dbg_lock_v <= v; dbg_out_lines <= m_out; m_out <= 0;
		// normally v and h are already right here; only a change of frame
		// length (or the start) moves them (v: the next clock)
		if (!fbm_v) begin
			if (h > 11'd7 || h < 11'd1) h <= 11'd4;
			dv_phase <= 2'd3;              // start the sum next clock
		end
	end
	else if (dv_phase == 2'd3) begin
		// the coming frame is of field fc_s: its last length, else the one
		// just measured
		begin : start
			reg [20:0] f;
			reg [9:0]  n, vt;
			reg [10:0] lr;
			f = tvalid[fc_s] ? tf[fc_s] : f_in_s;
			n = tvalid[fc_s] ? tn[fc_s] : n_in_s;
			if (!(n > 10'd250 && n < 10'd330)) n = 10'd262;   // no sensible frame (or interlace's 525 as one)
			vt = m720 ? n + {n[8:0], 1'b0} : {n[8:0], 1'b0};
			n_cur <= n;
			lr = {1'b0, vt} - {1'b0, k} + (m720 ? {top[9], top} + {top, 1'b0} : {top, 1'b0}) - 11'd2;
			v  <= (lr >= {1'b0, vt}) ? lr[9:0] - vt : lr[9:0];
			dv_num  <= {12'd0, f} * {20'd0, NUM} + {20'd0, carry};
			dv_den  <= {20'd0, DEN};
			dv_rem  <= 0; dv_q <= 0; dv_step <= 0;
		end
		dv_phase <= 2'd1;
	end
end

// the source line: 720p v/3, 480p v/2, minus top
reg  [9:0] vq = 0;
reg  [1:0] vr = 0;
reg  [9:0] v_prev = 0;
reg        v_ok = 0;
// (0.12) fit: picl_s source lines over 720 output lines, by an accumulator
reg  [10:0] facc = 0;
wire [10:0] fnext = facc + {1'b0, picl_s};
wire        flast = fnext >= 11'd720;          // this output line is its source line's last
always @(posedge clk_vid) begin
	v_prev <= v;
	if (v != v_prev) begin
		if (v == 10'd0) begin vq <= 0; vr <= 0; facc <= 0; v_ok <= 1; end
		else if (v == v_prev + 1'd1) begin
			if (fitv) begin
				if (flast) begin facc <= fnext - 11'd720; vq <= vq + 1'd1; end else facc <= fnext;
			end
			else if (vr == k[1:0] - 1'd1) begin vr <= 0; vq <= vq + 1'd1; end else vr <= vr + 1'd1;
		end
		else v_ok <= 0;                   // the frame lock jumped: blank until line 0
	end
end
wire [10:0] src_s = {1'b0, vq} - {top[9], top};          // signed: < 0 above the picture
wire        src_in = !src_s[10] && src_s[9:0] < picl_s;
wire  [1:0] src_line = src_s[1:0];
// (0.4) to the frame buffer's fetcher: the picture line the output is on
// (0 above the picture and in the vertical blanking), and its frame start
// (the blanking's start: the next frame's first lines are fetched in it)
reg [9:0] v_fs = 0;
always @(posedge clk_vid) begin
	v_fs <= v;
	if (v != v_fs && v == V_ACT) fb_fs_t <= ~fb_fs_t;
	// (0.7) a few clocks into the line, once vq has followed v: at h = 0 of
	// a frame's first line vq was still the last frame's (245 for a
	// 232-line picture), the fetcher took that for the line the output was
	// on and fetched lines 3 and 4 at once, and line 4 went into line 0's
	// slot before it was shown: flickering lines at the top in 60 Hz mode
	if (h == 11'd4) begin : pub
		reg [8:0] c;
		c = (src_s[10] || v >= V_ACT) ? 9'd0 : src_s[8:0];
		if (c != fb_cur_v) begin fb_cur_v <= c; fb_cur_t <= ~fb_cur_t; end
	end
end

// the pixel: a step of NX/DENX source pixels per output pixel from x = X0,
// SKIP source pixels in (a picture wider than the screen is cropped evenly).
// H40 (320) and H32 (256) fill the same width: 480p 704 wide (5/11, 4/11),
// 720p 1024 (5/16, 4/16), 720p 4:3 896 (5/14, 4/14); narrow H32 keeps H40's
// pixel (5/..); sharp 720p is whole pixels (1/4, H32 1/5).  The border adds
// 27 pixels (H40 347, H32 283).  (The table: /tmp/tab.py in the notes.)
reg         a43 = 0, h40_o = 0, shp = 0, nar = 0, bdo = 0;
always @(posedge clk_vid) begin a43 <= aspect43; h40_o <= h40_l[src_line]; shp <= sharp; nar <= narrow; bdo <= bd_s; end
// NEXTMSX: the source is always the 583 high-resolution pixels of a line.
// Without the border: the middle 512 (36 in), over 704 at 480p (8/11), 1024
// at 720p (1/2: two output pixels each, sharp) or 896 with 4:3 (4/7).  With
// it: 480p 4/5 (576 of them over 720), 720p all 583 over 1166 (1/2) or 991
// with 4:3 (10/17).
reg   [4:0] t_nx, t_den;
reg   [5:0] t_skip;
reg  [10:0] t_x0, t_xw;
always @* begin
	case ({a43 & m720, m720, bdo})
	3'b000: begin t_nx = 5'd8;  t_den = 5'd11; t_x0 = 11'd8;   t_xw = 11'd704;  t_skip = 6'd36; end
	3'b001: begin t_nx = 5'd4;  t_den = 5'd5;  t_x0 = 11'd0;   t_xw = 11'd720;  t_skip = 6'd4;  end
	3'b010: begin t_nx = 5'd1;  t_den = 5'd2;  t_x0 = 11'd128; t_xw = 11'd1024; t_skip = 6'd36; end
	3'b011: begin t_nx = 5'd1;  t_den = 5'd2;  t_x0 = 11'd57;  t_xw = 11'd1166; t_skip = 6'd0;  end
	3'b110: begin t_nx = 5'd4;  t_den = 5'd7;  t_x0 = 11'd192; t_xw = 11'd896;  t_skip = 6'd36; end
	3'b111: begin t_nx = 5'd10; t_den = 5'd17; t_x0 = 11'd144; t_xw = 11'd991;  t_skip = 6'd0;  end
	default: begin t_nx = 5'd8; t_den = 5'd11; t_x0 = 11'd8;   t_xw = 11'd704;  t_skip = 6'd36; end
	endcase
end
reg  [10:0] NX = 11'd5, DENX = 11'd11;
reg   [5:0] SKIP = 0;
reg  [10:0] XW = 11'd704, X0S = 11'd7;
// (0.6, 0.14: the start moved by the menu's left-right, 2 output pixels a
// step at 480p, 3 at 720p (about one console pixel); a start left of the
// line's first pixel begins counting in the line before, in its blanking)
reg  signed [12:0] X0 = 13'sd8;
wire signed [12:0] xsh = m720 ? $signed({{6{pos_v[6]}}, pos_v[6:0]}) * 13'sd3 : $signed({{5{pos_v[6]}}, pos_v[6:0], 1'b0});
wire signed [12:0] x0n = $signed({2'b00, t_x0}) + xsh;
// (0.12) fit: the picture's width pw_s scaled to OW = pw_s x F / lines,
// lines at least 240, F 665 at 4:3 (a 50 Hz TV's pixel shape, 0.923, x 720)
// or 886 wide; at most 1280, centred.  A divider, once a frame.
reg  [10:0] ow = 11'd886;
reg  [19:0] od_num = 0, od_q = 0;
reg  [19:0] od_rem = 0;
reg   [4:0] od_i = 0;
reg   [9:0] od_den = 10'd240;
reg         od_run = 0;
reg   [2:0] fsync_d = 0;
always @(posedge clk_vid) begin
	fsync_d <= {fsync_d[1:0], sync_s[2] ^ sync_s[1]};
	if (fsync_d[2]) begin
		od_num <= {10'd0, pw_s} * (a43 ? 20'd665 : 20'd886);
		od_den <= picl_s > 10'd240 ? picl_s : 10'd240;
		od_rem <= 0; od_q <= 0; od_i <= 0; od_run <= 1;
	end
	else if (od_run) begin : step
		reg [20:0] t;
		t = {od_rem, od_num[19]} - {11'd0, od_den};
		if (!t[20]) begin od_rem <= t[19:0]; od_q <= {od_q[18:0], 1'b1}; end
		else begin od_rem <= {od_rem[18:0], od_num[19]}; od_q <= {od_q[18:0], 1'b0}; end
		od_num <= {od_num[18:0], 1'b0};
		od_i <= od_i + 1'd1;
		if (od_i == 5'd19) begin
			od_run <= 0;
			ow <= (!t[20] ? {od_q[18:0], 1'b1} : {od_q[18:0], 1'b0}) > 20'd1280 ? 11'd1280
			    : (!t[20] ? {od_q[9:0], 1'b1} : {od_q[9:0], 1'b0});
		end
	end
end
wire signed [12:0] x0f = $signed({2'b00, (11'd1280 - ow) >> 1}) + xsh;
always @(posedge clk_vid) begin
	if (fitm) begin
		NX <= {1'b0, pw_s}; DENX <= ow; X0 <= x0f; XW <= ow; SKIP <= 0;
		X0S <= (x0f <= 13'sd0) ? h_len - 1'd1 + x0f[10:0] : x0f[10:0] - 1'd1;
	end
	else begin
		NX <= {6'd0, t_nx}; DENX <= {6'd0, t_den}; X0 <= x0n; XW <= t_xw; SKIP <= t_skip;
		X0S <= (x0n <= 13'sd0) ? h_len - 1'd1 + x0n[10:0] : x0n[10:0] - 1'd1;
	end
end
reg  [10:0] hx = 0;
reg   [9:0] sx = 0;
always @(posedge clk_vid) begin
	if (h == X0S) begin hx <= 0; sx <= {4'd0, SKIP}; end
	else if (hx + NX >= DENX) begin hx <= hx + NX - DENX; sx <= sx + 1'd1; end
	else hx <= hx + NX;
end
wire signed [12:0] h_s = $signed({2'b00, h});
wire        in_x   = (h_s >= X0) && (h_s < X0 + $signed({2'b00, XW}));
wire  [9:0] sample = sx;

reg  [17:0] pix12, pprev = 0;
reg         first1 = 0;                // (0.7) pix12 is the line's first pixel: no blend
reg  [1:0]  blank_vs = 0;
wire       blank_v = blank_vs[1];
always @(posedge clk_vid) blank_vs <= {blank_vs[0], blank};
reg   [9:0] smp_d = 0;
reg         de0 = 0, hs0 = 0, vs0 = 0, odd0 = 0, pic0 = 0;
always @(posedge clk_vid) begin
	pix12 <= lbuf[{src_line, sample}];
	first1 <= sample == {4'd0, SKIP};
	smp_d <= sample;
	if (sample != smp_d) pprev <= pix12;   // the source pixel before this one
	de0  <= (h < H_ACT) && (v < V_ACT);
	pic0 <= in_x && src_in && v_ok && !blank_v;
	hs0  <= (h >= H_SS) && (h < H_SE);
	// (CEA-861: the vsync edges coincide with an hsync's leading edge)
	if (h == H_SS) vs0 <= (v >= V_SS) && (v < V_SE);
	odd0 <= fitv ? flast : m720 ? (vr == 2'd2) : vr[0];
end

// 4 bits to 8, then scanlines on the last line of each group
reg  [1:0] sl_p = 0;
always @(posedge clk_vid) sl_p <= scanlines;
function [7:0] dim(input [7:0] c, input [1:0] s);
	case (s)
		2'd1: dim = c - {2'b00, c[7:2]};
		2'd2: dim = {1'b0, c[7:1]};
		2'd3: dim = {2'b00, c[7:2]};
		default: dim = c;
	endcase
endfunction

reg  [23:0] rgb1;
reg         bl_s = 0;
always @(posedge clk_vid) bl_s <= blend;
// composite blend: the mean of the pixel and the one before, 8 bits
function [7:0] mix(input [5:0] a, input [5:0] b);
	reg [6:0] t;
	begin t = a + b; mix = {t, 1'b0} + {6'd0, t[6:5]}; end
endfunction
// (0.7) not the line's first pixel: its "one before" was the last line's
// last read, a line of odd colours down the picture's edge
wire        bl_on = bl_s && !first1;
wire  [7:0] c_r = bl_on ? mix(pix12[17:12], pprev[17:12]) : x8(pix12[17:12]);
wire  [7:0] c_g = bl_on ? mix(pix12[11:6],  pprev[11:6])  : x8(pix12[11:6]);
wire  [7:0] c_b = bl_on ? mix(pix12[5:0],   pprev[5:0])   : x8(pix12[5:0]);
reg         de1 = 0, hs1 = 0, vs1 = 0;
always @(posedge clk_vid) begin
	rgb1 <= !(de0 && pic0) ? 24'd0 : odd0 ? {dim(c_r, sl_p), dim(c_g, sl_p), dim(c_b, sl_p)} : {c_r, c_g, c_b};
	de1 <= de0; hs1 <= hs0; vs1 <= vs0;
end

// ------------------------------------------------------------------ 15 kHz RGB
// The console's own picture, sampled in clk_pix.  In RGB mode the menu goes
// on this signal instead (HDMI keeps the 480p picture without it).
// (0.12) the 15 kHz picture's position, applied to the console's signals
// before the block below (so its output, and the HDMI side, are as in 0.5:
// 0.6 put the delay after it and HDMI went black).  Left-right: the
// picture is delayed 202 clocks and the syncs 202 - 4 x the setting (4
// clocks a step, about a console pixel).  Up-down: the vertical sync is put
// that many lines earlier (picture down) or later (up), from the last
// frame's line count, at a line's sync.
reg  [27:0] pos_p = 0, pos_p1 = 0;
reg   [8:0] wp15 = 0;
reg   [8:0] sdel = 9'd202;
reg  [18:0] pbuf [0:511];
reg   [1:0] sbuf [0:511];
reg  [18:0] pq = 0;             // {blank, pixel}
reg   [1:0] sq = 0;             // {hs, vs}
reg         vbl_l15 = 1;        // (0.69) the vertical blanking as it was at the line's sync
reg         hs_raw_q = 0;
always @(posedge clk_pix) begin
	pos_p1 <= pos; pos_p <= pos_p1;
	sdel   <= 9'd202 - {pos_p[20], pos_p[20:14], 1'b0} - {pos_p[20], pos_p[20:14], 1'b0};
	// (0.69) a line counts as picture only if the vertical blanking was
	// already over at its sync (see below)
	hs_raw_q <= hs_in;
	if (hs_in & ~hs_raw_q) vbl_l15 <= vbl_in;
	wp15   <= wp15 + 1'd1;
	pbuf[wp15] <= {hbl_in | vbl_in | vbl_l15, pix_hold};
	pq <= pbuf[wp15 - 9'd202];
	sbuf[wp15] <= {hs_in, vs_in};
	sq <= sbuf[wp15 - sdel];
end
wire signed [7:0] voff15 = {pos_p[27], pos_p[27:21]};
reg         hs_q = 0, vs_q = 0, vs_m = 0;
reg   [8:0] lc15 = 0, tot15 = 9'd262, vst15 = 0;
reg   [3:0] vlen15 = 4'd3, vcnt15 = 0, vleft15 = 0;
always @(posedge clk_pix) begin
	hs_q <= sq[1]; vs_q <= sq[0];
	if (sq[0] & ~vs_q) begin                     // the console's frame starts: line 0
		tot15 <= (lc15 > 9'd200) ? lc15 : 9'd262;
		lc15 <= 0; vcnt15 <= 0;
	end
	else if (sq[1] & ~hs_q) begin
		lc15 <= lc15 + 1'd1;
		if (vs_q && vcnt15 != 4'd15) vcnt15 <= vcnt15 + 1'd1;
	end
	if (~sq[0] & vs_q) vlen15 <= (vcnt15 == 0) ? 4'd1 : vcnt15;
	vst15 <= voff15[7] ? {2'b00, -voff15[6:0]} : tot15 - {2'b00, voff15[6:0]};
	if (voff15 == 0) vs_m <= sq[0];
	else if (sq[1] & ~hs_q) begin
		if ((sq[0] & ~vs_q ? 9'd0 : lc15 + 1'd1) == vst15) begin vs_m <= 1; vleft15 <= vlen15; end
		else if (vs_m) begin
			if (vleft15 <= 4'd1) vs_m <= 0;
			vleft15 <= vleft15 - 1'd1;
		end
	end
end

reg  [17:0] p15_s = 0;
reg  [2:0] c15_s = 0;          // {blank, hs, vs}
reg  [23:0] rgb15 = 0;
reg         de15 = 0, hs15 = 0, vs15 = 0, sel15 = 0, hs_q15 = 0;
reg  [12:0] idle15 = 13'h1FFF;
reg  [10:0] h15 = 0;
reg   [8:0] v15 = 0;
always @(posedge clk_pix) begin
	sel15 <= rgb15k;
	p15_s <= pq[17:0];
	// (0.69) a line counts as picture only if the vertical blanking was
	// already over at its sync: the VDP ends it a little before the line
	// does, which made a sliver of picture ahead of the first line. The menu
	// (osd.v) took the sliver for a frame's start and the first line for
	// another, and with the wrong one of the two it measured a frame of one
	// line and never drew itself (15 kHz only; which one was chance, and a
	// console reset could turn it over).  (0.12: vbl_l15 is taken above,
	// before the position's delay.)
	c15_s <= {pq[18], hs_q, vs_m};
	// black outside the picture: a TV takes its black level from the back
	// porch, so colour there darkens everything
	// no console picture (not running yet): a 15 kHz frame of our own, so
	// the menu is still there
	hs_q15 <= c15_s[1];
	if (c15_s[1] & ~hs_q15) idle15 <= 0;
	else if (idle15 != 13'h1FFF) idle15 <= idle15 + 1'd1;
	if (h15 == 11'd1715) begin h15 <= 0; v15 <= (v15 == 9'd261) ? 9'd0 : v15 + 1'd1; end
	else h15 <= h15 + 1'd1;
	if (idle15 == 13'h1FFF) begin
		rgb15 <= 24'd0;
		de15  <= (h15 >= 11'd330) && (h15 < 11'd1690) && (v15 >= 9'd20) && (v15 < 9'd260);
		hs15  <= h15 < 11'd127;
		vs15  <= v15 < 9'd3;
	end
	else begin
		rgb15 <= (c15_s[2] | blank) ? 24'd0 : {x8(p15_s[17:12]), x8(p15_s[11:6]), x8(p15_s[5:0])};
		de15  <= ~c15_s[2];
		hs15  <= c15_s[1];
		vs15  <= c15_s[0];
	end
end

// the menu's input: the HDMI/VGA picture, or the 15 kHz one in RGB mode
reg  [23:0] rgb_o = 0;
reg         de_o = 0, hs_o = 0, vs_o = 0;
always @(posedge clk_vid) begin
	rgb_o <= sel15 ? rgb15 : rgb1;
	de_o  <= sel15 ? de15  : de1;
	hs_o  <= sel15 ? hs15  : hs1;
	vs_o  <= sel15 ? vs15  : vs1;
end

// ------------------------------------------------------------------ OSD
wire [23:0] rgb2;
wire        de2, hs2, vs2;
osd osd
(
	.clk_sys   (clk_sys),
	.io_osd    (io_osd),
	.io_strobe (io_strobe),
	.io_din    (io_din),
	.clk_video (clk_vid),
	.din       (rgb_o),
	.de_in     (de_o),
	.vs_in     (vs_o),
	.hs_in     (hs_o),
	.dout      (rgb2),
	.de_out    (de2),
	.vs_out    (vs2),
	.hs_out    (hs2),
	.osd_status()
);

// VGA: the same 480p signal, syncs negative; or 15 kHz RGB with composite
// sync on the hsync pin (vsync pin high), as the Next does in RGB mode.  In
// 720p mode the VGA connector is off (the Next's VGA DAC path is made for
// clocks around 27 MHz); its pins are clocked by the 480p clock.
always @(posedge clk_vid) begin
	{vga_r, vga_g, vga_b} <= (de2 && !m720) ? rgb2 : 24'd0;
	vga_hs <= m720 ? 1'b1 : sel15 ? ~(hs2 ^ vs2) : ~hs2;
	vga_vs <= m720 ? 1'b1 : sel15 ? 1'b1 : ~vs2;
end

// ------------------------------------------------------------------ audio into clk_vid
reg        smp_t = 0;
reg [31:0] smp;
always @(posedge clk_sys) if (pcm_ce) begin smp <= {pcm_l, pcm_r}; smp_t <= ~smp_t; end

reg  [2:0] smp_s = 0;
reg [31:0] smp_pix;
always @(posedge clk_vid) begin
	smp_s <= {smp_s[1:0], smp_t};
	if (smp_s[2] ^ smp_s[1]) smp_pix <= smp;
end

// 48 kHz from 27.000 MHz: add 16, wrap at 9000; from 74.250 MHz (720p):
// wrap at 24750 (both exactly 48000 Hz)
reg [14:0] acc = 0;
reg        audio_ce = 0;
wire [14:0] acc_wrap = m720 ? 15'd24750 : 15'd9000;
always @(posedge clk_vid) begin
	audio_ce <= 0;
	if (acc >= acc_wrap - 15'd16) begin acc <= acc + 15'd16 - acc_wrap; audio_ce <= 1; end
	else acc <= acc + 15'd16;
end

// ------------------------------------------------------------------ TMDS
reg [3:0] rst_pix = 4'hF;
reg       m720_q = 0;
always @(posedge clk_vid or posedge rst)
	if (rst) begin rst_pix <= 4'hF; m720_q <= 0; end
	else begin
		m720_q <= m720;
		// a change of mode resets the transmitter and the serialisers too
		rst_pix <= (m720_q != m720) ? 4'hF : {rst_pix[2:0], 1'b0};
	end

// HDMI: the 480p picture with the menu; in 15 kHz RGB mode the menu is on the
// RGB picture, so HDMI keeps the 480p picture without it
reg [23:0] h_rgb = 0;
reg        h_de = 0, h_hs = 0, h_vs = 0;
always @(posedge clk_vid) begin
	h_rgb <= sel15 ? (de1 ? rgb1 : 24'd0) : (de2 ? rgb2 : 24'd0);
	h_de  <= sel15 ? de1 : de2;
	// (wire level: 480p syncs negative, 720p positive)
	h_hs  <= sel15 ? ~hs1 : m720 ? hs2 : ~hs2;
	h_vs  <= sel15 ? ~vs1 : m720 ? vs2 : ~vs2;
end

wire [9:0] tmds0, tmds1, tmds2;
// (VIDEO_RATE sizes the audio clock counter: the faster of the two)
hdmi_tx #(.VIDEO_RATE(74.25E6), .VIDEO_RATE_HZ(74250000), .AUDIO_RATE(48000), .VIC(2)) tx
(
	.clk     (clk_vid),
	.vic     (m720 ? 7'd4 : m576 ? 7'd17 : 7'd2),
	.reset   (rst_pix[3]),
	.rgb_in  (h_rgb),
	.de_in   (h_de),
	.hs_in   (h_hs),
	.vs_in   (h_vs),
	.audio_ce(audio_ce),
	.audio_l (smp_pix[31:16]),
	.audio_r (smp_pix[15:0]),
	.dvi_mode(dvi_mode),
	.tmds0   (tmds0),
	.tmds1   (tmds1),
	.tmds2   (tmds2)
);

// serialiser (SNESNext 0.14, as PCENext 0.9): the Next core's own scheme,
// as AmigaNext and hdmi_out_xilinx_a7.vhd in the Next core: the 5x clock
// shifts two bits a clock into ODDRs.  (0.12 and 0.13 used OSERDESE2 10:1 at
// 720p's 371.25 MHz and a KOORUI monitor showed no signal; PCENext 0.9, with
// the same clocks and 720p timing on this scheme, works on it.)  clk_x5 and
// clk_vid come from the same PLL, in phase, so the words cross as related
// clocks.
//
// 0.29, two changes for a KOORUI monitor that stays black when 720p is chosen
// in the menu after 480p (720p from power-on works, and so does the bench):
//
// - a change between 480p and 720p takes the signal away for 2.3 s (all four
//   pairs held still, the clock too).  The pixel clock otherwise goes from
//   one rate to the other without a gap, and a monitor that has settled on
//   480p may never look at the new mode.  (0.27 tried 0.4 s, which that
//   monitor rode through.)
//
// - the word is taken into the shift register at a fixed place, three of
//   the fast clocks after the pixel clock's edge.  It used to be wherever
//   the count of five happened to stand after the two clock switches had
//   changed over, which could be on the pixel clock's edge itself: allowed
//   by the timing report, but with nothing to spare at 371 MHz.  ph_t turns
//   over with every pixel; the fast clock sees it change one clock after the
//   pixel clock's edge and sets the count from that.
reg  [1:0] mq_s = 0;
reg        mq_q = 0, mute = 0;
reg [26:0] mute_c = 0;
always @(posedge clk_sys) begin
	mq_s <= {mq_s[0], mode720};
	mq_q <= mq_s[1];
	if (mq_q != mq_s[1]) begin mute <= 1; mute_c <= 0; end
	else if (mute) begin mute_c <= mute_c + 1'd1; if (mute_c == 27'd49500000) mute <= 0; end   // 2.3 s at 21.5 MHz
end
reg ph_t = 0;
always @(posedge clk_vid) ph_t <= ~ph_t;
`ifndef SIM
(* ASYNC_REG = "TRUE" *) reg [1:0] mute_x = 0;
always @(posedge clk_x5) mute_x <= {mute_x[0], mute};
reg       ph_a = 0, ph_b = 0;
reg [2:0] mod5 = 0;
reg [9:0] sh_r = 0, sh_g = 0, sh_b = 0, sh_c = 0;
always @(posedge clk_x5) begin
	ph_a <= ph_t;
	ph_b <= ph_a;
	if (mod5[2]) begin
		mod5 <= 0;
		sh_r <= mute_x[1] ? 10'd0 : tmds2;
		sh_g <= mute_x[1] ? 10'd0 : tmds1;
		sh_b <= mute_x[1] ? 10'd0 : tmds0;
		sh_c <= mute_x[1] ? 10'd0 : 10'b0000011111;
	end
	else begin
		mod5 <= mod5 + 1'd1;
		sh_r <= {2'b00, sh_r[9:2]};
		sh_g <= {2'b00, sh_g[9:2]};
		sh_b <= {2'b00, sh_b[9:2]};
		sh_c <= {2'b00, sh_c[9:2]};
	end
	if (ph_a != ph_b) mod5 <= 3'd4;      // two clocks after the pixel clock's edge: the word is taken on the next
end

wire [1:0] bits [0:3];
assign bits[0] = sh_b[1:0];
assign bits[1] = sh_g[1:0];
assign bits[2] = sh_r[1:0];
assign bits[3] = sh_c[1:0];

genvar i;
generate for (i = 0; i < 4; i = i + 1) begin : ser
	wire q;
	ODDR #(.DDR_CLK_EDGE("SAME_EDGE"), .INIT(1'b0), .SRTYPE("ASYNC")) oddr
		(.Q(q), .C(clk_x5), .CE(1'b1), .D1(bits[i][0]), .D2(bits[i][1]), .R(1'b0), .S(1'b0));
	OBUFDS #(.IOSTANDARD("TMDS_33")) obuf (.I(q), .O(tmds_p[i]), .OB(tmds_n[i]));
end endgenerate
`else
assign tmds_p = 4'd0;
assign tmds_n = 4'hF;
`endif

endmodule
