#include "nova_fat32.h"
#include "nova_disk.h"
#include "nova_arch.h"

/* Standard FAT32 packed structures */
typedef struct __attribute__((packed)) {
    uint8_t  boot_ind;
    uint8_t  chs_start[3];
    uint8_t  part_type;
    uint8_t  chs_end[3];
    uint32_t lba_start;
    uint32_t sectors;
} MbrPart;

typedef struct __attribute__((packed)) {
    uint8_t  jmp[3];
    uint8_t  oem[8];
    uint16_t bytes_per_sec;
    uint8_t  sec_per_clus;
    uint16_t rsvd_sec_cnt;
    uint8_t  num_fats;
    uint16_t root_ent_cnt;
    uint16_t tot_sec16;
    uint8_t  media;
    uint16_t fat_sz16;
    uint16_t sec_per_trk;
    uint16_t num_heads;
    uint32_t hidd_sec;
    uint32_t tot_sec32;
    uint32_t fat_sz32;
    uint16_t ext_flags;
    uint16_t fs_ver;
    uint32_t root_clus;
    uint16_t fs_info;
    uint16_t bk_boot_sec;
    uint8_t  rsv[12];
    uint8_t  drv_num;
    uint8_t  rsv1;
    uint8_t  boot_sig;
    uint32_t vol_id;
    char     vol_lab[11];
    char     fil_sys_type[8];
} Fat32Bpb;

typedef struct __attribute__((packed)) {
    char     name[11];
    uint8_t  attr;
    uint8_t  nt_res;
    uint8_t  crt_time_tenth;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t fst_clus_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t fst_clus_lo;
    uint32_t file_size;
} FatDirEnt;

typedef struct __attribute__((packed)) {
    uint8_t  ord;
    uint16_t name1[5];
    uint8_t  attr;
    uint8_t  type;
    uint8_t  chksum;
    uint16_t name2[6];
    uint16_t fst_clus_lo;
    uint16_t name3[2];
} FatLfnEnt;

#define FAT_ATTR_RO   0x01
#define FAT_ATTR_HID  0x02
#define FAT_ATTR_SYS  0x04
#define FAT_ATTR_VOL  0x08
#define FAT_ATTR_DIR  0x10
#define FAT_ATTR_ARC  0x20
#define FAT_ATTR_LFN  0x0F
#define FAT_EOC       0x0FFFFFF8U

typedef struct {
    bool     mounted;
    int      disk_idx;
    uint64_t part_lba;
    uint32_t sec_per_clus;
    uint32_t rsvd_secs;
    uint32_t num_fats;
    uint32_t fat_sz;
    uint32_t root_clus;
    uint32_t tot_secs;
    uint32_t data_start_sec;
    uint32_t total_clusters;
    uint32_t clus_bytes;
    uint32_t next_free_hint;
    char     vol_label[16];
} FatFs;

static FatFs g_fs = {0};

static inline uint32_t clus_to_lba(uint32_t clus) {
    return (uint32_t)g_fs.part_lba + g_fs.data_start_sec + (clus - 2U) * g_fs.sec_per_clus;
}

static bool read_clus(uint32_t clus, void *buf) {
    if (clus < 2 || clus >= g_fs.total_clusters + 2) return false;
    return disk_read(g_fs.disk_idx, clus_to_lba(clus), g_fs.sec_per_clus, buf);
}

static bool write_clus(uint32_t clus, const void *buf) {
    if (clus < 2 || clus >= g_fs.total_clusters + 2) return false;
    return disk_write(g_fs.disk_idx, clus_to_lba(clus), g_fs.sec_per_clus, buf);
}

static uint32_t fat_get(uint32_t clus) {
    if (clus < 2 || clus >= g_fs.total_clusters + 2) return 0x0FFFFFFFU;
    uint32_t off = clus * 4U;
    uint32_t sec = (uint32_t)g_fs.part_lba + g_fs.rsvd_secs + (off / 512U);
    uint32_t ent_off = off % 512U;
    uint8_t sbuf[512];
    if (!disk_read(g_fs.disk_idx, sec, 1, sbuf)) return 0x0FFFFFFFU;
    uint32_t val;
    memcpy(&val, sbuf + ent_off, 4);
    return val & 0x0FFFFFFFU;
}

static bool fat_set(uint32_t clus, uint32_t val) {
    if (clus < 2 || clus >= g_fs.total_clusters + 2) return false;
    uint32_t off = clus * 4U;
    uint32_t rel_sec = g_fs.rsvd_secs + (off / 512U);
    uint32_t ent_off = off % 512U;
    uint8_t sbuf[512];
    for (uint32_t f = 0; f < g_fs.num_fats; f++) {
        uint32_t sec = (uint32_t)g_fs.part_lba + rel_sec + f * g_fs.fat_sz;
        if (!disk_read(g_fs.disk_idx, sec, 1, sbuf)) return false;
        uint32_t cur;
        memcpy(&cur, sbuf + ent_off, 4);
        cur = (cur & 0xF0000000U) | (val & 0x0FFFFFFFU);
        memcpy(sbuf + ent_off, &cur, 4);
        if (!disk_write(g_fs.disk_idx, sec, 1, sbuf)) return false;
    }
    return true;
}

static uint32_t fat_alloc_clus_raw(uint32_t prev_clus, bool zero_init) {
    uint32_t start = (g_fs.next_free_hint >= 2 && g_fs.next_free_hint < g_fs.total_clusters + 2)
                     ? g_fs.next_free_hint : 2;
    uint8_t sbuf[512];
    uint32_t cached_sec = 0xFFFFFFFFU;
    for (uint32_t pass = 0; pass < 2; pass++) {
        uint32_t lo = (pass == 0) ? start : 2;
        uint32_t hi = (pass == 0) ? (g_fs.total_clusters + 2) : start;
        for (uint32_t c = lo; c < hi; c++) {
            uint32_t off = c * 4U;
            uint32_t sec = (uint32_t)g_fs.part_lba + g_fs.rsvd_secs + (off / 512U);
            if (sec != cached_sec) {
                if (!disk_read(g_fs.disk_idx, sec, 1, sbuf)) return 0;
                cached_sec = sec;
            }
            uint32_t v;
            memcpy(&v, sbuf + (off % 512U), 4);
            if ((v & 0x0FFFFFFFU) == 0) {
                if (!fat_set(c, 0x0FFFFFFFU)) return 0;
                if (prev_clus >= 2) fat_set(prev_clus, c);
                g_fs.next_free_hint = c + 1;
                if (zero_init) {
                    uint8_t *z = calloc(1, g_fs.clus_bytes);
                    if (z) { write_clus(c, z); free(z); }
                }
                return c;
            }
        }
    }
    return 0;
}

static uint32_t fat_alloc_clus(uint32_t prev_clus) {
    return fat_alloc_clus_raw(prev_clus, true);
}

static void fat_free_chain(uint32_t clus) {
    while (clus >= 2 && clus < g_fs.total_clusters + 2) {
        uint32_t nxt = fat_get(clus);
        fat_set(clus, 0);
        if (clus < g_fs.next_free_hint) g_fs.next_free_hint = clus;
        if (nxt >= FAT_EOC) break;
        clus = nxt;
    }
}

