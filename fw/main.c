// NEXTMSX control firmware: loads the MSX's system ROMs, cartridges and disk
// images from the SD card and runs the OSD menu.  (NEXTGX4000's firmware,
// which is NEXT7800's, made over for the MSX: its menu, settings file and
// file list are the same, with NEXTSNES's Controls, Picture and Sound pages.)
//
// GPL-3.0 (Tyke / Retro Port Lab)
#include "lib.h"
#include "hw.h"
#include "osd.h"
#include "icons.h"
#include "input.h"
#include "msxkeys.h"
#include "fatfs/ff.h"
int rtc_send(void);      // rtc.c
#include "version.h"     // CORE_VERSION, made from ../VERSION by the Makefile or tools/build_fw.ps1

#define VERSION "NEXTMSX " CORE_VERSION
#define SYS_DIR "/msx/system"

// Drives: 0: and 1: are the first FAT32 or exFAT partition of SD0 (the card the
// Next boots from) and SD1; 2: and 3: are SD0's partitions 2 and 3.
PARTITION VolToPart[FF_VOLUMES] = { {0,0}, {1,0}, {0,2}, {0,3} };
static FATFS fs[FF_VOLUMES];
static int sd_mounted;
static int card_ok[FF_VOLUMES];
static int home_card;            // the card with /msx: the default drive


// ------------------------------------------------------------ settings
static char cart[2][PATH_LEN];   // the cartridges in slots 1 and 2 (paths; empty: none)
static char disk[2][PATH_LEN];   // the disks in drives A and B
static char hdd[PATH_LEN];       // the hard disk image (with it, slot 2 is the IDE interface)
static char tape[PATH_LEN];      // the cassette
static char sysname[40];         // the system ROMs: a folder in /msx/system
static uint8_t map_sel[2];       // each slot's mapper: 0 found from the ROM, else msx_cart.sv's kind
static uint8_t slot2_extra;      // slot 2 while it is empty: 0 nothing, 1 an SCC, 2 an SCC+
static uint8_t speed;            // the CPU: 0 3.58, 1 5.37, 2 7.16, 3 10.74 MHz
static uint8_t rate;             // 0 as the program sets it, 1 60 Hz, 2 50 Hz
static uint8_t fm = 1;           // MSX-MUSIC
static uint8_t psg2;             // a second PSG (ports 10h-13h)
static uint8_t mouse;            // 0 none, 1 a mouse in joystick port 1, 2 in port 2, 3 Arkanoid's paddle in port 1, 4 in port 2
static uint8_t border = 1;       // the border shown round the picture
static uint8_t pause_menu;       // the MSX stands still while the menu is open
static uint8_t mdpad = 1;        // Mega Drive pads
static uint8_t joyswap = 1;      // player 1 on the right-hand port
// the picture's position, -50..+50 each, kept as 0..100 (50: the middle)
static uint8_t pos[4] = { 50, 50, 50, 50 };   // HDMI left-right, up-down, RGB left-right, up-down

// the keyboard's controls (input.h's KM_ order): player 1 up, down, left,
// right, trigger A, trigger B; player 2's; then (unused), reset, pause, (two
// unused).  None to start with: the cursor keys and Space are the MSX's own,
// and most games read them.
static uint16_t keys[KM_COUNT];

// the pad buttons' jobs, in the order B C Z Y X A Start Mode
enum { J_NONE, J_FIRE1, J_FIRE2, J_PAUSE, J_UNUSED4, J_RESET, JOBS };
static const uint8_t job_default[8] = { J_FIRE2, J_NONE, J_NONE, J_NONE, J_NONE, J_FIRE1, J_NONE, J_NONE };
static uint8_t job[8] = { J_FIRE2, J_NONE, J_NONE, J_NONE, J_NONE, J_FIRE1, J_NONE, J_NONE };

static uint8_t hdmi720 = 1;      // a new install starts at 720p
static uint8_t pal576;
static uint8_t aspect43 = 1;     // 720p: 4:3 or wide (whole pixels)
static uint8_t scanlines;
static uint8_t cblend;           // composite blend (each pixel with the one before)
static uint8_t vga_mode;         // VGA connector: 0 as the Next is set up, 1 31 kHz, 2 15 kHz RGB
static int8_t  next_rgb = -1;    // the Next's config.ini: 1 scandoubler=0 (RGB), 0 VGA, -1 not found
static uint8_t lowpass;          // 0 off, 1 light, 2 strong
static uint8_t hdmi_audio = 1;
static uint8_t autoload = 0;     // (0.8: off on a new install) start with the cartridges and disks that were in

static int running;              // the MSX is started
static char status_msg[34];
static char sys_info[34];        // what was loaded, for the menu

static const char *cfg_name(void) { return "/msx/nextmsx.cfg"; }

static int atoi_(const char *v) { int n = 0; while (*v >= '0' && *v <= '9') n = n * 10 + *v++ - '0'; return n; }

static const struct { const char *key; uint8_t *v; uint8_t max; } cfg_num[] = {
	{ "mapper1", &map_sel[0], 9 }, { "mapper2", &map_sel[1], 9 }, { "slot2_sound", &slot2_extra, 2 },
	{ "cpu_speed", &speed, 3 }, { "frame_rate", &rate, 2 }, { "msx_music", &fm, 1 }, { "second_psg", &psg2, 1 },
	{ "mouse", &mouse, 4 }, { "border", &border, 1 }, { "pause_with_menu", &pause_menu, 1 },
	{ "megadrive_pads", &mdpad, 1 }, { "swap_ports", &joyswap, 1 },
	{ "hdmi_left_right", &pos[0], 100 }, { "hdmi_up_down", &pos[1], 100 }, { "rgb_left_right", &pos[2], 100 }, { "rgb_up_down", &pos[3], 100 },
	{ "job_b", &job[0], JOBS - 1 }, { "job_c", &job[1], JOBS - 1 }, { "job_z", &job[2], JOBS - 1 }, { "job_y", &job[3], JOBS - 1 },
	{ "job_x", &job[4], JOBS - 1 }, { "job_a", &job[5], JOBS - 1 }, { "job_start", &job[6], JOBS - 1 }, { "job_mode", &job[7], JOBS - 1 },
	{ "aspect43", &aspect43, 1 }, { "scanlines", &scanlines, 3 }, { "composite_blend", &cblend, 1 },
	{ "lowpass", &lowpass, 2 }, { "hdmi_audio", &hdmi_audio, 1 }, { "autoload", &autoload, 1 },
	{ "keys_by_character", &kb_chars, 1 }, { "pc_keyboard_us", &kb_pc_us, 1 },
};
#define CFG_NUMS (sizeof(cfg_num) / sizeof(cfg_num[0]))
static const struct { const char *key; char *v; uint16_t len; } cfg_str[] = {
	{ "system", sysname, sizeof(sysname) }, { "cartridge1", cart[0], PATH_LEN }, { "cartridge2", cart[1], PATH_LEN },
	{ "disk_a", disk[0], PATH_LEN }, { "disk_b", disk[1], PATH_LEN }, { "hard_disk", hdd, PATH_LEN }, { "tape", tape, PATH_LEN },
};
#define CFG_STRS (sizeof(cfg_str) / sizeof(cfg_str[0]))

static const char *hdmi_name(void) { return hdmi720 ? "720p" : pal576 ? "576p" : "480p"; }

