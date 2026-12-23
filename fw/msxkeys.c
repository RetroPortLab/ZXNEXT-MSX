// NEXTMSX: the PC's (and the Next's) keys to the MSX keyboard's matrix.
//
// The matrix is 11 rows of 8 keys, a bit each in core_cfg3-5.  Letters,
// digits and the named keys go by place.  The symbol keys go by place too,
// or (kb_chars) by character: the character the PC key types, shifted or
// not, is looked up on the MSX's keyboard (international or Japanese), and
// the MSX's SHIFT is pressed or let go for it as that keyboard needs.
//
// GPL-3.0 (Tyke / Retro Port Lab)
#include "lib.h"
#include "hw.h"
#include "msxkeys.h"

uint8_t kb_chars = 1, kb_pc_us, kb_msx_jp, kb_from_next;

#define RB(r, b) ((r) * 8 + (b))
#define K_SHIFT RB(6, 0)

// the keys that go by place: PS/2 code (| 0x100 for E0), matrix place
static const struct { uint16_t k; uint8_t rb; } place[] = {
	{ 0x1C, RB(2,6) }, { 0x32, RB(2,7) }, { 0x21, RB(3,0) }, { 0x23, RB(3,1) }, { 0x24, RB(3,2) }, { 0x2B, RB(3,3) },   // A-F
	{ 0x34, RB(3,4) }, { 0x33, RB(3,5) }, { 0x43, RB(3,6) }, { 0x3B, RB(3,7) }, { 0x42, RB(4,0) }, { 0x4B, RB(4,1) },   // G-L
	{ 0x3A, RB(4,2) }, { 0x31, RB(4,3) }, { 0x44, RB(4,4) }, { 0x4D, RB(4,5) }, { 0x15, RB(4,6) }, { 0x2D, RB(4,7) },   // M-R
	{ 0x1B, RB(5,0) }, { 0x2C, RB(5,1) }, { 0x3C, RB(5,2) }, { 0x2A, RB(5,3) }, { 0x1D, RB(5,4) }, { 0x22, RB(5,5) },   // S-X
	{ 0x35, RB(5,6) }, { 0x1A, RB(5,7) },                                                                               // Y Z
	{ 0x14, RB(6,1) }, { 0x114, RB(6,1) },      // Ctrl: CTRL
	{ 0x11, RB(6,2) },                          // left Alt: GRAPH
	{ 0x58, RB(6,3) },                          // Caps Lock: CAPS
	{ 0x111, RB(6,4) },                         // right Alt: CODE / KANA
	{ 0x05, RB(6,5) }, { 0x06, RB(6,6) }, { 0x04, RB(6,7) }, { 0x0C, RB(7,0) }, { 0x03, RB(7,1) },   // F1-F5
	{ 0x76, RB(7,2) }, { 0x0D, RB(7,3) },       // Esc, Tab
	{ 0x0A, RB(7,4) }, { 0x169, RB(7,4) },      // F8, End: STOP
	{ 0x66, RB(7,5) },                          // Backspace: BS
	{ 0x83, RB(7,6) }, { 0x17A, RB(7,6) },      // F7, Page Down: SELECT
	{ 0x5A, RB(7,7) }, { 0x15A, RB(7,7) },      // Enter: RETURN
	{ 0x29, RB(8,0) }, { 0x16C, RB(8,1) }, { 0x170, RB(8,2) }, { 0x171, RB(8,3) },   // Space, Home, Insert, Delete
	{ 0x16B, RB(8,4) }, { 0x175, RB(8,5) }, { 0x172, RB(8,6) }, { 0x174, RB(8,7) },  // left, up, down, right
	{ 0x7C, RB(9,0) }, { 0x79, RB(9,1) }, { 0x14A, RB(9,2) }, { 0x70, RB(9,3) }, { 0x69, RB(9,4) }, { 0x72, RB(9,5) },   // the number pad
	{ 0x7A, RB(9,6) }, { 0x6B, RB(9,7) }, { 0x73, RB(10,0) }, { 0x74, RB(10,1) }, { 0x6C, RB(10,2) }, { 0x75, RB(10,3) },
	{ 0x7D, RB(10,4) }, { 0x7B, RB(10,5) }, { 0x71, RB(10,7) },
};
// the symbol keys: the PC key, its place on the MSX's keyboard, and what it
// types on a US PC keyboard (plain, shifted)
static const struct { uint8_t k, rb; char un, sh; } sym[] = {
	{ 0x45, RB(0,0), '0', ')' }, { 0x16, RB(0,1), '1', '!' }, { 0x1E, RB(0,2), '2', '@' }, { 0x26, RB(0,3), '3', '#' },
	{ 0x25, RB(0,4), '4', '$' }, { 0x2E, RB(0,5), '5', '%' }, { 0x36, RB(0,6), '6', '^' }, { 0x3D, RB(0,7), '7', '&' },
	{ 0x3E, RB(1,0), '8', '*' }, { 0x46, RB(1,1), '9', '(' }, { 0x4E, RB(1,2), '-', '_' }, { 0x55, RB(1,3), '=', '+' },
	{ 0x5D, RB(1,4), '\\', '|' }, { 0x54, RB(1,5), '[', '{' }, { 0x5B, RB(1,6), ']', '}' }, { 0x4C, RB(1,7), ';', ':' },
	{ 0x52, RB(2,0), '\'', '"' }, { 0x0E, RB(2,1), '`', '~' }, { 0x41, RB(2,2), ',', '<' }, { 0x49, RB(2,3), '.', '>' },
	{ 0x4A, RB(2,4), '/', '?' }, { 0x61, RB(2,5), '\\', '|' },
};
#define SYMS (sizeof(sym) / sizeof(sym[0]))
// a UK PC keyboard's differences: 2 ", 3 (pound: #), ' @, # ~ (the key a US
// one has \ on), ` (not sign: `)
static void uk_fix(uint8_t k, char *un, char *sh)
{
	switch (k) {
	case 0x1E: *sh = '"'; break;
	case 0x52: *sh = '@'; break;
	case 0x5D: *un = '#'; *sh = '~'; break;
	case 0x0E: *sh = '`'; break;
	}
}
// the MSX's symbol keys, in the matrix's order from row 0 bit 0 (22 keys):
// what each types plain and with SHIFT.  \ is the yen key on a Japanese one.
static const char intl_un[] = "0123456789-=\\[];'`,./\0";
static const char intl_sh[] = ")!@#$%^&*(_+|{}:\"~<>?\0";
static const char jp_un[]   = "0123456789-^\\@[;:],./\0";
static const char jp_sh[]   = "\0!\"#$%&'()=~|`{+*}<>?_";

