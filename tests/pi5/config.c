/* gcc -Wall -o config tests/pi5/config.c && ./config     config.txt of an updated card (kernel/bootconfig.h) */
#include <stdio.h>
#include <stdlib.h>
#include "../../kernel/bootconfig.h"
static int bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static char *load(const char *p) { static char b[8192]; FILE *f = fopen(p, "rb"); size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0; if (f) fclose(f); b[n] = 0; return b; }
/* the values that count on a model, comments aside: section by section as the firmware does it */
static void effect(const char *t, const char *model, char *o)
{
    char s[8192]; int on = 1; strcpy(s, t); *o = 0;
    for (char *l = strtok(s, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        if (*l == '#') continue;
        if (*l == '[') { on = !strcmp(l, "[all]") || !strcmp(l, model); continue; }
        if (on) { strcat(o, l); strcat(o, ";"); }
    }
}
int main(void)
{
    static char t[8192], a[8192], b[8192], keep[8192];
    strcpy(t, load("scripts/update-base/config.txt")); CHECK(*t);
    CHECK(config_complete(t, sizeof t) == 1);
    static const char *const m[] = { "[pi3]", "[pi4]", "[pi5]" };
    for (int i = 0; i < 3; i++) { effect(t, m[i], a); effect(load("image/config.txt"), m[i], b); if (strcmp(a, b)) printf("%s\n%s\n", a, b); CHECK(!strcmp(a, b)); }   /* as a new card */
    strcpy(keep, t); CHECK(config_complete(t, sizeof t) == 0 && !strcmp(t, keep));            /* once only */
    strcpy(t, load("image/config.txt")); strcpy(keep, t); CHECK(config_complete(t, sizeof t) == 0 && !strcmp(t, keep));
    /* a PC has written it, with lines of the user's own */
    strcpy(t, "arm_64bit=1\r\nmine=5\r\n[pi4]\r\nkernel=kernel8-rpi4.img\r\n[all]\r\ninclude hdmi.txt\r\nmine2=7"); effect(t, "[pi4]", b);
    CHECK(config_complete(t, sizeof t) == 1); effect(t, "[pi4]", a); CHECK(strstr(a, "mine=5;") && strstr(a, "mine2=7;") && strstr(a, "kernel8-rpi4") && !strstr(a, "2712"));
    effect(t, "[pi5]", a); CHECK(strstr(a, "kernel_2712.img;os_check=0;") && strstr(a, "mine2=7;"));
    strcpy(t, "[pi4]\nkernel=kernel8-rpi4.img"); CHECK(config_complete(t, sizeof t) == 1); effect(t, "[pi4]", a); CHECK(strstr(a, "kernel8-rpi4.img;") && !strstr(a, "2712")); effect(t, "[pi5]", a); CHECK(strstr(a, "2712"));
    strcpy(t, ""); CHECK(config_complete(t, sizeof t) == 1);
    strcpy(t, load("scripts/update-base/config.txt")); CHECK(config_complete(t, strlen(t) + 20) == -1);
    puts(bad ? "FAILED" : "config.txt: all fine"); return !!bad;
}
