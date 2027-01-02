/* midiout.c -- where the PC's MIDI goes: to a SoundFont, played here with
   TinySoundFont, or to a USB-MIDI cable with a real synthesizer on it. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <math.h>
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/midi.h>
#include <86box/plat.h>
#include <86box/thread.h>
#include <86box/plat_unused.h>
#include "pidos.h"
#include "menu.h"

#define TSF_IMPLEMENTATION
#define TSF_STATIC
#define TSF_NO_STDIO
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "tsf.h"
#pragma GCC diagnostic pop

#define RATE    48000
#define BLOCK   240                             /* frames played at once, 5 ms */
#define VOICES  (pidos_pi_speed < 60 ? 48 : 96)
extern int    pidos_pi_speed;
extern double cpuclock;
extern uint64_t tsc;

/* ---------------- the font ---------------- */

static tsf *font;                               /* stays when the PC starts again */
static char font_name[sizeof options.sf2 + 1] = "\1";
static int  font_state;                         /* 0: none, 1: is being read, 2: there, -1: bad file, -2: no memory */
int         pidos_font_state(void) { return font_state; }

static FILE *font_file;
static int in_read(void *p, void *to, unsigned n) { (void) p; pidos_rest(); return (int) fread(to, 1, n, font_file); }
static int in_skip(void *p, unsigned n) { (void) p; return fseek(font_file, n, SEEK_CUR) == 0; }

static void
font_load(void)
{
    char              path[700];
    struct stat       st;
    struct tsf_stream s = { NULL, in_read, in_skip };

    if (!strcmp(font_name, options.sf2)) return;
    if (font) tsf_close(font);
    font       = NULL;
    font_state = 1;
    strcpy(font_name, options.sf2);
    for (int own = font_name[0] != 0; own >= 0; own--) {    /* a font that is gone: the one that comes with PiDOS */
        if (own) snprintf(path, sizeof path, "%s/soundfonts/%s", pidos_root(), font_name);
        else snprintf(path, sizeof path, "%s/roms/pidos/gm.sf2", pidos_root());
        if (stat(path, &st) != 0) { font_state = -1; continue; }
        if (pidos_mem_left((size_t) st.st_size * 2) < (size_t) st.st_size * 3 + (16u << 20)) { font_state = -2; continue; }
        if (!(font_file = fopen(path, "rb"))) { font_state = -1; continue; }
        setvbuf(font_file, NULL, _IOFBF, 65536);
        font = tsf_load(&s);
        fclose(font_file);
        if (font) {
            tsf_set_output(font, TSF_STEREO_INTERLEAVED, RATE, 0.0f);
            tsf_set_max_voices(font, VOICES);
            font_state = 2;
            pidos_log("midi: %s, %d instruments", path, tsf_get_presetcount(font));
            return;
        }
        font_state = -1;
        pidos_log("midi: %s is no SoundFont", path);
    }
}

/* ---------------- the player ---------------- */

/* what the PC sends, each with its time in samples: written by the PC's thread, read by the player's */
#define EVENTS 4096
static struct { uint32_t at; uint8_t m[4]; } ev[EVENTS];
static volatile uint32_t ev_in, ev_out, now;    /* now: samples the PC has run */
static uint64_t          began;                 /* tsc then */
static volatile int      playing;
static thread_t         *player;
static event_t          *wake;
static void             *out;                   /* opened by the PC's thread, like all the others */
enum { GM_RESET = 0xFF };

static void
all_reset(void)
{
    tsf_reset(font);
    tsf_set_max_voices(font, VOICES);
    for (int c = 0; c < 16; c++) {
        tsf_channel_set_presetnumber(font, c, 0, c == 9);
        tsf_channel_midi_control(font, c, 7, 100);
        tsf_channel_midi_control(font, c, 11, 127);
        tsf_channel_midi_control(font, c, 10, 64);
    }
}

static void
event(const uint8_t *m)
{
    int c = m[0] & 15;
    if (m[0] == GM_RESET) { all_reset(); return; }
    switch (m[0] >> 4) {
        case 0x8: tsf_channel_note_off(font, c, m[1]); break;
        case 0x9:
            if (m[2]) tsf_channel_note_on(font, c, m[1], m[2] / 127.0f);
            else tsf_channel_note_off(font, c, m[1]);
            break;
        case 0xB: tsf_channel_midi_control(font, c, m[1], m[2]); break;
        case 0xC: tsf_channel_set_presetnumber(font, c, m[1], c == 9); break;
        case 0xE: tsf_channel_set_pitchwheel(font, c, m[1] | m[2] << 7); break;
    }
}