static uint8_t mx[11];                 // the keys held, by place
static uint8_t top5;
static uint8_t shifts;                 // the PC's Shift keys held (bit 0 left, 1 right)
// the symbol keys held by character: the PC key, the MSX key, the SHIFT it wants
static struct { uint8_t k, rb, sh; } held[6];
static uint8_t nheld;

static void put(void)
{
	uint8_t m[11];
	memcpy(m, mx, 11);
	if (shifts) m[6] |= 1;
	for (int i = 0; i < nheld; i++) m[held[i].rb >> 3] |= 1 << (held[i].rb & 7);
	if (nheld) { if (held[nheld - 1].sh) m[6] |= 1; else m[6] &= ~1; }   // (the last one pressed has the say)
	CORE_CFG3 = m[0] | m[1] << 8 | m[2] << 16 | (uint32_t)m[3] << 24;
	CORE_CFG4 = m[4] | m[5] << 8 | m[6] << 16 | (uint32_t)m[7] << 24;
	CORE_CFG5 = m[8] | m[9] << 8 | m[10] << 16 | (uint32_t)top5 << 24;
}

void msx_cfg5_top(uint8_t v) { top5 = v; put(); }

void msx_keys_clear(void)
{
	memset(mx, 0, sizeof(mx));
	shifts = 0; nheld = 0;
	put();
}

void msx_key(uint16_t k, int down)
{
	if (k == 0x12 || k == 0x59) {
		uint8_t b = k == 0x12 ? 1 : 2;
		if (down) shifts |= b; else shifts &= ~b;
		put();
		return;
	}
	if (k < 0x100)
		for (unsigned i = 0; i < SYMS; i++) if (sym[i].k == k) {
			uint8_t rb = sym[i].rb;
			if (!kb_chars) {
				if (down) mx[rb >> 3] |= 1 << (rb & 7); else mx[rb >> 3] &= ~(1 << (rb & 7));
				put();
				return;
			}
			for (int j = 0; j < nheld; j++)                    // (let go, or pressed again: out of the list first)
				if (held[j].k == k) { memmove(&held[j], &held[j + 1], (nheld - 1 - j) * sizeof(held[0])); nheld--; break; }
			if (down && nheld < 6) {
				char un = sym[i].un, sh = sym[i].sh;
				if (!kb_pc_us && !kb_from_next) uk_fix((uint8_t)k, &un, &sh);
				char c = shifts ? sh : un;
				const char *mu = kb_msx_jp ? jp_un : intl_un, *ms = kb_msx_jp ? jp_sh : intl_sh;
				uint8_t want = shifts != 0;
				for (int p = 0; p < 22; p++) {
					if (mu[p] == c) { rb = p; want = 0; break; }
					if (ms[p] == c) { rb = p; want = 1; break; }
				}
				held[nheld].k = (uint8_t)k; held[nheld].rb = rb; held[nheld].sh = want;
				nheld++;
			}
			put();
			return;
		}
	for (unsigned i = 0; i < sizeof(place) / sizeof(place[0]); i++) if (place[i].k == k) {
		uint8_t rb = place[i].rb;
		if (down) mx[rb >> 3] |= 1 << (rb & 7); else mx[rb >> 3] &= ~(1 << (rb & 7));
		put();
		return;
	}
}
