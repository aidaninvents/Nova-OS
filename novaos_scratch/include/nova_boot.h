#ifndef NOVA_BOOT_H
#define NOVA_BOOT_H

#include <stdint.h>

#define NOVA_BOOT_MAGIC 0x4E4F5641424F4F54ULL /* "NOVABOOT" */

#define NOVA_BOOT_SRC_ISO_MB2   0
#define NOVA_BOOT_SRC_BIOS_DISK 1
#define NOVA_BOOT_SRC_UEFI_DISK 2

typedef struct __attribute__((packed)) {
    uint64_t base;
    uint64_t length;
    uint32_t type; /* 1 = usable RAM */
    uint32_t acpi;
} NovaE820Entry;

typedef struct __attribute__((packed)) {
    uint64_t magic;
    uint32_t boot_source;     /* NOVA_BOOT_SRC_* */
    uint32_t boot_drive;      /* BIOS drive if applicable */
    uint64_t fb_addr;
    uint32_t fb_width;
    uint32_t fb_height;
    uint32_t fb_pitch;
    uint8_t  fb_bpp;
    uint8_t  fb_is_bgr;       /* 1 if BGRX (usual VBE/GOP), 0 if RGBX */
    uint16_t reserved0;
    uint64_t ram_bytes;
    uint32_t e820_count;
    uint32_t reserved1;
    NovaE820Entry e820[64];
    uint64_t initrd_addr;
    uint64_t initrd_size;
    char     boot_cmdline[128];
} NovaBootInfo;

#endif
