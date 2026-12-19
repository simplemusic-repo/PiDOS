/*
 * plat.c -- what 86Box asks of its host, for PiDOS.
 *
 * Plain C on top of the C library and a few pidos_*() functions (pidos.h), so
 * it is the same on the Pi and in the test program on a PC.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <sys/stat.h>
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/gameport.h>
#include <86box/mem.h>
#include <86box/rom.h>
#include <86box/path.h>
#include <86box/plat.h>
#include <86box/plat_dynld.h>
#include <86box/ui.h>
#include <86box/runctl.h>
#include <86box/sound.h>
#include <86box/media.h>
#include <86box/video.h>
#include "pidos.h"

int          mouse_capture = 1;
int          kbd_req_capture;
int          hide_status_bar;
int          hide_tool_bar;
int          rctrl_is_lalt;
int          update_icons;
int          usb_activity;
int          fixed_size_x = 640;
int          fixed_size_y = 480;
volatile int cpu_thread_run = 1;
char         gl3_shader_file[20][512];        /* as config.c declares them */
char         vk_shader_file[20][512];
joystick_state_t joystick_state[GAMEPORT_MAX][MAX_JOYSTICKS];

/* files */
FILE *plat_fopen(const char *path, const char *mode)   { return fopen(path, mode); }
FILE *plat_fopen64(const char *path, const char *mode) { return fopen(path, mode); }
void  plat_remove(char *path)                          { remove(path); }

int
plat_dir_check(char *path)
{
    struct stat st;
    return (stat(path, &st) == 0) && S_ISDIR(st.st_mode);
}

int
plat_file_check(const char *path)
{
    struct stat st;
    return (stat(path, &st) == 0) && !S_ISDIR(st.st_mode);
}

int     plat_dir_create(char *path)                             { return mkdir(path, 0777); }
int     plat_is_block_device(UNUSED(const char *path))          { return 0; }
int64_t plat_get_block_device_size(UNUSED(const char *path))    { return -1; }
int     plat_chdir(UNUSED(char *path))                          { return 0; }
plat_device_vol_locked_t *plat_lock_volumes(UNUSED(FILE *file)) { return NULL; }
void    plat_unlock_volumes(UNUSED(plat_device_vol_locked_t *v)) { }

int
plat_getcwd(char *bufp, int max)
{
    snprintf(bufp, max, "%s", pidos_root());
    return 0;
}

void plat_get_exe_name(char *s, int size)              { snprintf(s, size, "%s/pidos", pidos_root()); }
void plat_get_global_config_dir(char *out, size_t len) { snprintf(out, len, "%s/sys/", pidos_root()); }
void plat_get_global_data_dir(char *out, size_t len)   { snprintf(out, len, "%s/sys/", pidos_root()); }
void plat_get_temp_dir(char *out, uint8_t len)         { snprintf(out, len, "%s/sys/", pidos_root()); }
void plat_get_vmm_dir(char *out, size_t len)           { if (len) out[0] = 0; }
void plat_init_rom_paths(void)                         { }
void plat_init_asset_paths(void)                       { }

void
plat_tempfile(char *bufp, char *prefix, char *suffix)
{
    sprintf(bufp, "%s%08x%s", prefix ? prefix : "", (unsigned) plat_get_ticks(), suffix);
}

/* paths */
int  path_abs(char *path)                { return path[0] == '/' || strchr(path, ':') != NULL; }
void path_normalize(UNUSED(char *path))  { }

void
path_slash(char *path)
{
    size_t n = strlen(path);
    if (n == 0 || path[n - 1] != '/')
        strcpy(path + n, "/");
}

const char *
path_get_slash(char *path)
{
    size_t n = strlen(path);
    return (n && path[n - 1] == '/') ? "" : "/";
}

char *
path_get_filename(char *s)
{
    char *p = strrchr(s, '/');
    return p ? p + 1 : s;
}

char *path_get_basename(const char *path) { return path_get_filename((char *) path); }

char *
path_get_extension(char *s)
{
    char *p = strrchr(path_get_filename(s), '.');
    return p ? p + 1 : s + strlen(s);
}

void
path_append_filename(char *dest, const char *s1, const char *s2)
{
    if (dest != s1)
        strcpy(dest, s1);
    path_slash(dest);
    strcat(dest, s2);
}

void
path_get_dirname(char *dest, const char *path)
{
    const char *p = strrchr(path, '/');
    size_t      n = p ? (size_t) (p - path) : 0;
    memmove(dest, path, n);
    dest[n] = 0;
}

int stricmp(const char *a, const char *b)             { return strcasecmp(a, b); }
int strnicmp(const char *a, const char *b, size_t n)  { return strncasecmp(a, b, n); }

/* time */
uint64_t plat_timer_read(void)          { return pidos_micros(); }
uint64_t plat_get_ns(void)              { return pidos_micros() * 1000; }
uint32_t plat_get_ticks(void)           { return (uint32_t) (pidos_micros() / 1000); }
void
plat_delay_ms(uint32_t count)
{
    extern uint64_t pidos_idle;
    uint64_t        t = pidos_micros();

    pidos_sleep_ms(count);
    if (is_cpu_thread) pidos_idle += pidos_micros() - t;        /* for turbo.c */
}

