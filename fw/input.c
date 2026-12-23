// NEXTMSX input: the PS/2 keyboard and mouse, the Next's own keyboard, the
// pads' buttons (for the menu), and the Next's buttons.  (NEXTGX4000's,
// which is NEXT7800's and NEXTOric's; the keys go to fw/msxkeys.c, which
// keeps the MSX keyboard's matrix.)
//
// NEXT7800: the keys go to the core as PS/2 codes (a7800next_core.v takes
// the cursor keys, Space / Ctrl / Alt and F1-F5 as player 1's stick and the
// console's switches); the pads go to the core directly, their buttons given
// jobs by the menu, and are read here only for Start + Z (the menu) and the
// Controls page.  A mouse turns paddle 1 (input_mouse_paddle).
//
// The Oric core takes keys as MiSTer gives them (hps_io's ps2_key: a PS/2
// set 2 code, E0 or not, pressed or released) and turns them into the
// Oric's keyboard matrix itself (rtl/keyboard.sv): Alt is FUNCT, F10 the
// NMI (break), F11 reset.  So a PS/2 keyboard's codes go straight through,
// and the Next's own keyboard is first made into PS/2 codes here.  F1-F8 are
// the save state keys (rtl/savestate_hotkeys.v).
//
// The joysticks go to the core directly (as the PASE or IJK interface);
// their other buttons can each be given a key (the menu's Controls page).
//
// (NEXTMacPlus's input.c, without the mouse.)
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "input.h"
#include "msxkeys.h"
#include "osd.h"

// ------------------------------------------------------------ keys to the Oric

// upper half), so they can all be let go when the menu opens

// a count of how many sources hold each key (the keyboards, the pads'
// buttons), so one letting go doesn't release a key another still holds
static uint8_t key_hold[512 / 4];          // 2 bits a key
static int hold_get(uint16_t k) { return (key_hold[k >> 2] >> ((k & 3) * 2)) & 3; }
static void hold_set(uint16_t k, int v) { uint8_t *b = &key_hold[k >> 2]; int sh = (k & 3) * 2; *b = (*b & ~(3 << sh)) | (v << sh); }

// (0.9) the keyboard's controls: each job's key, and the joystick bit it sets
// (MiSTer's: [0] right [1] left [2] down [3] up [4] fire 1 [5] fire 2 [6]
// pause [7] select [8] reset [10] left difficulty [11] right difficulty;
// player 2's 12 higher)
static uint16_t kmap[KM_COUNT];
static uint32_t kbj;
static const uint8_t kbit[KM_COUNT] = { 3, 2, 1, 0, 4, 5,  15, 14, 13, 12, 16, 17,  7, 8, 6, 10, 11 };
static uint32_t kbj_top;                   // core_cfg8's top byte (cartridge 1's mask), kept with the keys' bits
void input_kbjoy_top(uint8_t v) { kbj_top = (uint32_t)v << 24; KBJOY = kbj | kbj_top; }
void input_keymap(const uint16_t *keys) { memcpy(kmap, keys, sizeof(kmap)); kbj = 0; KBJOY = kbj_top; }

void input_key(uint16_t k, int down)       // k: code | 0x100 for E0
{
	k &= 0x1FF;
	int n = hold_get(k);
	if (down) { if (n < 3) hold_set(k, n + 1); if (n) return; }
	else      { if (!n) return; hold_set(k, n - 1); if (n > 1) return; }
	msx_key(k, down);
	uint32_t b = kbj;
	for (int i = 0; i < KM_COUNT; i++)
		if (kmap[i] == k) { if (down) b |= 1u << kbit[i]; else b &= ~(1u << kbit[i]); }
	if (b != kbj) { kbj = b; KBJOY = b | kbj_top; }
}

void input_tap(uint16_t k)
{
	input_key(k, 1);
	delay_ms(60);
	input_key(k, 0);
}

static void pads_release(void);
void input_release_all(void)
{
	pads_release();
	for (int k = 0; k < 512; k++) while (hold_get(k)) input_key(k, 0);
}

// ------------------------------------------------------------ menu key queue
static uint16_t mq[16];
static uint8_t mq_r, mq_w;

static void menu_push(uint16_t k) { uint8_t n = (mq_w + 1) & 15; if (n != mq_r) { mq[mq_w] = k; mq_w = n; } }
void input_menu_push(int k) { menu_push((uint16_t)k); }
int input_menu_key(void) { if (mq_r == mq_w) return 0; int k = mq[mq_r]; mq_r = (mq_r + 1) & 15; return k; }