static void cfg_save(void)
{
	FIL fl; UINT n; char *line = (char *)scratch;
	if (f_open(&fl, cfg_name(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	// (a piece at a time: the paths alone can be 1.4 KB)
	for (unsigned i = 0; i < CFG_STRS; i++) {
		snprintf_(line, 400, "%s=%s\n", cfg_str[i].key, cfg_str[i].v);
		f_write(&fl, line, strlen(line), &n);
	}
	snprintf_(line, 400, "hdmi_video=%s\nvga=%s\n", hdmi_name(), vga_mode == 1 ? "31k" : vga_mode == 2 ? "15k" : "auto");
	for (unsigned i = 0; i < CFG_NUMS; i++) { int l = strlen(line); snprintf_(line + l, 2000 - l, "%s=%u\n", cfg_num[i].key, *cfg_num[i].v); }
	{ int l = strlen(line); snprintf_(line + l, 2000 - l, "keys="); }
	for (int i = 0; i < KM_COUNT; i++) { int l = strlen(line); snprintf_(line + l, 2000 - l, i ? ",%u" : "%u", keys[i]); }
	{ int l = strlen(line); snprintf_(line + l, 2000 - l, "\n"); }
	f_write(&fl, line, strlen(line), &n);
	f_close(&fl);
}

// The Next's own video setting (NextZXOS keeps it): scandoubler=0 is 15 kHz
// RGB for SCART, 1 is 31 kHz VGA (NEXTMegaCD's)
static __attribute__((noinline)) void next_cfg_load(void)
{
	FIL f; UINT n;
	if (f_open(&f, "0:/machines/next/config.ini", FA_READ) != FR_OK &&
	    f_open(&f, "1:/machines/next/config.ini", FA_READ) != FR_OK) return;
	char *data = (char *)scratch;
	f_read(&f, data, sizeof(scratch) - 1, &n);
	data[n] = 0;
	f_close(&f);
	for (char *l = data; *l; ) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *c = strchr(l, ';'); if (c) *c = 0;
		while (*l == ' ' || *l == '\t') l++;
		if (!memcmp(l, "scandoubler", 11)) {
			char *v = strchr(l, '=');
			if (v) { v++; while (*v == ' ') v++; next_rgb = *v == '0'; }
		}
		if (!e) break;
		l = e + 1;
	}
}


static __attribute__((noinline)) void cfg_load(void)
{
	FIL fl; UINT n;
	if (f_open(&fl, cfg_name(), FA_READ) != FR_OK) return;
	char *data = (char *)scratch;
	f_read(&fl, data, sizeof(scratch) - 1, &n);
	data[n] = 0;
	f_close(&fl);
	for (char *l = data; *l; ) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *r = strchr(l, '\r'); if (r) *r = 0;
		char *v = strchr(l, '=');
		if (v) {
			*v++ = 0;
			if (!strcmp(l, "hdmi_video")) { hdmi720 = !strcmp(v, "720p"); pal576 = !strcmp(v, "576p"); }
			else if (!strcmp(l, "keys")) {
				for (int i = 0; i < KM_COUNT && *v; i++) {
					int x = atoi_(v); keys[i] = x < 0x200 ? x : 0;
					while (*v && *v != ',') v++;
					if (*v == ',') v++;
				}
			}
			else if (!strcmp(l, "vga")) vga_mode = !strcmp(v, "31k") ? 1 : !strcmp(v, "15k") ? 2 : 0;
			else {
				for (unsigned i = 0; i < CFG_STRS; i++) if (!strcmp(l, cfg_str[i].key)) strlcpy_(cfg_str[i].v, v, cfg_str[i].len);
				for (unsigned i = 0; i < CFG_NUMS; i++) if (!strcmp(l, cfg_num[i].key)) { int x = atoi_(v); *cfg_num[i].v = x > cfg_num[i].max ? cfg_num[i].max : x; }
			}
		}
		if (!e) break;
		l = e + 1;
	}
}

// ------------------------------------------------------------ core control
static uint32_t cfg_shadow;      // the bits only the loader sets: run, cold
// what the loader found
static uint8_t rom_on;           // {Kanji driver, disk, MSX-MUSIC, sub, logo} ROM is in
static uint8_t have_kfont, f4inv, disk7ff8;
static uint8_t c_kind[2], c_mask[2], c_base[2];

// 15 kHz RGB on the VGA connector (HDMI then 480p, without the menu)
static int vga_rgb(void) { return vga_mode == 2 || (vga_mode == 0 && next_rgb == 1); }

static void set_video(void)
{
	VIDEO = (scanlines & 3) | (aspect43 ? 8u : 0) | (cblend ? 0x40u : 0) | (pal576 ? 0x100u : 0) | ((uint32_t)hdmi720 << 14);
	MISC  = (hdmi_audio ? 0 : MISC_DVI) | (vga_rgb() ? MISC_RGB15K : 0);
	uint32_t p = 0;
	for (int i = 0; i < 4; i++) p |= (uint32_t)((pos[i] - 50) & 0x7F) << (i * 7);
	POS_CFG = p;
}

static int joyoff_set;           // the pads kept from the MSX, as core_write last wrote it
static void core_write(void)
{
	uint32_t c = cfg_shadow & (CC_RUN | CC_COLD);
	c |= CC_SPEED(speed) | CC_LOWPASS(lowpass) | (mouse > 2 ? CC_MOUSE(mouse - 2) | CC_VAUS : CC_MOUSE(mouse));
	if (rate)        c |= CC_FORCEHZ | (rate == 2 ? CC_HZ50 : 0);
	if (have_kfont)  c |= CC_KANJI;
	if (fm)          c |= CC_OPLL;
	if (psg2)        c |= CC_PSG2;
	if (f4inv)       c |= CC_F4INV;
	if (disk7ff8)    c |= CC_DISK7FF8;
	if (mdpad)       c |= CC_MDPAD;
	if (joyswap)     c |= CC_JOYSWAP;
	if (border)      c |= CC_BORDER;
	if (pause_menu && osd_visible() && running) c |= CC_PAUSE;
	joyoff_set = osd_visible() || input_pads_held();
	if (joyoff_set) c |= CC_JOYOFF;
	CORE_CFG = c;
	uint32_t m = 0;
	for (int b = 0; b < 8; b++) m |= (uint32_t)(job[b] & 15) << (b * 4);
	CORE_CFG2 = m;
	CORE_CFG9 = c_kind[0] | c_kind[1] << 4 | c_base[0] << 8 | c_base[1] << 10 | (uint32_t)(rom_on & (fm ? 0x1F : 0x1B)) << 12;
	input_kbjoy_top(c_mask[0]);
	msx_cfg5_top(c_mask[1]);
}

// ------------------------------------------------------------ the SRAM
static void sram_wait(void) { while (DL_BUSY & 1) ; }

// bytes from a file into the SRAM at a word address (an even byte in a
// word's low half); 0 if it could not be read whole
static int file_to_sram(FIL *f, uint32_t waddr, uint32_t size)
{
	UINT n;
	uint32_t a = 0;
	DL_ADDR = waddr;
	while (a < size) {
		uint32_t want = size - a > 2048 ? 2048 : size - a;
		if (f_read(f, scratch, want, &n) != FR_OK || !n) break;
		if (n & 1) scratch[n] = 0;
		for (UINT i = 0; i < n; i += 2) DL_DATA = scratch[i] | ((uint32_t)scratch[i + 1] << 8);
		a += n;
	}
	sram_wait();
	return a >= size;
}

static void fill_sram(uint32_t waddr, uint32_t words, uint16_t v)
{
	DL_ADDR = waddr;
	while (words--) DL_DATA = v;
	sram_wait();
}

static uint16_t sram_word(void)
{
	SRAM_RD = 0;
	sram_wait();
	return (uint16_t)SRAM_RD;
}


// ------------------------------------------------------------ files
static const char *basename_(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static int ext_is(const char *name, const char *ext) { const char *e = strrchr(name, '.'); return e && !strcasecmp(e, ext); }
static uint32_t le32(const uint8_t *b) { return b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24); }


static void core_stop(void)
{
	cfg_shadow &= ~CC_RUN;
	core_write();
	running = 0;
}

// a, without regard to case, somewhere in s
static int has(const char *s, const char *a)
{
	int n = strlen(a);
	for (; *s; s++) {
		int i = 0;
		while (i < n && tolower((uint8_t)s[i]) == a[i]) i++;
		if (i == n) return 1;
	}
	return 0;
}

// A ROM file into the SRAM at a word address, at most max bytes; its size,
// or 0.  (Read 2 KB at a time into scratch + 2.)  While it goes by it is looked at: what = 1, the main ROM, for IN
// A,(0F4h) / CPL (the "started before" flag read inverted); 2, the disk ROM,
// for where the drive's registers are (7FF8 or 7FB8); 3, a cartridge, for
// the bank registers it writes to (the mapper) and its headers.
static uint32_t scan_n[6];       // what = 1: [0] hits; 2: [0] 7FF8, [1] 7FB8; 3: Konami SCC, Konami, ASCII 8, ASCII 16
static uint8_t  head[16], head4[4];
static uint32_t rom_to_sram(const char *path, uint32_t waddr, uint32_t max, int what)
{
	FIL f; UINT n;
	uint32_t a = 0;
	uint8_t p1 = 0, p2 = 0;
	uint8_t *buf = scratch + 2;          // (the two bytes before it: the last block's last two)
	memset(scan_n, 0, sizeof(scan_n));
	memset(head, 0, sizeof(head)); memset(head4, 0, sizeof(head4));
	if (f_open(&f, path, FA_READ) != FR_OK) return 0;
	uint32_t size = f_size(&f);
	if (size > max) size = max;
	scratch[0] = scratch[1] = 0;
	DL_ADDR = waddr;
	while (a < size) {
		uint32_t want = size - a > 2048 ? 2048 : size - a;
		if (f_read(&f, buf, want, &n) != FR_OK || !n) break;
		if (n & 1) buf[n] = 0xFF;
		for (UINT i = 0; i < n; i += 2) DL_DATA = buf[i] | ((uint32_t)buf[i + 1] << 8);
		if (!a) memcpy(head, buf, 16);
		if (a == 0x4000) memcpy(head4, buf, 4);
		if (what == 3) {
			// LD (nnnn),A: 32, then the address (the block's last two bytes
			// are looked at with the next block)
			for (UINT i = 0; i < n; i++) if (scratch[i] == 0x32) {
				switch (scratch[i + 1] | scratch[i + 2] << 8) {
				case 0x5000: case 0x9000: case 0xB000: scan_n[0]++; break;
				case 0x4000: case 0x8000: case 0xA000: scan_n[1]++; break;
				case 0x6800: case 0x7800: scan_n[2]++; break;
				case 0x6000: scan_n[1]++; scan_n[2]++; scan_n[3]++; break;
				case 0x7000: scan_n[0]++; scan_n[2]++; scan_n[3]++; break;
				case 0x77FF: scan_n[3]++; break;
				}
			}
			scratch[0] = buf[n - 2]; scratch[1] = buf[n - 1];
		}
		else if (what) for (UINT i = 0; i < n; i++) {
			uint8_t b = buf[i];
			if (what == 1) { if (p2 == 0xDB && p1 == 0xF4 && b == 0x2F) scan_n[0]++; }
			else if (b == 0x7F) { if (p1 == 0xF8) scan_n[0]++; else if (p1 == 0xB8) scan_n[1]++; }
			p2 = p1; p1 = b;
		}
		a += n;
	}
	f_close(&f);
	sram_wait();
	return a >= size ? size : 0;
}

// ------------------------------------------------------------ the system ROMs
// A set is a folder in /msx/system.  Its files are told apart by their
// names: ...kanjifont / font: the Kanji font; kanji...: the Kanji driver (an
// MSX2+'s, with its logo); sub: the sub ROM; logo: C-BIOS's logo; disk: the
// disk ROM; fmbasic / music / fmpac: MSX-MUSIC; bios / main: the main ROM
// (of two, the one with 2+ or 2p in its name).
enum { R_MAIN, R_SUB, R_LOGO, R_MUSIC, R_DISK, R_KDRV, R_KFONT, ROLES };
static char rname[ROLES][64];
static int role_of(const char *n)
{
	if (has(n, "font")) return R_KFONT;
	if (has(n, "kanji") || has(n, "kdr")) return R_KDRV;
	if (has(n, "sub")) return R_SUB;
	if (has(n, "logo")) return R_LOGO;
	if (has(n, "disk")) return R_DISK;
	if (has(n, "fmbasic") || has(n, "music") || has(n, "fmpac")) return R_MUSIC;
	if (has(n, "bios") || has(n, "main")) return R_MAIN;
	return -1;
}
static int plus_name(const char *n) { return has(n, "2+") || has(n, "2p"); }

static __attribute__((noinline)) void sys_find(void)
{
	DIR d; FILINFO fi;
	char *dir = (char *)scratch;
	memset(rname, 0, sizeof(rname));
	snprintf_(dir, 128, SYS_DIR "/%s", sysname);
	if (f_opendir(&d, dir) != FR_OK) return;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) continue;
		if (!ext_is(fi.fname, ".rom") && !ext_is(fi.fname, ".bin")) continue;
		if (strlen(fi.fname) >= sizeof(rname[0])) continue;
		int r = role_of(fi.fname);
		if (r < 0) continue;
		if (rname[r][0] && !(plus_name(fi.fname) && !plus_name(rname[r]))) continue;
		strcpy(rname[r], fi.fname);
	}
	f_closedir(&d);
}

// the first set there is (when none is chosen, or the chosen one is gone);
// or the one after sysname (step 1) or before it (-1), round and round
static __attribute__((noinline)) void sys_pick(int step)
{
	DIR d; FILINFO fi;
	char first[40], prev[40], last[40];
	int found = 0, take = 0;
	first[0] = prev[0] = last[0] = 0;
	if (f_opendir(&d, SYS_DIR) != FR_OK) { sysname[0] = 0; return; }
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (!(fi.fattrib & AM_DIR) || (fi.fattrib & (AM_HID | AM_SYS)) || strlen(fi.fname) >= sizeof(first)) continue;
		if (!first[0]) strcpy(first, fi.fname);
		if (take) { strcpy(sysname, fi.fname); f_closedir(&d); return; }
		if (!strcasecmp(fi.fname, sysname)) {
			found = 1;
			if (step > 0) take = 1;
			else if (step < 0 && prev[0]) { strcpy(sysname, prev); f_closedir(&d); return; }
		}
		if (!found) strcpy(prev, fi.fname);
		strcpy(last, fi.fname);
	}
	f_closedir(&d);
	if (found && !step) return;
	strcpy(sysname, (step < 0 && found) ? last : first);
}