static bool fat32_format_volume(int disk_idx, uint64_t part_lba, uint64_t part_secs, const char *vol_label) {
    /* Compute FAT32 geometry ensuring >= 65525 clusters (UEFI FatDxe / MS FAT32 spec) */
    uint32_t spc = 8;
    if (part_secs < 560000ULL) spc = 4;
    if (part_secs < 280000ULL) spc = 2;
    if (part_secs < 140000ULL) spc = 1;
    uint32_t rsvd = 32;
    uint32_t tmp1 = (uint32_t)part_secs - rsvd;
    uint32_t tmp2 = (128U * spc) + 2U; /* 128 FAT32 entries per 512B sector */
    uint32_t fat_sz = (tmp1 + tmp2 - 1) / tmp2 + 2U;
    if (fat_sz < 16) fat_sz = 16;

    Fat32Bpb bpb;
    memset(&bpb, 0, sizeof(bpb));
    bpb.jmp[0] = 0xEB; bpb.jmp[1] = 0x58; bpb.jmp[2] = 0x90;
    memcpy(bpb.oem, "NOVAOS25", 8);
    bpb.bytes_per_sec = 512;
    bpb.sec_per_clus  = (uint8_t)spc;
    bpb.rsvd_sec_cnt  = (uint16_t)rsvd;
    bpb.num_fats      = 2;
    bpb.media         = 0xF8;
    bpb.sec_per_trk   = 63;
    bpb.num_heads     = 255;
    bpb.hidd_sec      = (uint32_t)part_lba;
    bpb.tot_sec32     = (uint32_t)part_secs;
    bpb.fat_sz32      = fat_sz;
    bpb.root_clus     = 2;
    bpb.fs_info       = 1;
    bpb.bk_boot_sec   = 6;
    bpb.drv_num       = 0x80;
    bpb.boot_sig      = 0x29;
    bpb.vol_id        = 0x20027600U;
    memset(bpb.vol_lab, ' ', 11);
    if (vol_label) {
        for (int i = 0; i < 11 && vol_label[i]; i++) bpb.vol_lab[i] = vol_label[i];
    } else {
        memcpy(bpb.vol_lab, "NOVAOS_276 ", 11);
    }
    memcpy(bpb.fil_sys_type, "FAT32   ", 8);

    uint8_t sec[512];
    memset(sec, 0, 512);
    memcpy(sec, &bpb, sizeof(bpb));
    sec[510] = 0x55; sec[511] = 0xAA;
    if (!disk_write(disk_idx, part_lba, 1, sec)) return false;
    if (!disk_write(disk_idx, part_lba + 6, 1, sec)) return false;

    /* FSInfo sector */
    memset(sec, 0, 512);
    uint32_t s0 = 0x41615252U, s1 = 0x61417272U, s2 = 0xFFFFFFFFU, s3 = 3, s4 = 0xAA550000U;
    memcpy(sec + 0, &s0, 4);
    memcpy(sec + 484, &s1, 4);
    memcpy(sec + 488, &s2, 4);
    memcpy(sec + 492, &s3, 4);
    memcpy(sec + 508, &s4, 4);
    disk_write(disk_idx, part_lba + 1, 1, sec);
    disk_write(disk_idx, part_lba + 7, 1, sec);

    /* Zero FATs + root directory cluster */
    uint8_t *zbuf = calloc(1, 64 * 512);
    if (!zbuf) return false;
    uint32_t fat_total_secs = fat_sz * 2;
    uint64_t lba = part_lba + rsvd;
    uint32_t rem = fat_total_secs + spc;
    while (rem > 0) {
        uint32_t ch = (rem > 64) ? 64 : rem;
        disk_write(disk_idx, lba, ch, zbuf);
        lba += ch; rem -= ch;
    }
    free(zbuf);

    /* Initialize FAT entries 0, 1, 2 */
    uint8_t f0[512];
    memset(f0, 0, 512);
    uint32_t e0 = 0x0FFFFFF8U, e1 = 0x0FFFFFFFU, e2 = 0x0FFFFFFFU;
    memcpy(f0 + 0, &e0, 4);
    memcpy(f0 + 4, &e1, 4);
    memcpy(f0 + 8, &e2, 4);
    disk_write(disk_idx, part_lba + rsvd, 1, f0);
    disk_write(disk_idx, part_lba + rsvd + fat_sz, 1, f0);
    disk_flush(disk_idx);
    serial_printf("[FAT32] Formatted disk %d @ LBA %llu (%u MB, FAT=%u secs)\n",
                  disk_idx, (unsigned long long)part_lba, (unsigned)((part_secs * 512ULL) >> 20), fat_sz);
    return true;
}

bool fat32_format_partition(int disk_idx, int slot, uint64_t part_lba, uint64_t part_secs, bool set_active, const char *vol_label) {
    if (slot < 0 || slot >= 4 || part_secs < 8192) return false;
    if (disk_idx >= 0) {
        const NovaDiskDev *d = disk_get(disk_idx);
        if (!d || part_lba + part_secs > d->sectors) return false;
        uint8_t mbr[512];
        memset(mbr, 0, sizeof(mbr));
        disk_read(disk_idx, 0, 1, mbr);
        MbrPart parts[4];
        memcpy(parts, mbr + 446, sizeof(parts));
        if (mbr[510] != 0x55 || mbr[511] != 0xAA) memset(parts, 0, sizeof(parts));
        if (set_active) {
            for (int i = 0; i < 4; i++) parts[i].boot_ind = 0;
        }
        parts[slot].boot_ind = set_active ? 0x80 : 0x00;
        parts[slot].part_type = 0xEF;
        parts[slot].chs_start[0] = 0xFE; parts[slot].chs_start[1] = 0xFF; parts[slot].chs_start[2] = 0xFF;
        parts[slot].chs_end[0]   = 0xFE; parts[slot].chs_end[1]   = 0xFF; parts[slot].chs_end[2]   = 0xFF;
        parts[slot].lba_start = (uint32_t)part_lba;
        parts[slot].sectors   = (uint32_t)part_secs;
        memcpy(mbr + 446, parts, sizeof(parts));
        mbr[510] = 0x55; mbr[511] = 0xAA;
        if (!disk_write(disk_idx, 0, 1, mbr)) return false;
    }
    return fat32_format_volume(disk_idx, part_lba, part_secs, vol_label);
}

