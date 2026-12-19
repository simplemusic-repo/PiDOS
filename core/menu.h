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
typedef struct {
    int language;               /* 0 German, 1 English */
    int hotkeys;                /* Ctrl+Esc and Ctrl+Tab belong to PiDOS */
    int speed;                  /* show the speed of the Pi on the screen */
    int sound;                  /* SND_ */
    int volume;                 /* 0..10 */
    int shape;                  /* SHAPE_: form of the monitor */
    int turbo;                  /* 0, 1, 2 */
    int border;                 /* 0: none, 1: narrow, 2: wide */
} pidos_options;
extern pidos_options options;   /* sys/pidos.ini */
void options_load(void);

/* scan codes as for keyboard_input(); 1: the key belongs to the menu */
int  menu_key(int down, unsigned scan);
int  menu_is_open(void);
void menu_draw(uint32_t *pixels);       /* MENU_W x MENU_H_, 0xRRGGBB */
int  menu_dirty(void);                  /* something to draw? */

/* the host gives */
enum { ACT_RESTART_PI, ACT_POWER_OFF, ACT_TONE };
void menu_action(int action);
void menu_info(char *text, unsigned size);      /* one line about the Pi */
const char *menu_sound(void);                   /* what plays the sound, or why it does not */
#ifdef __cplusplus
}
#endif
#endif