static int sys_load(void)
{
	static const uint32_t at[ROLES]  = { SRAM_MAIN, SRAM_SUB, SRAM_LOGO, SRAM_MUSIC, SRAM_DISK, SRAM_KDRV, SRAM_KFONT };
	static const uint32_t max[ROLES] = { 0x8000, 0x4000, 0x4000, 0x4000, 0x4000, 0x8000, 0x40000 };
	static const uint8_t  bit[ROLES] = { 0, 0x02, 0x01, 0x04, 0x08, 0x10, 0 };
	static char path[160];
	rom_on = 0; have_kfont = 0; f4inv = 0; disk7ff8 = 1;
	sys_info[0] = 0;
	if (!sysname[0]) { strlcpy_(status_msg, "No ROMs in /msx/system", sizeof(status_msg)); return 0; }
	sys_find();
	if (!rname[R_MAIN][0]) { strlcpy_(status_msg, "No main ROM in that folder", sizeof(status_msg)); return 0; }
	for (int r = 0; r < ROLES; r++) {
		if (!rname[r][0]) continue;
		snprintf_(path, sizeof(path), SYS_DIR "/%s/%s", sysname, rname[r]);
		uint32_t n = rom_to_sram(path, at[r], max[r], r == R_MAIN ? 1 : r == R_DISK ? 2 : 0);
		if (!n) { if (r == R_MAIN) { strlcpy_(status_msg, "Can't read the main ROM", sizeof(status_msg)); return 0; } continue; }
		rom_on |= bit[r];
		if (r == R_MAIN)  f4inv = scan_n[0] != 0;
		if (r == R_DISK)  disk7ff8 = scan_n[0] >= scan_n[1];
		if (r == R_KFONT) have_kfont = 1;
	}
	kb_msx_jp = (rom_on & 0x10) || have_kfont || has(sysname, "jp") || has(sysname, "hb-f") || has(rname[R_MAIN], "jp");   // (a Japanese machine: its keyboard)
	snprintf_(sys_info, sizeof(sys_info), "%s%s%s%s", sysname, (rom_on & 8) ? ", disk" : "", (rom_on & 4) ? ", FM" : "", have_kfont ? ", Kanji" : "");
	return 1;
}

// ------------------------------------------------------------ the cartridges
static const char *const kind_names[10] = { "found from the ROM", "plain", "ASCII 8K", "ASCII 16K", "Konami", "Konami SCC",
	"ASCII 8K + SRAM", "ASCII 16K + SRAM", "SCC+", "8K banks" };
static uint16_t save_sum[2];     // the battery RAM as it was last saved (or loaded)
static char cart_info[2][20];

static char *save_path(int s)
{
	static char p[PATH_LEN];
	strlcpy_(p, cart[s], PATH_LEN - 4);
	char *e = strrchr(p, '.');
	if (e && e > strrchr(p, '/')) *e = 0;
	strlcat_(p, ".sav", PATH_LEN);
	return p;
}

// the 8 KB of battery RAM: its sum; with a file, written there too
static uint16_t save_read(int s, FIL *f)
{
	uint16_t sum = 0; UINT n;
	DL_ADDR = s ? SRAM_SAVE2 : SRAM_SAVE1;
	for (int blk = 0; blk < 4; blk++) {
		for (int i = 0; i < 2048; i += 2) { uint16_t w = sram_word(); scratch[i] = (uint8_t)w; scratch[i + 1] = w >> 8; sum = (sum << 1 | sum >> 15) ^ w; }
		if (f) f_write(f, scratch, 2048, &n);
	}
	return sum;
}

static int files_shown(void);    // the file list is on the screen (it lives in scratch)

// a game's battery RAM is written to its .sav file when it has changed
static void save_flush(void)
{
	if (files_shown()) return;
	for (int s = 0; s < 2; s++) {
		if (!running || (c_kind[s] != 6 && c_kind[s] != 7) || !cart[s][0]) continue;
		if (save_read(s, 0) == save_sum[s]) continue;
		FIL f;
		if (f_open(&f, save_path(s), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) continue;
		save_sum[s] = save_read(s, &f);
		f_close(&f);
	}
}

// Nextor's kernel ROM for the Sunrise IDE interface: a .rom in /msx/system
// (not in a machine's folder) with nextor or sunrise in its name
static const char *ide_rom(void)
{
	static char path[160];
	DIR d; FILINFO fi;
	path[0] = 0;
	if (f_opendir(&d, SYS_DIR) != FR_OK) return 0;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if ((fi.fattrib & (AM_DIR | AM_HID | AM_SYS)) || !ext_is(fi.fname, ".rom") || strlen(fi.fname) > 120) continue;
		if (has(fi.fname, "nextor") || has(fi.fname, "sunrise")) { snprintf_(path, sizeof(path), SYS_DIR "/%s", fi.fname); break; }
	}
	f_closedir(&d);
	return path[0] ? path : 0;
}

// Slot s's cartridge into the SRAM, and its mapper found.  0: it could not
// be loaded (status_msg says why), and the slot is left empty.
static int cart_load(int s)
{
	uint32_t at = s ? SRAM_CART2 : SRAM_CART1, max = s ? 0x80000 : 0x200000;
	c_kind[s] = 0; c_mask[s] = 0; c_base[s] = 0; cart_info[s][0] = 0;
	if (s && hdd[0]) {
		// the hard disk's interface has slot 2: Nextor's kernel ROM in the cartridge's place
		const char *rom = ide_rom();
		uint32_t n = rom ? rom_to_sram(rom, at, 0x80000, 0) : 0;
		if (!n) { strlcpy_(status_msg, "No Nextor ROM in /msx/system", sizeof(status_msg)); return 1; }
		uint32_t p = 0x4000;
		while (p < n) p <<= 1;
		if (p > n) fill_sram(at + (n + 1) / 2, (p - n) / 2, 0xFFFF);
		c_kind[s] = 10; c_mask[s] = p / 0x2000 - 1;
		strlcpy_(cart_info[s], "hard disk interface", sizeof(cart_info[s]));
		return 1;
	}
	if (!cart[s][0]) {
		if (s && slot2_extra) {
			// no ROM: FF in its first 8 KB (an SCC), or 128 KB of RAM (an SCC+)
			fill_sram(at, slot2_extra == 2 ? 0x10000 : 0x1000, 0xFFFF);
			c_kind[s] = slot2_extra == 2 ? 8 : 5;
			c_mask[s] = slot2_extra == 2 ? 15 : 0;
		}
		return 1;
	}
	uint32_t size = rom_to_sram(cart[s], at, max + 1, 3);
	if (!size) { strlcpy_(status_msg, "Can't read the cartridge", sizeof(status_msg)); return 0; }
	if (size > max) { strlcpy_(status_msg, s ? "Too big for slot 2 (512 KB)" : "Too big (2 MB at most)", sizeof(status_msg)); return 0; }
	uint32_t p2 = 0x2000;
	while (p2 < size) p2 <<= 1;
	if (p2 > size) fill_sram(at + (size + 1) / 2, (p2 - size) / 2, 0xFFFF);
	c_mask[s] = p2 / 0x2000 - 1;
	int k = map_sel[s];
	if (!k) {
		if (size <= 0x10000) k = 1;
		else {
			// (openMSX's guess: the most written bank register addresses win;
			// an ASCII 8K needs one more than the others)
			if (scan_n[2]) scan_n[2]--;
			k = 9;
			uint32_t best = 0;
			static const uint8_t kn[4] = { 5, 4, 2, 3 };
			for (int i = 0; i < 4; i++) if (scan_n[i] > best) { best = scan_n[i]; k = kn[i]; }
			// an ASCII mapper's battery RAM is always there (a game without
			// one never asks for it); the 16K one's is at bank 16, so only
			// with ROMs that have no bank 16
			if (k == 2) k = 6;
			if (k == 3 && size <= 0x40000) k = 7;
		}
	}
	if (k == 1) {
		int ab0 = head[0] == 'A' && head[1] == 'B', ab4 = head4[0] == 'A' && head4[1] == 'B';
		uint32_t init = head[2] | head[3] << 8, text = head[8] | head[9] << 8;
		if (size <= 0x4000)      c_base[s] = (!init && text) || (init >= 0x8000 && init < 0xC000) ? 2 : 1;
		else if (size <= 0x8000) c_base[s] = (!ab0 && ab4) ? 0 : 1;
		else                     c_base[s] = (ab0 && !ab4 && size <= 0xC000) ? 1 : 0;
	}
	c_kind[s] = k;
	if (k == 6 || k == 7) {
		// its battery RAM: the .sav file beside the ROM, or blank
		uint32_t sa = s ? SRAM_SAVE2 : SRAM_SAVE1;
		fill_sram(sa, 0x1000, 0xFFFF);
		rom_to_sram(save_path(s), sa, 0x2000, 0);
		save_sum[s] = save_read(s, 0);
	}
	snprintf_(cart_info[s], sizeof(cart_info[s]), "%u KB, %s", (unsigned)(size / 1024), kind_names[k]);
	return 1;
}

// ------------------------------------------------------------ the disks
// rtl/wd1793.sv asks for a sector (or just whether it is there, for READ
// ADDRESS) by its track, side and number; the image is 80 tracks of 9
// sectors of 512 bytes, on two sides (720 KB) or one (360 KB).
static FIL dfile[2];
static uint8_t dopen[2], dro[2], dbuf[512];
static uint32_t dsize[2];

static void disk_out(int d)
{
	if (dopen[d]) f_close(&dfile[d]);
	dopen[d] = 0;
	IMG_SIZE = 0; IMG_MOUNT = d;
}
static int disk_in(int d)
{
	disk_out(d);
	if (!disk[d][0]) return 1;
	dro[d] = 0;
	if (f_open(&dfile[d], disk[d], FA_READ | FA_WRITE) != FR_OK) {
		dro[d] = 1;
		if (f_open(&dfile[d], disk[d], FA_READ) != FR_OK) { strlcpy_(status_msg, "Can't open the disk", sizeof(status_msg)); return 0; }
	}
	dsize[d] = f_size(&dfile[d]);
	if (dsize[d] < 512 * 9) { f_close(&dfile[d]); strlcpy_(status_msg, "Not a disk image", sizeof(status_msg)); return 0; }
	dopen[d] = 1;
	IMG_SIZE = dsize[d]; IMG_MOUNT = d | (dro[d] ? 0x100u : 0);
	return 1;
}

