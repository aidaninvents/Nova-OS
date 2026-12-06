#include <stdint.h>
#include <stddef.h>

/* Compact 32-bit Stage2 ELF32 + ELF64 loader: ATA PIO + AHCI SATA + FAT32 -> /BOOT/NOVAOS.ELF */
static inline void outb(uint16_t p, uint8_t v) { __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t inb(uint16_t p) { uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }
static inline void insw(uint16_t p, void *dst, uint32_t cnt) {
    __asm__ volatile("rep insw" : "+D"(dst), "+c"(cnt) : "d"(p) : "memory");
}
static inline void outl(uint16_t p, uint32_t v) { __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p)); }
static inline uint32_t inl(uint16_t p) { uint32_t r; __asm__ volatile("inl %1,%0":"=a"(r):"Nd"(p)); return r; }

static void *mcpy(void *d, const void *s, uint32_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    for (uint32_t i = 0; i < n; i++) dd[i] = ss[i];
    return d;
}
static void *mset(void *d, int c, uint32_t n) {
    uint8_t *dd = (uint8_t *)d;
    for (uint32_t i = 0; i < n; i++) dd[i] = (uint8_t)c;
    return d;
}
static int mcmp(const void *a, const void *b, uint32_t n) {
    const uint8_t *pa = (const uint8_t *)a, *pb = (const uint8_t *)b;
    for (uint32_t i = 0; i < n; i++) if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    return 0;
}

typedef struct {
    int is_ahci;
    uint16_t io;
    uint8_t slave;
    volatile uint32_t *ahci_port;
} S2Disk;

static S2Disk g_dk;
static uint8_t g_sec[512];
static uint8_t g_cl[32768];
static uint8_t g_fat_sec[512];
static uint32_t g_fat_cached = 0xFFFFFFFFU;

/* AHCI DMA scratch @ 0x74000..0x78000 */
#define AHCI_CLB  0x74000U
#define AHCI_FB   0x75000U
#define AHCI_CTBL 0x76000U
#define AHCI_BUF  0x78000U

static int ata_wait_bsy(uint16_t io) {
    for (int i = 0; i < 200000; i++) {
        uint8_t s = inb((uint16_t)(io + 7));
        if (!(s & 0x80)) return 1;
    }
    return 0;
}

static int ata_read1(uint16_t io, uint8_t slave, uint32_t lba, uint8_t *buf) {
    if (!ata_wait_bsy(io)) return 0;
    outb((uint16_t)(io + 6), (uint8_t)(0xE0 | (slave << 4) | ((lba >> 24) & 0x0F)));
    outb((uint16_t)(io + 2), 1);
    outb((uint16_t)(io + 3), (uint8_t)(lba & 0xFF));
    outb((uint16_t)(io + 4), (uint8_t)((lba >> 8) & 0xFF));
    outb((uint16_t)(io + 5), (uint8_t)((lba >> 16) & 0xFF));
    outb((uint16_t)(io + 7), 0x20);
    for (int i = 0; i < 200000; i++) {
        uint8_t s = inb((uint16_t)(io + 7));
        if (s & 0x01) return 0;
        if (!(s & 0x80) && (s & 0x08)) { insw(io, buf, 256); return 1; }
    }
    return 0;
}

static int ahci_read1(volatile uint32_t *pr, uint32_t lba, uint8_t *buf) {
    pr[0x10 / 4] = 0xFFFFFFFFU;
    volatile uint8_t *cmd = (volatile uint8_t *)(uintptr_t)AHCI_CTBL;
    mset((void *)(uintptr_t)AHCI_CTBL, 0, 256);
    volatile uint32_t *hdr = (volatile uint32_t *)(uintptr_t)AHCI_CLB;
    hdr[0] = 5 | (1U << 16);
    hdr[1] = 0;
    hdr[2] = AHCI_CTBL;
    hdr[3] = 0;
    cmd[0] = 0x27; cmd[1] = 0x80; cmd[2] = 0x25; cmd[3] = 0;
    cmd[4] = (uint8_t)(lba & 0xFF);
    cmd[5] = (uint8_t)((lba >> 8) & 0xFF);
    cmd[6] = (uint8_t)((lba >> 16) & 0xFF);
    cmd[7] = 0x40;
    cmd[8] = (uint8_t)((lba >> 24) & 0xFF);
    cmd[12] = 1; cmd[13] = 0;
    volatile uint32_t *prdt = (volatile uint32_t *)(uintptr_t)(AHCI_CTBL + 0x80);
    prdt[0] = AHCI_BUF; prdt[1] = 0; prdt[2] = 0; prdt[3] = 511U | (1U << 31);
    pr[0x38 / 4] = 1;
    for (int i = 0; i < 500000; i++) {
        if (!(pr[0x38 / 4] & 1U)) { mcpy(buf, (const void *)(uintptr_t)AHCI_BUF, 512); return 1; }
        if (pr[0x10 / 4] & 0x40000000U) return 0;
    }
    return 0;
}

