/* zlib.h -- compressed CD images are not supported yet */
#ifndef PIDOS_ZLIB_H
#define PIDOS_ZLIB_H
typedef struct { unsigned char *next_in, *next_out; unsigned avail_in, avail_out; void *zalloc, *zfree, *opaque; unsigned long total_out; } z_stream;
typedef unsigned char Bytef; typedef unsigned uInt; typedef unsigned long uLong;
#define Z_NULL 0
#define Z_OK 0
#define Z_NO_FLUSH 0
#define inflateInit(s) (-2)
#define inflate(s, f)  (-2)
#define inflateEnd(s)  (-2)
#endif
