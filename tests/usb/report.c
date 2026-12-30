/* from Pi4000: keyboards without the boot protocol (Arduino).
 * SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "circle/usb/usbkeyboardreport.h"
static int bad;
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)
int main(void)
{
    struct bm_kbd k; uint8_t o[8];
    /* the Arduino library Keyboard */
    static const uint8_t ard[] = { 5,1,9,6,0xa1,1,0x85,2,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,3,
        0x95,6,0x75,8,0x15,0,0x25,0x73,5,7,0x19,0,0x29,0x73,0x81,0,0xc0 };
    CHECK(bm_kbd_parse(&k, ard, sizeof ard) && k.id == 2 && k.need == 9);
    static const uint8_t r[] = { 2, 0x81, 0, 4, 0x44, 0, 0, 0, 0x29 }, w[] = { 0x81, 0, 4, 0x44, 0x29, 0, 0, 0 };
    CHECK(bm_kbd_read(&k, r, 9, o) && !memcmp(o, w, 8));
    CHECK(!bm_kbd_read(&k, r, 8, o)); CHECK(!bm_kbd_read(&k, r + 1, 9 - 1, o));
    /* the boot keyboard's own descriptor: the same report comes out */
    static const uint8_t boot[] = { 5,1,9,6,0xa1,1,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,
        0x95,5,0x75,1,5,8,0x19,1,0x29,5,0x91,2,0x95,1,0x75,3,0x91,1,0x95,6,0x75,8,0x15,0,0x25,0x65,5,7,0x19,0,0x29,0x65,0x81,0,0xc0 };
    static const uint8_t b[] = { 2, 0, 4, 5, 6, 7, 8, 9 };
    CHECK(bm_kbd_parse(&k, boot, sizeof boot) && !k.id && k.need == 8 && bm_kbd_read(&k, b, 8, o) && !memcmp(o, b, 8));
    /* a bit for every key (N-key rollover): more than six held, six arrive */
    static const uint8_t nkro[] = { 5,1,9,6,0xa1,1,0x85,1,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x19,0,0x29,0x77,0x95,120,0x81,2,0xc0 };
    static const uint8_t n[17] = { 1, 1, 0xf0, 0x0f }, nw[] = { 1, 0, 4, 5, 6, 7, 8, 9 };
    CHECK(bm_kbd_parse(&k, nkro, sizeof nkro) && k.need == 17 && bm_kbd_read(&k, n, 17, o) && !memcmp(o, nw, 8));
    /* #82: 8BitDo's receiver: promises the boot protocol and sends its own. "1 2 3 4 5", "7 8 9 0" as the user's log has them */
    {
        static const uint8_t bd[] = { 5,1,9,6,0xa1,1,0x85,1,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,3,
            0x95,6,0x75,8,0x15,0,0x26,0xff,0,5,7,0x19,0,0x2a,0xff,0,0x81,0,0xc0,
            5,1,9,6,0xa1,1,0x85,12,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x19,0,0x29,0x77,0x95,120,0x81,2,0xc0 };
        static const struct { uint8_t at, bit, usage; } key[] = { {5,0x40,0x1e}, {5,0x80,0x1f}, {6,1,0x20}, {6,2,0x21}, {6,4,0x22}, {6,0x10,0x24}, {6,0x20,0x25}, {6,0x40,0x26}, {6,0x80,0x27}, {2,0x10,4} };
        for (int with = 0; with < 2; with++) {
            struct bm_kbd_wide w; bm_kbd_wide_init(&w, with ? bd : 0, with ? sizeof bd : 0, 0x2dc8);
            CHECK(with ? w.k[0].ok && w.k[0].id == 1 && w.k[1].ok && w.k[1].id == 12 && !w.bitdo : !w.k[0].ok && w.bitdo);
            for (unsigned i = 0; i < sizeof key / sizeof *key; i++) {
                uint8_t x[17] = { 12, 2 }; x[key[i].at] = key[i].bit;
                CHECK(bm_kbd_wide_read(&w, x, 17, o) && o[0] == 2 && !o[1] && o[2] == key[i].usage && !o[3]);
            }
            static const uint8_t six[9] = { 1, 1, 0, 6, 0, 0, 0, 0, 0 }, plain[8] = { 12, 0, 4 };
            CHECK(bm_kbd_wide_read(&w, six, 9, o) == with); CHECK(!with || (o[0] == 1 && o[2] == 6));
            CHECK(!bm_kbd_wide_read(&w, plain, 8, o));                       /* a real boot report: Alt, Windows and A */
        }
        /* another maker's: only by its descriptor. And one that pads its boot reports stays a boot keyboard */
        struct bm_kbd_wide w; uint8_t x[17] = { 12, 0, 0x10 }, z[16] = { 0, 0, 4 }, c[16] = { 1, 0, 6 };
        bm_kbd_wide_init(&w, 0, 0, 0x046d); CHECK(!bm_kbd_wide_read(&w, x, 17, o));
        bm_kbd_wide_init(&w, bd, sizeof bd, 0x046d); CHECK(bm_kbd_wide_read(&w, x, 17, o) && o[2] == 4);
        CHECK(!bm_kbd_wide_read(&w, z, 16, o)); CHECK(!bm_kbd_wide_read(&w, c, 16, o));
        bm_kbd_wide_init(&w, boot, sizeof boot, 0x046d); CHECK(!bm_kbd_wide_read(&w, x, 17, o));
    }
    /* no keyboards: media keys, a mouse, a keypad alone */
    static const uint8_t media[] = { 5,12,9,1,0xa1,1,0x85,3,0x15,0,0x26,0xff,3,0x19,0,0x2a,0xff,3,0x75,16,0x95,1,0x81,0,0xc0 };
    static const uint8_t pad[] = { 5,1,9,6,0xa1,1,5,7,0x19,0x53,0x29,0x63,0x15,0,0x25,1,0x75,1,0x95,16,0x81,2,0xc0 };
    CHECK(!bm_kbd_parse(&k, media, sizeof media)); CHECK(!bm_kbd_parse(&k, pad, sizeof pad)); CHECK(!bm_kbd_parse(&k, 0, 0));
    /* rubbish, cut off or changed: never outside the buffers */
    srand(1);
    for (int i = 0; i < 400000; i++) {
        const uint8_t *s[] = { ard, boot, nkro, media }; unsigned l[] = { sizeof ard, sizeof boot, sizeof nkro, sizeof media };
        int q = rand() & 3; unsigned len = l[q] - (rand() & 3 ? 0 : rand() % l[q]);
        uint8_t *d = malloc(len + 1); memcpy(d, s[q], len);
        for (int j = rand() % 4; j > 0 && len; j--) d[rand() % len] = (uint8_t)rand();
        if (bm_kbd_parse(&k, d, len)) {
            unsigned z = rand() % 64 + 1; uint8_t *x = malloc(z);
            for (unsigned j = 0; j < z; j++) x[j] = (uint8_t)rand();
            if (k.id && rand() & 1) x[0] = k.id;
            bm_kbd_read(&k, x, z, o);
            struct bm_kbd_wide w; bm_kbd_wide_init(&w, d, len, rand() & 1 ? 0x2dc8 : 1); if (rand() & 1) x[0] = 12;
            bm_kbd_wide_read(&w, x, z, o); free(x);
        }
        free(d);
    }
    printf("%s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