/* memory */
void *
plat_mmap(size_t size, uint8_t executable, uint8_t *large)
{
    if (large)
        *large = 0;
    return pidos_alloc(size, executable);
}

void plat_munmap(void *ptr, size_t size) { pidos_free(ptr, size); }

/* messages */
int
ui_msgbox_header(int flags, char *header, char *message)
{
    pidos_message((flags & 0x80) != 0, header ? header : "", message ? message : "");
    return 0;
}

int  ui_msgbox(int flags, char *message) { return ui_msgbox_header(flags, "PiDOS", message); }
int  ui_confirm_unsupported_hardware(UNUSED(const ui_unsupported_hardware_t *items), UNUSED(int count),
                                     UNUSED(int machine_missing)) { return 1; }

char *
plat_get_string(int id)
{
    switch (id) {
        case STRING_HW_NOT_AVAILABLE_TITLE:   return "ROMs missing";
        case STRING_HW_NOT_AVAILABLE_MACHINE: return "No ROMs for the machine \"%s\".";
        case STRING_HW_NOT_AVAILABLE_VIDEO:   return "No ROM for the video card \"%s\".";
        case STRING_HW_NOT_AVAILABLE_DEVICE:  return "No ROM for \"%s\".";
        case STRING_CDROM_OPEN_ISO_ERROR:     return "Unable to open image \"%s\".";
        case STRING_CDROM_OPEN_CUE_ERROR:     return "Unable to open cue sheet \"%s\".";
        case STRING_CDROM_LOAD_IMAGE_ERROR:   return "Unable to load CD-ROM image \"%s\".";
        default:                              return "Error: %s";
    }
}

void
ui_notify(int what)
{
    if (what == UI_NOTIFY_MEDIA)
        for (int k = 0; k < MEDIA_KIND_MAX; k++)
            (void) media_take_changed((media_kind_t) k);
}

void ui_emu_status(UNUSED(int speed_percent))                          { }
void ui_hard_reset_completed(void)                                     { }
void ui_init_monitor(UNUSED(monitor_t *m))                             { }
void ui_deinit_monitor(UNUSED(monitor_t *m))                           { }
void ui_sb_set_ready(UNUSED(int ready))                                { }
void ui_sb_update_panes(void)                                          { }
void ui_sb_bugui(UNUSED(char *str))                                    { }
void ui_sb_mt32lcd(UNUSED(char *str))                                  { }
void ui_update_force_interpreter(void)                                 { }
wchar_t *ui_window_title(wchar_t *s)                                   { return s; }

void plat_mouse_capture(int on)                                        { mouse_capture = on; }
int  plat_vidapi(UNUSED(const char *name))                             { return 0; }
char *plat_vidapi_name(UNUSED(int api))                                { return "default"; }
void plat_resize(UNUSED(int x), UNUSED(int y), UNUSED(monitor_t *m))   { }
void plat_resize_request(UNUSED(int x), UNUSED(int y), UNUSED(monitor_t *m)) { }
int  plat_language_code(UNUSED(char *langcode))                        { return 0; }
void plat_language_code_r(UNUSED(int id), char *out, int len)          { if (len) out[0] = 0; }
void plat_ui_language(char *out, int len)                              { if (len) out[0] = 0; }
void plat_get_cpu_string(char *out, uint8_t len)                       { snprintf(out, len, "Raspberry Pi"); }
void plat_set_thread_name(UNUSED(void *thread), UNUSED(const char *n)) { }
int  plat_run_command(UNUSED(const char *cmd), UNUSED(const char **env), UNUSED(const char *title)) { return 0; }
void startblit(void)                                                   { }
void endblit(void)                                                     { }
void do_start(void)                                                    { }
void do_stop(void)                                                     { cpu_thread_run = 0; }
void plat_power_off(void)                                              { runctl_request_stop(); pidos_power_off(); }
void *dynld_module(UNUSED(const char *name), UNUSED(dllimp_t *table))  { return NULL; }
void  dynld_close(UNUSED(void *handle))                                { }

/* sound: every source is mixed by pidos_audio() */
static void *snd_init(void)                                            { return (void *) 1; }
static void  snd_close(UNUSED(void *priv))                             { }
static void *snd_source(UNUSED(void *priv), int rate, UNUSED(int size)) { return pidos_audio_open(rate); }
static void  snd_source_close(UNUSED(void *priv), void *src)           { pidos_audio_close(src); }
static void
snd_give(UNUSED(void *priv), void *src, const void *buf, int size, int gain)
{
    pidos_audio(src, buf, size / 2, gain);
}

const sound_backend_t sound_backend_openal = {
    .name          = "PiDOS",
    .internal_name = "openal",
    .give_buffer   = snd_give,
    .init_source   = snd_source,
    .close_source  = snd_source_close,
    .init          = snd_init,
    .close         = snd_close
};