// a new blank 720 KB disk, /msx/blankNNN.dsk, put in drive d
static int blank_disk(int d)
{
	static char path[24];
	FIL f; FILINFO fi; UINT n;
	int i;
	for (i = 1; i < 1000; i++) {
		snprintf_(path, sizeof(path), "/msx/blank%03u.dsk", (unsigned)i);
		if (f_stat(path, &fi) != FR_OK) break;
	}
	if (i == 1000 || f_open(&f, path, FA_WRITE | FA_CREATE_NEW) != FR_OK) { strlcpy_(status_msg, "Can't make the file", sizeof(status_msg)); return 0; }
	int ok = 1;
	for (int s = 0; s < 1440 && ok; s++) {
		memset(dbuf, 0, 512);
		if (!s) {
			// the boot sector: 512-byte sectors, 2 a cluster, 1 reserved, 2 FATs of 3, 112 names, 1440 sectors, 9 a track, 2 sides
			static const uint8_t bpb[30] = { 0xEB, 0xFE, 0x90, 'N','E','X','T','M','S','X',' ', 0x00, 0x02, 0x02, 0x01, 0x00,
				0x02, 0x70, 0x00, 0xA0, 0x05, 0xF9, 0x03, 0x00, 0x09, 0x00, 0x02, 0x00, 0x00, 0x00 };
			memcpy(dbuf, bpb, 30);
			dbuf[0x1E] = 0xC9;             // (nothing to start: RET)
		}
		if (s == 1 || s == 4) { dbuf[0] = 0xF9; dbuf[1] = 0xFF; dbuf[2] = 0xFF; }
		ok = f_write(&f, dbuf, 512, &n) == FR_OK && n == 512;
	}
	f_close(&f);
	if (!ok) { f_unlink(path); strlcpy_(status_msg, "The SD card is full", sizeof(status_msg)); return 0; }
	strlcpy_(disk[d], path, PATH_LEN);
	return disk_in(d);
}

// ---- the hard disk: a .vhd (or any raw image), its sectors for rtl/msx_ide.sv
static FIL hfile;
static uint8_t hopen, hro;
static uint32_t hsecs;
static DWORD hclt[40];           // where the file's pieces are (up to 19), so a seek is quick

static void hdd_out(void)
{
	if (hopen) f_close(&hfile);
	hopen = 0;
	IMG_SIZE = 0; IMG_MOUNT = 2;
}
static int hdd_in(void)
{
	hdd_out();
	if (!hdd[0]) return 1;
	hro = 0;
	if (f_open(&hfile, hdd, FA_READ | FA_WRITE) != FR_OK) {
		hro = 1;
		if (f_open(&hfile, hdd, FA_READ) != FR_OK) { strlcpy_(status_msg, "Can't open the hard disk", sizeof(status_msg)); return 0; }
	}
	FSIZE_t sz = f_size(&hfile);
	hsecs = sz >= ((FSIZE_t)0x0FFFFFFF << 9) ? 0x0FFFFFFF : (uint32_t)(sz >> 9);
	if (hsecs < 64) { f_close(&hfile); strlcpy_(status_msg, "Not a hard disk image", sizeof(status_msg)); return 0; }
	hfile.cltbl = hclt; hclt[0] = sizeof(hclt) / sizeof(hclt[0]);
	if (f_lseek(&hfile, CREATE_LINKMAP) != FR_OK) hfile.cltbl = 0;   // (in too many pieces: seeks the slow way)
	hopen = 1;
	IMG_SIZE = hsecs; IMG_MOUNT = 2 | (hro ? 0x100u : 0);
	return 1;
}
static void put16(int w, uint32_t v) { dbuf[w * 2] = (uint8_t)v; dbuf[w * 2 + 1] = (uint8_t)(v >> 8); }
static void put_str(int w, int words, const char *s)   // (ATA's strings: the first character in a word's high byte)
{
	for (int i = 0; i < words * 2; i++) { char c = *s ? *s++ : ' '; dbuf[w * 2 + (i ^ 1)] = (uint8_t)c; }
}
static void ide_poll(uint32_t req)
{
	UINT n;
	if (req & 0x008) {               // IDENTIFY's block
		uint32_t cyl = hsecs / (16 * 63);
		memset(dbuf, 0, 512);
		put16(0, 0x0040); put16(1, cyl > 16383 ? 16383 : cyl); put16(3, 16); put16(6, 63);
		put_str(10, 10, "NEXTMSX"); put_str(23, 4, CORE_VERSION); put_str(27, 20, "NEXTMSX hard disk");
		put16(49, 0x0200);           // LBA
		put16(60, hsecs); put16(61, hsecs >> 16);
		BLK_SEL = 3; BLK_RES = 0x80000000u; BLK_SEL = 3 | 0x100;
		for (int i = 0; i < 512; i++) BLK_DATA = dbuf[i];
		for (volatile int w = 0; w < 40; w++) ;
		BLK_SEL = 3;
	}
	if (req & 0x404) {
		int wr = (req & 0x400) != 0;
		BLK_SEL = 3;
		uint32_t idx = BLK_LBA & 0xFF;
		BLK_SEL = 2;
		uint32_t r = BLK_LBA, lba = r & 0x0FFFFFFF;
		if (!(r & 0x10000000)) {     // cylinder, head, sector: 16 heads, 63 sectors
			uint32_t sec = r & 0xFF, c = (r >> 8) & 0xFFFF, h = (r >> 24) & 15;
			lba = sec ? (c * 16 + h) * 63 + sec - 1 : 0x0FFFFFFF;
		}
		lba += idx;
		int ok = hopen && lba < hsecs && !(wr && hro) && f_lseek(&hfile, (FSIZE_t)lba << 9) == FR_OK;
		if (ok && !wr) ok = f_read(&hfile, dbuf, 512, &n) == FR_OK && n == 512;
		BLK_RES = ok ? 0x80000000u : 0;
		BLK_SEL = 2 | 0x100;
		if (ok && !wr) for (int i = 0; i < 512; i++) BLK_DATA = dbuf[i];
		if (ok && wr) {
			for (int i = 0; i < 512; i++) dbuf[i] = (uint8_t)BLK_DATA;
			ok = f_write(&hfile, dbuf, 512, &n) == FR_OK && n == 512 && f_sync(&hfile) == FR_OK;
			BLK_RES = ok ? 0x80000000u : 0;
		}
		for (volatile int w = 0; w < 40; w++) ;
		BLK_SEL = 2;
	}
}

// ---- the tape: a .cas file, sent to rtl/msx_tape.sv an item at a time.  A
// .cas is the bytes of each block, with 1F A6 DE BA CC 13 7D 74 where a
// block starts (at a multiple of 8): there the tape has its pilot tone, the
// long one before a file's first block (the one that names it: ten bytes of
// D0, D3 or EA, then the name).
static FIL tfile;
static uint8_t topen, tend, ttype, tbuf[536];
static uint16_t tn, tp;
static uint32_t tpos;            // the file's offset of tbuf[0]

static void tape_out(void)
{
	if (topen) f_close(&tfile);
	topen = 0;
	ITEM = 0x301; ITEM = 0x302;      // forget what is queued; no more to come
}
static int tape_in(void)             // (also: rewind)
{
	tape_out();
	if (!tape[0]) return 1;
	if (f_open(&tfile, tape, FA_READ) != FR_OK) { strlcpy_(status_msg, "Can't open the tape", sizeof(status_msg)); return 0; }
	topen = 1; tend = 0; ttype = 0; tn = tp = 0; tpos = 0;
	ITEM = 0x306;                    // more to come
	return 1;
}
static void tape_poll(void)
{
	static const uint8_t mark[8] = { 0x1F, 0xA6, 0xDE, 0xBA, 0xCC, 0x13, 0x7D, 0x74 };
	if (!topen || tend) return;
	for (uint32_t room = CORE_STAT3 & 63; room; room--) {
		if (tn - tp < 24 && !f_eof(&tfile)) {
			UINT n;
			tn -= tp; tpos += tp;
			memmove(tbuf, tbuf + tp, tn);
			tp = 0;
			if (f_read(&tfile, tbuf + tn, 512, &n) != FR_OK) n = 0;
			tn += n;
		}
		if (tp >= tn) { tend = 1; ITEM = 0x302; return; }
		if (!((tpos + tp) & 7) && tn - tp >= 8 && !memcmp(tbuf + tp, mark, 8)) {
			const uint8_t *b = tbuf + tp + 8;
			int typed = tn - tp >= 18 && (b[0] == 0xD0 || b[0] == 0xD3 || b[0] == 0xEA);
			for (int i = 1; typed && i < 10; i++) if (b[i] != b[0]) typed = 0;
			int lng = typed || !ttype;
			if (typed) ttype = b[0];
			else if (ttype != 0xEA) ttype = 0;   // (a text file's blocks all have the short one)
			ITEM = 0x100 | lng;
			tp += 8;
		}
		else ITEM = tbuf[tp++];
	}
}

static void disk_poll(void)
{
	uint32_t req = BLK_REQ;
	if (req & 0x40C) ide_poll(req);
	if (!(req & 0x303)) return;
	for (int d = 0; d < 2; d++) {
		int rd = (req >> d) & 1, wr = (req >> (8 + d)) & 1;
		if (!rd && !wr) continue;
		BLK_SEL = d;
		uint32_t l = BLK_LBA, tr = (l >> 8) & 255, side = (l >> 16) & 1, sc = l & 255, id = (l >> 18) & 1;
		uint32_t sides = dsize[d] > 400000 ? 2 : 1, res = 2u << 24;
		UINT n;
		if (id) sc = sc % 9 + 1;                 // (the track's IDs in turn)
		uint32_t off = ((tr * sides + side) * 9 + sc - 1) * 512;
		int ok = dopen[d] && sc >= 1 && sc <= 9 && side < sides && off + 512 <= dsize[d];
		if (id) res |= tr << 16 | side << 8 | sc;
		if (ok && !id && rd) ok = f_lseek(&dfile[d], off) == FR_OK && f_read(&dfile[d], dbuf, 512, &n) == FR_OK && n == 512;
		if (ok && !id && wr && dro[d]) ok = 0;
		BLK_RES = res | (ok ? 0x80000000u : 0);
		BLK_SEL = d | 0x100;
		if (ok && !id) {
			if (rd) for (int i = 0; i < 512; i++) BLK_DATA = dbuf[i];
			else {
				for (int i = 0; i < 512; i++) dbuf[i] = (uint8_t)BLK_DATA;
				if (f_lseek(&dfile[d], off) == FR_OK) { f_write(&dfile[d], dbuf, 512, &n); f_sync(&dfile[d]); }
			}
		}
		for (volatile int w = 0; w < 40; w++) ;  // (the drive sees the transfer on before it goes off)
		BLK_SEL = d;
	}
}

// ------------------------------------------------------------ starting the MSX
static uint8_t sys_loaded;       // the system ROMs in the SRAM are sysname's