static int dk_read(uint32_t lba, uint8_t *buf) {
    if (g_dk.is_ahci) return ahci_read1(g_dk.ahci_port, lba, buf);
    return ata_read1(g_dk.io, g_dk.slave, lba, buf);
}

static uint32_t pci_rd(uint8_t b, uint8_t d, uint8_t f, uint8_t off) {
    outl(0xCF8, 0x80000000U | ((uint32_t)b << 16) | ((uint32_t)d << 11) | ((uint32_t)f << 8) | (off & 0xFC));
    return inl(0xCFC);
}

static int pick_mbr_fat_part(const uint8_t *mbr, uint32_t *part_lba_out) {
    int fallback = -1;
    for (int p = 0; p < 4; p++) {
        uint8_t act = mbr[446 + p * 16 + 0];
        uint8_t ty  = mbr[446 + p * 16 + 4];
        uint32_t lba = 0, secs = 0;
        mcpy(&lba, mbr + 446 + p * 16 + 8, 4);
        mcpy(&secs, mbr + 446 + p * 16 + 12, 4);
        if ((ty == 0x0C || ty == 0x0B || ty == 0xEF || ty == 0x06) && lba > 0 && secs > 0) {
            if (act == 0x80) { *part_lba_out = lba; return 1; }
            if (fallback < 0) fallback = (int)lba;
        }
    }
    if (fallback > 0) { *part_lba_out = (uint32_t)fallback; return 1; }
    return 0;
}

static int find_boot_disk(uint32_t *part_lba_out) {
    static const uint16_t ios[2] = { 0x1F0, 0x170 };
    for (int ch = 0; ch < 2; ch++) {
        for (int sl = 0; sl < 2; sl++) {
            g_dk.is_ahci = 0; g_dk.io = ios[ch]; g_dk.slave = (uint8_t)sl;
            if (ata_read1(ios[ch], (uint8_t)sl, 0, g_sec) && g_sec[510] == 0x55 && g_sec[511] == 0xAA) {
                if (pick_mbr_fat_part(g_sec, part_lba_out)) return 1;
            }
        }
    }
    /* AHCI scan */
    for (int b = 0; b < 8; b++) {
        for (int d = 0; d < 32; d++) {
            uint32_t id = pci_rd((uint8_t)b, (uint8_t)d, 0, 0);
            if ((id & 0xFFFF) == 0xFFFF) continue;
            uint32_t cls = pci_rd((uint8_t)b, (uint8_t)d, 0, 8);
            if (((cls >> 16) & 0xFFFF) == 0x0106) {
                uint32_t abar = pci_rd((uint8_t)b, (uint8_t)d, 0, 0x24) & ~0xFU;
                volatile uint32_t *hba = (volatile uint32_t *)(uintptr_t)abar;
                uint32_t pi = hba[3];
                for (int pt = 0; pt < 6; pt++) {
                    if (!(pi & (1U << pt))) continue;
                    volatile uint32_t *pr = (volatile uint32_t *)(uintptr_t)(abar + 0x100 + (uint32_t)pt * 0x80);
                    if ((pr[0x28 / 4] & 0xF) != 3) continue;
                    pr[0x18 / 4] &= ~((1U << 0) | (1U << 4));
                    mset((void *)(uintptr_t)AHCI_CLB, 0, 4096);
                    pr[0] = AHCI_CLB; pr[1] = 0; pr[2] = AHCI_FB; pr[3] = 0;
                    pr[0x18 / 4] |= (1U << 4) | (1U << 0);
                    g_dk.is_ahci = 1; g_dk.ahci_port = pr;
                    if (ahci_read1(pr, 0, g_sec) && g_sec[510] == 0x55 && g_sec[511] == 0xAA) {
                        if (pick_mbr_fat_part(g_sec, part_lba_out)) return 1;
                    }
                }
            }
        }
    }
    return 0;
}

static uint32_t g_part_lba, g_fat_lba, g_data_lba, g_spc, g_root_cl;

static uint32_t next_cl(uint32_t cl) {
    uint32_t sec = g_fat_lba + (cl * 4) / 512;
    uint32_t off = (cl * 4) % 512;
    if (sec != g_fat_cached) {
        if (!dk_read(sec, g_fat_sec)) return 0x0FFFFFFFU;
        g_fat_cached = sec;
    }
    uint32_t v; mcpy(&v, g_fat_sec + off, 4);
    return v & 0x0FFFFFFFU;
}

static int read_cl(uint32_t cl, uint8_t *dst) {
    uint32_t lba = g_data_lba + (cl - 2) * g_spc;
    for (uint32_t i = 0; i < g_spc; i++) if (!dk_read(lba + i, dst + i * 512)) return 0;
    return 1;
}