bool fat32_create_split_partitions(int disk_idx, int num_parts) {
    const NovaDiskDev *d = disk_get(disk_idx);
    if (!d || d->sectors < 32768) return false;
    if (num_parts < 1) num_parts = 1;
    if (num_parts > 3) num_parts = 3;
    uint8_t mbr[512];
    memset(mbr, 0, sizeof(mbr));
    disk_read(disk_idx, 0, 1, mbr);
    memset(mbr + 446, 0, 64);
    uint64_t avail = d->sectors - 2048ULL;
    uint64_t slice = (avail / (uint64_t)num_parts) & ~2047ULL;
    if (slice < 8192) return false;
    MbrPart parts[4];
    memset(parts, 0, sizeof(parts));
    uint64_t cur = 2048ULL;
    for (int i = 0; i < num_parts; i++) {
        uint64_t secs = (i == num_parts - 1) ? (d->sectors - cur) : slice;
        if (secs > 0xFFFFFFFFULL) secs = 0xFFFFFFFFULL;
        parts[i].boot_ind = (i == 0) ? 0x80 : 0x00;
        parts[i].part_type = 0xEF;
        parts[i].chs_start[0] = 0xFE; parts[i].chs_start[1] = 0xFF; parts[i].chs_start[2] = 0xFF;
        parts[i].chs_end[0]   = 0xFE; parts[i].chs_end[1]   = 0xFF; parts[i].chs_end[2]   = 0xFF;
        parts[i].lba_start = (uint32_t)cur;
        parts[i].sectors   = (uint32_t)secs;
        cur += secs;
    }
    memcpy(mbr + 446, parts, sizeof(parts));
    mbr[510] = 0x55; mbr[511] = 0xAA;
    if (!disk_write(disk_idx, 0, 1, mbr)) return false;
    for (int i = 0; i < num_parts; i++) {
        char lbl[12];
        snprintf(lbl, sizeof(lbl), i == 0 ? "NOVAOS_SYS" : "NOVADATA_%d", i + 1);
        fat32_format_volume(disk_idx, parts[i].lba_start, parts[i].sectors, lbl);
    }
    return true;
}

bool fat32_format_disk(int disk_idx, uint64_t reserve_lba, const char *vol_label) {
    uint64_t tot_sec = 0;
    if (disk_idx == -1) {
        tot_sec = 131072; /* 64 MiB */
    } else {
        const NovaDiskDev *d = disk_get(disk_idx);
        if (!d) return false;
        tot_sec = d->sectors;
    }
    if (reserve_lba < 1) reserve_lba = 2048;
    if (tot_sec <= reserve_lba + 8192) return false;
    uint64_t part_secs = tot_sec - reserve_lba;
    if (part_secs > 0xFFFFFFFFULL) part_secs = 0xFFFFFFFFULL;
    return fat32_format_partition(disk_idx, 0, reserve_lba, part_secs, true, vol_label);
}

bool fat32_write_raw_boot(int disk_idx, const void *mbr_512, const void *stage2, uint32_t stage2_bytes) {
    if (disk_idx < 0) return false;
    if (mbr_512) {
        uint8_t cur[512];
        if (!disk_read(disk_idx, 0, 1, cur)) return false;
        /* Copy bootstrap code 0..445, preserve partition table 446..509! */
        memcpy(cur, mbr_512, 446);
        cur[510] = 0x55; cur[511] = 0xAA;
        if (!disk_write(disk_idx, 0, 1, cur)) return false;
    }
    if (stage2 && stage2_bytes > 0) {
        uint32_t secs = (stage2_bytes + 511U) / 512U;
        uint8_t *pad = calloc(1, (size_t)secs * 512U);
        if (!pad) return false;
        memcpy(pad, stage2, stage2_bytes);
        bool ok = disk_write(disk_idx, 1, secs, pad);
        free(pad);
        disk_flush(disk_idx);
        return ok;
    }
    return true;
}

bool fat32_mount_part(int disk_idx, uint64_t req_lba) {
    uint8_t sbuf[512];
    if (!disk_read(disk_idx, req_lba, 1, sbuf)) return false;
    uint64_t part_lba = req_lba;
    if (req_lba == 0) {
        if (memcmp(sbuf + 82, "FAT32   ", 8) == 0) {
            part_lba = 0;
        } else {
            MbrPart parts[4];
            memcpy(parts, sbuf + 446, sizeof(parts));
            uint64_t fallback = 0;
            for (int i = 0; i < 4; i++) {
                if ((parts[i].part_type == 0x0B || parts[i].part_type == 0x0C || parts[i].part_type == 0xEF || parts[i].part_type == 0x06) &&
                    parts[i].lba_start > 0 && parts[i].sectors > 0) {
                    if (parts[i].boot_ind == 0x80) { part_lba = parts[i].lba_start; break; }
                    if (fallback == 0) fallback = parts[i].lba_start;
                }
            }
            if (part_lba == 0) part_lba = fallback;
            if (part_lba == 0) return false;
            if (!disk_read(disk_idx, part_lba, 1, sbuf)) return false;
        }
    }

    Fat32Bpb bpb;
    memcpy(&bpb, sbuf, sizeof(bpb));
    if (bpb.bytes_per_sec != 512 || bpb.sec_per_clus == 0 || bpb.fat_sz32 == 0) return false;

    memset(&g_fs, 0, sizeof(g_fs));
    g_fs.mounted        = true;
    g_fs.disk_idx       = disk_idx;
    g_fs.part_lba       = part_lba;
    g_fs.sec_per_clus   = bpb.sec_per_clus;
    g_fs.rsvd_secs      = bpb.rsvd_sec_cnt;
    g_fs.num_fats       = bpb.num_fats;
    g_fs.fat_sz         = bpb.fat_sz32;
    g_fs.root_clus      = bpb.root_clus;
    g_fs.tot_secs       = bpb.tot_sec32;
    g_fs.data_start_sec = g_fs.rsvd_secs + g_fs.num_fats * g_fs.fat_sz;
    g_fs.total_clusters = (g_fs.tot_secs - g_fs.data_start_sec) / g_fs.sec_per_clus;
    g_fs.clus_bytes     = g_fs.sec_per_clus * 512U;
    g_fs.next_free_hint = 3;
    memcpy(g_fs.vol_label, bpb.vol_lab, 11);
    g_fs.vol_label[11] = '\0';
    serial_printf("[FAT32] Mounted disk %d @ LBA %llu (%u clusters)\n",
                  disk_idx, (unsigned long long)part_lba, g_fs.total_clusters);
    return true;
}

bool fat32_mount(int disk_idx) {
    return fat32_mount_part(disk_idx, 0);
}

