// NEXTMSX control processor: hardware registers (see next/host_soc.v and
// next/msxnext_core.sv)
#ifndef HW_H
#define HW_H

#include <stdint.h>

#define REG(n) (*(volatile uint32_t *)(0x10000000u + ((n) << 2)))

#define HOST_CTRL   REG(0x00)   // bit2 OSD
#define HOST_UIO  1
#define HOST_FPGA 2
#define HOST_OSD  4
#define HOST_DATA   REG(0x01)   // write: an OSD byte/word
#define SPI_DATA    REG(0x02)   // write: send byte; read: [8] busy, [7:0] rx
#define SPI_CTRL    REG(0x03)   // [0] SD CS (1 = deselect), [1] card, [2] flash (CS, clock and MISO), [15:8] divider
#define PS2_KBD     REG(0x04)   // read: [8] valid, [7:0] byte (pops)
#define PS2_MOUSE   REG(0x05)
#define KEYB_LO     REG(0x06)   // Next membrane matrix bits 0..31
#define KEYB_HI     REG(0x07)   // bits 32..55
#define PS2_LINES   REG(0x0A)   // write [3:2] data low, [1:0] clk low; read [3:2] data, [1:0] clk
#define UART        REG(0x0B)   // write byte / read [0] busy
#define MISC        REG(0x0C)   // [1] 15 kHz RGB on VGA, [2] DVI (no HDMI audio), [7] reboot to the Next
#define INPUTS      REG(0x0D)   // [5:0] joy L, [13:8] joy R, [18:16] buttons
#define MS_TIMER    REG(0x0E)   // milliseconds since power-on
#define DL_ADDR     REG(0x0F)   // the SRAM: word address
#define DL_DATA     REG(0x10)   // the SRAM: a word there (the address steps)
#define DL_BUSY     REG(0x11)   // [0] a word written or read is still on its way
#define POST        REG(0x12)   // status code
#define SPI_BURST   REG(0x18)   // write: receive N bytes (0xFF out); read: next 32-bit word, first byte in [7:0]
#define JOY_RAW     REG(0x1A)   // [5:0] joy L, [10:6] L: Z Y X A Start, [16:11] joy R, [21:17] R: Z Y X A Start, [22] L Mode, [23] R Mode
#define VIDEO       REG(0x1B)   // [1:0] scanlines, [3] 4:3, [14] 720p
#define CORE_CFG    REG(0x1C)
#define CORE_STAT   REG(0x1D)   // [0] Caps lamp, [1] Kana lamp, [2] tape motor, [3] disk busy, [15] paused
#define CORE_STAT2  REG(0x1E)   // [9:0] the console's lines a frame, [10] clk_sys locked
#define SPI_CRC     REG(0x1F)   // read: [0] the last burst (data + its 2 CRC bytes) failed CRC16
#define KEY         REG(0x20)   // [9] pressed, [8] E0, [7:0] PS/2 set 2 code
#define SRAM_RD     REG(0x2B)   // write: read the word at DL_ADDR; read: the word (the address steps)
#define CORE_CFG2   REG(0x2D)   // a job for each pad button, 4 bits each: B C Z Y X A Start Mode
#define CORE_CFG6   REG(0x31)   // the mouse's packets (MiSTer's ps2_mouse)
#define KBJOY       REG(0x33)   // the keyboard's controls (0.9): [11:0] player 1, [23:12] player 2, as core_cfg2's joystick bits
#define POS_CFG     REG(0x32)   // the picture's position, 7 bits each (two's complement): HDMI x, y, RGB x, y

#define BTN_DRIVE  (1u << 16)   // "Drive" / DivMMC button
#define BTN_NMI    (1u << 17)   // NMI / Multiface button
#define BTN_RESET  (1u << 18)

// core_cfg (next/msxnext_core.sv)
#define CC_RUN        (1u << 0)
#define CC_SPEED(m)   ((uint32_t)((m) & 3) << 1)   // 0 3.58, 1 5.37, 2 7.16, 3 10.74 MHz
#define CC_FORCEHZ    (1u << 3)
#define CC_HZ50       (1u << 4)
#define CC_KANJI      (1u << 5)
#define CC_OPLL       (1u << 6)
#define CC_PSG2       (1u << 7)
#define CC_F4INV      (1u << 8)
#define CC_MOUSE(m)   ((uint32_t)((m) & 3) << 9)   // 0 none, 1 joystick port 1, 2 port 2
#define CC_MDPAD      (1u << 11)
#define CC_JOYSWAP    (1u << 12)
#define CC_LOWPASS(m) ((uint32_t)(m) << 13)
#define CC_VAUS       (1u << 15)           // the mouse is Arkanoid's paddle
#define CC_JOYOFF     (1u << 16)
#define CC_BORDER     (1u << 17)
#define CC_DISK7FF8   (1u << 18)
#define CC_COLD       (1u << 19)
#define CC_PAUSE      (1u << 20)
#define CORE_CFG3   REG(0x2E)   // the MSX keyboard's rows 0-3 (fw/msxkeys.c)
#define CORE_CFG4   REG(0x2F)   // rows 4-7
#define CORE_CFG5   REG(0x30)   // rows 8-10; [31:24] cartridge 2's mask
#define CORE_CFG9   REG(0x2C)   // [3:0] cartridge 1's mapper, [7:4] 2's, [9:8] 1's first page, [11:10] 2's, [16:12] ROMs loaded
// disks (next/host_soc.v)
#define BLK_REQ     REG(0x22)   // [3:0] a drive wants a sector read, [11:8] written
#define BLK_SEL     REG(0x23)   // [1:0] drive, [8] the transfer is on (the buffer's address back to 0)
#define BLK_LBA     REG(0x24)   // what the chosen drive asks for (rtl/wd1793.sv)
#define BLK_DATA    REG(0x25)   // a byte into, or out of, the sector buffer (the address steps)
#define IMG_MOUNT   REG(0x26)   // [1:0] drive, [8] read only: a disk goes in (its size: IMG_SIZE) or out
#define IMG_SIZE    REG(0x27)
#define BLK_RES     REG(0x29)   // the request's result
#define ITEM        REG(0x20)   // an item for the core: 0x000 | a tape byte, 0x100 | a tape pilot ([0] long), 0x200 | a byte of the time, 0x300 | the tape's control
#define CORE_STAT3  REG(0x28)   // [5:0] room in the tape's queue
#define I2C         REG(0x2A)   // write [1:0] pull {SDA, SCL} low; read [1:0] {SDA, SCL}
// SRAM (byte addresses / 2: next/msxnext_core.sv)
#define SRAM_MAIN   (0x020000u >> 1)
#define SRAM_LOGO   (0x028000u >> 1)
#define SRAM_MUSIC  (0x02C000u >> 1)
#define SRAM_SUB    (0x030000u >> 1)
#define SRAM_KDRV   (0x034000u >> 1)
#define SRAM_DISK   (0x03C000u >> 1)
#define SRAM_KFONT  (0x040000u >> 1)
#define SRAM_RAM    (0x080000u >> 1)
#define SRAM_CART1  (0x100000u >> 1)
#define SRAM_CART2  (0x300000u >> 1)
#define SRAM_SAVE1  (0x3FC000u >> 1)
#define SRAM_SAVE2  (0x3FE000u >> 1)
static inline uint32_t millis(void) { return MS_TIMER; }
void delay_ms(uint32_t ms);

#endif
