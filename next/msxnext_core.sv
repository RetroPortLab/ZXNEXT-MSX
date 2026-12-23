// NEXTMSX core: the MSX2+ (rtl/msx2p.sv) with the Next's I/O.  The shell is
// NEXTGX4000's (gx4000next_core.v, from NEXT7800): the control CPU and its
// firmware, the pads (next_joystick, Start + Z for the menu), the sound's
// low-pass and jack DAC; with NEXTOric's two-slot SRAM sequencer on clk_mem.
//
// Clocks: clk_sys is 21.525 MHz (clocks_msx.v: the VDP's 21.477 MHz, 0.22 %
// fast, so that an MSX line is two 480p lines or three 720p lines); clk_mem
// is four times it and in phase.
//
// core_cfg (control CPU register 0x1C):
//   [0]     run (0 holds the MSX in reset)
//   [2:1]   the CPU's speed: 0 3.58, 1 5.37, 2 7.16, 3 10.74 MHz
//   [3]     the frame rate is the menu's (else the program's own)
//   [4]     ... 50 Hz (else 60)
//   [5]     the Kanji font is loaded
//   [6]     MSX-MUSIC
//   [7]     the second PSG
//   [8]     port F4 reads inverted (as the main ROM expects)
//   [10:9]  the mouse: 0 none, 1 in joystick port 1, 2 in port 2
//   [11]    Mega Drive pads (else Atari sticks)
//   [12]    player 1 on the right-hand port
//   [14:13] low-pass: 0 off, 1 light, 2 strong
//   [15]    the mouse is Arkanoid's paddle (in the port [10:9] says)
//   [16]    the pads held off (the menu is open)
//   [17]    the border shown
//   [18]    the disk interface's registers: 0 at 7FB8 (National, Panasonic),
//           1 at 7FF8 (Sony, Philips)
//   [19]    cold start (with run 0): the main ROM's "started before" flag cleared
//   [20]    paused (the menu is open, with "pause with the menu" on)
// core_cfg2 (0x2D): a job for each pad button, 4 bits each: B, C, Z, Y, X,
//   A, Start, Mode (bits 3:0 = B): 0 none, 1 trigger A, 2 trigger B, 3 pause,
//   5 reset
// core_cfg3, 4, 5 (0x2E-0x30): the MSX keyboard, a bit a key (1 = pressed):
//   rows 0-3, 4-7, 8-10 of its matrix, 8 keys a row.  The firmware turns the
//   Next's and the PS/2 keyboard's keys into these (the keyboard layouts are
//   its tables).  core_cfg5 [31:24]: cartridge 2's size mask
// core_cfg6 (0x31): the mouse's packets as MiSTer's ps2_mouse
// core_cfg8 (0x33): [11:0] player 1's joystick bits from the keyboard,
//   [23:12] 2's; [31:24] cartridge 1's size mask (its last 8 KB page)
// core_cfg9 (0x2C): [3:0] cartridge 1's mapper, [7:4] 2's (rtl/msx_cart.sv),
//   [9:8] cartridge 1's start (16 KB pages in), [11:10] 2's, [16:12] the
//   ROMs loaded: {Kanji driver, disk, MSX-MUSIC, sub, logo}
// core_status3 (0x28): [5:0] room in the tape's queue
// cartridge 2's mapper 10 is the hard disk interface (its ROM in cartridge
//   2's place); the hard disk is drive 2 of the disks below, and drive 3
//   is its IDENTIFY block
// disks (0x22-0x29, as NEXTOric): a sector at a time, asked for by
//   rtl/wd1793.sv; drive 0 is A, 1 is B.  0x26 / 0x27 put a disk in (its
//   size 0: out)
//
// core_status (0x1D): [0] Caps lamp, [1] Kana lamp, [2] the tape's motor,
//   [3] a disk is being read or written, [4] the drive chosen, [15] paused
// core_status2 (0x1E): [9:0] the MSX's lines a frame, [10] clk_sys is locked
//
// SRAM map (bytes; words are little-endian):
//   0x000000  the VDP's memory, 128 KB
//   0x020000  main ROM 32 KB        0x028000  logo ROM 16 KB (C-BIOS)
//   0x02C000  MSX-MUSIC 16 KB       0x030000  sub ROM 16 KB
//   0x034000  Kanji driver 32 KB    0x03C000  disk ROM 16 KB
//   0x040000  Kanji font 256 KB     0x080000  RAM 512 KB
//   0x100000  cartridge 1, 2 MB     0x300000  cartridge 2, 1 MB (their last
//             16 KB: each one's 8 KB of battery RAM)
//
// GPL-3.0 (Tyke / Retro Port Lab)

