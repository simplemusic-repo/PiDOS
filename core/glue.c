/* glue.c -- the C library (newlib) of the emulator core, on top of pidos_*().
   Only for the Pi. The core is linked together with its own C library, so it
   does not get in the way of the functions of Circle. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <reent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/lock.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include "pidos.h"

/* memory: the size is kept in front of the block */
void *
malloc(size_t n)
{
    size_t *p = pidos_malloc(n + 16);
    if (!p)
        return NULL;
    *p = n;
    return memset((char *) p + 16, 0, n);       /* as fresh memory of a PC system would be */
}
void free(void *p) { if (p) pidos_mfree((char *) p - 16); }
void *
calloc(size_t a, size_t b)
{
    size_t n;
    if (__builtin_mul_overflow(a, b, &n))
        return NULL;
    return malloc(n);
}
void *
realloc(void *old, size_t n)
{
    if (!old)
        return malloc(n);
    size_t had = *(size_t *) ((char *) old - 16);
    void  *p   = malloc(n);
    if (!p)
        return NULL;
    memcpy(p, old, had < n ? had : n);
    free(old);
    return p;
}
void *_malloc_r(struct _reent *r, size_t n)            { (void) r; return malloc(n); }
void  _free_r(struct _reent *r, void *p)               { (void) r; free(p); }
void *_calloc_r(struct _reent *r, size_t a, size_t b)  { (void) r; return calloc(a, b); }
void *_realloc_r(struct _reent *r, void *p, size_t n)  { (void) r; return realloc(p, n); }
void *_sbrk(ptrdiff_t n)                               { (void) n; return (void *) -1; }

/* locks, also between the processor cores */
struct __lock { void *owner; int depth; };
#define L(n) struct __lock __lock___##n = { 0, 0 };
L(sfp_recursive_mutex) L(atexit_recursive_mutex) L(at_quick_exit_mutex) L(malloc_recursive_mutex)
L(env_recursive_mutex) L(tz_mutex) L(dd_hash_mutex) L(arc4random_mutex)
/* every thread has a table of its own in tpidr_el0 (kernel/threads.cpp) */
static inline void **self(void) { void **p; __asm__("mrs %0, tpidr_el0" : "=r"(p)); return p; }

/* this compiler has no real __thread: it asks here for the address */
struct emutls { size_t size, align; uintptr_t index; void *init; };
void *
__emutls_get_address(struct emutls *v)
{
    static uintptr_t count;
    uintptr_t        i = __atomic_load_n(&v->index, __ATOMIC_ACQUIRE);
    if (!i) {
        uintptr_t none = 0, n = __atomic_add_fetch(&count, 1, __ATOMIC_RELAXED);
        i = __atomic_compare_exchange_n(&v->index, &none, n, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) ? n : none;
    }
    void **t = self();
    if (!t[i]) {
        t[i] = calloc(1, v->size + 16);
        if (v->init) memcpy(t[i], v->init, v->size);
    }
    return t[i];
}