static int hotkey_menu;
static int hotkey_reset;
int input_take_menu_toggle(void) { int r = hotkey_menu; hotkey_menu = 0; return r; }
int input_take_reset(void)       { int r = hotkey_reset; hotkey_reset = 0; return r; }

// PS/2 set 2 code -> a character, for jumping in the file list
static char key_chr(uint8_t c)
{
	static const uint8_t codes[36] = {
		0x1C,0x32,0x21,0x23,0x24,0x2B,0x34,0x33,0x43,0x3B,0x42,0x4B,0x3A,0x31,0x44,0x4D,0x15,0x2D,
		0x1B,0x2C,0x3C,0x2A,0x1D,0x22,0x35,0x1A,0x45,0x16,0x1E,0x26,0x25,0x2E,0x36,0x3D,0x3E,0x46 };
	for (int i = 0; i < 36; i++) if (codes[i] == c) return i < 26 ? 'a' + i : '0' + i - 26;
	return 0;
}

void input_key_name(uint16_t k, char *out)
{
	static const struct { uint16_t k; const char *n; } nm[] = {
		{0x175,"Up"},{0x172,"Down"},{0x16B,"Left"},{0x174,"Right"},{0x029,"Space"},{0x05A,"Enter"},{0x15A,"KP Enter"},
		{0x00D,"Tab"},{0x014,"L Ctrl"},{0x114,"R Ctrl"},{0x011,"L Alt"},{0x111,"R Alt"},{0x012,"L Shift"},{0x059,"R Shift"},
		{0x066,"Backspace"},{0x076,"Esc"},{0x058,"Caps Lock"},{0x170,"Insert"},{0x171,"Delete"},{0x16C,"Home"},{0x169,"End"},
		{0x17D,"Page Up"},{0x17A,"Page Down"},{0x005,"F1"},{0x006,"F2"},{0x004,"F3"},{0x00C,"F4"},{0x003,"F5"},{0x00B,"F6"},
		{0x083,"F7"},{0x00A,"F8"},{0x001,"F9"},{0x009,"F10"},{0x078,"F11"},{0x070,"KP 0"},{0x069,"KP 1"},{0x072,"KP 2"},
		{0x07A,"KP 3"},{0x06B,"KP 4"},{0x073,"KP 5"},{0x074,"KP 6"},{0x06C,"KP 7"},{0x075,"KP 8"},{0x07D,"KP 9"},
		{0x041,","},{0x049,"."},{0x04A,"/"},{0x04C,";"},{0x052,"'"},{0x054,"["},{0x05B,"]"},{0x04E,"-"},{0x055,"="},
		{0x05D,"#"},{0x061,"\\"},{0x00E,"`"},{0x11F,"L Win"},{0x127,"R Win"},{0x12F,"Menu"} };
	if (!k) { strcpy(out, "none"); return; }
	for (unsigned i = 0; i < sizeof(nm) / sizeof(nm[0]); i++) if (nm[i].k == k) { strcpy(out, nm[i].n); return; }
	char c = k < 0x100 ? key_chr((uint8_t)k) : 0;
	if (c) { out[0] = c >= 'a' ? c - 32 : c; out[1] = 0; return; }
	static const char hx[] = "0123456789ABCDEF";
	out[0] = 'k'; out[1] = 'e'; out[2] = 'y'; out[3] = ' ';
	out[4] = hx[(k >> 8) & 15]; out[5] = hx[(k >> 4) & 15]; out[6] = hx[k & 15]; out[7] = 0;
}

// a key being learnt for a pad button (the Controls page): the next key
// pressed, of either keyboard
static int learn_key;
static uint16_t learnt;
void input_learn_key(int on) { learn_key = on; learnt = 0; }
int  input_learnt_key(void) { int k = learnt; learnt = 0; return k; }

// a key, from either keyboard: to the menu while it is open, else the Oric
static void key_event(uint16_t k, int down)
{
	if (osd_visible()) {
		if (!down) return;
		if (learn_key) { learnt = k ? k : 0x200; learn_key = 0; return; }
		switch (k) {
		case 0x175: menu_push(MK_UP); break;
		case 0x172: menu_push(MK_DOWN); break;
		case 0x16B: menu_push(MK_LEFT); break;
		case 0x174: menu_push(MK_RIGHT); break;
		case 0x05A: case 0x15A: case 0x029: menu_push(MK_ENTER); break;
		case 0x076: menu_push(MK_ESC); break;
		case 0x066: menu_push(MK_BACK); break;
		default: if (k < 0x100) { char c = key_chr((uint8_t)k); if (c) menu_push((uint8_t)c); } break;
		}
		return;
	}
	input_key(k, down);
}