module msxnext_core
(
	input         clk_sys,       // 21.525 MHz
	input         clk_mem,       // 86.1 MHz, in phase
	input         reset,

	// SRAM
	output reg [20:0] sram_a = 0,
	output reg [15:0] sram_dout = 0,
	(* dont_touch = "true" *)
	output reg [15:0] sram_dout_en = 0,   // (a copy for each pin: each goes in its I/O block)
	input  [15:0] sram_din,
	output        sram_ce_n,
	output reg    sram_oe_n = 1,
	output reg    sram_we_n = 1,
	output reg    sram_ub_n = 0,
	output reg    sram_lb_n = 0,

	// SD card
	output        sd_cs_n,
	output        sd_cs1_n,
	output        sd_sclk,
	output        sd_mosi,
	input         sd_miso,

	// PS/2
	input   [1:0] ps2_clk_in,
	input   [1:0] ps2_dat_in,
	output  [1:0] ps2_clk_low,
	output  [1:0] ps2_dat_low,

	// Next keyboard, joysticks, buttons
	output  [7:0] keyb_row_n,
	input   [6:0] keyb_col_n,
	input   [5:0] joy_pins,
	output        joy_sel,
	input   [2:0] buttons_n,
	output        uart_tx,

	// video (to video_msx, clk_sys)
	output  [5:0] vid_r, vid_g, vid_b,
	output        vid_ce,
	output        vid_hbl, vid_vbl,
	output        vid_hs, vid_vs,
	output        vid_blank,
	output        vid_border,
	input         locked_sys,
	input   [9:0] vid_lines,
	output        io_osd,
	output        io_strobe,
	output [15:0] io_din,

	// audio
	output        audio_l,
	output        audio_r,
	output [15:0] pcm_l,
	output [15:0] pcm_r,
	output reg    pcm_ce = 0,

	output  [7:0] misc,
	output [15:0] video_cfg,
	output [31:0] pos_cfg,     // the picture's position (0x32)
	// the Next's real-time clock (I2C): {SDA, SCL}
	input   [1:0] i2c_in,
	output  [1:0] i2c_low
);

assign sram_ce_n = 1'b0;