// Everything into the SRAM and the MSX switched on (a cold start).  0: no
// system ROMs (status_msg says what is missing).
static int msx_start(void)
{
	status_msg[0] = 0;
	save_flush();
	core_stop();
	if (!sys_loaded) {
		sys_pick(0);
		if (!sys_load()) return 0;
		sys_loaded = 1;
	}
	for (int s = 0; s < 2; s++) if (!cart_load(s)) { cart[s][0] = 0; cart_load(s); }
	fill_sram(SRAM_RAM, 0x40000, 0);
	for (int d = 0; d < 2; d++) if (!disk_in(d)) disk[d][0] = 0;
	if (!hdd_in()) hdd[0] = 0;
	if (!tape_in()) tape[0] = 0;
	rtc_send();
	cfg_shadow |= CC_COLD; core_write();
	delay_ms(5);
	cfg_shadow = (cfg_shadow & ~CC_COLD) | CC_RUN; core_write();
	running = 1;
	return 1;
}

static void console_reset(void)
{
	if (!running) { msx_start(); return; }
	save_flush();
	cfg_shadow &= ~CC_RUN; core_write();
	delay_ms(20);
	cfg_shadow |= CC_RUN; core_write();
}

// ------------------------------------------------------------ file list
// (NEXTMegaCD's: only the lines on the screen are held, a window of WIN
// entries in the scratch buffer, so a folder can hold any number of files)
#define WIN  13
#define SLOT 130
#define SLOTP(i) ((char *)scratch + (i) * SLOT)
#define WKEY  SLOTP(WIN)
#define WCAND SLOTP(WIN + 1)
#define FNAME(n) (SLOTP((n) - menu_top) + 1)
#define ISDIR(n) (SLOTP((n) - menu_top)[0] < 2)
static int menu_mode, menu_sel, menu_top;
static int file_count, wn, wrank;
static uint8_t wmode, wkeyed;
static char cur_dir[128] = "/msx";

static char *mk_entry(char *e, int cls, const char *name) { e[0] = cls; strlcpy_(e + 1, name, SLOT - 1); return e; }
static int ecmp(const char *a, const char *b) { return a[0] != b[0] ? a[0] - b[0] : strcasecmp(a + 1, b + 1); }

static void win_add(int cls, const char *name)
{
	char *c = mk_entry(WCAND, cls, name);
	int i;
	file_count++;
	if (wkeyed) {
		int d = ecmp(c, WKEY);
		if (wmode == 2 ? d >= 0 : wmode ? d < 0 : d <= 0) { if (wmode != 2) wrank++; return; }
	}
	if (wmode != 2) {
		for (i = wn; i > 0 && ecmp(c, SLOTP(i - 1)) < 0; i--) ;
		if (i >= WIN) return;
		if (wn < WIN) wn++;
		memmove(SLOTP(i + 1), SLOTP(i), (wn - 1 - i) * SLOT);
	}
	else {
		for (i = 0; i < wn && ecmp(c, SLOTP(i)) > 0; i++) ;
		if (wn < WIN) { memmove(SLOTP(i + 1), SLOTP(i), (wn - i) * SLOT); wn++; }
		else { if (!i) return; i--; memmove(SLOTP(0), SLOTP(1), i * SLOT); }
	}
	memcpy(SLOTP(i), c, SLOT);
}

static int at_root(const char *p)
{
	if (p[0] && p[1] == ':') p += 2;
	return !p[0] || !strcmp(p, "/");
}
static int is_card_name(const char *n) { return n[0] >= '0' && n[0] < '0' + FF_VOLUMES && n[1] == ':' && !n[2]; }
static const char *drive_name(const char *n)
{
	static char b[16];
	int v = n[0] - '0';
	if (v < 2) snprintf_(b, sizeof(b), "SD card %d", v);
	else snprintf_(b, sizeof(b), "SD%d part %d", VolToPart[v].pd, VolToPart[v].pt);
	return b;
}

static uint8_t pick;             // what the file list is choosing: 0 cartridge 1, 1 cartridge 2, 2 disk A, 3 disk B, 4 the hard disk, 5 the tape
static int ext_ok(const char *name)
{
	if (pick == 5) return ext_is(name, ".cas");
	if (pick == 4) return ext_is(name, ".vhd") || ext_is(name, ".img") || ext_is(name, ".hdf");
	if (pick >= 2) return ext_is(name, ".dsk");
	return ext_is(name, ".rom") || ext_is(name, ".mx1") || ext_is(name, ".mx2");
}

static void win_load(const char *key, int mode)
{
	DIR d; FILINFO fi;
	wkeyed = key != 0; wmode = mode;
	if (key) memmove(WKEY, key, SLOT);
	file_count = wn = wrank = 0;
	if (!at_root(cur_dir)) win_add(0, "..");
	else {
		int here = (cur_dir[0] && cur_dir[1] == ':') ? cur_dir[0] - '0' : home_card;
		for (int v = 0; v < FF_VOLUMES; v++)
			if (card_ok[v] && v != here) { char dn[3] = { '0' + v, ':', 0 }; win_add(0, dn); }
	}
	if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) return;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (fi.fattrib & (AM_HID | AM_SYS)) continue;
		int dir = (fi.fattrib & AM_DIR) != 0;
		if (!dir && !ext_ok(fi.fname)) continue;
		win_add(dir ? 1 : 2, fi.fname);
	}
	f_closedir(&d);
}

static void win_start(const char *name)
{
	if (name) {
		win_load(mk_entry(WKEY, 2, name), 1);
		menu_top = wrank;
		if (wn) { menu_sel = menu_top; return; }
	}
	win_load(0, 0);
	menu_sel = menu_top = 0;
}


// ------------------------------------------------------------ menu
// the main menu's first six lines: cartridges 1 and 2, disks A and B, the hard disk, the tape
static char *path_of(int i) { i &= 7; return i < 2 ? cart[i] : i < 4 ? disk[i - 2] : i == 4 ? hdd : i == 5 ? tape : cart[0]; }
enum { M_MAIN, M_FILES, M_MACH, M_CTRL, M_VIDEO, M_SOUND, M_KEYS };
static int files_shown(void) { return osd_visible() && menu_mode == M_FILES; }

// the Keyboard page: whose keys, their jobs, the typing options, Default keys, Back
enum { KI_WHO, KI_A0, KI_TYPE = KI_A0 + 6, KI_PC, KI_DEFAULT, KI_BACK, KEYS_ITEMS };
static uint8_t kwho;             // 0 player 1, 1 player 2, 2 the MSX
static uint8_t klearn;           // a job waits for its key
static int kjobs(void) { return kwho == 2 ? 2 : 6; }
static int kidx(int a) { return kwho == 2 ? KM_CON + 1 + a : kwho * 6 + a; }

enum { MI_CART1, MI_CART2, MI_DISKA, MI_DISKB, MI_HDD, MI_TAPE, MI_RESET, MI_MACH, MI_CTRL, MI_KEYS, MI_VIDEO, MI_SOUND, MI_EXIT, MAIN_ITEMS };
enum { HI_SYS, HI_SPEED, HI_RATE, HI_FM, HI_SLOT2, HI_PSG2, HI_MAP1, HI_MAP2, HI_MOUSE, HI_BORDER, HI_PAUSE, HI_AUTO, HI_BLANK, HI_BACK, MACH_ITEMS };
enum { CI_MDPAD, CI_SWAP, CI_JOB0, CI_DEFAULT = CI_JOB0 + 4, CI_BACK, CTRL_ITEMS };
enum { VI_HDMI, VI_SHAPE, VI_SCAN, VI_CBLEND, VI_VGA, VI_HX, VI_HY, VI_RX, VI_RY, VI_BACK, VIDEO_ITEMS };
enum { SI_LOWPASS, SI_AUDIO, SI_BACK, SOUND_ITEMS };
static uint8_t mach_dirty;       // the Machine page changed something that needs the MSX started again

static int scroll_t, scroll_on;
static int learning;              // the Controls page waits for a pad button
static const char *scrolled(const char *s, int room)
{
	int max = (int)strlen(s) - room;
	if (max <= 0) return s;
	scroll_on = 1;
	if (scroll_t > max + 10) scroll_t = 0;
	int pos = scroll_t < 5 ? 0 : scroll_t - 5;
	return s + (pos > max ? max : pos);
}

static void draw_title(const char *page)
{
	char line[40];
	snprintf_(line, sizeof(line), " %s", page ? page : VERSION);
	osd_print(0, line, 0);
	osd_style(0, ST_TITLE);
}

static void draw_footer(const char *text, int warn)
{
	char line[40];
	snprintf_(line, sizeof(line), " %s", text);
	osd_print(15, line, 0);
	osd_style(15, warn ? ST_WARN : ST_FOOT);
}


static const char *const scan_names[4] = { "off", "light (25%)", "medium (50%)", "dark (75%)" };
static const char *const lp_names[3] = { "off", "light", "strong" };
static const char *const speed_names[4] = { "3.58 MHz", "5.37 MHz", "7.16 MHz", "10.74 MHz" };
static const char *const rate_names[3] = { "as the program", "60 Hz", "50 Hz" };
static const char *const slot2_names[3] = { "nothing", "SCC", "SCC+" };
static const char *const mouse_names[5] = { "none", "mouse, port 1", "mouse, port 2", "paddle, port 1", "paddle, port 2" };
static const char *const btn_names[8] = { "B", "C", "Z", "Y", "X", "A", "Start", "Mode" };
static const char *const job_names[JOBS] = { "none", "Trigger A", "Trigger B", "Pause", "", "Reset" };
// the Controls page's jobs, in the order shown
static const uint8_t ctrl_job[4] = { J_FIRE1, J_FIRE2, J_PAUSE, J_RESET };

// the buttons with a job, as text ("B", "B, A", or "none")
static const char *job_buttons(int j)
{
	static char b[24];
	b[0] = 0;
	for (int i = 0; i < 8; i++)
		if (job[i] == j && (mdpad || i < 2)) { if (b[0]) strlcat_(b, ", ", sizeof(b)); strlcat_(b, btn_names[i], sizeof(b)); }
	return b[0] ? b : "none";
}

