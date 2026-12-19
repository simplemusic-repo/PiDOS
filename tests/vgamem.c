/* vgamem.c -- for host.c: the memory of the VGA */
#include <stdint.h>
#include <wchar.h>
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/mem.h>
#include <86box/timer.h>
#include <86box/video.h>
#include <86box/vid_svga.h>
const uint8_t *video_text_memory(void) { svga_t *s = svga_get_pri(); return s ? s->vram : 0; }
