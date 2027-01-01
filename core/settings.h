/* settings.h -- the PC as it can be put together in the menu */
#ifndef SETTINGS_H
#define SETTINGS_H
enum {
    SET_TYPE, SET_MACHINE, SET_CPU, SET_SPEED, SET_FPU, SET_MEM, SET_JIT,
    SET_VIDEO, SET_VOODOO, SET_SOUND, SET_SOUND2, SET_MIDI, SET_FONT, SET_NET, SET_MOUSE, SET_FDD_A, SET_FDD_B, SET_CD,
    SET_COUNT
};
void        set_begin(void);                    /* take over the running PC */
int         set_count(int row);
const char *set_name(int row, int i);
int         set_get(int row);
void        set_choose(int row, int i);
void        set_lists(void);                    /* make all lists valid again after a choice */

#define SET_DISKS 3
/* hard disks: C: D: E: as files in hdd/, "" = none */
const char *set_disk(int n);
void        set_disk_choose(int n, const char *path);   /* folders and images */

/* options of a device, as 86Box has them */
int         opt_open(int row);                  /* number of options, 0: none */
const char *opt_title(void);
const char *opt_label(int i);
int         opt_count(int i);
const char *opt_name(int i, int k);
int         opt_get(int i);
void        opt_choose(int i, int k);

int         set_pc(const char *board, const char *family, int mhz, int mb, const char *video, const char *sound);   /* 0: ROMs missing */
/* ready-made PCs from slow to fast */
int         ready_count(void);
const char *ready_name(int i);
int         ready_there(int i);                 /* 0: its ROMs are missing */
int         ready_turbo(int i);
int         ready_take(int i);                  /* set_apply() starts it */

int         set_changed(void);
void        set_apply(void);                    /* writes pidos.cfg and restarts the PC */
const char *set_problem(void);                  /* why it can not be applied, or NULL */

/* floppies and CDs while the PC runs: 0 = A:, 1 = B:, 2 = CD */
const char *media_path(int drive);
int         media_insert(int drive, const char *path);  /* "" ejects; 0: failed */
void        core_pause(int on);
void        core_reset(int hard);
void        core_set_turbo(int n);              /* 0: off, 1, 2 */
void        core_sync(void);                    /* disks only, no settings */
void        core_save(void);                    /* before the Pi goes off */
#endif