// disks: rtl/wd1793.sv's sector requests, to the control CPU
wire [31:0] sd_lba, sd_res, img_size;
wire        sd_rd, sd_wr, sd_buff_wr, img_readonly, disk_drive, disk_busy;
wire  [3:0] blk_ack, img_mounted;
wire  [8:0] sd_buff_addr;
wire  [7:0] sd_buff_dout, sd_buff_din;
// the hard disk's (rtl/msx_ide.sv): drive 2 its sectors, drive 3 IDENTIFY's
// block; drive 3's "lba" is which sector of the command drive 2 wants
wire [28:0] ide_regs;
wire  [7:0] ide_idx, ide_bq;
wire        ide_rq_rd, ide_rq_wr, ide_rq_id;
wire  [3:0] blk_rd = {ide_rq_id, ide_rq_rd, sd_rd & disk_drive, sd_rd & ~disk_drive};
wire  [3:0] blk_wr = {1'b0, ide_rq_wr, sd_wr & disk_drive, sd_wr & ~disk_drive};

// ------------------------------------------------------------------ control CPU
wire [55:0] keyb_matrix;
wire  [5:0] joy_l, joy_r, ext_l, ext_r;
wire [31:0] core_cfg, core_cfg2, core_cfg3, core_cfg4, core_cfg5, core_cfg6, core_cfg8;
wire [17:0] core_cfg9;
wire [31:0] core_status3;
wire        soc_uart_tx;
wire  [7:0] post_code;
wire        dl_req_t;
reg         dl_ack_t = 0;
wire        dl_rd;
wire [20:0] dl_addr;
wire [15:0] dl_data;
reg  [15:0] dl_q = 0;
wire [10:0] ps2_key;
wire [31:0] core_status, core_status2;

reg [2:0] btn_s1 = 0, btn_s2 = 0;
always @(posedge clk_sys) begin btn_s1 <= ~buttons_n; btn_s2 <= btn_s1; end

wire soc_sd_cs_n, soc_sd_card, soc_flash;
assign sd_cs_n  = soc_sd_cs_n |  soc_sd_card | soc_flash;
assign sd_cs1_n = soc_sd_cs_n | ~soc_sd_card | soc_flash;

localparam FW_WORDS = 18432;    // 72 KB, 18 block RAMs (fw_a.hex ... fw_r.hex)
host_soc #(
	.RAM_WORDS(FW_WORDS),
`ifdef SIM_FAST
	.MS_DIV   (214),            // (simulation: the firmware's milliseconds a hundred times shorter)
`else
	.MS_DIV   (21524),          // 21.525 MHz: 21525 clocks a ms
`endif
	.UART_DIV (186),            // 187 clocks a bit: 115107 baud
	.STACK    (FW_WORDS * 4)
) soc (
	.clk          (clk_sys),
	.reset        (reset),
	.io_osd       (io_osd),
	.io_strobe    (io_strobe),
	.io_din       (io_din),
	.sd_cs_n      (soc_sd_cs_n),
	.sd_card      (soc_sd_card),
	.sd_flash     (soc_flash),
	.sd_sclk      (sd_sclk),
	.sd_mosi      (sd_mosi),
	.sd_miso      (sd_miso),
	.ps2_clk_in   (ps2_clk_in),
	.ps2_dat_in   (ps2_dat_in),
	.ps2_clk_low  (ps2_clk_low),
	.ps2_dat_low  (ps2_dat_low),
	.keyb_matrix  (keyb_matrix),
	.joy_l        (joy_l),
	.joy_r        (joy_r),
	.buttons      (btn_s2),
	.joy_raw      ({ext_r[5], ext_l[5], ext_r[4:0], joy_r, ext_l[4:0], joy_l}),
	.uart_tx      (soc_uart_tx),
	.i2c_in       (i2c_in),
	.i2c_low      (i2c_low),
	.post_code    (post_code),
	.trap         (),
	.misc         (misc),
	.video_cfg    (video_cfg),
	.core_cfg     (core_cfg),
	.core_status  (core_status),
	.core_status2 (core_status2),
	.core_status3 (core_status3),
	.dl_req_t     (dl_req_t),
	.dl_ack_t     (dl_ack_t),
	.dl_rd        (dl_rd),
	.dl_addr      (dl_addr),
	.dl_data      (dl_data),
	.dl_q         (dl_q),
	.dl_last      (core_cfg9),
	.core_cfg2    (core_cfg2),
	.core_cfg3    (core_cfg3),
	.core_cfg4    (core_cfg4),
	.core_cfg5    (core_cfg5),
	.core_cfg6    (core_cfg6),
	.core_cfg7    (pos_cfg),
	.core_cfg8    (core_cfg8),
	.key          (ps2_key),
	.blk_rd       (blk_rd),
	.blk_wr       (blk_wr),
	.blk_lba      ({24'd0, ide_idx, 3'd0, ide_regs, sd_lba, sd_lba}),
	.blk_ack      (blk_ack),
	.blk_res      (sd_res),
	.buff_addr    (sd_buff_addr),
	.buff_dout    (sd_buff_dout),
	.buff_wr      (sd_buff_wr),
	.buff_din     ({ide_bq, ide_bq, sd_buff_din, sd_buff_din}),
	.img_mounted  (img_mounted),
	.img_size     (img_size),
	.img_readonly (img_readonly)
);


next_keyb keyb (.clk(clk_sys), .row_n(keyb_row_n), .col_n(keyb_col_n), .matrix(keyb_matrix));

reg  [31:0] cfg = 0, cfg2 = 0, cfg3 = 0, cfg4 = 0, cfg5 = 0, cfg6 = 0, cfg8 = 0;
reg  [17:0] cfg9 = 0;
always @(posedge clk_sys) begin
	cfg <= core_cfg; cfg2 <= core_cfg2; cfg3 <= core_cfg3; cfg4 <= core_cfg4; cfg5 <= core_cfg5; cfg6 <= core_cfg6;
	cfg8 <= core_cfg8; cfg9 <= core_cfg9;
end

wire md_en = cfg[11];
wire joy_p7;
next_joystick #(.SLOT(43050), .STEP(258), .MID(227)) joy   // 2 ms, 12 us at 21.525 MHz
(
	.clk  (clk_sys),
	.p1(joy_pins[0]), .p2(joy_pins[1]), .p3(joy_pins[2]), .p4(joy_pins[3]), .p6(joy_pins[4]), .p9(joy_pins[5]),
	.md_en(md_en),
	.sel  (joy_sel),
	.p7   (joy_p7),
	.joy_l(joy_l),
	.joy_r(joy_r),
	.ext_l(ext_l),
	.ext_r(ext_r)
);
// (pin 7 is the pads' select line with Mega Drive pads, else the debug UART)
assign uart_tx = md_en ? joy_p7 : soc_uart_tx;

// ------------------------------------------------------------------ settings
wire       run        = cfg[0];
wire [1:0] cpu_speed  = cfg[2:1];
wire [1:0] mouse_port = cfg[10:9];
wire       joyswap    = cfg[12];
wire [1:0] lp_mode    = cfg[14:13];
wire       pads_off   = cfg[16];
wire       menu_pause = cfg[20];
wire [24:0] ps2_mouse = cfg6[24:0];

reg  [3:0] run_s = 0;
always @(posedge clk_sys) run_s <= {run_s[2:0], run & ~reset};
wire       core_reset_c = ~run_s[3];

// ------------------------------------------------------------------ pads
// A port's buttons, a bit each: {Mode, Start, A, X, Y, Z, C, B}
function [7:0] pad_btn(input [5:0] j, input [5:0] e);
	pad_btn = {e[5], e[4], e[3], e[2], e[1], e[0], j[5], j[4]};
endfunction
// the jobs (core_cfg2): [0] right [1] left [2] down [3] up [4] trigger A
// [5] trigger B [6] pause [8] reset
function [11:0] pad_joy(input [5:0] j, input [5:0] e, input [31:0] map);
	integer b;
	reg [7:0] p;
	begin
		p = pad_btn(j, e);
		pad_joy = {8'd0, j[3:0]};
		for (b = 0; b < 8; b = b + 1)
			if (p[b])
				case (map[b * 4 +: 4])
					4'd1: pad_joy[4] = 1'b1;
					4'd2: pad_joy[5] = 1'b1;
					4'd3: pad_joy[6] = 1'b1;
					4'd5: pad_joy[8] = 1'b1;
					default: ;
				endcase
	end
endfunction

wire [11:0] kjoy  = cfg8[11:0];
wire [11:0] kjoy2 = cfg8[23:12];
// Start + Z opens the menu (NEXT7800 0.21's start_gate: neither goes
// through to the game on the way to the chord)
wire [7:0] pb_l0 = pad_btn(joy_l, md_en ? ext_l : 6'd0);
wire [7:0] pb_r0 = pad_btn(joy_r, md_en ? ext_r : 6'd0);
wire       st_l, st_r, zt_l, zt_r;
start_gate sg_l (.clk(clk_sys), .start(pb_l0[6]), .z(pb_l0[2]), .out(st_l));
start_gate sg_r (.clk(clk_sys), .start(pb_r0[6]), .z(pb_r0[2]), .out(st_r));
start_gate zg_l (.clk(clk_sys), .start(pb_l0[2]), .z(pb_l0[6]), .out(zt_l));
start_gate zg_r (.clk(clk_sys), .start(pb_r0[2]), .z(pb_r0[6]), .out(zt_r));
reg  chord_l = 0, chord_r = 0;
always @(posedge clk_sys) begin
	if (pb_l0[6] & pb_l0[2]) chord_l <= 1; else if (~|pb_l0 && ~|joy_l[3:0]) chord_l <= 0;
	if (pb_r0[6] & pb_r0[2]) chord_r <= 1; else if (~|pb_r0 && ~|joy_r[3:0]) chord_r <= 0;
end
wire  [5:0] ext_lg = md_en ? {ext_l[5], st_l, ext_l[3:1], zt_l} : 6'd0;
wire  [5:0] ext_rg = md_en ? {ext_r[5], st_r, ext_r[3:1], zt_r} : 6'd0;
wire [11:0] pj_l = (chord_l | (pb_l0[6] & pb_l0[2])) ? 12'd0 : pad_joy(joy_l, ext_lg, cfg2);
wire [11:0] pj_r = (chord_r | (pb_r0[6] & pb_r0[2])) ? 12'd0 : pad_joy(joy_r, ext_rg, cfg2);
wire [11:0] joy0 = pads_off ? 12'd0 : (joyswap ? pj_r : pj_l) | kjoy;   // player 1
wire [11:0] joy1 = pads_off ? 12'd0 : (joyswap ? pj_l : pj_r) | kjoy2;  // player 2

// a pad's reset job: the MSX restarts
reg  [21:0] pad_rst = 0;
always @(posedge clk_sys) begin
	if (joy0[8] | joy1[8]) pad_rst <= 22'h3FFFFF;
	else if (pad_rst != 0) pad_rst <= pad_rst - 1'd1;
end
wire core_reset = core_reset_c | (pad_rst != 0);

// paused: a pad's pause job flips it, or the menu while it is open
reg  pz_d = 0, halt = 0;
always @(posedge clk_sys) begin
	pz_d <= joy0[6] | joy1[6];
	if (core_reset) halt <= 0;
	else if ((joy0[6] | joy1[6]) & ~pz_d) halt <= ~halt;
end
wire paused = (halt | menu_pause) & ~core_reset;
assign vid_blank = 1'b0;

// ------------------------------------------------------------------ the joystick ports
// as the PSG reads them: {trigger B, trigger A, right, left, down, up}, 0 = pressed
wire [1:0] joy_strobe;
wire [5:0] ms_pins;
wire [1:0] joy_pin6;
wire       vaus_on   = cfg[15];                // the mouse is Arkanoid's paddle
wire       ms_strobe = mouse_port == 2'd2 ? joy_strobe[1] : joy_strobe[0];
wire       ms_pin6   = mouse_port == 2'd2 ? joy_pin6[1] : joy_pin6[0];
msx_mouse mouse (.clk(clk_sys), .reset(core_reset), .ps2_mouse(ps2_mouse), .strobe(ms_strobe), .pins(ms_pins));
wire [5:0] mj0 = ~{joy0[5], joy0[4], joy0[0], joy0[1], joy0[2], joy0[3]};
wire [5:0] mj1 = ~{joy1[5], joy1[4], joy1[0], joy1[1], joy1[2], joy1[3]};
// (the paddle's button is the mouse's left button, or the pad's trigger A)
wire       vaus_d, vaus_btn;
msx_vaus vaus (.clk(clk_sys), .reset(core_reset), .ps2_mouse(ps2_mouse), .pin8(ms_strobe), .pin6(ms_pin6), .data(vaus_d), .button(vaus_btn));
wire [5:0] vs0 = {4'b1111, ~(vaus_btn | joy0[4]), vaus_d};
wire [5:0] vs1 = {4'b1111, ~(vaus_btn | joy1[4]), vaus_d};
wire [5:0] port1 = mouse_port == 2'd1 ? (vaus_on ? vs0 : ms_pins) : mj0;
wire [5:0] port2 = mouse_port == 2'd2 ? (vaus_on ? vs1 : ms_pins) : mj1;

// the keyboard: the firmware's matrix, the row the PPI asks for (0 = pressed)
wire [3:0] kb_row;
wire [87:0] kb_m = {cfg5[23:0], cfg4, cfg3};
wire [7:0] kb_col = kb_row < 4'd11 ? ~kb_m[kb_row * 8 +: 8] : 8'hFF;

// disks in the drives
reg  [1:0] disk_in = 0, disk_wp = 0, disk_new = 0;
reg        hdd_in = 0;
always @(posedge clk_sys) begin
	if (img_mounted[2]) hdd_in <= img_size != 0;
	if (img_mounted[0]) begin disk_in[0] <= img_size != 0; disk_wp[0] <= img_readonly; disk_new[0] <= ~disk_new[0]; end
	if (img_mounted[1]) begin disk_in[1] <= img_size != 0; disk_wp[1] <= img_readonly; disk_new[1] <= ~disk_new[1]; end
end

// ------------------------------------------------------------------ items from the firmware
// Register 0x20 (ten bits, and a bit that turns over with each write):
//   [9:8] 0  a byte of the tape            1  a pilot tone of the tape
//         2  a byte of the time: seconds, minutes, hours, day, month, year
//            (from 2000), day of the week, each BCD, in that order
//         3  the tape's control (rtl/msx_tape.sv)
reg         key_t = 0, item_wr = 0;
reg  [63:0] rtc_bcd = 0;
always @(posedge clk_sys) begin
	key_t   <= ps2_key[10];
	item_wr <= key_t != ps2_key[10];
	if (item_wr && ps2_key[9:8] == 2'd2) rtc_bcd <= {8'd0, ps2_key[7:0], rtc_bcd[55:8]};
end
wire        cpu_ce, tape_out, tape_starved, motor_on;
wire  [5:0] tape_free;
msx_tape tape (.clk(clk_sys), .tick(cpu_ce), .motor(motor_on), .wr(item_wr), .item(ps2_key[9:0]), .out(tape_out), .free(tape_free), .starved(tape_starved));

// ------------------------------------------------------------------ the MSX
wire [21:0] mem_a;
wire  [7:0] mem_d, mem_q, vram_d;
wire        mem_we;
wire [15:0] vram_a;
wire  [1:0] vram_we;
reg  [15:0] vram_q = 0;
wire        caps, kana, key_click, dhclk, hblank, vblank, hs, vs, cpu_act;
wire  [9:0] snd_psg1, snd_psg2;
wire signed [15:0] snd_opll;
wire signed [14:0] snd_scc1, snd_scc2;
msx2p msx
(
	.clk(clk_sys), .reset(core_reset), .cold(cfg[19]), .pause(paused | tape_starved), .ce_3m58(), .cpu_ce(cpu_ce),
	.speed(cpu_speed), .force_hz(cfg[3]), .hz50(cfg[4]),
	.rom_on(cfg9[16:12]), .f4_inv(cfg[8]), .kanji_on(cfg[5]), .ram_mask(5'd31),
	.c1_kind(cfg9[3:0]), .c2_kind(cfg9[7:4]), .c1_mask(cfg8[31:24]), .c2_mask(cfg5[31:24]), .c1_base(cfg9[9:8]), .c2_base(cfg9[11:10]),
	.opll_on(cfg[6]), .psg2_on(cfg[7]), .border(1'b1), .disk_style(cfg[18]),
	.mem_a(mem_a), .mem_d(mem_d), .mem_we(mem_we), .mem_q(mem_q), .mem_act(cpu_act),
	.vram_a(vram_a), .vram_d(vram_d), .vram_we(vram_we), .vram_q(vram_q),
	.kb_row(kb_row), .kb_col(kb_col), .joy1(port1), .joy2(port2), .joy_strobe(joy_strobe), .joy_pin6(joy_pin6),
	.tape_in(tape_out), .motor_on(motor_on), .caps(caps), .kana(kana), .key_click(key_click),
	.disk_in(disk_in), .disk_wp(disk_wp), .disk_new(disk_new), .disk_drive(disk_drive), .disk_busy(disk_busy),
	.sd_lba(sd_lba), .sd_rd(sd_rd), .sd_wr(sd_wr), .sd_ack(|blk_ack[1:0]), .sd_res(sd_res),
	.sd_buff_addr(sd_buff_addr), .sd_buff_dout(sd_buff_dout), .sd_buff_din(sd_buff_din), .sd_buff_wr(sd_buff_wr),
	.ide_present(hdd_in), .ide_regs(ide_regs), .ide_idx(ide_idx), .ide_rq_rd(ide_rq_rd), .ide_rq_wr(ide_rq_wr), .ide_rq_id(ide_rq_id),
	.ide_ack(|blk_ack[3:2]), .ide_ok(sd_res[31]), .ide_bq(ide_bq),
	.rtc({1'b0, rtc_bcd}),
	.r(vid_r), .g(vid_g), .b(vid_b), .hs(hs), .vs(vs), .hblank(hblank), .vblank(vblank), .de(), .dhclk(dhclk), .dlclk(),
	.interlace(), .field(),
	.snd_psg1(snd_psg1), .snd_psg2(snd_psg2), .snd_opll(snd_opll), .snd_scc1(snd_scc1), .snd_scc2(snd_scc2),
	.dbg_a(), .dbg_m1()
);
// the VDP's picture: with its border always (video_msx.v leaves the border
// out when it isn't wanted), a pixel at its high-resolution rate
assign vid_ce  = dhclk;
assign vid_hbl = hblank;
assign vid_vbl = vblank;
assign vid_hs  = hs;
assign vid_vs  = vs;
assign vid_border = cfg[17];

// ------------------------------------------------------------------ sound
// The PSGs (0-765 each) x 16, MSX-MUSIC, the SCCs and the key click, summed;
// then what stands still taken away (the PSG's voices only go up from 0: a
// one-pole high-pass at 2 Hz, as the capacitor on an MSX's sound output),
// to signed 16 bits
wire signed [18:0] s_sum = $signed({5'd0, snd_psg1, 4'd0}) + $signed({5'd0, snd_psg2, 4'd0})
                         + $signed({{3{snd_opll[15]}}, snd_opll})
                         + $signed({{4{snd_scc1[14]}}, snd_scc1}) + $signed({{4{snd_scc2[14]}}, snd_scc2})
                         + (key_click ? 19'sd1024 : 19'sd0);
reg  signed [30:0] dc_acc = 0;
wire signed [18:0] dc   = dc_acc[30:12];
wire signed [19:0] s_ac = $signed({s_sum[18], s_sum}) - $signed({dc[18], dc});
always @(posedge clk_sys) if (pcm_ce) dc_acc <= dc_acc + $signed({{11{s_ac[19]}}, s_ac});
reg signed [15:0] s_m = 0;
always @(posedge clk_sys)
	s_m <= s_ac > 20'sd32767 ? 16'sd32767 : s_ac < -20'sd32768 ? -16'sd32768 : s_ac[15:0];
reg lp_div = 0;
always @(posedge clk_sys) lp_div <= ~lp_div;
lowpass_msx lp (.clk(clk_sys), .ce(lp_div), .mode(lp_mode), .x(s_m), .y(pcm_l));
assign pcm_r = pcm_l;
sigma_delta2 dac (.clk(clk_sys), .din(pcm_l), .dout(audio_l));
assign audio_r = audio_l;
// a sample for HDMI about every 48 kHz
reg [8:0] snd_div = 0;
always @(posedge clk_sys) begin
	pcm_ce  <= snd_div == 9'd447;
	snd_div <= (snd_div == 9'd447) ? 9'd0 : snd_div + 1'd1;
end

assign core_status  = {16'd0, paused, 10'd0, disk_drive, disk_busy, motor_on, kana, caps};
assign core_status2 = {21'd0, locked_sys, vid_lines};
assign core_status3 = {26'd0, tape_free};

// ------------------------------------------------------------------ SRAM
// Two accesses in every clk_sys clock, sequenced by clk_mem (four steps a
// clock, in phase with it), as NEXTOric:
//   slot A, steps 1-3: the VDP's memory, a word read or a byte written at
//     the address the VDP gives in this clock (from its registers); a read
//     is there at the next clk_sys edge: a block RAM's timing, as the VDP
//     expects.
//   slot B, steps 3-1: the CPU's memory (ROM, RAM, cartridges, Kanji font)
//     at the address worked out in this clock, taken three quarters of the
//     way through it (the slots, the mapper and the cartridges' mappers
//     have that long: vivado/nextmsx_ks3.xdc says so for the nets named
//     sb_k); the byte is in mem_q half-way through the next clock, in time
//     for the CPU's data register at its end: a block RAM's timing again.
//     In a clock in which the CPU has no access, the control CPU's host
//     port has the slot (the ROMs' loading, the battery RAM's saving).
// Each access has its address for two steps (23 ns); a write's WE is low
// from the middle of the first step to the middle of the second, so the
// address and data are steady around it; OE (a read) goes low half a step
// after the address and the data is taken at the end of the second step, by
// registers in the I/O blocks (the address and control registers are in
// them too).  The bus is let go half a step before the next slot's OE.

// ---- slot B's request (clk_sys, taken at step 3)
reg         host_pend = 0, dl_req_d = 0, host_rd = 0, h1 = 0;
wire        host_now = host_pend & ~cpu_act;
reg  [15:0] b_qm = 0;
(* dont_touch = "true" *) wire [20:0] sb_k_a  = host_now ? dl_addr : mem_a[21:1];
(* dont_touch = "true" *) wire [15:0] sb_k_d  = host_now ? dl_data : {mem_d, mem_d};
(* dont_touch = "true" *) wire        sb_k_we = host_now ? ~host_rd : mem_we;
(* dont_touch = "true" *) wire  [1:0] sb_k_be = host_now ? 2'b11 : {mem_a[0], ~mem_a[0]};
always @(posedge clk_sys) begin
	dl_req_d <= dl_req_t;
	if (dl_req_t != dl_req_d) begin host_pend <= 1; host_rd <= dl_rd; end
	h1 <= host_now;
	if (host_now) begin
		host_pend <= 0;
		if (!host_rd) dl_ack_t <= ~dl_ack_t;
	end
	if (h1 && host_rd) begin dl_q <= b_qm; dl_ack_t <= ~dl_ack_t; end
end

// ---- the sequencer (clk_mem)
reg        tog = 0;
always @(posedge clk_sys) tog <= ~tog;

reg        tog_m = 0, tog_md = 0;
reg  [1:0] ph = 0;                        // after an edge: which step it began (1: the clk_sys clock's second)
always @(posedge clk_mem) begin
	tog_m  <= tog;
	tog_md <= tog_m;
	ph     <= (tog_m != tog_md) ? 2'd2 : ph + 1'd1;
end
wire [1:0] e = ph + 1'd1;                 // the step this edge begins

reg        a_we = 0, sb_we = 0, sb_rd = 0, b_hi = 0, b_hi_q = 0;
// the data pins are taken at every step, in the I/O blocks: slot A's read
// is what they hold at step 3, slot B's at step 1
(* IOB = "TRUE" *) reg [15:0] din_r = 0;
always @(posedge clk_mem) begin
	din_r <= sram_din;
	case (e)
		2'd1: begin
			// slot A starts
			sram_a    <= {5'd0, vram_a};
			a_we      <= |vram_we;
			sram_ub_n <= |vram_we & ~vram_we[1];
			sram_lb_n <= |vram_we & ~vram_we[0];
			sram_dout <= {vram_d, vram_d};
			sram_dout_en <= {16{|vram_we}};
		end
		2'd2: begin
			// slot B's read, taken at step 1
			if (sb_rd) begin b_qm <= din_r; b_hi_q <= b_hi; end
			sb_rd <= 0;
		end
		2'd3: begin
			// slot B starts
			sram_a    <= sb_k_a;
			sb_we     <= sb_k_we;
			sb_rd     <= ~sb_k_we;
			b_hi      <= sb_k_be[1];
			sram_ub_n <= sb_k_we & ~sb_k_be[1];
			sram_lb_n <= sb_k_we & ~sb_k_be[0];
			sram_dout <= sb_k_d;
			sram_dout_en <= {16{sb_k_we}};
		end
		default: ;
	endcase
end
// WE and OE on the falling edges: after step 1 (slot A) or step 3 (slot B)
// begins, WE low for a step; OE low half a step after the address, until
// the next slot's address
always @(negedge clk_mem) begin
	case (ph)
		2'd1: begin sram_we_n <= ~a_we;  sram_oe_n <= a_we; end
		2'd2: sram_we_n <= 1'b1;
		2'd3: begin sram_we_n <= ~sb_we; sram_oe_n <= sb_we; end
		2'd0: sram_we_n <= 1'b1;
	endcase
end

// into clk_sys: the VDP's word at the next edge (the pins as taken at step
// 3: din_r takes the next ones on the same edge); the CPU's byte from
// half-way through the next clock
always @(posedge clk_sys) vram_q <= din_r;
assign mem_q = b_hi_q ? b_qm[15:8] : b_qm[7:0];

endmodule

// Arkanoid's paddle (Taito's, for Arkanoid and Arkanoid II), from the mouse.
// As openMSX's ArkanoidPad: the dial is a number from 55 to 325 (236 the
// middle the games use); pin 8 going high copies it into a 9-bit shift
// register, pin 6 going high shifts it up, and pin 1 reads its top bit;
// pin 2 is the button (0: pressed).  The mouse moves the dial one for two
// of its counts.
module msx_vaus
(
	input             clk, reset,
	input      [24:0] ps2_mouse,
	input             pin8, pin6,
	output            data,
	output            button
);
reg        t = 0, p8 = 0, p6 = 0;
reg  [9:0] pos = 10'd472;          // the dial, in halves
reg  [8:0] sh = 0;
wire signed [11:0] np = $signed({2'b00, pos}) + $signed({{4{ps2_mouse[4]}}, ps2_mouse[15:8]});
always @(posedge clk) begin
	t  <= ps2_mouse[24];
	p8 <= pin8;
	p6 <= pin6;
	if (t != ps2_mouse[24]) pos <= np < 12'sd110 ? 10'd110 : np > 12'sd650 ? 10'd650 : np[9:0];
	if (pin8 & ~p8) sh <= pos[9:1];
	else if (pin6 & ~p6) sh <= {sh[7:0], sh[0]};
	if (reset) pos <= 10'd472;
end
assign data   = sh[8];
assign button = ps2_mouse[0];
endmodule

// The MSX mouse: on its port, pin 8 turned over asks for the next of four
// nibbles (X high, X low, Y high, Y low); pin 8 left alone for 1.5 ms starts
// again, with what the mouse has moved since.  Right and down are negative
// X and positive Y here (the BIOS turns them round).  The buttons are the
// port's two triggers.  (From the PS/2 mouse's packets, as MiSTer's
// ps2_mouse gives them: [24] turns over with each, [7:0] its flags,
// [15:8] x, [23:16] y.)
module msx_mouse
(
	input             clk, reset,
	input      [24:0] ps2_mouse,
	input             strobe,
	output      [5:0] pins          // {right button, left button, the nibble}
);
reg         t = 0, st = 0;
reg  signed [9:0] ax = 0, ay = 0;
reg   [7:0] lx = 0, ly = 0;
reg   [1:0] ph = 0;
reg  [15:0] idle = 16'hFFFF;
wire signed [9:0] dx = $signed({{2{ps2_mouse[4]}}, ps2_mouse[15:8]});
wire signed [9:0] dy = $signed({{2{ps2_mouse[5]}}, ps2_mouse[23:16]});
function signed [9:0] lim(input signed [10:0] v);
	lim = v > 11'sd127 ? 10'sd127 : v < -11'sd127 ? -10'sd127 : v[9:0];
endfunction
always @(posedge clk) begin
	t  <= ps2_mouse[24];
	st <= strobe;
	if (idle != 16'hFFFF) idle <= idle + 1'd1;
	if (t != ps2_mouse[24]) begin
		ax <= lim($signed({ax[9], ax}) - $signed({dx[9], dx}));
		ay <= lim($signed({ay[9], ay}) + $signed({dy[9], dy}));
	end
	if (st != strobe) begin
		idle <= 0;
		// (st is the pin as it was: strobe is its new level)
		if (idle >= 16'd32288) begin
			// a new reading: this edge is taken as the one before X high
			ph <= 0;
			if (strobe) begin lx <= ax[7:0]; ly <= ay[7:0]; ax <= 0; ay <= 0; end
		end
		else case (ph)
			2'd0: if (!strobe) ph <= 2'd1;
			2'd1: if (strobe)  ph <= 2'd2;
			2'd2: if (!strobe) ph <= 2'd3;
			2'd3: if (strobe) begin ph <= 2'd0; lx <= ax[7:0]; ly <= ay[7:0]; ax <= 0; ay <= 0; end
		endcase
	end
	if (reset) begin ph <= 0; ax <= 0; ay <= 0; end
end
wire [3:0] nib = ph == 2'd0 ? lx[7:4] : ph == 2'd1 ? lx[3:0] : ph == 2'd2 ? ly[7:4] : ly[3:0];
assign pins = {~ps2_mouse[1], ~ps2_mouse[0], nib};
endmodule

// One-pole low-pass (NEXT7800's lowpass_a78, run on a clock enable): at
// 10.76 MHz b = 2 puts the pole at 13.4 kHz, b = 1 at 6.7 kHz.
(* use_dsp = "yes" *)
module lowpass_msx
(
	input                    clk,
	input                    ce,
	input             [1:0]  mode,     // 0 off, 1 light, 2 strong
	input      signed [15:0] x,
	output reg signed [15:0] y = 0
);
reg  signed [24:0] acc = 0;
wire signed [16:0] d = $signed({x[15], x}) - $signed(acc[24:8]);
always @(posedge clk) begin
	if (ce) acc <= acc + d * $signed({1'b0, mode[0], ~mode[0]});
	y   <= mode != 0 ? acc[23:8] : x;
end
endmodule

// Start, held back a little (NEXT7800's): through when held T without Z;
// a shorter press (no Z) goes through for T when let go
module start_gate #(parameter [22:0] T = 23'd2152500)   // 0.1 s at 21.525 MHz
(
	input      clk,
	input      start,
	input      z,
	output reg out = 0
);
reg [22:0] held = 0, pulse = 0;
reg        zs = 0, was = 0;
always @(posedge clk) begin
	was <= start;
	if (start) begin
		if (z) zs <= 1;
		if (held != T) held <= held + 1'd1;
	end
	else begin
		if (was && !zs && held != T) pulse <= T;
		held <= 0;
		zs   <= 0;
	end
	if (pulse != 0) pulse <= pulse - 1'd1;
	out <= (start && held == T && !zs && !z) || pulse != 0;
end
endmodule