// ------------------------------------------------------------ PS/2 devices
// The Next's PS/2 socket has two channels: the main pins (channel 0) and
// pins 2/6 (channel 1, the other half of a splitter cable).  A mouse can be
// on either, so each channel is identified at start-up (reset: a mouse
// answers AA 00, a keyboard AA) and again whenever a device is plugged in.
// (AmigaNext's.)
enum { DEV_NONE, DEV_KBD, DEV_MOUSE };
static uint8_t ps2_role[2] = { DEV_KBD, DEV_NONE };

static uint32_t ps2_fifo(int ch) { return ch ? PS2_MOUSE : PS2_KBD; }
static void ps2_flush(int ch) { while (ps2_fifo(ch) & 0x100) ; }

static int ps2_recv(int ch, uint32_t ms)
{
	uint32_t t = millis(), v;
	do { if ((v = ps2_fifo(ch)) & 0x100) return v & 0xFF; } while (millis() - t < ms);
	return -1;
}

// host -> device byte, bit-banged on the open-drain lines of one channel
static int ps2_send(int ch, uint8_t v)
{
	const uint32_t CLK = 1u << ch, DAT = 4u << ch;
	uint32_t t;
	PS2_LINES = CLK;                      // clock low: inhibit the device
	delay_ms(1);
	PS2_LINES = CLK | DAT;                // start bit
	PS2_LINES = DAT;                      // release clock: the device clocks the bits in
	int par = 1;
	for (int i = 0; i < 10; i++) {
		int bit = (i < 8) ? (v >> i) & 1 : (i == 8) ? par : 1;
		if (i < 8) par ^= bit;
		t = millis();
		while (PS2_LINES & CLK) if (millis() - t > 30) goto fail;     // clock low
		PS2_LINES = bit ? 0 : DAT;
		t = millis();
		while (!(PS2_LINES & CLK)) if (millis() - t > 30) goto fail;  // clock high
	}
	PS2_LINES = 0;
	t = millis();
	while (PS2_LINES & DAT) if (millis() - t > 30) goto fail;         // ack: device pulls data low
	t = millis();
	while ((PS2_LINES & (CLK | DAT)) != (CLK | DAT)) if (millis() - t > 30) break;
	return 1;
fail:
	PS2_LINES = 0;
	return 0;
}

static int ps2_cmd(int ch, uint8_t v)
{
	for (int tries = 0; tries < 2; tries++) {
		ps2_flush(ch);
		if (!ps2_send(ch, v)) return 0;
		int r;
		uint32_t t = millis();
		while ((r = ps2_recv(ch, 30)) >= 0 && millis() - t < 60) {
			if (r == 0xFA) return 1;
			if (r == 0xFE) break;
		}
	}
	return 0;
}

// a mouse: streaming on; its packets turn paddle 1 (and its buttons are
// that paddle's button)
static uint8_t mouse_pkt[3], mouse_n;
static int16_t mouse_pos = 128;
static uint8_t mouse_btn, mouse_new, mouse_pnew;
static uint32_t mouse_word;        // the packet as MiSTer's ps2_mouse (the light gun, the trakball)
static int ps2_cmd(int ch, uint8_t v);
static void mouse_enable(int ch)
{
	ps2_role[ch] = DEV_MOUSE;
	mouse_n = 0;
	ps2_cmd(ch, 0xF4);
	printf_("ps2: mouse on channel %d\n", ch);
}
static void mouse_byte(uint8_t b)
{
	if (mouse_n == 0 && !(b & 0x08)) return;          // (out of step: wait for a first byte)
	mouse_pkt[mouse_n++] = b;
	if (mouse_n < 3) return;
	mouse_n = 0;
	int dx = mouse_pkt[1] - ((mouse_pkt[0] & 0x10) ? 256 : 0);
	// right is a lower paddle value (a7800next_core.v); half a step a count
	mouse_pos -= dx / 2;
	if (mouse_pos < 0) mouse_pos = 0;
	if (mouse_pos > 255) mouse_pos = 255;
	mouse_btn = mouse_pkt[0] & 3;
	mouse_new = 1;
	mouse_word = ((~mouse_word) & (1u << 24)) | ((uint32_t)mouse_pkt[2] << 16) | ((uint32_t)mouse_pkt[1] << 8) | mouse_pkt[0];
	mouse_pnew = 1;
}
int input_mouse_packet(uint32_t *v)
{
	if (!mouse_pnew) return 0;
	mouse_pnew = 0;
	*v = mouse_word;
	return 1;
}
int input_mouse_paddle(uint32_t *v)
{
	if (!mouse_new) return 0;
	mouse_new = 0;
	*v = (uint32_t)mouse_pos | (mouse_btn ? 0x100u : 0);
	return 1;
}

