// NEXTMSX: the PC's (and the Next's) keys to the MSX keyboard's matrix
#ifndef MSXKEYS_H
#define MSXKEYS_H
#include <stdint.h>
// how the symbol keys are read: 1 by the character on the PC key (the MSX
// key, with or without SHIFT, that types it), 0 by the key's place
extern uint8_t kb_chars;
extern uint8_t kb_pc_us;       // the PC keyboard is a US one (else UK)
extern uint8_t kb_msx_jp;      // the MSX's ROM is a Japanese one (else international)
extern uint8_t kb_from_next;   // the key comes from the Next's own keyboard (its symbols are sent as a US PC's)
void msx_key(uint16_t k, int down);   // k: PS/2 set 2 code | 0x100 for E0
void msx_keys_clear(void);
void msx_cfg5_top(uint8_t v);         // core_cfg5's top byte (cartridge 2's mask), kept with the matrix's last rows
#endif
