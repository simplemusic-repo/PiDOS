/* pad.h -- game controllers: USB and Bluetooth pads become a joystick or keys of the PC */
#ifndef PIDOS_PAD_H
#define PIDOS_PAD_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* bit n: 0 south (cross, B), 1 east, 2 west, 3 north, 4 L1, 5 R1, 6 L2, 7 R2, 8 share, 9 options,
   10 left stick, 11 right stick, 12 PS / home; 16 left, 17 right, 18 up, 19 down */
#define PAD_BUTTONS 13
#define PAD_LEFT    (1u << 16)
#define PAD_RIGHT   (1u << 17)
#define PAD_UP      (1u << 18)
#define PAD_DOWN    (1u << 19)

/* what a button does, options.pad[]: 0 nothing, 1-4 joystick button, or one of these */
enum { PADDO_AUTO = 5, PADDO_MENU, PADDO_SIMPLE, PADDO_KEY = 0x200 };   /* KEY + scan code */

/* functions (options.padfn), as in Pi4000: each takes one input of the controllers */
enum { PADFN_B1, PADFN_B2, PADFN_B3, PADFN_B4, PADFN_UP, PADFN_DOWN, PADFN_LEFT, PADFN_RIGHT, PADFN_AUTO, PADFN_ESC, PADFN_MENU, PADFN_COUNT };
/* inputs: 0 none, 1-13 button 1-13 (bit 0-12), 14-17 the cross (or stick) up, down, left, right */
#define PADIN_COUNT 18
int         pad_source(int fn);                                             /* the input of a function */
void        pad_set_source(int fn, int in);                                 /* and no other function keeps that input */
int         pad_input(uint32_t bits);                                       /* the first input in bits, 0 none */

#define PAD_SLOTS 14            /* 0-3 USB, 4-7 Bluetooth, 8-9 Atari joysticks on the GPIO pins, 10-13 second pads of twin USB adapters */
void        pad_set_name(int slot, const char *name);                       /* the device's own name */
int         pad_chosen_there(void);                                         /* the one of options.padname */
void        pad_choose(int d);                                              /* the next or previous one, or none */
void        pad_set(int slot, int there, uint32_t bits, int x, int y);      /* core 0; x, y: left stick, -32768 to 32767 */
void        pad_poll(void);                                                 /* core 0, often */
uint32_t    pad_held(void);                                                 /* all pads together */
int         pad_there(void);
const char *pad_key_name(int scan, int english);

/* kernel/bluetooth.c */
void        bt_status(char *text, int english);
int         bt_ready(void);
int         bt_scanning(void);
int         bt_scan_left(void);
int         bt_found(void);
const char *bt_found_name(int i);
int         bt_paired(void);
void        bt_scan(void);
void        bt_pair(int i);
void        bt_forget(void);

#ifdef __cplusplus
}
#endif
#endif