static void ps2_probe(int ch)
{
	if (!ps2_cmd(ch, 0xFF)) {
		if (ch == 1) ps2_role[ch] = DEV_NONE;
		return;
	}
	int r = -1;
	uint32_t t = millis();
	while (millis() - t < 1500 && (r = ps2_recv(ch, 50)) != 0xAA) ;
	if (r != 0xAA) return;
	if (ps2_recv(ch, 60) == 0x00) mouse_enable(ch);
	else ps2_role[ch] = DEV_KBD;
}

static int ps2_e0, ps2_f0, ps2_skip;

static void ps2_kbd_byte(uint8_t b)
{
	if (ps2_skip) { ps2_skip--; return; }
	if (b == 0xE1) { ps2_skip = 7; ps2_e0 = ps2_f0 = 0; return; }   // Pause: 8 bytes, not used
	if (b == 0xE0) { ps2_e0 = 1; return; }
	if (b == 0xF0) { ps2_f0 = 1; return; }
	if (b == 0xAA || b == 0xFA || b == 0xEE || b == 0xFE || b == 0x00 || b == 0xFF) { ps2_e0 = ps2_f0 = 0; return; }
	int down = !ps2_f0, ext = ps2_e0;
	ps2_e0 = ps2_f0 = 0;
	if (ext && (b == 0x12 || b == 0x7C)) return;  // Print Screen's fake shifts
	if (!ext && b == 0x07) { if (down) hotkey_menu = 1; return; }     // F12: menu
	key_event((ext ? 0x100 : 0) | b, down);
}

static uint8_t ps2_last[2];
static uint32_t ps2_last_t[2];

static void ps2_byte(int ch, uint8_t b)
{
	uint32_t now = millis();
	int plugged_mouse = ps2_last[ch] == 0xAA && b == 0x00 && now - ps2_last_t[ch] < 60;
	ps2_last[ch] = b; ps2_last_t[ch] = now;
	if (plugged_mouse) { mouse_enable(ch); return; }
	if (ps2_role[ch] == DEV_MOUSE) { mouse_byte(b); return; }
	else {
		if (ps2_role[ch] == DEV_NONE) ps2_role[ch] = DEV_KBD;
		ps2_kbd_byte(b);
	}
}

// ------------------------------------------------------------ Next membrane
// bit = row*7 + col.  Rows/columns as on the Next (the first of the two
// extra keys is col 6, the second col 5):
//   row0 CS Z X C V | UP EXTEND
//   row1 A S D F G  | GRAPH CAPSLOCK
//   row2 Q W E R T  | INV TRUE
//   row3 1 2 3 4 5  | EDIT BREAK
//   row4 0 9 8 7 6  | " ;
//   row5 P O I U Y  | . ,
//   row6 EN L K J H | RIGHT DELETE
//   row7 SP SS M N B| DOWN LEFT
// As PS/2 set 2 codes (0x100: E0), for the CPC way (below).  CAPS SHIFT is
// Shift, SYMBOL SHIFT Control, GRAPH Copy (Alt), INV VIDEO and TRUE VIDEO
// - and =, EDIT Esc, BREAK F10 (nothing).  EXTEND + ENTER opens the menu; EXTEND with a
// letter gives the symbols the Next's keyboard has no keys for (below).
#define K(r,c) ((r)*7+(c))
static const uint16_t memb_map[56] = {
	[K(0,0)]=0x012, [K(0,1)]=0x01A, [K(0,2)]=0x022, [K(0,3)]=0x021, [K(0,4)]=0x02A, [K(0,5)]=0,     [K(0,6)]=0x175,
	[K(1,0)]=0x01C, [K(1,1)]=0x01B, [K(1,2)]=0x023, [K(1,3)]=0x02B, [K(1,4)]=0x034, [K(1,5)]=0x011, [K(1,6)]=0,    
	[K(2,0)]=0x015, [K(2,1)]=0x01D, [K(2,2)]=0x024, [K(2,3)]=0x02D, [K(2,4)]=0x02C, [K(2,5)]=0x055, [K(2,6)]=0x04E,
	[K(3,0)]=0x016, [K(3,1)]=0x01E, [K(3,2)]=0x026, [K(3,3)]=0x025, [K(3,4)]=0x02E, [K(3,5)]=0x076, [K(3,6)]=0x009,
	[K(4,0)]=0x045, [K(4,1)]=0x046, [K(4,2)]=0x03E, [K(4,3)]=0x03D, [K(4,4)]=0x036, [K(4,5)]=0x04C, [K(4,6)]=0x052,
	[K(5,0)]=0x04D, [K(5,1)]=0x044, [K(5,2)]=0x043, [K(5,3)]=0x03C, [K(5,4)]=0x035, [K(5,5)]=0x041, [K(5,6)]=0x049,
	[K(6,0)]=0x05A, [K(6,1)]=0x04B, [K(6,2)]=0x042, [K(6,3)]=0x03B, [K(6,4)]=0x033, [K(6,5)]=0x066, [K(6,6)]=0x174,
	[K(7,0)]=0x029, [K(7,1)]=0x014, [K(7,2)]=0x03A, [K(7,3)]=0x031, [K(7,4)]=0x032, [K(7,5)]=0x16B, [K(7,6)]=0x172,
};
// EXTEND + a key: V /, B \, N [, M ]
static uint16_t memb_ext(int i)
{
	switch (i) {
	case K(0,4): return 0x04A;   // V: /
	case K(7,4): return 0x05D;   // B: backslash
	case K(7,3): return 0x054;   // N: [
	case K(7,2): return 0x05B;   // M: ]
	}
	return 0;
}