static void draw_menu(void)
{
	char v[40];
	osd_clear();
	scroll_on = 0;
	if (menu_mode == M_MAIN) {
		static const char *const mlabel[6] = { "Cartridge 1", "Cartridge 2", "Disk A", "Disk B", "Hard disk", "Tape" };
		static const char *const micon[6] = { IC_FILE, IC_FILE, IC_FLOPPY, IC_FLOPPY, IC_HDD, IC_TRACK };
		draw_title(0);
		for (int i = 0; i < MAIN_ITEMS; i++) {
			int sel = i == menu_sel, l = 1 + i;
			switch (i) {
			case MI_CART1: case MI_CART2: case MI_DISKA: case MI_DISKB: case MI_HDD: case MI_TAPE: {
				const char *p = path_of(i);
				const char *g = i == MI_CART2 && hdd[0] ? "(hard disk)" : p[0] ? basename_(p) : i == MI_CART2 && slot2_extra ? slot2_names[slot2_extra] : "empty";
				osd_item(l, micon[i], mlabel[i], sel ? scrolled(g, 16) : g, sel, 0);
				break; }
			case MI_RESET:  osd_item(l, IC_RESET, "Reset the MSX", 0, sel, 0); break;
			case MI_MACH:   osd_item(l, IC_CHIPSET, "Machine", 0, sel, 0); break;
			case MI_CTRL:   osd_item(l, IC_JOYSTICK, "Controls", 0, sel, 0); break;
			case MI_KEYS:   osd_item(l, IC_KEYBOARD, "Keyboard", 0, sel, 0); break;
			case MI_VIDEO:  osd_item(l, IC_VIDEO, "Picture", 0, sel, 0); break;
			case MI_SOUND:  osd_item(l, IC_AUDIO, "Sound", 0, sel, 0); break;
			case MI_EXIT:   osd_item(l, IC_EXIT, "Exit menu", 0, sel, 0); break;
			}
		}
		{
			const char *inf = menu_sel <= MI_CART2 && cart_info[menu_sel][0] ? cart_info[menu_sel] : sys_info;
			if (inf[0]) { snprintf_(v, sizeof(v), " %s", inf); osd_print(14, v, 0); osd_style(14, ST_DIM); }
		}
		osd_rule(1 + MI_TAPE); osd_rule(1 + MI_RESET); osd_rule(1 + MI_SOUND);
		if (!sd_mounted) draw_footer("No SD card (FAT32 or exFAT)", 1);
		else if (status_msg[0]) draw_footer(status_msg, 1);
		else if (menu_sel == MI_TAPE && tape[0]) draw_footer("Enter choose \x1e out \x1f rewind", 0);
		else if (menu_sel <= MI_TAPE) draw_footer("Enter choose   \x1e take out", 0);
		else draw_footer("Enter select   Esc close", 0);
	}
	else if (menu_mode == M_MACH) {
		draw_title("Machine");
		osd_item(1 + HI_SYS,    IC_CHIPSET, "System ROMs", sysname[0] ? sysname : "none", menu_sel == HI_SYS, 1);
		osd_item(1 + HI_SPEED,  IC_CPU, "Processor", speed_names[speed & 3], menu_sel == HI_SPEED, 1);
		osd_item(1 + HI_RATE,   IC_VIDEO, "Frame rate", rate_names[rate], menu_sel == HI_RATE, 1);
		osd_item(1 + HI_FM,     IC_AUDIO, "MSX-MUSIC", fm ? "on" : "off", menu_sel == HI_FM, 1);
		osd_item(1 + HI_SLOT2,  IC_AUDIO, "Slot 2 when empty", slot2_names[slot2_extra], menu_sel == HI_SLOT2, 1);
		osd_item(1 + HI_PSG2,   IC_AUDIO, "Second PSG", psg2 ? "on" : "off", menu_sel == HI_PSG2, 1);
		osd_item(1 + HI_MAP1,   IC_FILE, "Mapper 1", kind_names[map_sel[0]], menu_sel == HI_MAP1, 1);
		osd_item(1 + HI_MAP2,   IC_FILE, "Mapper 2", kind_names[map_sel[1]], menu_sel == HI_MAP2, 1);
		osd_item(1 + HI_MOUSE,  IC_JOYSTICK, "Mouse", mouse_names[mouse], menu_sel == HI_MOUSE, 1);
		osd_item(1 + HI_BORDER, IC_VIDEO, "Border", border ? "shown" : "hidden", menu_sel == HI_BORDER, 1);
		osd_item(1 + HI_PAUSE,  IC_MACHINE, "Pause with the menu", pause_menu ? "on" : "off", menu_sel == HI_PAUSE, 1);
		osd_item(1 + HI_AUTO,   IC_TRACK, "At start", autoload ? "as it was left" : "nothing in", menu_sel == HI_AUTO, 1);
		osd_item(1 + HI_BLANK,  IC_FLOPPY, "New blank disk in A", 0, menu_sel == HI_BLANK, 0);
		osd_item(1 + HI_BACK,   IC_EXIT, "Back", 0, menu_sel == HI_BACK, 0);
		osd_rule(1 + HI_RATE); osd_rule(1 + HI_PSG2); osd_rule(1 + HI_MAP2); osd_rule(1 + HI_AUTO);
		draw_footer(mach_dirty ? "Going back restarts the MSX" :
		            status_msg[0] ? status_msg : menu_sel >= HI_BLANK ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", mach_dirty);
	}
	else if (menu_mode == M_CTRL) {
		draw_title("Controls");
		osd_item(1 + CI_MDPAD, IC_JOYSTICK, "Mega Drive pads", mdpad ? "on" : "off", menu_sel == CI_MDPAD, 1);
		osd_item(1 + CI_SWAP,  IC_JOYSTICK, "Player 1", joyswap ? "right port" : "left port", menu_sel == CI_SWAP, 1);
		for (int i = 0; i < 4; i++) {
			int sel = menu_sel == CI_JOB0 + i;
			osd_item(1 + CI_JOB0 + i, IC_KEYBOARD, job_names[ctrl_job[i]], (sel && learning) ? "press a button" : job_buttons(ctrl_job[i]), sel, 0);
		}
		osd_item(1 + CI_DEFAULT, IC_RESET, "Default buttons", 0, menu_sel == CI_DEFAULT, 0);
		osd_item(1 + CI_BACK, IC_EXIT, "Back", 0, menu_sel == CI_BACK, 0);
		osd_rule(1 + CI_SWAP); osd_rule(1 + CI_JOB0 + 3);
		{   // the pads' buttons as the core reads them, live: B C Z Y X A Start Mode
			uint32_t raw = JOY_RAW;
			char t[32];
			int n = 0;
			for (int p = 0; p < 2; p++) {
				uint32_t j = p ? (raw >> 11) & 0x3F : raw & 0x3F;
				uint32_t e = p ? (raw >> 17) & 0x1F : (raw >> 6) & 0x1F;
				uint32_t m = p ? (raw >> 23) & 1 : (raw >> 22) & 1;
				uint32_t b = ((j >> 4) & 3) | (e << 2) | (m << 7);
				t[n++] = p ? ' ' : 'P'; if (!p) { t[n++] = 'a'; t[n++] = 'd'; t[n++] = 's'; }
				t[n++] = ' '; t[n++] = '1' + p; t[n++] = ' ';
				for (int i = 0; i < 8; i++) t[n++] = (b >> i) & 1 ? "BCZYXASM"[i] : '.';
			}
			t[n] = 0;
			osd_item(11, 0, t, 0, 0, 0);
			osd_style(11, ST_DIM);
		}
		osd_print(12, " Start + Z opens this menu", 0); osd_style(12, ST_DIM);
		draw_footer(learning ? "Press the pad button for this" :
		            menu_sel >= CI_JOB0 && menu_sel < CI_DEFAULT ? "Enter, press a button  \x1e none" :
		            menu_sel >= CI_DEFAULT ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else if (menu_mode == M_KEYS) {
		static const char *const who_names[3] = { "player 1", "player 2", "the MSX" };
		static const char *const pjob[6] = { "Up", "Down", "Left", "Right", "Trigger A", "Trigger B" };
		static const char *const cjob[2] = { "Reset", "Pause" };
		draw_title("Keyboard");
		osd_item(1 + KI_WHO, IC_KEYBOARD, "Joystick keys for", who_names[kwho], menu_sel == KI_WHO, 1);
		for (int a = 0; a < kjobs(); a++) {
			int sel = menu_sel == KI_A0 + a;
			char kn[12];
			input_key_name(keys[kidx(a)], kn);
			osd_item(1 + KI_A0 + a, IC_KEYBOARD, kwho == 2 ? cjob[a] : pjob[a], (sel && klearn) ? "press a key" : kn, sel, 0);
		}
		osd_item(1 + KI_TYPE, IC_KEYBOARD, "Symbol keys", kb_chars ? "as printed" : "by position", menu_sel == KI_TYPE, 1);
		osd_item(1 + KI_PC, IC_KEYBOARD, "PC keyboard", kb_pc_us ? "US" : "UK", menu_sel == KI_PC, 1);
		osd_item(1 + KI_DEFAULT, IC_RESET, "No joystick keys", 0, menu_sel == KI_DEFAULT, 0);
		osd_item(1 + KI_BACK, IC_EXIT, "Back", 0, menu_sel == KI_BACK, 0);
		osd_rule(1 + KI_WHO); osd_rule(1 + KI_A0 + 5); osd_rule(1 + KI_PC);
		osd_print(12, " F12 menu  F7 SELECT  F8 STOP", 0); osd_style(12, ST_DIM);
		osd_print(13, " Alt GRAPH  right Alt CODE/KANA", 0); osd_style(13, ST_DIM);
		draw_footer(klearn ? "Press a key  (Esc cancel, Bksp none)" :
		            menu_sel == KI_WHO || menu_sel == KI_TYPE || menu_sel == KI_PC ? "\x1e \x1f change   Esc back" :
		            menu_sel < KI_TYPE ? "Enter, then press the key" : "Enter select   Esc back", 0);
	}
	else if (menu_mode == M_VIDEO) {
		int rgb = vga_rgb(), m720 = hdmi720 && !rgb;
		draw_title("Picture");
		osd_item(1 + VI_HDMI, IC_VIDEO, "HDMI video", rgb ? "480p (VGA is 15 kHz)" : hdmi720 ? "720p (VGA off)" : pal576 ? "576p at 50 Hz" : "480p",
		         menu_sel == VI_HDMI, !rgb);
		if (rgb) osd_style(1 + VI_HDMI, ST_DIM);
		osd_item(1 + VI_SHAPE, IC_VIDEO, "Shape", m720 ? (aspect43 ? "TV (4:3)" : "wide, whole pixels") : "(720p only)", menu_sel == VI_SHAPE, m720);
		if (!m720) osd_style(1 + VI_SHAPE, ST_DIM);
		osd_item(1 + VI_SCAN, IC_VIDEO, "Scanlines", scan_names[scanlines & 3], menu_sel == VI_SCAN, 1);
		osd_item(1 + VI_CBLEND, IC_VIDEO, "Composite blend", cblend ? "on" : "off", menu_sel == VI_CBLEND, 1);
		osd_item(1 + VI_VGA, IC_VIDEO, "VGA", vga_mode == 1 ? "31 kHz" : vga_mode == 2 ? "15 kHz RGB" : rgb ? "as Next: RGB" : "as Next: 31 kHz", menu_sel == VI_VGA, 1);
		{
			static const char *const pos_lbl[4] = { "HDMI left-right", "HDMI up-down", "RGB left-right", "RGB up-down" };
			for (int i = 0; i < 4; i++) {
				char pv[8];
				int n = pos[i] - 50;
				if (n) snprintf_(pv, sizeof(pv), "%c%d", n > 0 ? '+' : '-', n > 0 ? n : -n); else strlcpy_(pv, "0", sizeof(pv));
				osd_item(1 + VI_HX + i, IC_VIDEO, pos_lbl[i], pv, menu_sel == VI_HX + i, 1);
				if (i >= 2 && !rgb && menu_sel != VI_HX + i) osd_style(1 + VI_HX + i, ST_DIM);   // (RGB's: in use with 15 kHz)
			}
		}
		osd_item(1 + VI_BACK, IC_EXIT, "Back", 0, menu_sel == VI_BACK, 0);
		osd_rule(1 + VI_CBLEND); osd_rule(1 + VI_VGA); osd_rule(1 + VI_RY);
		snprintf_(v, sizeof(v), "%s   (%u lines a frame)", menu_sel == VI_BACK ? "Esc back" : "\x1e \x1f change", (unsigned)(CORE_STAT2 & 0x3FF));
		draw_footer(v, 0);
	}
	else if (menu_mode == M_SOUND) {
		draw_title("Sound");
		osd_item(1 + SI_LOWPASS, IC_AUDIO, "Low-pass filter", lp_names[lowpass], menu_sel == SI_LOWPASS, 1);
		osd_item(1 + SI_AUDIO,   IC_AUDIO, "HDMI audio", hdmi_audio ? "on" : "off (DVI)", menu_sel == SI_AUDIO, 1);
		osd_item(1 + SI_BACK,    IC_EXIT, "Back", 0, menu_sel == SI_BACK, 0);
		osd_rule(1 + SI_AUDIO);
		osd_print(5, " MSX-MUSIC, the SCC and the", 0); osd_style(5, ST_DIM);
		osd_print(6, " second PSG: the Machine page", 0); osd_style(6, ST_DIM);
		draw_footer(menu_sel == SI_BACK ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else {
		draw_title(pick == 5 ? "Choose a tape" : pick == 4 ? "Choose a hard disk" : pick >= 2 ? "Choose a disk" : "Choose a cartridge");
		for (int i = 0; i < 13; i++) {
			int n = menu_top + i;
			if (i >= wn) break;
			const char *ic = ISDIR(n) ? (strcmp(FNAME(n), "..") ? IC_FOLDER : IC_PARENT) : pick == 5 ? IC_TRACK : pick == 4 ? IC_HDD : pick >= 2 ? IC_FLOPPY : IC_FILE;
			const char *nm = !strcmp(FNAME(n), "..") ? "Parent folder" : is_card_name(FNAME(n)) ? drive_name(FNAME(n)) : FNAME(n);
			if (n == menu_sel) { strlcpy_(v, scrolled(nm, 28), 29); nm = v; }
			osd_item(2 + i, ic, nm, 0, n == menu_sel, 0);
		}
		osd_scrollbar(2, 13, menu_top, 13, file_count);
		snprintf_(v, sizeof(v), " %s", cur_dir[0] ? cur_dir : "/");
		osd_print(1, v, 0);
		osd_style(1, ST_DIM);
		osd_rule(1);
		if (!file_count) osd_item(3, 0, "Nothing of that kind here", 0, 0, 0);
		draw_footer(pick == 5 ? ".cas tapes" : pick == 4 ? ".vhd hard disks (needs Nextor)" : pick >= 2 ? ".dsk disks (720 KB, 360 KB)" : ".rom cartridges", 0);
	}
	osd_update();
}

static void menu_open(void)
{
	input_release_all();
	save_flush();               // (a game's battery RAM goes to the card when the menu opens)
	menu_mode = M_MAIN; menu_sel = 0; learning = 0;
	osd_show(1);
	core_write();               // (the pads held off)
	draw_menu();
}

static void menu_close(void)
{
	learning = 0;
	input_pad_learn(0);
	klearn = 0; input_learn_key(0);
	osd_show(0);
	input_pads_hold();          // (the pads kept from the MSX until every button is up)
	core_write();
}

static char *pick_path(void) { return path_of(pick); }

static void open_files(int what)
{
	pick = what;
	menu_mode = M_FILES;
	const char *p = pick_path();
	if (!p[0]) for (int i = 0; i < 6 && !p[0]; i++) p = path_of(pick ^ 1 ^ i);                        // (where the other one came from, or anything else)
	if (p[0]) {
		strlcpy_(cur_dir, p, sizeof(cur_dir));
		char *s = strrchr(cur_dir, '/'); if (s) *s = 0; else cur_dir[0] = 0;
		DIR d; if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) strcpy(cur_dir, "/msx"); else f_closedir(&d);
	}
	win_start(pick_path()[0] ? basename_(pick_path()) : 0);
}

static int step3(int v, int k) { return (v + (k == MK_LEFT ? 2 : 1)) % 3; }

// the Machine page is left: what it changed that needs it, the MSX starts again
static void mach_leave(void)
{
	menu_mode = M_MAIN; menu_sel = MI_MACH;
	if (mach_dirty) { mach_dirty = 0; draw_footer("Starting the MSX...", 0); osd_update(); msx_start(); }
}

static __attribute__((noinline)) void menu_key(int k)
{
	scroll_t = 0;
	if (menu_mode == M_MAIN) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + MAIN_ITEMS - 1) % MAIN_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % MAIN_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_close(); return;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			status_msg[0] = 0;
			switch (menu_sel) {
			case MI_CART1: case MI_CART2:
				if (k != MK_LEFT) open_files(menu_sel);
				else if (cart[menu_sel][0]) {       // taken out: the MSX starts again without it
					save_flush();
					cart[menu_sel][0] = 0;
					draw_footer("Starting the MSX...", 0); osd_update();
					msx_start(); cfg_save();
				}
				break;
			case MI_DISKA: case MI_DISKB:
				if (k != MK_LEFT) open_files(menu_sel);
				else { disk[menu_sel - MI_DISKA][0] = 0; disk_out(menu_sel - MI_DISKA); cfg_save(); }
				break;
			case MI_HDD:
				if (k != MK_LEFT) open_files(menu_sel);
				else if (hdd[0]) {                  // taken out: the MSX starts again without its interface
					hdd[0] = 0;
					draw_footer("Starting the MSX...", 0); osd_update();
					msx_start(); cfg_save();
				}
				break;
			case MI_TAPE:
				if (k == MK_ENTER || !tape[0]) { if (k != MK_LEFT) open_files(menu_sel); }
				else if (k == MK_RIGHT) { tape_in(); strlcpy_(status_msg, "Tape rewound", sizeof(status_msg)); }
				else { tape[0] = 0; tape_out(); cfg_save(); }
				break;
			case MI_RESET:  if (k == MK_ENTER) { console_reset(); menu_close(); return; } break;
			case MI_MACH:   if (k != MK_LEFT) { menu_mode = M_MACH; menu_sel = 0; mach_dirty = 0; } break;
			case MI_CTRL:   if (k != MK_LEFT) { menu_mode = M_CTRL; menu_sel = 0; } break;
			case MI_KEYS:   if (k != MK_LEFT) { menu_mode = M_KEYS; menu_sel = 0; } break;
			case MI_VIDEO:  if (k != MK_LEFT) { menu_mode = M_VIDEO; menu_sel = 0; } break;
			case MI_SOUND:  if (k != MK_LEFT) { menu_mode = M_SOUND; menu_sel = 0; } break;
			case MI_EXIT:   if (k == MK_ENTER) { menu_close(); return; } break;
			}
			break;
		}
	}
	else if (menu_mode == M_MACH) {
		int d = k == MK_LEFT ? -1 : 1;
		status_msg[0] = 0;
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + MACH_ITEMS - 1) % MACH_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % MACH_ITEMS; break;
		case MK_ESC: case MK_BACK: mach_leave(); break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case HI_SYS:    sys_pick(d); sys_loaded = 0; mach_dirty = 1; break;
			case HI_SPEED:  speed = (speed + d) & 3; break;
			case HI_RATE:   rate = step3(rate, k); break;
			case HI_FM:     fm = !fm; mach_dirty = 1; break;
			case HI_SLOT2:  slot2_extra = step3(slot2_extra, k); if (!cart[1][0]) mach_dirty = 1; break;
			case HI_PSG2:   psg2 = !psg2; break;
			case HI_MAP1: case HI_MAP2: {
				int s = menu_sel - HI_MAP1;
				map_sel[s] = (map_sel[s] + (d < 0 ? 9 : 1)) % 10;
				if (map_sel[s] == 8) map_sel[s] += d;        // (the SCC+ is not a game's mapper)
				if (cart[s][0]) mach_dirty = 1;
				break; }
			case HI_MOUSE:  mouse = (mouse + (k == MK_LEFT ? 4 : 1)) % 5; break;
			case HI_BORDER: border = !border; break;
			case HI_PAUSE:  pause_menu = !pause_menu; break;
			case HI_AUTO:   autoload = !autoload; break;
			case HI_BLANK:
				if (k == MK_ENTER) {
					draw_footer("Making a blank disk...", 0); osd_update();
					if (blank_disk(0)) strlcpy_(status_msg, "A blank disk is in drive A", sizeof(status_msg));
				}
				break;
			case HI_BACK:   if (k == MK_ENTER) { cfg_save(); mach_leave(); draw_menu(); return; } break;
			}
			core_write(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_CTRL) {
		if (learning) {
			if (k == MK_ESC || k == MK_BACK) { learning = 0; input_pad_learn(0); }
			draw_menu();
			return;
		}
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + CTRL_ITEMS - 1) % CTRL_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % CTRL_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_CTRL; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			if (menu_sel == CI_MDPAD)      mdpad = !mdpad;
			else if (menu_sel == CI_SWAP)  joyswap = !joyswap;
			else if (menu_sel >= CI_JOB0 && menu_sel < CI_DEFAULT) {
				int j = ctrl_job[menu_sel - CI_JOB0];
				if (k == MK_ENTER) { learning = 1; input_pad_learn(1); }
				else if (k == MK_LEFT) for (int b = 0; b < 8; b++) if (job[b] == j) job[b] = J_NONE;
			}
			else if (menu_sel == CI_DEFAULT) { if (k == MK_ENTER) memcpy(job, job_default, sizeof(job)); }
			else if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_CTRL; }
			core_write(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_KEYS) {
		if (klearn) return;                          // (the key comes by keys_poll)
		switch (k) {
		case MK_UP:   do menu_sel = (menu_sel + KEYS_ITEMS - 1) % KEYS_ITEMS; while (menu_sel >= KI_A0 + kjobs() && menu_sel < KI_TYPE); break;
		case MK_DOWN: do menu_sel = (menu_sel + 1) % KEYS_ITEMS; while (menu_sel >= KI_A0 + kjobs() && menu_sel < KI_TYPE); break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_KEYS; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			if (menu_sel == KI_WHO) kwho = (kwho + (k == MK_LEFT ? 2 : 1)) % 3;
			else if (menu_sel < KI_TYPE) { if (k == MK_ENTER) { klearn = 1; input_learn_key(1); } }
			else if (menu_sel == KI_TYPE) { kb_chars ^= 1; cfg_save(); }
			else if (menu_sel == KI_PC) { kb_pc_us ^= 1; cfg_save(); }
			else if (menu_sel == KI_DEFAULT) {
				if (k == MK_ENTER) { memset(keys, 0, sizeof(keys)); input_keymap(keys); cfg_save(); }
			}
			else if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_KEYS; }
			break;
		}
	}
	else if (menu_mode == M_VIDEO) {
		int d = k == MK_LEFT ? -1 : 1, rgb = vga_rgb();
		switch (k) {
		case MK_UP:   do menu_sel = (menu_sel + VIDEO_ITEMS - 1) % VIDEO_ITEMS;
		              while ((menu_sel == VI_HDMI && rgb) || (menu_sel == VI_SHAPE && (rgb || !hdmi720))); break;
		case MK_DOWN: do menu_sel = (menu_sel + 1) % VIDEO_ITEMS;
		              while ((menu_sel == VI_HDMI && rgb) || (menu_sel == VI_SHAPE && (rgb || !hdmi720))); break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_VIDEO; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case VI_HDMI:   // 576p 50 Hz, 720p, 480p
				if (!rgb) {
					int m = hdmi720 ? 1 : pal576 ? 0 : 2;
					m = step3(m, k);
					hdmi720 = m == 1; pal576 = m == 0;
				}
				break;
			case VI_SHAPE:  if (hdmi720 && !rgb) aspect43 = !aspect43; break;
			case VI_SCAN:   scanlines = (scanlines + d) & 3; break;
			case VI_CBLEND: cblend = !cblend; break;
			case VI_VGA:    vga_mode = step3(vga_mode, k); break;
			case VI_HX: case VI_HY: case VI_RX: case VI_RY: {   // (Enter: back to the middle)
				uint8_t *q = &pos[menu_sel - VI_HX];
				if (k == MK_ENTER) *q = 50; else if (k == MK_LEFT) { if (*q) (*q)--; } else if (*q < 100) (*q)++;
				break; }
			case VI_BACK:   if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_VIDEO; } break;
			}
			set_video(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_SOUND) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + SOUND_ITEMS - 1) % SOUND_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % SOUND_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_SOUND; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case SI_LOWPASS: lowpass = step3(lowpass, k); break;
			case SI_AUDIO:   hdmi_audio = !hdmi_audio; set_video(); break;
			case SI_BACK:    if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_SOUND; } break;
			}
			core_write(); cfg_save();
			break;
		}
	}
	else {
		switch (k) {
		case MK_UP:
			if (menu_sel <= 0) break;
			if (--menu_sel < menu_top) {
				int e = menu_top + wn - 1;
				win_load(SLOTP(wn - 1), 2); menu_top = e - wn;
				if (wn < WIN) { win_load(0, 0); menu_top = 0; }
			}
			break;
		case MK_DOWN:
			if (menu_sel >= file_count - 1) break;
			if (++menu_sel >= menu_top + wn) { win_load(SLOTP(0), 0); menu_top++; }
			break;
		case MK_LEFT:
			if (menu_top < WIN) win_start(0);
			else { win_load(SLOTP(0), 2); menu_top -= wn; menu_sel = menu_top; }
			break;
		case MK_RIGHT:
			if (menu_top + wn < file_count) { menu_top += wn; win_load(SLOTP(wn - 1), 0); menu_sel = menu_top; }
			else if (file_count) menu_sel = file_count - 1;
			break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_CART1 + pick; break;
		case MK_ENTER:
			if (!file_count) break;
			if (ISDIR(menu_sel)) {
				if (!strcmp(FNAME(menu_sel), "..")) { char *s = strrchr(cur_dir, '/'); if (s) *s = 0; }
				else if (is_card_name(FNAME(menu_sel))) strlcpy_(cur_dir, FNAME(menu_sel), sizeof(cur_dir));
				else { strlcat_(cur_dir, "/", sizeof(cur_dir)); strlcat_(cur_dir, FNAME(menu_sel), sizeof(cur_dir)); }
				win_start(0);
			}
			else {
				static char path[PATH_LEN];
				snprintf_(path, sizeof(path), "%s/%s", cur_dir, FNAME(menu_sel));
				draw_footer("Loading...", 0); osd_update();
				menu_mode = M_MAIN; menu_sel = MI_CART1 + pick;
				if (pick == 5) {
					strlcpy_(tape, path, PATH_LEN);
					if (!tape_in()) tape[0] = 0;
					cfg_save();
					if (tape[0] && running) { menu_close(); return; }
				}
				else if (pick == 2 || pick == 3) {
					// a disk goes in while the MSX runs
					strlcpy_(disk[pick - 2], path, PATH_LEN);
					if (!disk_in(pick - 2)) disk[pick - 2][0] = 0;
					cfg_save();
					if (disk[pick - 2][0]) { if (!running) msx_start(); if (running) { menu_close(); return; } }
				}
				else {
					save_flush();
					strlcpy_(pick_path(), path, PATH_LEN);
					if (pick < 2) map_sel[pick] = 0;    // (a new cartridge: its mapper found again)
					int ok = msx_start() && pick_path()[0] && !status_msg[0];
					cfg_save();
					if (ok) { menu_close(); return; }
				}
			}
			break;
		default:
			if (k > 0 && k < 0x100) { char l[2] = { (char)k, 0 }; win_start(l); }
			break;
		}
	}
	draw_menu();
}