int fat32_scan_partitions(int disk_idx, NovaPartInfo *out, int max_n) {
    if (!out || max_n <= 0 || disk_idx < 0) return 0;
    const NovaDiskDev *dk = disk_get(disk_idx);
    if (!dk) return 0;
    uint8_t sbuf[512];
    if (!disk_read(disk_idx, 0, 1, sbuf)) return 0;

    FatFs saved = g_fs;
    int cnt = 0;

    if (memcmp(sbuf + 82, "FAT32   ", 8) == 0) {
        NovaPartInfo *pi = &out[cnt++];
        memset(pi, 0, sizeof(*pi));
        pi->slot = 0; pi->part_type = 0x0C; pi->bootable = true;
        pi->lba_start = 0; pi->sectors = dk->sectors; pi->size_mb = dk->size_mb;
        if (fat32_mount_part(disk_idx, 0)) {
            pi->has_fat32 = true;
            snprintf(pi->label, sizeof(pi->label), "%s", g_fs.vol_label);
            uint8_t *idat = NULL; size_t isz = 0;
            if (vfs_read_file("C:\\SYSTEM\\INST.DAT", &idat, &isz) && idat) {
                pi->has_novaos = true;
                char *bp = strstr((const char *)idat, "build=");
                if (bp) {
                    bp += 6; int k = 0;
                    while (bp[k] && bp[k] != '\n' && bp[k] != '\r' && k < 30) { pi->novaos_ver[k] = bp[k]; k++; }
                    pi->novaos_ver[k] = '\0';
                }
                free(idat);
            } else if (vfs_exists("C:\\BOOT\\NOVAOS.ELF")) {
                pi->has_novaos = true; snprintf(pi->novaos_ver, sizeof(pi->novaos_ver), "NovaOS");
            }
        }
        g_fs = saved;
        return cnt;
    }

    if (sbuf[510] == 0x55 && sbuf[511] == 0xAA) {
        MbrPart parts[4];
        memcpy(parts, sbuf + 446, sizeof(parts));
        for (int i = 0; i < 4 && cnt < max_n; i++) {
            if (parts[i].part_type == 0 || parts[i].sectors == 0) continue;
            NovaPartInfo *pi = &out[cnt++];
            memset(pi, 0, sizeof(*pi));
            pi->slot = i;
            pi->part_type = parts[i].part_type;
            pi->bootable = (parts[i].boot_ind == 0x80);
            pi->lba_start = parts[i].lba_start;
            pi->sectors = parts[i].sectors;
            pi->size_mb = (parts[i].sectors * 512ULL) >> 20;
            if (fat32_mount_part(disk_idx, parts[i].lba_start)) {
                pi->has_fat32 = true;
                snprintf(pi->label, sizeof(pi->label), "%s", g_fs.vol_label);
                uint8_t *idat = NULL; size_t isz = 0;
                if (vfs_read_file("C:\\SYSTEM\\INST.DAT", &idat, &isz) && idat) {
                    pi->has_novaos = true;
                    char *bp = strstr((const char *)idat, "build=");
                    if (bp) {
                        bp += 6; int k = 0;
                        while (bp[k] && bp[k] != '\n' && bp[k] != '\r' && k < 30) { pi->novaos_ver[k] = bp[k]; k++; }
                        pi->novaos_ver[k] = '\0';
                    }
                    free(idat);
                } else if (vfs_exists("C:\\BOOT\\NOVAOS.ELF")) {
                    pi->has_novaos = true; snprintf(pi->novaos_ver, sizeof(pi->novaos_ver), "NovaOS");
                } else if (vfs_exists("C:\\BOOT\\KERNEL.BIN")) {
                    pi->has_novaos = true; snprintf(pi->novaos_ver, sizeof(pi->novaos_ver), "1.03 (OG)");
                }
            } else {
                /* Probe legacy raw NVFS header (sectors 1..128) for OG 1.00 - 1.03 installs */
                uint8_t psec[512];
                for (uint64_t lba = parts[i].lba_start; lba < parts[i].lba_start + 32; lba += 8) {
                    if (disk_read(disk_idx, lba, 1, psec) && memcmp(psec, "NVFS", 4) == 0) {
                        pi->has_novaos = true;
                        snprintf(pi->novaos_ver, sizeof(pi->novaos_ver), "1.0x Legacy");
                        break;
                    }
                }
            }
        }
    }
    g_fs = saved;
    return cnt;
}

bool fat32_is_mounted(void) { return g_fs.mounted; }
int  fat32_mounted_disk(void) { return g_fs.disk_idx; }
uint64_t fat32_part_lba(void) { return g_fs.part_lba; }

/* ---------------- VFAT LFN / SFN Helpers ---------------- */
static uint8_t sfn_checksum(const char *sfn11) {
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++) sum = (uint8_t)(((sum & 1) ? 0x80 : 0) + (sum >> 1) + (uint8_t)sfn11[i]);
    return sum;
}

static void decode_sfn(const char *sfn11, char *out) {
    int p = 0;
    for (int i = 0; i < 8 && sfn11[i] != ' '; i++) out[p++] = sfn11[i];
    if (sfn11[8] != ' ') {
        out[p++] = '.';
        for (int i = 8; i < 11 && sfn11[i] != ' '; i++) out[p++] = sfn11[i];
    }
    out[p] = '\0';
}

static void build_sfn(const char *name, char *sfn11, int suffix_num) {
    memset(sfn11, ' ', 11);
    const char *dot = strrchr(name, '.');
    int base_len = dot ? (int)(dot - name) : (int)strlen(name);
    char clean[32];
    int cn = 0;
    for (int i = 0; i < base_len && cn < 16; i++) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') clean[cn++] = c;
    }
    if (cn == 0) { clean[0] = 'F'; clean[1] = 'I'; clean[2] = 'L'; cn = 3; }

    if (suffix_num <= 0 && cn <= 8 && (!dot || strlen(dot + 1) <= 3)) {
        for (int i = 0; i < cn; i++) sfn11[i] = clean[i];
    } else {
        char suf[10];
        snprintf(suf, sizeof(suf), "~%d", (suffix_num > 0) ? suffix_num : 1);
        int sl = (int)strlen(suf);
        int copy = (cn > 8 - sl) ? (8 - sl) : cn;
        for (int i = 0; i < copy; i++) sfn11[i] = clean[i];
        for (int i = 0; i < sl; i++) sfn11[copy + i] = suf[i];
    }
    if (dot && dot[1]) {
        int ei = 0;
        for (const char *q = dot + 1; *q && ei < 3; q++) {
            char c = *q;
            if (c >= 'a' && c <= 'z') c -= 32;
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) sfn11[8 + ei++] = c;
        }
    }
}

/* Iterate directory entries inside dir_clus, invoking callback or matching name */
typedef struct {
    char     name[128];
    bool     is_dir;
    uint32_t size;
    uint32_t first_cluster;
    uint32_t ent_clus;
    uint32_t ent_idx;      /* index inside ent_clus */
    uint32_t lfn_start_clus;
    uint32_t lfn_start_idx;
    int      lfn_count;
} DirFound;

static void lfn_collect(const FatLfnEnt *l, char *lfn_buf) {
    int ord = (l->ord & 0x3F) - 1;
    if (ord < 0 || ord >= 10) return;
    int base = ord * 13;
    uint16_t u[13];
    for (int i = 0; i < 5; i++) u[i] = l->name1[i];
    for (int i = 0; i < 6; i++) u[5 + i] = l->name2[i];
    for (int i = 0; i < 2; i++) u[11 + i] = l->name3[i];
    for (int i = 0; i < 13; i++) {
        if (base + i >= 127) break;
        if (u[i] == 0 || u[i] == 0xFFFF) { lfn_buf[base + i] = '\0'; break; }
        lfn_buf[base + i] = (u[i] < 128) ? (char)u[i] : '?';
    }
}

