/* png.h -- 86Box writes no screenshots here */
#ifndef PIDOS_PNG_H
#define PIDOS_PNG_H
#include <stdio.h>
typedef void *png_structp, *png_infop;
typedef unsigned char png_byte, *png_bytep;
#define PNG_LIBPNG_VER_STRING ""
#define png_create_write_struct(a, b, c, d) NULL
#define png_create_info_struct(p)           NULL
#define png_destroy_write_struct(p, i)      ((void) 0)
#define png_init_io(p, f)                   ((void) 0)
#define png_set_IHDR(...)                   ((void) 0)
#define png_get_rowbytes(p, i)              0
#define png_write_info(p, i)                ((void) 0)
#define png_write_image(p, b)               ((void) 0)
#define png_write_end(p, i)                 ((void) 0)
#endif
