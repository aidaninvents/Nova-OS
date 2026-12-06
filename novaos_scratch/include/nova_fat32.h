#ifndef NOVA_FAT32_H
#define NOVA_FAT32_H

#include "nova_types.h"

typedef struct {
    char     name[128];
    bool     is_dir;
    uint32_t size;
    uint32_t first_cluster;
} VfsEntry;

/* Format a disk (MBR partition 1 @ LBA 2048, type 0x0C FAT32 LBA) */
bool fat32_format_disk(int disk_idx, uint64_t reserve_lba, const char *vol_label);
/* Mount FAT32 partition on disk_idx (-1 = ramdisk). If disk_idx >= 0 scans MBR/LBA0. */
bool fat32_mount(int disk_idx);
bool fat32_is_mounted(void);
int  fat32_mounted_disk(void);
uint64_t fat32_part_lba(void);

/* Write reserved sectors 0..(reserve_lba-1) on disk_idx (MBR + Stage2 bootloader) */
bool fat32_write_raw_boot(int disk_idx, const void *mbr_512, const void *stage2, uint32_t stage2_bytes);

/* High-level Virtual FS API (maps C:\... and /... onto mounted FAT32 volume) */
bool vfs_exists(const char *path);
bool vfs_is_dir(const char *path);
bool vfs_mkdir(const char *path);
bool vfs_mkdir_p(const char *path);
int  vfs_list_dir(const char *path, VfsEntry *out, int max_entries);
bool vfs_read_file(const char *path, uint8_t **data_out, size_t *size_out);
bool vfs_write_file(const char *path, const void *data, size_t size);
bool vfs_delete(const char *path);
void vfs_stat(uint64_t *total_bytes, uint64_t *free_bytes, char *vol_out, size_t vsz);

#endif