static uint32_t memb_prev[2];
static uint16_t memb_sent[56];          // the code sent for each key while held (0 none)
static uint8_t memb_shifted[56];        // (the Spectrum's way) a Shift was added for this key

static int bit_(const uint32_t *m, int i) { return (m[i >> 5] >> (i & 31)) & 1; }
static int ones_(uint32_t t) { int n = 0; for (; t; t &= t - 1) n++; return n; }

// ---- the Next's keyboard, the Spectrum's way
// (From NEXTAmiga 0.12.115 / NEXTAtari800 0.2 / NEXTGX4000.)  As the Next's
// own core does it (membrane.vhd): each extra key of the Next's keyboard
// stands for a Spectrum key with CAPS SHIFT or SYMBOL SHIFT, so a keyboard
// with only the Spectrum's 40 keys (the N-Go's, a 48K's) types the same.
// The combinations are then made into PC keys (PS/2 codes), which
// msxkeys.c turns into the MSX's:
//   CAPS SHIFT + 1 EDIT: INS, 2 CAPS LOCK: CAPS, 3 TRUE VIDEO: TAB, 4 INV
//     VIDEO: HOME, 5 6 7 8: the arrows, 9 GRAPH: CTRL, 0 DELETE: BS, SPACE
//     BREAK: STOP; with a letter: that letter shifted.  While CTRL is held
//     this way, other keys go without the Shift.
//   SYMBOL SHIFT + a key: the symbol printed on it
//   EXTEND (CAPS SHIFT + SYMBOL SHIFT, or the EXTEND key; pressed and let
//     go, it waits for the next key) + 1-5: F1-F5, 6 SELECT, 7 STOP, 8
//     GRAPH, 9 CODE / KANA, 0 Esc; + a letter the other symbols; + ENTER
//     the menu; + CAPS SHIFT 0 DEL
// CAPS SHIFT and SYMBOL SHIFT send nothing by themselves.
static int memb_spectrum = 1;
void input_spectrum_keys(int on) { memb_spectrum = on; }

#define CS_ K(0,0)
#define SS_ K(7,1)
#define SH_ 0x8000                      // (with Shift)
#define KSHIFT 0x012
#define KCTRL  0x014
static uint8_t extra_fold(int i, int *mod)
{
	switch (i) {
	case K(0,6): *mod = 1; return K(4,3);   // UP: CS 7
	case K(1,6): *mod = 1; return K(4,1);   // GRAPH: CS 9
	case K(1,5): *mod = 1; return K(3,1);   // CAPS LOCK: CS 2
	case K(2,6): *mod = 1; return K(3,3);   // INV VIDEO: CS 4
	case K(2,5): *mod = 1; return K(3,2);   // TRUE VIDEO: CS 3
	case K(3,6): *mod = 1; return K(3,0);   // EDIT: CS 1
	case K(3,5): *mod = 1; return K(7,0);   // BREAK: CS SPACE
	case K(4,6): *mod = 2; return K(5,0);   // ": SS P
	case K(4,5): *mod = 2; return K(5,1);   // ;: SS O
	case K(5,6): *mod = 2; return K(7,2);   // .: SS M
	case K(5,5): *mod = 2; return K(7,3);   // ,: SS N
	case K(6,6): *mod = 1; return K(4,2);   // RIGHT: CS 8
	case K(6,5): *mod = 1; return K(4,0);   // DELETE: CS 0
	case K(7,6): *mod = 1; return K(4,4);   // DOWN: CS 6
	case K(7,5): *mod = 1; return K(3,4);   // LEFT: CS 5
	}
	*mod = 0;
	return (uint8_t)i;
}