// The menu with a joystick: directions move (repeating while held),
// fire 1 = Enter, fire 2 = back.  Either port.
static void joy_menu_poll(void)
{
	static uint32_t prev, t_next;
	uint32_t in = INPUTS, j = (in & 0x3F) | ((in >> 8) & 0x3F);
	uint32_t now = millis(), pressed = j & ~prev;
	prev = j;
	if (learning || input_pads_held()) return;
	if (pressed & 0x08) input_menu_push(MK_UP);
	if (pressed & 0x04) input_menu_push(MK_DOWN);
	if (pressed & 0x02) input_menu_push(MK_LEFT);
	if (pressed & 0x01) input_menu_push(MK_RIGHT);
	if (pressed & 0x10) input_menu_push(MK_ENTER);
	if (pressed & 0x20) input_menu_push(MK_ESC);
	if (pressed & 0x0F) t_next = now + 400;
	else if ((j & 0x0C) && (int32_t)(now - t_next) >= 0) {
		input_menu_push((j & 0x08) ? MK_UP : MK_DOWN);
		t_next = now + 80;
	}
}

// the Keyboard page waits for a key: Esc gives up, Backspace leaves the job
// without one, any other key is the job's (and no other job's)
static void keys_poll(void)
{
	if (!klearn) return;
	int k = input_learnt_key();
	if (!k) return;
	klearn = 0;
	if (k != 0x076) {
		int i = kidx(menu_sel - KI_A0);
		if (k == 0x066 || k == 0x200) keys[i] = 0;
		else {
			for (int j = 0; j < KM_COUNT; j++) if (keys[j] == k) keys[j] = 0;
			keys[i] = k;
		}
		input_keymap(keys);
		cfg_save();
	}
	draw_menu();
}

