/* menu.h -- the menus of PiDOS: settings (Ctrl+Esc) and disks (Ctrl+Tab) */
#ifndef MENU_H
#define MENU_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MENU_W 640
#define MENU_H_ 480

enum { SND_AUTO, SND_HDMI, SND_USB, SND_JACK, SND_OFF, SND_COUNT };
enum { SHAPE_AUTO, SHAPE_4_3, SHAPE_5_4, SHAPE_16_10, SHAPE_16_9, SHAPE_COUNT };
enum { FILTER_SHARP, FILTER_SOFT, FILTER_COUNT };
enum { OVER_NONE, OVER_LINES, OVER_MASK, OVER_BOTH, OVER_COUNT };
typedef struct {
    int language;               /* 0 German, 1 English */
    int hotkeys;                /* Ctrl+Esc and Ctrl+Tab belong to PiDOS */
    int speed;                  /* show the speed of the Pi on the screen */
    int sound;                  /* SND_ */
    int volume;                 /* 0..10 */
    int shape;                  /* SHAPE_: form of the monitor */
    int turbo;                  /* 0, 1, 2 */
    int border;                 /* 0: none, 1: narrow, 2: wide */
    int rate;                   /* RATE_ of hdmi.h: of the monitor, from the next start of the Pi */
    int rateset;                /* 70 Hz have been chosen or refused once */
    int follow;                 /* 1: the monitor runs at the rate of the PC */
    int followok;               /* bit 0: fine near 50 Hz, bit 1: near 60; has been asked for */
    int ratetest;               /* 1: new, to be asked for; 2: has been asked for */
    int monitor;                /* which one the rate was chosen for */
    int bluetooth;              /* the Pi's own radio, for controllers */
    int paddir;                 /* 0: the pad is a joystick, 1: its directions are the arrow keys */
    int padrate;                /* 0..3: autofire */
    int pad[13];                /* what its buttons do, see pad.h */
    int gpiojoy;                /* 0, 1 or 2 Atari joysticks on the GPIO pins (as in Pi4000 and BMC64) */
    int padfn[11];              /* which input each function has, see pad.h; 0: none */
    int mousespeed;             /* 10..200 percent, in steps of 10 */
    int cdfirst;                /* DOS gives D: to the CD drive (dos/cdfirst.asm) */
    int netlan;                 /* the PC: 0 behind the Pi, 1 with an address of its own in the home network */
    int filter;                 /* FILTER_: how the picture is made bigger */
    int overlay;                /* OVER_: what an old monitor lays over it */
    int midivol;                /* 0..10: the SoundFont, against the other sounds */
    char sf2[64];               /* SoundFont in soundfonts/, empty: the one of PiDOS */
    char padname[32];           /* the controller the PC uses, by its name; empty: none */
} pidos_options;
extern pidos_options options;   /* sys/pidos.ini */
void options_load(void);

/* scan codes as for keyboard_input(); 1: the key belongs to the menu */
int  menu_key(int down, unsigned scan);
int  menu_is_open(void);
void menu_open_setup(void);
void menu_pad(uint32_t hit);            /* buttons and directions of pad.h that have just been pressed */
void menu_draw(uint32_t *pixels);       /* MENU_W x MENU_H_, 0xRRGGBB */
int  menu_dirty(void);                  /* something to draw? */

/* the host gives */
enum { ACT_RESTART_PI, ACT_POWER_OFF, ACT_TONE, ACT_RATE, ACT_LOG };     /* RATE: writes options.rate for the firmware, restarts the Pi */
void menu_action(int action);
void menu_info(char *text, unsigned size);      /* one line about the Pi */
int  menu_log(void);                            /* is sys/log.txt being written? ACT_LOG changes it */
int  menu_rates(void);                          /* bit n: the monitor says it can do RATE_ n; bit n + 8: one may try */
void menu_ask_follow(int hz);                   /* while the PC runs: the monitor has just changed to it */
void menu_ask_rate(void);                       /* after the start with a new rate */
void options_save(void);
const char *menu_sound(void);                   /* what plays the sound, or why it does not */
#ifdef __cplusplus
}
#endif
#endif
