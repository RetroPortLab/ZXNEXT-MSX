// NEXTMSX: the menu firmware built for this computer, to try its menus.
// The registers are plain memory at their own address; the SD card is an
// image file; the joystick's bits move the menu and each page is printed.
//   ./menu card.img "M ? D D E ? ..."    M the menu button, U D L R, E enter, X back, ? print, W wait
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/mman.h>
#include <time.h>
#define REG(n) (*(volatile uint32_t *)(0x10000000u + ((n) << 2)))
static FILE *img;
unsigned char h_status(void) { return img ? 0 : 1; }
int h_read(unsigned char *b, unsigned long long s, unsigned n) { fseeko(img, s * 512, SEEK_SET); return fread(b, 512, n, img) == n; }
int h_write(const unsigned char *b, unsigned long long s, unsigned n) { fseeko(img, s * 512, SEEK_SET); return fwrite(b, 512, n, img) == n; }
int fw_main(void);
void osd_dump(void);
static void *fw_thread(void *a) { fw_main(); return 0; }
static void *clock_thread(void *a)
{
	struct timespec t0, t; clock_gettime(CLOCK_MONOTONIC, &t0);
	for (;;) { clock_gettime(CLOCK_MONOTONIC, &t); REG(0x0E) = (uint32_t)(((t.tv_sec - t0.tv_sec) * 1000000000LL + t.tv_nsec - t0.tv_nsec) / 50000); usleep(20); }   // (20 times as fast)
	return 0;
}
int main(int argc, char **argv)
{
	if (mmap((void *)0x10000000, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) { perror("mmap"); return 1; }
	img = fopen(argv[1], "r+b");
	pthread_t a, b;
	pthread_create(&b, 0, clock_thread, 0);
	pthread_create(&a, 0, fw_thread, 0);
	usleep(1500000);
	for (const char *s = argc > 2 ? argv[2] : "?"; *s; s++) {
		uint32_t bit = 0;
		switch (*s) {
		case 'M': bit = 1u << 16; break;
		case 'U': bit = 0x08; break; case 'D': bit = 0x04; break; case 'L': bit = 0x02; break; case 'R': bit = 0x01; break;
		case 'E': bit = 0x10; break; case 'X': bit = 0x20; break;
		case '?': usleep(60000); osd_dump(); continue;
		case 'W': usleep(1000000); continue;
		default: continue;
		}
		REG(0x0D) = bit; usleep(8000); REG(0x0D) = 0; usleep(*s == 'E' ? 400000 : 60000);
	}
	fflush(stdout);
	if (img) fclose(img);
	_exit(0);
}
