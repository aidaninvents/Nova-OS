#ifndef NOVA_ISO_H
#define NOVA_ISO_H

#include "nova_types.h"
#include "nova_media.h"

/* Stream/read any .ISO image file (FAT32 path or RAM buffer) */
bool iso_mount_open(const char *fat_path, const uint8_t *opt_buf, size_t opt_len, char *vol_out, size_t vsz);
void iso_mount_close(void);
bool iso_is_mounted(void);
const char *iso_mount_source_name(void);
int  iso_mount_list_dir(const char *path, NovaMediaFile *out, int max_n);
bool iso_mount_read_file(const char *path, uint8_t **data_out, size_t *size_out);

#endif