// the key alone (0: none): letters, digits, Enter, Space
static uint16_t plain_map(int i) { return i == K(0,5) || i == CS_ || i == SS_ || i % 7 >= 5 ? 0 : memb_map[i]; }

// SYMBOL SHIFT + a key: the symbol printed on it, as the key (with Shift or
// not) that types it on a US PC keyboard; msxkeys.c finds the MSX's key for
// the character (NEXTMSX: NEXTGX4000 had the CPC's keys here)
static uint16_t sym_map(int i)
{
	switch (i) {
	case K(3,0): return 0x016|SH_;  // 1 !
	case K(3,1): return 0x01E|SH_;  // 2 @
	case K(3,2): return 0x026|SH_;  // 3 #
	case K(3,3): return 0x025|SH_;  // 4 $
	case K(3,4): return 0x02E|SH_;  // 5 %
	case K(4,4): return 0x03D|SH_;  // 6 &
	case K(4,3): return 0x052;      // 7 '
	case K(4,2): return 0x046|SH_;  // 8 (
	case K(4,1): return 0x045|SH_;  // 9 )
	case K(4,0): return 0x04E|SH_;  // 0 _
	case K(2,3): return 0x041|SH_;  // R <
	case K(2,4): return 0x049|SH_;  // T >
	case K(5,1): return 0x04C;      // O ;
	case K(5,0): return 0x052|SH_;  // P "
	case K(6,4): return 0x036|SH_;  // H ^
	case K(6,3): return 0x04E;      // J -
	case K(6,2): return 0x055|SH_;  // K +
	case K(6,1): return 0x055;      // L =
	case K(0,1): return 0x04C|SH_;  // Z :
	case K(0,3): return 0x04A|SH_;  // C ?
	case K(0,4): return 0x04A;      // V /
	case K(7,4): return 0x03E|SH_;  // B *
	case K(7,3): return 0x041;      // N ,
	case K(7,2): return 0x049;      // M .
	}
	return 0;
}

// EXTEND + a letter: the other symbols
static uint16_t ext_sym(int i)
{
	switch (i) {
	case K(1,0): return 0x00E|SH_;  // A ~
	case K(1,1): return 0x05D|SH_;  // S |
	case K(1,2): return 0x05D;      // D backslash (the yen sign on a Japanese MSX)
	case K(1,3): return 0x054|SH_;  // F {
	case K(1,4): return 0x05B|SH_;  // G }
	case K(5,4): return 0x054;      // Y [
	case K(5,3): return 0x05B;      // U ]
	case K(6,4): return 0x00E;      // H `
	}
	return sym_map(i);
}
// EXTEND + 1..0: F1-F5, SELECT (F7), STOP (F8), GRAPH (Alt), CODE / KANA (right Alt), Esc
static const uint16_t ext_digit[10] = { 0x005, 0x006, 0x004, 0x00C, 0x003, 0x083, 0x00A, 0x011, 0x111, 0x076 };

// CAPS SHIFT + a key
static uint16_t caps_map(int i)
{
	switch (i) {
	case K(3,0): return 0x170;      // 1 EDIT: INS
	case K(3,1): return 0x058;      // 2 CAPS LOCK
	case K(3,2): return 0x00D;      // 3 TRUE VIDEO: TAB
	case K(3,3): return 0x16C;      // 4 INV VIDEO: HOME / CLS
	case K(3,4): return 0x16B;      // 5 left
	case K(4,4): return 0x172;      // 6 down
	case K(4,3): return 0x175;      // 7 up
	case K(4,2): return 0x174;      // 8 right
	case K(4,1): return KCTRL;      // 9 GRAPH: CTRL
	case K(4,0): return 0x066;      // 0 DELETE: BS
	case K(7,0): return 0x00A;      // SPACE BREAK: STOP (with CAPS SHIFT + 9 held: CTRL + STOP)
	}
	uint16_t a = plain_map(i);
	return a ? a | SH_ : 0;
}

static uint8_t shift_n;                 // keys holding the Shift this way
static void sent_key(int i, uint16_t a, int down)
{
	if (!a) return;
	if (down) {
		if ((a & SH_) && !osd_visible()) { memb_shifted[i] = 1; if (!shift_n++) key_event(KSHIFT, 1); }
		key_event(a & 0x1FF, 1);
	}
	else {
		key_event(a & 0x1FF, 0);
		if (memb_shifted[i]) { memb_shifted[i] = 0; if (shift_n && !--shift_n) key_event(KSHIFT, 0); }
	}
}

static uint8_t ext_wait, ext_used, ext_was;

