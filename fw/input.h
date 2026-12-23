#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

enum { MK_UP = 0x100, MK_DOWN, MK_LEFT, MK_RIGHT, MK_ENTER, MK_ESC, MK_BACK };

#define MISC_RGB15K      0x02   // 15 kHz RGB on the VGA connector (HDMI 480p)
#define MISC_DVI         0x04
#define MISC_REBOOT_NEXT 0x80

void input_init(void);
void input_poll(void);
void input_release_all(void);
void input_key(uint16_t k, int down);    // a key to the Oric (code | 0x100 for E0)
void input_tap(uint16_t k);              // pressed, then let go
int  input_menu_key(void);
void input_menu_push(int k);
int  input_take_menu_toggle(void);
int  input_take_reset(void);
void input_pads(int on);                 // the pads' buttons give their keys
int  input_pads_held(void);              // Start + Z still held after opening the menu (or a button after closing it)
void input_pads_hold(void);              // keep the pads from the game until every button is up
int  input_mouse_packet(uint32_t *v);    // the mouse's last packet as MiSTer's ps2_mouse, when there is a new one
void input_pad_keys(const uint16_t *keys);   // a key for each button: B C Z Y X A Start Mode
void input_pad_learn(int on);            // the next pad button pressed is remembered
int  input_pad_learnt(void);             // that button (0-7), or -1
void input_learn_key(int on);            // the next key pressed (menu open) is remembered
int  input_learnt_key(void);             // that key (0x200: none / cleared), or 0
// (0.9) the keyboard's controls: a key (code | 0x100 for E0, 0 none) for each
// of the KM_ jobs; the core sees them as the players' joysticks
enum { KM_P1 = 0, KM_P2 = 6, KM_CON = 12, KM_COUNT = 17 };
void input_keymap(const uint16_t *keys);
void input_kbjoy_top(uint8_t v);          // core_cfg8's top byte (cartridge 1's mask)
void input_spectrum_keys(int on);         // (0.7) the Next's keyboard the Spectrum's way (else the CPC way)
void input_membrane_release(void);        // let go of every key the Next's keyboard holds
void input_key_name(uint16_t k, char *out);   // a short name (up to 9 characters)
int  input_mouse_paddle(uint32_t *v);    // the mouse's paddle position [7:0] and button [8], when it has moved

#endif