// the Controls page waits for a pad button: it takes the job
static void learn_poll(void)
{
	if (!learning) return;
	int b = input_pad_learnt();
	if (b < 0) return;
	int j = ctrl_job[menu_sel - CI_JOB0];
	for (int i = 0; i < 8; i++) if (job[i] == j) job[i] = J_NONE;   // (one button a job)
	job[b] = j;
	learning = 0;
	core_write(); cfg_save();
	draw_menu();
}


// ------------------------------------------------------------ main
static __attribute__((noinline)) void pick_home_card(void)
{
	FILINFO fi;
	int has0 = card_ok[0] && f_stat("0:/msx", &fi) == FR_OK;
	int has1 = card_ok[1] && f_stat("1:/msx", &fi) == FR_OK;
	home_card = (!has0 && has1) || (!card_ok[0] && card_ok[1]);
	f_chdrive(home_card ? "1:" : "0:");
}

int main(void)
{
	POST = 0x01;
	printf_("\n" VERSION "\n");
	CORE_CFG = 0;
	set_video();
	osd_show(0);
	input_init();

	for (int tries = 0; tries < 3 && !card_ok[0]; tries++) {
		card_ok[0] = f_mount(&fs[0], "0:", 1) == FR_OK;
		if (!card_ok[0]) delay_ms(200);
	}
	card_ok[1] = f_mount(&fs[1], "1:", 1) == FR_OK;
	for (int v = 2; v < FF_VOLUMES; v++) {
		int c = VolToPart[v].pd;
		if (!card_ok[c] || fs[c].volbase == 0) continue;
		char dn[3] = { '0' + v, ':', 0 };
		card_ok[v] = f_mount(&fs[v], dn, 1) == FR_OK;
		if (card_ok[v] && fs[v].volbase == fs[c].volbase) { f_unmount(dn); card_ok[v] = 0; }
	}
	sd_mounted = card_ok[0] | card_ok[1];
	pick_home_card();
	POST = sd_mounted ? 0x02 : 0x42;
	if (sd_mounted) { next_cfg_load(); cfg_load(); }
	input_keymap(keys);
	input_spectrum_keys(1);
	msx_keys_clear();
	set_video();
	core_write();
	if (!autoload) { cart[0][0] = cart[1][0] = 0; disk[0][0] = disk[1][0] = 0; hdd[0] = 0; tape[0] = 0; }
	int ok = sd_mounted && msx_start();
	if (!ok || !autoload) menu_open();
	input_pads(1);
	for (;;) {
		input_poll();
		disk_poll();
		tape_poll();
		if ((osd_visible() || input_pads_held()) != joyoff_set) core_write();
		POST = 0x80 | ((millis() >> 9) & 0x3F);
		uint32_t mp;
		if (input_mouse_packet(&mp)) CORE_CFG6 = mp;
		if (input_take_menu_toggle()) { if (osd_visible()) { if (menu_mode == M_MACH) mach_leave(); menu_close(); } else menu_open(); }
		if (input_take_reset()) console_reset();
		if (osd_visible()) {
			joy_menu_poll();
			learn_poll();
			keys_poll();
			{   // the Controls page's live pad line
				static uint32_t jr;
				if (menu_mode == M_CTRL && JOY_RAW != jr) { jr = JOY_RAW; draw_menu(); }
			}
			int k; while ((k = input_menu_key())) menu_key(k);
			static uint32_t scroll_next;
			if (scroll_on && osd_visible() && (int32_t)(millis() - scroll_next) >= 0) {
				scroll_next = millis() + 220;
				scroll_t++;
				draw_menu();
			}
		}
	}
}