static bool dir_find_or_list(uint32_t dir_clus, const char *target_name, DirFound *found_out,
                             VfsEntry *list_out, int max_list, int *list_cnt_out) {
    if (!g_fs.mounted) return false;
    uint8_t *cbuf = malloc(g_fs.clus_bytes);
    if (!cbuf) return false;

    char lfn_buf[132];
    memset(lfn_buf, 0, sizeof(lfn_buf));
    uint32_t lfn_sc = 0, lfn_si = 0;
    int lfn_cnt = 0;
    int lcnt = 0;

    uint32_t c = dir_clus;
    while (c >= 2 && c < g_fs.total_clusters + 2) {
        if (!read_clus(c, cbuf)) break;
        int nent = (int)(g_fs.clus_bytes / 32U);
        FatDirEnt *ents = (FatDirEnt *)cbuf;
        for (int i = 0; i < nent; i++) {
            uint8_t first = (uint8_t)ents[i].name[0];
            if (first == 0x00) { free(cbuf); if (list_cnt_out) *list_cnt_out = lcnt; return false; }
            if (first == 0xE5) { lfn_cnt = 0; memset(lfn_buf, 0, sizeof(lfn_buf)); continue; }
            if (ents[i].attr == FAT_ATTR_LFN) {
                FatLfnEnt *l = (FatLfnEnt *)&ents[i];
                if (l->ord & 0x40) {
                    memset(lfn_buf, 0, sizeof(lfn_buf));
                    lfn_sc = c; lfn_si = (uint32_t)i; lfn_cnt = 0;
                }
                lfn_collect(l, lfn_buf);
                lfn_cnt++;
                continue;
            }
            if (ents[i].attr & FAT_ATTR_VOL) { lfn_cnt = 0; continue; }

            char nm[128];
            if (lfn_cnt > 0 && lfn_buf[0]) snprintf(nm, sizeof(nm), "%s", lfn_buf);
            else decode_sfn(ents[i].name, nm);

            uint32_t fclus = ((uint32_t)ents[i].fst_clus_hi << 16) | ents[i].fst_clus_lo;
            bool is_dir = (ents[i].attr & FAT_ATTR_DIR) != 0;

            if (target_name && strcasecmp(nm, target_name) == 0) {
                if (found_out) {
                    snprintf(found_out->name, sizeof(found_out->name), "%s", nm);
                    found_out->is_dir = is_dir;
                    found_out->size = ents[i].file_size;
                    found_out->first_cluster = fclus;
                    found_out->ent_clus = c;
                    found_out->ent_idx = (uint32_t)i;
                    found_out->lfn_start_clus = (lfn_cnt > 0) ? lfn_sc : c;
                    found_out->lfn_start_idx  = (lfn_cnt > 0) ? lfn_si : (uint32_t)i;
                    found_out->lfn_count = lfn_cnt;
                }
                free(cbuf);
                return true;
            }
            if (!target_name && list_out && lcnt < max_list &&
                strcmp(nm, ".") != 0 && strcmp(nm, "..") != 0) {
                snprintf(list_out[lcnt].name, sizeof(list_out[lcnt].name), "%s", nm);
                list_out[lcnt].is_dir = is_dir;
                list_out[lcnt].size = ents[i].file_size;
                list_out[lcnt].first_cluster = fclus;
                lcnt++;
            }
            lfn_cnt = 0;
            memset(lfn_buf, 0, sizeof(lfn_buf));
        }
        c = fat_get(c);
    }
    free(cbuf);
    if (list_cnt_out) *list_cnt_out = lcnt;
    return false;
}

static bool resolve_parent(const char *path, uint32_t *parent_clus_out, char *leaf_out) {
    if (!g_fs.mounted || !path || strlen(path) >= 510) return false;
    const char *p = path;
    if ((p[0] == 'C' || p[0] == 'c') && p[1] == ':') p += 2;
    while (*p == '/' || *p == '\\') p++;
    if (strstr(p, "..") != NULL) return false; /* Dec 2026 Security Update: block directory traversal */
    if (!*p) {
        *parent_clus_out = g_fs.root_clus;
        leaf_out[0] = '\0';
        return true;
    }
    char work[512];
    snprintf(work, sizeof(work), "%s", p);
    for (int i = 0; work[i]; i++) if (work[i] == '\\') work[i] = '/';
    int wl = (int)strlen(work);
    while (wl > 0 && work[wl - 1] == '/') work[--wl] = '\0';

    uint32_t cur = g_fs.root_clus;
    char *s = work;
    while (*s) {
        char *sl = strchr(s, '/');
        if (!sl) {
            snprintf(leaf_out, 128, "%s", s);
            *parent_clus_out = cur;
            return true;
        }
        *sl = '\0';
        DirFound df;
        if (!dir_find_or_list(cur, s, &df, NULL, 0, NULL) || !df.is_dir) return false;
        cur = df.first_cluster ? df.first_cluster : g_fs.root_clus;
        s = sl + 1;
    }
    return false;
}

static bool resolve_path(const char *path, DirFound *out) {
    uint32_t pclus = 0;
    char leaf[128];
    if (!resolve_parent(path, &pclus, leaf)) return false;
    if (!leaf[0]) {
        memset(out, 0, sizeof(*out));
        out->is_dir = true;
        out->first_cluster = g_fs.root_clus;
        return true;
    }
    return dir_find_or_list(pclus, leaf, out, NULL, 0, NULL);
}

static bool sfn_exists(uint32_t dir_clus, const char *sfn11) {
    uint8_t *cbuf = malloc(g_fs.clus_bytes);
    if (!cbuf) return false;
    uint32_t c = dir_clus;
    while (c >= 2 && c < g_fs.total_clusters + 2) {
        if (!read_clus(c, cbuf)) break;
        FatDirEnt *ents = (FatDirEnt *)cbuf;
        int nent = (int)(g_fs.clus_bytes / 32U);
        for (int i = 0; i < nent; i++) {
            uint8_t f = (uint8_t)ents[i].name[0];
            if (f == 0x00) { free(cbuf); return false; }
            if (f == 0xE5 || ents[i].attr == FAT_ATTR_LFN) continue;
            if (memcmp(ents[i].name, sfn11, 11) == 0) { free(cbuf); return true; }
        }
        c = fat_get(c);
    }
    free(cbuf);
    return false;
}