static void membrane_spectrum(const uint32_t *m, const uint32_t *ch)
{
	int cs = bit_(m, CS_), ss = bit_(m, SS_);
	int chord = cs && ss, ext_now = bit_(m, K(0,5)) || chord;
	if (ext_now && !ext_was) ext_used = 0;
	if (!ext_now && ext_was && !ext_used) ext_wait = 1;
	ext_was = ext_now;
	int ctrl = 0;                       // Control held this way
	for (int j = 0; j < 56; j++) if ((memb_sent[j] & 0x1FF) == KCTRL) ctrl = 1;
	for (int i = 0; i < 56; i++) {
		if (!bit_(ch, i) || i == K(0,5) || i == CS_ || i == SS_) continue;
		if (!bit_(m, i)) {
			if (memb_sent[i]) { sent_key(i, memb_sent[i], 0); memb_sent[i] = 0; }
			continue;
		}
		int mod, b = extra_fold(i, &mod);
		uint16_t a;
		if (ext_now || ext_wait) {
			ext_used = 1; ext_wait = 0;
			if (b == K(6,0) && !mod) { hotkey_menu = 1; memb_sent[i] = 0; continue; }
			int c = mod == 1 || (!mod && cs && !chord);
			int digit = -1;
			if (b >= K(3,0) && b <= K(3,4)) digit = b - K(3,0);
			if (b >= K(4,0) && b <= K(4,4)) digit = 9 - (b - K(4,0));
			if (c && b == K(4,0)) a = 0x171;           // Clr
			else if (digit >= 0 && !mod) a = ext_digit[digit];
			else a = mod ? 0 : ext_sym(b);
		}
		else if (mod == 2 || (!mod && ss)) a = sym_map(b);
		else if (mod == 1 || cs) {
			a = caps_map(b);
			if (ctrl && !mod && (a & SH_)) a &= 0x1FF;   // (Control held: no Shift)
		}
		else a = plain_map(b);
		memb_sent[i] = a;
		if (a) { sent_key(i, a, 1); if ((a & 0x1FF) == KCTRL) ctrl = 1; }
	}
}

// (switching between the two ways: every key the keyboard holds let go first)
void input_membrane_release(void)
{
	for (int i = 0; i < 56; i++)
		if (memb_sent[i]) {
			if (memb_spectrum) sent_key(i, memb_sent[i], 0);
			else key_event(memb_sent[i], 0);
			memb_sent[i] = 0;
		}
	shift_n = 0; ext_wait = 0;
}

static void membrane_poll(void)
{
	uint32_t m[2] = { KEYB_LO, KEYB_HI };
	// a floating or misread matrix shows lots of keys at once: ignore it
	if (ones_(m[0]) + ones_(m[1]) > 8) m[0] = m[1] = 0;
	uint32_t ch[2] = { m[0] ^ memb_prev[0], m[1] ^ memb_prev[1] };
	if (!(ch[0] | ch[1])) return;
	memb_prev[0] = m[0]; memb_prev[1] = m[1];
	if (memb_spectrum) { kb_from_next = 1; membrane_spectrum(m, ch); kb_from_next = 0; return; }
	// the CPC way (Keyboard > Next keyboard: CPC, as 0.6): CAPS SHIFT is
	// Shift, SYMBOL SHIFT Control, each key itself
	int extend = bit_(m, K(0,5));
	for (int i = 0; i < 56; i++) {
		if (!bit_(ch, i) || i == K(0,5)) continue;
		if (bit_(m, i)) {
			uint16_t k = memb_map[i];
			if (extend) {
				if (i == K(6,0)) { hotkey_menu = 1; memb_sent[i] = 0; continue; }
				uint16_t e = memb_ext(i);
				if (e) k = e;
			}
			memb_sent[i] = k;
			if (k) key_event(k, 1);
		}
		else if (memb_sent[i]) {
			key_event(memb_sent[i], 0);
			memb_sent[i] = 0;
		}
	}
}

// ------------------------------------------------------------ the pads' buttons as keys
// The buttons, a bit each: B, C, Z, Y, X, A, Start, Mode (the order of
// core_cfg2's Fire mask).  Each can be given a key; those that are Fire go
// to the core directly.  Start + Z on a 6-button pad opens the menu, and
// nothing goes to the Oric until every button is up again.
static uint16_t pad_key[8];
static uint8_t pad_on;            // the pads' buttons are read (not while the menu is open)
static uint8_t pads_prev[2];
static uint8_t pads_hold;
static uint8_t pad_learn;         // the Controls page waits for a button
static int8_t  pad_learnt = -1;

