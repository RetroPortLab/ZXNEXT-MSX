// the firmware's parts that need the hardware, for this computer
#include <stdint.h>
#include "fatfs/ff.h"
#include "fatfs/diskio.h"
unsigned char h_status(void);
int h_read(unsigned char *b, unsigned long long s, unsigned n);
int h_write(const unsigned char *b, unsigned long long s, unsigned n);
DSTATUS disk_status(BYTE p) { return p == 0 ? h_status() : STA_NOINIT; }
DSTATUS disk_initialize(BYTE p) { return disk_status(p); }
DRESULT disk_read(BYTE p, BYTE *b, LBA_t s, UINT n) { return p == 0 && h_read(b, s, n) ? RES_OK : RES_ERROR; }
DRESULT disk_write(BYTE p, const BYTE *b, LBA_t s, UINT n) { return p == 0 && h_write(b, s, n) ? RES_OK : RES_ERROR; }
DRESULT disk_ioctl(BYTE p, BYTE c, void *b) { return c == CTRL_SYNC ? RES_OK : RES_PARERR; }
int rtc_send(void) { return 0; }