static bool dir_insert_entry(uint32_t dir_clus, const char *name, uint8_t attr, uint32_t first_clus, uint32_t size) {
    int nlen = (int)strlen(name);
    int lfn_slots = (nlen + 12) / 13;
    int need = lfn_slots + 1;

    char sfn[11];
    build_sfn(name, sfn, 0);
    for (int suf = 1; suf < 99 && sfn_exists(dir_clus, sfn); suf++) build_sfn(name, sfn, suf);
    uint8_t chk = sfn_checksum(sfn);

    uint8_t *cbuf = malloc(g_fs.clus_bytes);
    if (!cbuf) return false;
    int nent = (int)(g_fs.clus_bytes / 32U);

    /* Find `need` contiguous free slots inside a single cluster (extend dir if needed) */
    uint32_t c = dir_clus, prev = 0, target_c = 0;
    int start_idx = -1;
    while (c >= 2 && c < g_fs.total_clusters + 2) {
        if (!read_clus(c, cbuf)) { free(cbuf); return false; }
        FatDirEnt *ents = (FatDirEnt *)cbuf;
        int run = 0;
        for (int i = 0; i < nent; i++) {
            uint8_t f = (uint8_t)ents[i].name[0];
            if (f == 0x00 || f == 0xE5) run++; else run = 0;
            if (run == need) { target_c = c; start_idx = i - need + 1; break; }
        }
        if (start_idx >= 0) break;
        prev = c;
        c = fat_get(c);
    }
    if (start_idx < 0) {
        target_c = fat_alloc_clus(prev);
        if (!target_c) { free(cbuf); return false; }
        memset(cbuf, 0, g_fs.clus_bytes);
        start_idx = 0;
    } else {
        read_clus(target_c, cbuf);
    }

    FatDirEnt *ents = (FatDirEnt *)cbuf;
    for (int k = 0; k < lfn_slots; k++) {
        int ord = lfn_slots - k;
        FatLfnEnt *l = (FatLfnEnt *)&ents[start_idx + k];
        memset(l, 0xFF, sizeof(*l));
        l->ord = (uint8_t)(ord | (k == 0 ? 0x40 : 0));
        l->attr = FAT_ATTR_LFN;
        l->type = 0;
        l->chksum = chk;
        l->fst_clus_lo = 0;
        int base = (ord - 1) * 13;
        uint16_t u[13];
        for (int j = 0; j < 13; j++) {
            int pos = base + j;
            if (pos < nlen) u[j] = (uint8_t)name[pos];
            else if (pos == nlen) u[j] = 0x0000;
            else u[j] = 0xFFFF;
        }
        for (int j = 0; j < 5; j++) l->name1[j] = u[j];
        for (int j = 0; j < 6; j++) l->name2[j] = u[5 + j];
        for (int j = 0; j < 2; j++) l->name3[j] = u[11 + j];
    }

    FatDirEnt *de = &ents[start_idx + lfn_slots];
    memset(de, 0, sizeof(*de));
    memcpy(de->name, sfn, 11);
    de->attr = attr;
    de->fst_clus_hi = (uint16_t)(first_clus >> 16);
    de->fst_clus_lo = (uint16_t)(first_clus & 0xFFFFU);
    de->file_size = size;

    bool ok = write_clus(target_c, cbuf);
    free(cbuf);
    return ok;
}

bool vfs_exists(const char *path) {
    DirFound df;
    return resolve_path(path, &df);
}

bool vfs_is_dir(const char *path) {
    DirFound df;
    return resolve_path(path, &df) && df.is_dir;
}

bool vfs_mkdir(const char *path) {
    if (vfs_exists(path)) return vfs_is_dir(path);
    uint32_t pclus = 0;
    char leaf[128];
    if (!resolve_parent(path, &pclus, leaf) || !leaf[0]) return false;

    uint32_t dclus = fat_alloc_clus(0);
    if (!dclus) return false;
    uint8_t *cbuf = calloc(1, g_fs.clus_bytes);
    if (!cbuf) return false;
    FatDirEnt *ents = (FatDirEnt *)cbuf;
    memset(ents[0].name, ' ', 11); ents[0].name[0] = '.';
    ents[0].attr = FAT_ATTR_DIR;
    ents[0].fst_clus_hi = (uint16_t)(dclus >> 16);
    ents[0].fst_clus_lo = (uint16_t)(dclus & 0xFFFFU);
    memset(ents[1].name, ' ', 11); ents[1].name[0] = '.'; ents[1].name[1] = '.';
    ents[1].attr = FAT_ATTR_DIR;
    uint32_t pset = (pclus == g_fs.root_clus) ? 0 : pclus;
    ents[1].fst_clus_hi = (uint16_t)(pset >> 16);
    ents[1].fst_clus_lo = (uint16_t)(pset & 0xFFFFU);
    write_clus(dclus, cbuf);
    free(cbuf);

    return dir_insert_entry(pclus, leaf, FAT_ATTR_DIR, dclus, 0);
}

bool vfs_mkdir_p(const char *path) {
    if (!path) return false;
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (int i = 0; tmp[i]; i++) if (tmp[i] == '\\') tmp[i] = '/';
    for (int i = 1; tmp[i]; i++) {
        if (tmp[i] == '/') {
            if (i == 2 && tmp[1] == ':') continue;
            tmp[i] = '\0';
            vfs_mkdir(tmp);
            tmp[i] = '/';
        }
    }
    return vfs_mkdir(tmp);
}

int vfs_list_dir(const char *path, VfsEntry *out, int max_entries) {
    DirFound df;
    if (!resolve_path(path, &df) || !df.is_dir) return 0;
    int cnt = 0;
    uint32_t cl = df.first_cluster ? df.first_cluster : g_fs.root_clus;
    dir_find_or_list(cl, NULL, NULL, out, max_entries, &cnt);
    return cnt;
}

bool vfs_read_range(const char *path, uint64_t offset, size_t len, void *out, size_t *out_read) {
    if (out_read) *out_read = 0;
    DirFound df;
    if (!resolve_path(path, &df) || df.is_dir || !out) return false;
    if (offset >= df.size) return true;
    if (offset + len > df.size) len = (size_t)(df.size - offset);
    if (len == 0) return true;

    uint8_t *cbuf = malloc(g_fs.clus_bytes);
    if (!cbuf) return false;

    uint32_t skip_clus = (uint32_t)(offset / g_fs.clus_bytes);
    uint32_t in_off    = (uint32_t)(offset % g_fs.clus_bytes);
    uint32_t c = df.first_cluster;
    for (uint32_t s = 0; s < skip_clus && c >= 2 && c < g_fs.total_clusters + 2; s++) {
        c = fat_get(c);
    }
    size_t got = 0;
    while (got < len && c >= 2 && c < g_fs.total_clusters + 2) {
        if (!read_clus(c, cbuf)) { free(cbuf); return false; }
        uint32_t avail = g_fs.clus_bytes - in_off;
        size_t take = ((len - got) < avail) ? (len - got) : avail;
        memcpy((uint8_t *)out + got, cbuf + in_off, take);
        got += take;
        in_off = 0;
        c = fat_get(c);
    }
    free(cbuf);
    if (out_read) *out_read = got;
    return got == len;
}

bool vfs_read_file(const char *path, uint8_t **data_out, size_t *size_out) {
    DirFound df;
    if (!resolve_path(path, &df) || df.is_dir) return false;
    uint8_t *buf = malloc((size_t)df.size + 1);
    if (!buf) return false;
    uint8_t *cbuf = malloc(g_fs.clus_bytes);
    if (!cbuf) { free(buf); return false; }

    uint32_t rem = df.size, pos = 0;
    uint32_t c = df.first_cluster;
    while (rem > 0 && c >= 2 && c < g_fs.total_clusters + 2) {
        if (!read_clus(c, cbuf)) { free(cbuf); free(buf); return false; }
        uint32_t take = (rem > g_fs.clus_bytes) ? g_fs.clus_bytes : rem;
        memcpy(buf + pos, cbuf, take);
        pos += take; rem -= take;
        c = fat_get(c);
    }
    free(cbuf);
    buf[df.size] = '\0';
    *data_out = buf;
    if (size_out) *size_out = df.size;
    return true;
}