void input_pad_keys(const uint16_t *keys) { memcpy(pad_key, keys, sizeof(pad_key)); }
void input_pad_learn(int on) { pad_learn = on; pad_learnt = -1; }
int  input_pad_learnt(void) { int b = pad_learnt; pad_learnt = -1; return b; }

static uint8_t pad_buttons(uint32_t raw, int port)
{
	uint32_t j = port ? (raw >> 11) & 0x3F : raw & 0x3F;
	uint32_t e = port ? (raw >> 17) & 0x1F : (raw >> 6) & 0x1F;
	uint32_t m = port ? (raw >> 23) & 1 : (raw >> 22) & 1;
	// {Mode, Start, A, X, Y, Z, C, B}
	return (uint8_t)(((j >> 4) & 3) | (e << 2) | (m << 7));
}

static void pads_release(void)
{
	for (int p = 0; p < 2; p++)
		for (int b = 0; b < 8; b++)
			if ((pads_prev[p] >> b) & 1 && pad_key[b]) input_key(pad_key[b], 0);
	pads_prev[0] = pads_prev[1] = 0;
}

static void pads_poll(void)
{
	uint32_t raw = JOY_RAW;
	uint8_t now[2] = { pad_buttons(raw, 0), pad_buttons(raw, 1) };
	// Start + Z: the menu.  (0.7) Held together 30 ms, then not again until
	// both are let go for 60 ms: a pad read that drops out for a moment
	// opened and at once closed the menu.
	{
		static uint32_t t_on, t_off;
		static uint8_t armed = 1;
		uint32_t ms = millis();
		int chord = (now[0] & 0x44) == 0x44 || (now[1] & 0x44) == 0x44;
		int none  = !((now[0] | now[1]) & 0x44);
		if (!chord) t_on = ms;
		if (!none) t_off = ms;
		if (!armed && ms - t_off >= 60) armed = 1;
		if (armed && chord && ms - t_on >= 30) { hotkey_menu = 1; pads_hold = 1; armed = 0; t_off = ms; }
	}
	for (int p = 0; p < 2; p++) {
		uint8_t pressed = now[p] & ~pads_prev[p];
		if (pad_learn && pressed) {
			for (int b = 0; b < 8; b++) if ((pressed >> b) & 1) { pad_learnt = b; break; }
			pad_learn = 0;
		}
	}
	if (pads_hold) {
		if (!(now[0] | now[1])) pads_hold = 0;
		pads_release();
		pads_prev[0] = now[0]; pads_prev[1] = now[1];
		return;
	}
	if (!pad_on || osd_visible()) { pads_release(); pads_prev[0] = now[0]; pads_prev[1] = now[1]; return; }
	for (int p = 0; p < 2; p++) {
		uint8_t ch = now[p] ^ pads_prev[p];
		for (int b = 0; b < 8; b++)
			if ((ch >> b) & 1 && pad_key[b]) input_key(pad_key[b], (now[p] >> b) & 1);
		pads_prev[p] = now[p];
	}
}

void input_pads(int on) { pad_on = on; if (!on) pads_release(); }
int  input_pads_held(void) { return pads_hold; }
void input_pads_hold(void) { pads_hold = 1; }

// ------------------------------------------------------------ buttons
static uint32_t btn_prev, reset_t0;

static void buttons_poll(void)
{
	uint32_t b = INPUTS & (BTN_DRIVE | BTN_NMI | BTN_RESET);
	uint32_t pressed = b & ~btn_prev;
	if (pressed & BTN_DRIVE) hotkey_menu = 1;
	if (pressed & BTN_RESET) reset_t0 = millis();
	if ((b & BTN_RESET) && millis() - reset_t0 > 2000) { CORE_CFG = 0; MISC = MISC_REBOOT_NEXT; }   // back to NextZXOS (the console held first)
	if ((btn_prev & BTN_RESET) && !(b & BTN_RESET)) hotkey_reset = 1;
	btn_prev = b;
}

// ------------------------------------------------------------ public
void input_init(void)
{
	memset(memb_sent, 0, sizeof(memb_sent));
	memset(key_hold, 0, sizeof(key_hold));
	memb_prev[0] = memb_prev[1] = 0;
	memset(memb_shifted, 0, sizeof(memb_shifted)); shift_n = 0; ext_wait = 0;
	ps2_probe(0);
	ps2_probe(1);
}

void input_poll(void)
{
	uint32_t v;
	while ((v = PS2_KBD) & 0x100)   ps2_byte(0, (uint8_t)v);
	while ((v = PS2_MOUSE) & 0x100) ps2_byte(1, (uint8_t)v);
	membrane_poll();
	buttons_poll();
	pads_poll();
}