static int
lock(struct __lock *l, int wait)
{
    void *me = self();
    void *none = NULL;
    if (__atomic_load_n(&l->owner, __ATOMIC_RELAXED) == me) { l->depth++; return 1; }
    while (!__atomic_compare_exchange_n(&l->owner, &none, me, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) {
        if (!wait)
            return 0;
        none = NULL;
        pidos_yield();
    }
    l->depth = 1;
    return 1;
}
static void unlock(struct __lock *l) { if (--l->depth == 0) __atomic_store_n(&l->owner, NULL, __ATOMIC_RELEASE); }
void __retarget_lock_init(_LOCK_T *l)                  { *l = calloc(1, sizeof(struct __lock)); }
void __retarget_lock_init_recursive(_LOCK_T *l)        { *l = calloc(1, sizeof(struct __lock)); }
void __retarget_lock_close(_LOCK_T l)                  { free(l); }
void __retarget_lock_close_recursive(_LOCK_T l)        { free(l); }
void __retarget_lock_acquire(_LOCK_T l)                { lock(l, 1); }
void __retarget_lock_acquire_recursive(_LOCK_T l)      { lock(l, 1); }
int  __retarget_lock_try_acquire(_LOCK_T l)            { return lock(l, 0); }
int  __retarget_lock_try_acquire_recursive(_LOCK_T l)  { return lock(l, 0); }
void __retarget_lock_release(_LOCK_T l)                { unlock(l); }
void __retarget_lock_release_recursive(_LOCK_T l)      { unlock(l); }

/* files; 0..2 are the console */
#define FD0 3
static int64_t pos[64];
static char    append[64];

int
_open(const char *path, int flags, int mode)
{
    (void) mode;
    int wr = (flags & O_ACCMODE) != O_RDONLY;
    int fd = pidos_open(path, wr, (flags & O_CREAT) != 0, (flags & O_TRUNC) != 0);
    if (fd < 0) { errno = ENOENT; return -1; }
    pos[fd]    = 0;
    append[fd] = (flags & O_APPEND) != 0;
    return fd + FD0;
}
int _close(int fd) { return fd < FD0 ? 0 : pidos_close(fd - FD0); }
int
_read(int fd, void *buf, size_t n)
{
    if (fd < FD0) return 0;
    fd -= FD0;
    if (pidos_seek(fd, pos[fd]) < 0) { errno = EIO; return -1; }
    long r = pidos_read(fd, buf, n);
    if (r < 0) { errno = EIO; return -1; }
    pos[fd] += r;
    return r;
}
int
_write(int fd, const void *buf, size_t n)
{
    if (fd < FD0) {
        static char line[256];
        static size_t len;
        for (size_t i = 0; i < n; i++) {
            char c = ((const char *) buf)[i];
            if (c != '\n') line[len++] = c;
            if (c == '\n' || len == sizeof line - 1) { line[len] = 0; if (len) pidos_log("%s", line); len = 0; }
        }
        return n;
    }
    fd -= FD0;
    if (append[fd]) pos[fd] = pidos_size(fd);
    if (pidos_seek(fd, pos[fd]) != pos[fd]) { errno = ENOSPC; return -1; }
    long r = pidos_write(fd, buf, n);
    if (r < 0) { errno = EIO; return -1; }
    pos[fd] += r;
    return r;
}
off_t
_lseek(int fd, off_t off, int whence)
{
    if (fd < FD0) { errno = ESPIPE; return -1; }
    fd -= FD0;
    int64_t p = whence == SEEK_SET ? off : whence == SEEK_CUR ? pos[fd] + off : pidos_size(fd) + off;
    if (p < 0) { errno = EINVAL; return -1; }
    return pos[fd] = p;
}
static void
fill(struct stat *st, int64_t size, int dir, uint32_t t)
{
    memset(st, 0, sizeof *st);
    st->st_mode  = dir ? S_IFDIR | 0777 : S_IFREG | 0666;
    st->st_size  = size;
    st->st_mtime = t;
}
int
_fstat(int fd, struct stat *st)
{
    if (fd < FD0) { memset(st, 0, sizeof *st); st->st_mode = S_IFCHR; return 0; }
    fill(st, pidos_size(fd - FD0), 0, 0);
    return 0;
}
int
_stat(const char *path, struct stat *st)
{
    int64_t size; int dir; uint32_t t;
    if (!pidos_stat(path, &size, &dir, &t)) { errno = ENOENT; return -1; }
    fill(st, size, dir, t);
    return 0;
}
int stat(const char *path, struct stat *st)      { return _stat(path, st); }
int lstat(const char *path, struct stat *st)     { return _stat(path, st); }
int _isatty(int fd)                              { return fd < FD0; }
int _unlink(const char *path)                    { return pidos_unlink(path) ? 0 : -1; }
int _link(const char *a, const char *b)          { (void) a; (void) b; return -1; }
int _rename(const char *a, const char *b)        { return pidos_rename(a, b) ? 0 : -1; }
int rename(const char *a, const char *b)         { return _rename(a, b); }
int mkdir(const char *path, mode_t mode)         { (void) mode; return pidos_mkdir(path) ? 0 : -1; }
int rmdir(const char *path)                      { return _unlink(path); }
int ftruncate(int fd, off_t size)                { return fd >= FD0 && pidos_truncate(fd - FD0, size) ? 0 : -1; }
int fsync(int fd)                                { return fd >= FD0 && pidos_sync(fd - FD0) ? 0 : -1; }
int access(const char *path, int mode)           { struct stat st; (void) mode; return _stat(path, &st); }
char *getcwd(char *b, size_t n)                  { snprintf(b, n, "%s", pidos_root()); return b; }
int _kill(int pid, int sig)                      { (void) pid; (void) sig; return -1; }
int _getpid(void)                                { return 1; }
void _exit(int code)                             { pidos_message(1, "PiDOS", "The emulator has stopped."); (void) code; for (;;) pidos_sleep_ms(100); }

struct pidos_dir { void *d; struct dirent e; char path[512]; };
DIR *
opendir(const char *path)
{
    void *d = pidos_opendir(path);
    if (!d) return NULL;
    DIR *dir = calloc(1, sizeof *dir);
    dir->d = d;
    snprintf(dir->path, sizeof dir->path, "%s", path);
    return dir;
}
struct dirent *
readdir(DIR *dir)
{
    int is_dir;
    if (!dir->d || !pidos_readdir(dir->d, dir->e.d_name, sizeof dir->e.d_name, &is_dir)) return NULL;
    dir->e.d_type = is_dir ? DT_DIR : DT_REG;
    return &dir->e;
}
void rewinddir(DIR *dir) { pidos_closedir(dir->d); dir->d = pidos_opendir(dir->path); }
int closedir(DIR *dir) { if (dir->d) pidos_closedir(dir->d); free(dir); return 0; }

int
_gettimeofday(struct timeval *tv, void *tz)
{
    (void) tz;
    uint64_t t = pidos_micros();
    uint32_t now = pidos_unix();                 /* from the internet, if there is WLAN */
    tv->tv_sec  = now ? now : 1798761600 + t / 1000000;      /* else 1 January 2027 */
    tv->tv_usec = t % 1000000;
    return 0;
}

ssize_t pread(int fd, void *b, size_t n, off_t o)         { return _lseek(fd, o, SEEK_SET) < 0 ? -1 : _read(fd, b, n); }
ssize_t pwrite(int fd, const void *b, size_t n, off_t o)  { return _lseek(fd, o, SEEK_SET) < 0 ? -1 : _write(fd, b, n); }
int     usleep(useconds_t us)                             { pidos_sleep_ms((us + 999) / 1000); return 0; }
int     _getentropy(void *b, size_t n)                    { uint64_t t = pidos_micros(); for (size_t i = 0; i < n; i++) ((char *) b)[i] = t >> (i & 7) * 8; return 0; }
void    _fini(void)                                       { }
void   *__dso_handle;