bool vfs_delete(const char *path) {
    uint32_t pclus = 0;
    char leaf[128];
    if (!resolve_parent(path, &pclus, leaf) || !leaf[0]) return false;
    DirFound df;
    if (!dir_find_or_list(pclus, leaf, &df, NULL, 0, NULL)) return false;
    if (df.first_cluster >= 2) fat_free_chain(df.first_cluster);

    /* Mark LFN + SFN directory slots deleted (0xE5) across clusters if needed */
    uint8_t *cbuf = malloc(g_fs.clus_bytes);
    if (!cbuf) return false;
    int nent = (int)(g_fs.clus_bytes / 32U);
    uint32_t c = df.lfn_start_clus;
    uint32_t i = df.lfn_start_idx;
    int to_del = df.lfn_count + 1;
    while (to_del > 0 && c >= 2 && c < g_fs.total_clusters + 2) {
        if (!read_clus(c, cbuf)) break;
        FatDirEnt *ents = (FatDirEnt *)cbuf;
        while (to_del > 0 && (int)i < nent) {
            ents[i].name[0] = (char)0xE5;
            i++; to_del--;
        }
        write_clus(c, cbuf);
        c = fat_get(c);
        i = 0;
    }
    free(cbuf);
    disk_flush(g_fs.disk_idx);
    return true;
}

static bool fat_alloc_chain(uint32_t need, uint32_t *chain_out) {
    if (need == 0) return true;
    uint32_t start = (g_fs.next_free_hint >= 2 && g_fs.next_free_hint < g_fs.total_clusters + 2)
                     ? g_fs.next_free_hint : 2;
    uint8_t sbuf[512];
    uint32_t cached_rel = 0xFFFFFFFFU;
    bool dirty = false;
    uint32_t got = 0;

    for (uint32_t pass = 0; pass < 2 && got < need; pass++) {
        uint32_t lo = (pass == 0) ? start : 2;
        uint32_t hi = (pass == 0) ? (g_fs.total_clusters + 2) : start;
        for (uint32_t c = lo; c < hi && got < need; c++) {
            uint32_t off = c * 4U;
            uint32_t rel = g_fs.rsvd_secs + (off / 512U);
            if (rel != cached_rel) {
                if (dirty) {
                    for (uint32_t f = 0; f < g_fs.num_fats; f++)
                        disk_write(g_fs.disk_idx, (uint32_t)g_fs.part_lba + cached_rel + f * g_fs.fat_sz, 1, sbuf);
                    dirty = false;
                }
                if (!disk_read(g_fs.disk_idx, (uint32_t)g_fs.part_lba + rel, 1, sbuf)) return false;
                cached_rel = rel;
            }
            uint32_t v;
            memcpy(&v, sbuf + (off % 512U), 4);
            if ((v & 0x0FFFFFFFU) == 0) {
                /* Mark newly claimed cluster EOC provisionally; link previous below */
                uint32_t nv = (v & 0xF0000000U) | 0x0FFFFFFFU;
                memcpy(sbuf + (off % 512U), &nv, 4);
                dirty = true;
                chain_out[got++] = c;
                g_fs.next_free_hint = c + 1;
            }
        }
    }
    if (dirty) {
        for (uint32_t f = 0; f < g_fs.num_fats; f++)
            disk_write(g_fs.disk_idx, (uint32_t)g_fs.part_lba + cached_rel + f * g_fs.fat_sz, 1, sbuf);
    }
    if (got < need) {
        for (uint32_t i = 0; i < got; i++) fat_set(chain_out[i], 0);
        return false;
    }
    /* Link cluster[i] -> cluster[i+1] batching adjacent FAT entries per sector */
    cached_rel = 0xFFFFFFFFU;
    dirty = false;
    for (uint32_t i = 0; i + 1 < need; i++) {
        uint32_t c = chain_out[i], nxt = chain_out[i + 1];
        uint32_t off = c * 4U;
        uint32_t rel = g_fs.rsvd_secs + (off / 512U);
        if (rel != cached_rel) {
            if (dirty) {
                for (uint32_t f = 0; f < g_fs.num_fats; f++)
                    disk_write(g_fs.disk_idx, (uint32_t)g_fs.part_lba + cached_rel + f * g_fs.fat_sz, 1, sbuf);
                dirty = false;
            }
            if (!disk_read(g_fs.disk_idx, (uint32_t)g_fs.part_lba + rel, 1, sbuf)) return false;
            cached_rel = rel;
        }
        uint32_t v; memcpy(&v, sbuf + (off % 512U), 4);
        v = (v & 0xF0000000U) | (nxt & 0x0FFFFFFFU);
        memcpy(sbuf + (off % 512U), &v, 4);
        dirty = true;
    }
    if (dirty) {
        for (uint32_t f = 0; f < g_fs.num_fats; f++)
            disk_write(g_fs.disk_idx, (uint32_t)g_fs.part_lba + cached_rel + f * g_fs.fat_sz, 1, sbuf);
    }
    return true;
}

bool vfs_write_file(const char *path, const void *data, size_t size) {
    uint32_t pclus = 0;
    char leaf[128];
    if (!resolve_parent(path, &pclus, leaf) || !leaf[0]) return false;
    if (vfs_exists(path)) vfs_delete(path);

    uint32_t need = (uint32_t)((size + g_fs.clus_bytes - 1) / g_fs.clus_bytes);
    uint32_t first_clus = 0;
    if (need > 0) {
        uint32_t *chain = malloc((size_t)need * sizeof(uint32_t));
        if (!chain) return false;
        if (!fat_alloc_chain(need, chain)) { free(chain); return false; }
        first_clus = chain[0];

        uint32_t ci = 0;
        size_t pos = 0;
        uint8_t *tail_buf = NULL;
        while (ci < need) {
            /* Merge contiguous clusters with full-cluster payload up to 16 clusters (64 KB) */
            uint32_t run = 1;
            while (ci + run < need && run < 16 &&
                   chain[ci + run] == chain[ci + run - 1] + 1 &&
                   (pos + (size_t)(run + 1) * g_fs.clus_bytes) <= size) {
                run++;
            }
            size_t run_bytes = (size_t)run * g_fs.clus_bytes;
            if (pos + run_bytes <= size) {
                if (!disk_write(g_fs.disk_idx, clus_to_lba(chain[ci]),
                                run * g_fs.sec_per_clus, (const uint8_t *)data + pos)) {
                    free(tail_buf); free(chain); return false;
                }
                pos += run_bytes;
            } else {
                if (!tail_buf) tail_buf = malloc(g_fs.clus_bytes);
                if (!tail_buf) { free(chain); return false; }
                memset(tail_buf, 0, g_fs.clus_bytes);
                size_t rem = size - pos;
                if (rem > 0) memcpy(tail_buf, (const uint8_t *)data + pos, rem);
                write_clus(chain[ci], tail_buf);
                pos += rem;
            }
            ci += run;
        }
        free(tail_buf);
        free(chain);
    }
    bool ok = dir_insert_entry(pclus, leaf, FAT_ATTR_ARC, first_clus, (uint32_t)size);
    disk_flush(g_fs.disk_idx);
    return ok;
}

