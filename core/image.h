/* image.h -- new disk images, ready for DOS */
#ifndef IMAGE_H
#define IMAGE_H
#define IMAGE_SIZES    8
#define IMAGE_FLOPPIES 4
extern const int image_mb[IMAGE_SIZES], image_kb[IMAGE_FLOPPIES];
int image_make(const char *path, int is_floppy, int size);     /* MB, floppies KB; 0: failed */
#endif
