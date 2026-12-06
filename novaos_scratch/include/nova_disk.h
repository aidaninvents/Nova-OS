#ifndef NOVA_DISK_H
#define NOVA_DISK_H

#include "nova_types.h"

#define DISK_TYPE_NONE 0
#define DISK_TYPE_IDE  1
#define DISK_TYPE_AHCI 2
#define DISK_TYPE_RAM  3

typedef struct {
    int      id;
    int      type;
    uint64_t sectors;
    uint64_t size_mb;
    char     model[48];
    char     dev_name[16]; /* e.g. /dev/sda */
    /* Internal driver info */
    uint16_t io_base;
    uint16_t ctrl_base;
    uint8_t  slave;
    uint8_t  mult_sectors;
    uint8_t  ahci_port;
    uint64_t ahci_abar;
} NovaDiskDev;

int  disk_init(void);
int  disk_count(void);
const NovaDiskDev *disk_get(int idx);

bool disk_read(int idx, uint64_t lba, uint32_t count, void *buf);
bool disk_write(int idx, uint64_t lba, uint32_t count, const void *buf);
void disk_flush(int idx);

/* 64 MiB RamDisk fallback when running Live CD before install */
void ramdisk_init(void *mem_base, uint64_t size_bytes);
bool ramdisk_active(void);

#endif