static uint32_t find_sfn(uint32_t dir_cl, const char sfn11[11], uint32_t *sz_out) {
    uint32_t cl = dir_cl;
    while (cl >= 2 && cl < 0x0FFFFFF8U) {
        if (!read_cl(cl, g_cl)) return 0;
        uint32_t n = (g_spc * 512) / 32;
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t *e = g_cl + i * 32;
            if (e[0] == 0) return 0;
            if (e[0] == 0xE5 || e[11] == 0x0F || (e[11] & 0x08)) continue;
            if (mcmp(e, sfn11, 11) == 0) {
                uint16_t hi, lo; mcpy(&hi, e + 20, 2); mcpy(&lo, e + 26, 2);
                if (sz_out) mcpy(sz_out, e + 28, 4);
                return ((uint32_t)hi << 16) | lo;
            }
        }
        cl = next_cl(cl);
    }
    return 0;
}

typedef struct __attribute__((packed)) {
    uint8_t e_ident[16]; uint16_t e_type, e_machine; uint32_t e_version;
    uint32_t e_entry, e_phoff, e_shoff, e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum;
} Ehdr32;
typedef struct __attribute__((packed)) {
    uint32_t p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align;
} Phdr32;
typedef struct __attribute__((packed)) {
    uint8_t e_ident[16]; uint16_t e_type, e_machine; uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff; uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum;
} Ehdr64;
typedef struct __attribute__((packed)) {
    uint32_t p_type, p_flags;
    uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
} Phdr64;

uint32_t stage2_load_kernel(void *bi) {
    (void)bi;
    if (!find_boot_disk(&g_part_lba)) return 0;
    if (!dk_read(g_part_lba, g_sec)) return 0;
    uint16_t bps; mcpy(&bps, g_sec + 11, 2);
    g_spc = g_sec[13];
    uint16_t rsvd; mcpy(&rsvd, g_sec + 14, 2);
    uint8_t nf = g_sec[16];
    uint32_t fsz; mcpy(&fsz, g_sec + 36, 4);
    mcpy(&g_root_cl, g_sec + 44, 4);
    if (bps != 512 || g_spc == 0 || g_spc > 64) return 0;
    g_fat_lba = g_part_lba + rsvd;
    g_data_lba = g_fat_lba + (uint32_t)nf * fsz;

    uint32_t boot_cl = find_sfn(g_root_cl, "BOOT       ", NULL);
    if (!boot_cl) return 0;
    uint32_t elf_sz = 0;
    uint32_t elf_cl = find_sfn(boot_cl, "NOVAOS  ELF", &elf_sz);
    if (!elf_cl || elf_sz < sizeof(Ehdr32) || elf_sz > 12 * 1024 * 1024) return 0;

    /* Stage raw ELF at 0x400000 (4 MiB), well below 0x1000000 kernel base */
    uint8_t *raw = (uint8_t *)(uintptr_t)0x400000U;
    uint32_t pos = 0, cl = elf_cl, cl_bytes = g_spc * 512;
    while (cl >= 2 && cl < 0x0FFFFFF8U && pos < elf_sz) {
        if (!read_cl(cl, raw + pos)) return 0;
        pos += cl_bytes;
        cl = next_cl(cl);
    }

    const Ehdr64 *eh = (const Ehdr64 *)raw;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') return 0;
    if (eh->e_ident[4] == 1 /* ELFCLASS32 */) {
        const Ehdr32 *eh32 = (const Ehdr32 *)raw;
        const Phdr32 *ph32 = (const Phdr32 *)(raw + eh32->e_phoff);
        for (uint16_t i = 0; i < eh32->e_phnum; i++) {
            if (ph32[i].p_type != 1) continue;
            uint8_t *dst = (uint8_t *)(uintptr_t)ph32[i].p_paddr;
            mcpy(dst, raw + ph32[i].p_offset, ph32[i].p_filesz);
            if (ph32[i].p_memsz > ph32[i].p_filesz) {
                mset(dst + ph32[i].p_filesz, 0, ph32[i].p_memsz - ph32[i].p_filesz);
            }
        }
        return eh32->e_entry;
    }
    const Phdr64 *ph = (const Phdr64 *)(raw + (uint32_t)eh->e_phoff);
    for (uint16_t i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != 1) continue;
        uint8_t *dst = (uint8_t *)(uintptr_t)(uint32_t)ph[i].p_paddr;
        mcpy(dst, raw + (uint32_t)ph[i].p_offset, (uint32_t)ph[i].p_filesz);
        if (ph[i].p_memsz > ph[i].p_filesz) {
            mset(dst + (uint32_t)ph[i].p_filesz, 0, (uint32_t)(ph[i].p_memsz - ph[i].p_filesz));
        }
    }
    return (uint32_t)eh->e_entry;
}