static void
play(UNUSED(void *priv))
{
    static float   f[2 * BLOCK];
    static int16_t s[2 * BLOCK];
    uint32_t       done = now - 2 * BLOCK;         /* so far behind the PC: an event is never late, and all come evenly */

    font_load();
    if (font) all_reset();
    while (playing) {
        thread_wait_event(wake, 100);
        thread_reset_event(wake);
        if (now - done > RATE / 4) done = now - 3 * BLOCK;         /* the font took its time */
        while (playing && now - done >= 2 * BLOCK) {
            uint32_t at = done, end = done + BLOCK;
            memset(f, 0, sizeof f);
            while (at != end) {
                uint32_t to = end;
                while (ev_out != ev_in) {
                    uint32_t e = ev_out % EVENTS, when = ev[e].at;
                    __sync_synchronize();
                    if ((int32_t) (when - at) > 0) { if ((int32_t) (when - end) < 0) to = when; break; }
                    if (font) event(ev[e].m);
                    __sync_synchronize();
                    ev_out++;
                }
                if (font) tsf_render_float(font, f + 2 * (at - done), (int) (to - at), 0);
                at = to;
            }
            for (int i = 0; i < 2 * BLOCK; i++) {
                float v = f[i] * 327.67f * (float) (options.midivol * options.midivol);
                s[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t) v;
            }
            pidos_audio(out, s, BLOCK, 100);
            done = end;
            pidos_rest();
        }
    }
}

static void
put(const uint8_t *m, int n)
{
    uint32_t i = ev_in;
    if (i - ev_out >= EVENTS) return;
    uint32_t dt = (uint32_t) ((double) (tsc - began) / cpuclock * RATE);     /* since the last sf2_poll() */
    ev[i % EVENTS].at = now + (dt < 2 * BLOCK ? dt : 2 * BLOCK - 1);
    for (int k = 0; k < 4; k++) ev[i % EVENTS].m[k] = k < n ? m[k] : 0;
    __sync_synchronize();
    ev_in = i + 1;
}

static void sf2_msg(uint8_t *m) { put(m, 3); }
static void
sf2_sysex(uint8_t *s, unsigned n)
{
    static const uint8_t gs[] = { 0xF0, 0x41, 0, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41 }, gm = GM_RESET;
    if (n >= 6 && s[0] == 0xF0 && s[1] == 0x7E && s[3] == 0x09 && (s[4] == 1 || s[4] == 3)) put(&gm, 1);
    else if (n >= sizeof gs && s[0] == 0xF0 && s[1] == 0x41 && !memcmp(s + 3, gs + 3, 7)) put(&gm, 1);
}
static void
sf2_poll(void)                                  /* every 10 ms of the PC */
{
    began = tsc;
    __sync_synchronize();
    now += 2 * BLOCK;
    if (wake) thread_set_event(wake);
}
static void sf2_reset(void) { uint8_t m = GM_RESET; put(&m, 1); }

static void *
sf2_init(UNUSED(const device_t *info))
{
    midi_device_t *d = calloc(1, sizeof *d);
    d->play_msg   = sf2_msg;
    d->play_sysex = sf2_sysex;
    d->poll       = sf2_poll;
    d->reset      = sf2_reset;
    ev_in = ev_out = 0;
    playing = 1;
    out     = pidos_audio_open(RATE);
    wake    = thread_create_event();
    player  = thread_create(play, NULL);
    midi_out_init(d);
    return d;
}

static void
sf2_close(void *priv)
{
    playing = 0;
    thread_set_event(wake);
    thread_wait(player);
    thread_destroy_event(wake);
    wake = NULL;
    pidos_audio_close(out);
    midi_out_close();
    (void) priv;                                /* midi_out_close() has freed it or keeps it, as with the devices of 86Box */
}

/* ---------------- the cable ---------------- */

static void
usb_msg(uint8_t *m)
{
    int n = (m[0] & 0xF0) == 0xC0 || (m[0] & 0xF0) == 0xD0 ? 2 : m[0] < 0xF0 ? 3 : m[0] == 0xF2 ? 3 : m[0] == 0xF1 || m[0] == 0xF3 ? 2 : 1;
    pidos_midi(m, n);
}
static void usb_sysex(uint8_t *s, unsigned n) { pidos_midi(s, n); }
static void
usb_reset(void)                                 /* nothing may sound on for ever */
{
    for (int c = 0; c < 16; c++) {
        uint8_t m[3] = { 0xB0 | c, 123, 0 }, p[3] = { 0xB0 | c, 64, 0 };
        pidos_midi(p, 3);
        pidos_midi(m, 3);
    }
}
static void *
usb_init(UNUSED(const device_t *info))
{
    midi_device_t *d = calloc(1, sizeof *d);
    d->play_msg   = usb_msg;
    d->play_sysex = usb_sysex;
    d->reset      = usb_reset;
    d->pace_sysex = 1;
    midi_out_init(d);
    return d;
}
static void usb_close(UNUSED(void *priv)) { usb_reset(); midi_out_close(); }

const device_t pidos_sf2_device = {
    .name = "SoundFont", .internal_name = "pidos_sf2", .init = sf2_init, .close = sf2_close
};
const device_t pidos_usbmidi_device = {
    .name = "USB-MIDI", .internal_name = "pidos_usbmidi", .init = usb_init, .close = usb_close
};
