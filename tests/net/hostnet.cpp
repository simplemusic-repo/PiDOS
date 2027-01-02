/* hostnet CARD.img (while a file "busy" exists, hdd/busy.img and the folder hdd/Disk are disks of the PC) -- the network part of PiDOS on Linux, on the interface tap0, with the
   FatFs of the kernel on a card image (one FAT32 or exFAT partition, no partition table). See run.sh. */
#include "stubs.h"
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <fatfs/ff.h>
#include <fatfs/diskio.h>
#include "../../core/menu.h"
#include "../../kernel/net/wlan.h"
pidos_options options;
PARTITION VolToPart[FF_VOLUMES] = { { 0, 0 } };
static int card, tap;
static void (*rx)(const uint8_t *, uint32_t);
extern "C" {
void kprintf(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); }
int pidos_folder_mounts = 1;
int pidos_in_use(const char *p) { struct stat s; static int was; int is = !stat("busy", &s); if (is && !was) pidos_folder_mounts++; was = is; if (!is) return 0; return !strcmp(p, "hdd/busy.img") ? 1 : !strncmp(p, "hdd/Disk/", 9) ? 2 : 0; }
int bt_load(const char *, void *, int) { return -1; }
int bt_save(const char *n, const void *p, int l) { printf("save %s: %.*s\n", n, l, (const char *) p); return 0; }
uint32_t bm_wlan_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
const uint8_t *bm_wlan_mac(void) { static uint8_t m[6] = { 2, 0, 0, 0, 0, 9 }; return m; }
int bm_wlan_state(void) { return BM_WLAN_CONNECTED; }
int bm_wlan_tx(const uint8_t *e, uint32_t n) { return write(tap, e, n) == (ssize_t) n ? 0 : -1; }
void bm_wlan_set_rx(void (*cb)(const uint8_t *, uint32_t)) { rx = cb; }
void bm_wlan_request_on(int) {} void bm_wlan_request_join(const char *, const char *, int) {} void bm_wlan_request_join_saved(const char *, const char *, int) {}
void bm_wlan_service(void) { uint8_t b[2000]; for (int i = 0; i < 16; i++) { ssize_t n = read(tap, b, sizeof b); if (n <= 0) { usleep(300); break; } if (rx) rx(b, n); } }
DSTATUS disk_initialize(BYTE) { return 0; } DSTATUS disk_status(BYTE) { return 0; }
DRESULT disk_read(BYTE, BYTE *b, LBA_t s, UINT n) { return pread(card, b, n * 512, s * 512ll) == n * 512 ? RES_OK : RES_ERROR; }
DRESULT disk_write(BYTE, const BYTE *b, LBA_t s, UINT n) { return pwrite(card, b, n * 512, s * 512ll) == n * 512 ? RES_OK : RES_ERROR; }
DRESULT disk_ioctl(BYTE, BYTE c, void *p) { struct stat s; fstat(card, &s); if (c == GET_SECTOR_COUNT) *(LBA_t *) p = s.st_size / 512; if (c == GET_BLOCK_SIZE) *(DWORD *) p = 1; return RES_OK; }
void *ff_memalloc(UINT n) { return malloc(n); } void ff_memfree(void *p) { free(p); }
DWORD get_fattime(void) { return (2026u - 1980) << 25 | 12 << 21 | 19 << 16 | 20 << 11; }
int ff_mutex_create(int) { return 1; } void ff_mutex_delete(int) {} int ff_mutex_take(int) { return 1; } void ff_mutex_give(int) {}
void net_files_idle(void);
}
static int locked;
void FilesLock(void) { if (locked++) { printf("LOCKED TWICE\n"); abort(); } }
void FilesUnlock(void) { locked--; }
int main(int c, char **v)
{
    card = open(v[1], O_RDWR);
    tap = open("/dev/net/tun", O_RDWR | O_NONBLOCK);
    struct ifreq r; memset(&r, 0, sizeof r); r.ifr_flags = IFF_TAP | IFF_NO_PI; strcpy(r.ifr_name, "tap0");
    if (card < 0 || tap < 0 || ioctl(tap, TUNSETIFF, &r)) { perror("hostnet"); return 1; }
    static FATFS fs; FRESULT m = f_mount(&fs, "SD:", 1); printf("mount %d, type %d\n", m, fs.fs_type);
    for (const char *d : { "SD:/fdd", "SD:/hdd", "SD:/cd", "SD:/roms", "SD:/scr", "SD:/soundfonts", "SD:/sys" }) f_mkdir(d);
    bm_net_link(1);
    for (uint32_t last = 0;;) { bm_net_service(); if (bm_wlan_ms() - last > 2000) { last = bm_wlan_ms(); net_files_idle(); } }
}
// the PC's own network card (kernel/net/pcnet.c) has its test in tests/host_net.c
extern "C" { int pcnet_from_wlan(const void *, unsigned) { return 0; } void pcnet_poll(void) {} }