static bool fat_flush_stream_part(FatWriteStream *st, bool final_part) {
    if (st->clus_used > 0) {
        memset(st->clus_buf + st->clus_used, 0, st->clus_bytes - st->clus_used);
        uint32_t nc = fat_alloc_clus_raw(st->last_clus, false);
        if (!nc || !write_clus(nc, st->clus_buf)) return false;
        if (!st->first_clus) st->first_clus = nc;
        st->last_clus = nc;
        st->clus_used = 0;
    }
    if (st->first_clus == 0 && st->part_bytes == 0 && !final_part) return true;
    char part_leaf[144];
    if (st->part_idx > 0 || !final_part) {
        snprintf(part_leaf, sizeof(part_leaf), "%s.part%03u", st->leaf, st->part_idx + 1U);
        char part_full[256];
        snprintf(part_full, sizeof(part_full), "%s.part%03u", st->base_path, st->part_idx + 1U);
        if (vfs_exists(part_full)) vfs_delete(part_full);
    } else {
        snprintf(part_leaf, sizeof(part_leaf), "%s", st->leaf);
    }
    bool ok = dir_insert_entry(st->parent_clus, part_leaf, FAT_ATTR_ARC, st->first_clus, (uint32_t)st->part_bytes);
    st->first_clus = 0;
    st->last_clus = 0;
    st->part_bytes = 0;
    if (ok && !final_part) st->part_idx++;
    return ok;
}

bool vfs_stream_open(FatWriteStream *st, const char *path) {
    if (!st || !g_fs.mounted) return false;
    memset(st, 0, sizeof(*st));
    snprintf(st->base_path, sizeof(st->base_path), "%s", path);
    if (!resolve_parent(path, &st->parent_clus, st->leaf) || !st->leaf[0]) return false;
    if (vfs_exists(path)) vfs_delete(path);
    st->clus_bytes = g_fs.clus_bytes ? g_fs.clus_bytes : 4096U;
    st->clus_buf = malloc(st->clus_bytes);
    if (!st->clus_buf) return false;
    st->active = true;
    return true;
}

bool vfs_stream_write(FatWriteStream *st, const void *data, size_t len) {
    if (!st || !st->active || (!data && len > 0)) return false;
    const uint8_t *src = (const uint8_t *)data;
    size_t pos = 0;
    while (pos < len) {
        uint64_t part_rem = 0xFFFF0000ULL - st->part_bytes;
        if (part_rem == 0) {
            if (!fat_flush_stream_part(st, false)) return false;
            part_rem = 0xFFFF0000ULL;
        }
        uint32_t avail = st->clus_bytes - st->clus_used;
        size_t take = (len - pos < avail) ? (len - pos) : avail;
        if ((uint64_t)take > part_rem) take = (size_t)part_rem;
        memcpy(st->clus_buf + st->clus_used, src + pos, take);
        st->clus_used += (uint32_t)take;
        st->total_size += (uint64_t)take;
        st->part_bytes += (uint64_t)take;
        pos += take;
        if (st->clus_used == st->clus_bytes) {
            uint32_t nc = fat_alloc_clus_raw(st->last_clus, false);
            if (!nc || !write_clus(nc, st->clus_buf)) return false;
            if (!st->first_clus) st->first_clus = nc;
            st->last_clus = nc;
            st->clus_used = 0;
        }
    }
    return true;
}

bool vfs_stream_close(FatWriteStream *st, bool commit) {
    if (!st || !st->active) return false;
    bool ok = false;
    if (commit) {
        bool multi = (st->part_idx > 0);
        uint32_t parts = st->part_idx + 1U;
        ok = fat_flush_stream_part(st, true);
        if (ok && multi) {
            char manifest_path[256], hdr[512];
            snprintf(manifest_path, sizeof(manifest_path), "%s.parts", st->base_path);
            uint32_t hi = (uint32_t)(st->total_size / 1000000000ULL);
            uint32_t lo = (uint32_t)(st->total_size % 1000000000ULL);
            if (hi > 0) snprintf(hdr, sizeof(hdr), "NovaOS MultiPart Archive (FAT32 >4GiB Split)\r\nBaseFile: %s\r\nParts: %u\r\nTotalBytes: %u%09u\r\n", st->leaf, parts, hi, lo);
            else        snprintf(hdr, sizeof(hdr), "NovaOS MultiPart Archive (FAT32 >4GiB Split)\r\nBaseFile: %s\r\nParts: %u\r\nTotalBytes: %u\r\n", st->leaf, parts, lo);
            vfs_write_file(manifest_path, hdr, strlen(hdr));
        }
    }
    if (!ok) {
        if (st->first_clus >= 2) fat_free_chain(st->first_clus);
        for (uint32_t pi = 0; pi < st->part_idx; pi++) {
            char part_full[256];
            snprintf(part_full, sizeof(part_full), "%s.part%03u", st->base_path, pi + 1U);
            vfs_delete(part_full);
        }
    }
    if (st->clus_buf) free(st->clus_buf);
    memset(st, 0, sizeof(*st));
    disk_flush(g_fs.disk_idx);
    return ok;
}

void vfs_stat(uint64_t *total_bytes, uint64_t *free_bytes, char *vol_out, size_t vsz) {
    if (vol_out) snprintf(vol_out, vsz, "%s", g_fs.vol_label[0] ? g_fs.vol_label : "NOVAOS_275");
    if (!g_fs.mounted) {
        if (total_bytes) *total_bytes = 0;
        if (free_bytes) *free_bytes = 0;
        return;
    }
    if (total_bytes) *total_bytes = (uint64_t)g_fs.total_clusters * g_fs.clus_bytes;
    if (free_bytes) {
        uint32_t free_cl = 0;
        uint8_t sbuf[512];
        uint32_t cached_sec = 0xFFFFFFFFU;
        uint32_t cap = g_fs.total_clusters + 2;
        for (uint32_t c = 2; c < cap; c++) {
            uint32_t off = c * 4U;
            uint32_t sec = (uint32_t)g_fs.part_lba + g_fs.rsvd_secs + (off / 512U);
            if (sec != cached_sec) {
                if (!disk_read(g_fs.disk_idx, sec, 1, sbuf)) break;
                cached_sec = sec;
            }
            uint32_t v; memcpy(&v, sbuf + (off % 512U), 4);
            if ((v & 0x0FFFFFFFU) == 0) free_cl++;
        }
        *free_bytes = (uint64_t)free_cl * g_fs.clus_bytes;
    }
}
