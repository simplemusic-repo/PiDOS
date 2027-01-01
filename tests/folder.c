/* folder.c -- checks core/folder.c: folder <folder> export IMG | import OLD NEW ...
   "import" writes the sectors that differ, as the PC would, and brings the folder up to date. */
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#include "../core/pidos_folder.h"
uint64_t pidos_micros(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000ull + t.tv_nsec / 1000; }
void pidos_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
void pidos_message(int f, const char *a, const char *b) { printf("[message] %s: %s\n", a, b); }
void pidos_yield(void) { usleep(10); }
size_t mem_left = (size_t) 1 << 30;     /* MEMLEFT: what the pieces may take */
size_t pidos_mem_left(size_t n) { extern char *getenv(const char *); const char *m = getenv("MEMLEFT"); static size_t calls; return m ? strtoull(m, 0, 0) > ++calls * 4200000 ? (size_t) 1 << 30 : 0 : mem_left; }
void pidos_utime(const char *p, uint32_t s) { struct tm m = { .tm_year = (s >> 25) + 80, .tm_mon = (s >> 21 & 15) - 1, .tm_mday = s >> 16 & 31, .tm_hour = s >> 11 & 31, .tm_min = s >> 5 & 63, .tm_sec = (s & 31) * 2 }; struct utimbuf u; u.actime = u.modtime = timegm(&m); utime(p, &u); }
void plat_delay_ms(uint32_t ms) { usleep(ms * 1000); }
void *thread_create_mutex(void) { pthread_mutex_t *m = malloc(sizeof *m); pthread_mutex_init(m, 0); return m; }
void  thread_close_mutex(void *m) { free(m); }
int   thread_wait_mutex(void *m) { return pthread_mutex_lock(m); }
int   thread_release_mutex(void *m) { return pthread_mutex_unlock(m); }
void *thread_create_named(void (*f)(void *), void *p, const char *n) { return (void *) 1; }       /* no worker: we say when */
int main(int argc, char **argv)
{
    uint32_t c, h, s;
    static uint8_t a[64 * 512], b[64 * 512];
    void *d = folder_open(argv[1], &c, &h, &s);
    if (!d) return 1;
    uint64_t size = (uint64_t) c * h * s * 512;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "export")) {
            FILE *f = fopen(argv[++i], "wb");
            for (uint64_t o = 0; o < size; o += sizeof a) {
                uint64_t n = size - o < sizeof a ? size - o : sizeof a;
                if (folder_read(d, o, a, n)) { printf("read error at %llu\n", (unsigned long long) o); return 2; }
                int z = 1; for (uint64_t k = 0; k < n; k++) if (a[k]) { z = 0; break; }
                if (!z) { fseeko(f, o, SEEK_SET); fwrite(a, 1, n, f); }
            }
            fflush(f); if (ftruncate(fileno(f), size)) return 3; fclose(f);
        } else if (!strcmp(argv[i], "run")) { if (system(argv[++i])) printf("command failed: %s\n", argv[i]); }
        else if (!strcmp(argv[i], "import")) {
            FILE *f = fopen(argv[i + 1], "rb"), *g = fopen(argv[i + 2], "rb"); i += 2;
            for (uint64_t o = 0; o < size; o += 512) {
                if (o % sizeof a == 0) { if (!fread(a, 1, sizeof a, f) || !fread(b, 1, sizeof b, g)) break; }
                if (memcmp(a + o % sizeof a, b + o % sizeof a, 512) && folder_write(d, o, b + o % sizeof a, 512)) printf("write error\n");
            }
            fclose(f); fclose(g);
            folder_sync(d);
        }
    }
    folder_close(d);
    return 0;
}
