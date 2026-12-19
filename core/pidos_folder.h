/* pidos_folder.h -- a folder of the card as a hard disk of the PC */
#ifndef PIDOS_FOLDER_H
#define PIDOS_FOLDER_H
#include <stdint.h>
int   folder_is(const char *path);
/* the disk with a FAT16 partition made from the folder, NULL: not possible */
void *folder_open(const char *path, uint32_t *cyl, uint32_t *heads, uint32_t *spt);
int   folder_read(void *disk, uint64_t off, void *buf, uint64_t len);       /* 0: fine */
int   folder_write(void *disk, uint64_t off, const void *buf, uint64_t len);
void  folder_sync(void *disk);          /* everything DOS has changed goes into the folder now */
void  folder_close(void *disk);
#endif
