#ifndef NOVA_FAT32_H
#define NOVA_FAT32_H

#include "nova_types.h"

typedef struct {
    char     name[128];
    bool     is_dir;
    uint32_t size;
    uint32_t first_cluster;
} VfsEntry;

typedef struct {
    int      slot;           /* 0..3 MBR slot */
    uint8_t  part_type;      /* 0xEF / 0x0C / 0x0B / 0x00 */
    bool     bootable;       /* boot_ind == 0x80 */
    uint64_t lba_start;
    uint64_t sectors;
    uint64_t size_mb;
    bool     has_fat32;
    bool     has_novaos;
    char     label[16];
    char     novaos_ver[32];
} NovaPartInfo;

/* Scan MBR partitions & detect existing FAT32 / NovaOS installs */
int  fat32_scan_partitions(int disk_idx, NovaPartInfo *out, int max_n);
bool fat32_create_split_partitions(int disk_idx, int num_parts);
bool fat32_format_partition(int disk_idx, int slot, uint64_t part_lba, uint64_t part_secs, bool set_active, const char *vol_label);

/* Format a disk (MBR partition 1 @ LBA 2048, type 0xEF FAT32 LBA) */
bool fat32_format_disk(int disk_idx, uint64_t reserve_lba, const char *vol_label);
/* Mount FAT32 partition on disk_idx (-1 = ramdisk). If part_lba > 0 mounts exact LBA. */
bool fat32_mount_part(int disk_idx, uint64_t part_lba);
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
bool vfs_read_range(const char *path, uint64_t offset, size_t len, void *out, size_t *out_read);
bool vfs_write_file(const char *path, const void *data, size_t size);
bool vfs_delete(const char *path);
void vfs_stat(uint64_t *total_bytes, uint64_t *free_bytes, char *vol_out, size_t vsz);

typedef struct {
    bool     active;
    uint32_t parent_clus;
    char     leaf[128];
    char     base_path[220];
    uint32_t first_clus;
    uint32_t last_clus;
    uint64_t total_size;
    uint64_t part_bytes;
    uint32_t part_idx;
    uint8_t *clus_buf;
    uint32_t clus_used;
    uint32_t clus_bytes;
} FatWriteStream;

bool vfs_stream_open(FatWriteStream *st, const char *path);
bool vfs_stream_write(FatWriteStream *st, const void *data, size_t len);
bool vfs_stream_close(FatWriteStream *st, bool commit);

#endif
