#include "nova_disk.h"
#include "nova_arch.h"

#define MAX_DISKS 8
static NovaDiskDev g_disks[MAX_DISKS];
static int g_disk_cnt = 0;

static uint8_t *g_ramdisk = NULL;
static uint64_t g_ramdisk_sectors = 0;

void ramdisk_init(void *mem_base, uint64_t size_bytes) {
    g_ramdisk = (uint8_t *)mem_base;
    g_ramdisk_sectors = size_bytes / 512ULL;
    serial_printf("[DISK] RamDisk ready: %llu MiB (%llu sectors)\n",
                  (unsigned long long)(size_bytes >> 20), (unsigned long long)g_ramdisk_sectors);
}

bool ramdisk_active(void) { return g_ramdisk != NULL && g_ramdisk_sectors > 0; }

/* ---------------- ATA PIO (IDE) ---------------- */
static bool ata_wait_not_bsy(uint16_t io) {
    for (int i = 0; i < 200000; i++) {
        uint8_t st = inb(io + 7);
        if (st == 0xFF) return false;
        if (!(st & 0x80)) return true;
    }
    return false;
}

static bool ata_wait_drq(uint16_t io) {
    for (int i = 0; i < 200000; i++) {
        uint8_t st = inb(io + 7);
        if (st & 0x01 || st & 0x20) return false;
        if (!(st & 0x80) && (st & 0x08)) return true;
    }
    return false;
}

static void ata_swap_str(char *dst, const uint16_t *words, int nwords) {
    int p = 0;
    for (int i = 0; i < nwords; i++) {
        dst[p++] = (char)(words[i] >> 8);
        dst[p++] = (char)(words[i] & 0xFF);
    }
    dst[p] = '\0';
    while (p > 0 && (dst[p - 1] == ' ' || dst[p - 1] == '\0')) dst[--p] = '\0';
}

static void ata_probe_channel(uint16_t io, uint16_t ctrl, uint8_t slave) {
    if (g_disk_cnt >= MAX_DISKS) return;
    outb(io + 6, (uint8_t)(0xA0 | (slave << 4)));
    for (int i = 0; i < 4; i++) inb(ctrl);
    if (inb(io + 7) == 0xFF) return;
    outb(io + 2, 0); outb(io + 3, 0); outb(io + 4, 0); outb(io + 5, 0);
    outb(io + 7, 0xEC); /* IDENTIFY */
    uint8_t st = inb(io + 7);
    if (st == 0 || st == 0xFF) return;
    if (!ata_wait_not_bsy(io)) return;
    uint8_t lba_mid = inb(io + 4), lba_hi = inb(io + 5);
    if (lba_mid != 0 || lba_hi != 0) return; /* ATAPI / SATA signature skipped here */
    if (!ata_wait_drq(io)) return;

    uint16_t id[256];
    for (int i = 0; i < 256; i++) id[i] = inw(io);

    uint64_t secs = 0;
    if (id[83] & (1 << 10)) {
        secs = (uint64_t)id[100] | ((uint64_t)id[101] << 16) |
               ((uint64_t)id[102] << 32) | ((uint64_t)id[103] << 48);
    } else {
        secs = (uint64_t)id[60] | ((uint64_t)id[61] << 16);
    }
    if (secs < 2048) return;

    NovaDiskDev *d = &g_disks[g_disk_cnt];
    memset(d, 0, sizeof(*d));
    d->id = g_disk_cnt;
    d->type = DISK_TYPE_IDE;
    d->sectors = secs;
    d->size_mb = (secs * 512ULL) >> 20;
    d->io_base = io;
    d->ctrl_base = ctrl;
    d->slave = slave;
    d->mult_sectors = 1;
    uint8_t max_m = (uint8_t)(id[47] & 0xFF);
    if (max_m > 16) max_m = 16;
    if (max_m >= 2) {
        outb(io + 6, (uint8_t)(0xA0 | (slave << 4)));
        outb(io + 2, max_m);
        outb(io + 7, 0xC6); /* SET MULTIPLE MODE */
        if (ata_wait_not_bsy(io) && !(inb(io + 7) & 0x01)) {
            d->mult_sectors = max_m;
        }
    }
    ata_swap_str(d->model, &id[27], 20);
    snprintf(d->dev_name, sizeof(d->dev_name), "/dev/sd%c", 'a' + g_disk_cnt);
    serial_printf("[DISK] IDE %s: %s (%llu MB, mult=%u)\n", d->dev_name, d->model,
                  (unsigned long long)d->size_mb, d->mult_sectors);
    g_disk_cnt++;
}

static bool ide_rw(const NovaDiskDev *d, uint64_t lba, uint32_t count, void *buf, bool write) {
    uint16_t io = d->io_base;
    uint8_t *p = (uint8_t *)buf;
    uint32_t mult = (d->mult_sectors >= 2) ? d->mult_sectors : 1;
    uint8_t cmd = (mult >= 2) ? (write ? 0x39 : 0x29) : (write ? 0x34 : 0x24);
    while (count > 0) {
        uint32_t chunk = (count > 128) ? 128 : count;
        if (!ata_wait_not_bsy(io)) return false;
        outb(io + 6, (uint8_t)(0x40 | (d->slave << 4)));
        outb(io + 2, (uint8_t)((chunk >> 8) & 0xFF));
        outb(io + 3, (uint8_t)((lba >> 24) & 0xFF));
        outb(io + 4, (uint8_t)((lba >> 32) & 0xFF));
        outb(io + 5, (uint8_t)((lba >> 40) & 0xFF));
        outb(io + 2, (uint8_t)(chunk & 0xFF));
        outb(io + 3, (uint8_t)(lba & 0xFF));
        outb(io + 4, (uint8_t)((lba >> 8) & 0xFF));
        outb(io + 5, (uint8_t)((lba >> 16) & 0xFF));
        outb(io + 7, cmd);
        uint32_t s = 0;
        while (s < chunk) {
            uint32_t blk = chunk - s;
            if (blk > mult) blk = mult;
            if (!ata_wait_drq(io)) return false;
            void *ptr = p;
            uint32_t words = blk * 256U;
            if (write) {
                __asm__ volatile("rep outsw" : "+S"(ptr), "+c"(words) : "d"(io) : "memory");
            } else {
                __asm__ volatile("rep insw" : "+D"(ptr), "+c"(words) : "d"(io) : "memory");
            }
            p += blk * 512U;
            s += blk;
        }
        if (write) {
            ata_wait_not_bsy(io);
        }
        lba += chunk;
        count -= chunk;
    }
    return true;
}

/* ---------------- AHCI SATA HBA ---------------- */
typedef volatile struct __attribute__((packed)) {
    uint32_t clb, clbu, fb, fbu, is, ie, cmd, rsv0;
    uint32_t tfd, sig, ssts, sctl, serr, sact, ci, sntf, fbs;
    uint32_t rsv1[11], vendor[4];
} HbaPort;

typedef volatile struct __attribute__((packed)) {
    uint32_t cap, ghc, is, pi, vs, ccc_ctl, ccc_pts, em_loc, em_ctl, cap2, bohc;
    uint8_t  rsv[0xA0 - 0x2C];
    uint8_t  vendor[0x100 - 0xA0];
    HbaPort  ports[32];
} HbaMem;

typedef struct __attribute__((packed)) {
    uint8_t  cfl:5, a:1, w:1, p:1;
    uint8_t  r:1, b:1, c:1, rsv0:1, pmp:4;
    uint16_t prdtl;
    volatile uint32_t prdbc;
    uint32_t ctba, ctbau, rsv1[4];
} HbaCmdHdr;

typedef struct __attribute__((packed)) {
    uint32_t dba, dbau, rsv0, dbc;
} HbaPrdt;

typedef struct __attribute__((packed)) {
    uint8_t cfis[64];
    uint8_t acmd[16];
    uint8_t rsv[48];
    HbaPrdt prdt[1];
} HbaCmdTbl;

typedef struct __attribute__((packed)) {
    uint8_t fis_type, pmport_c, command, featurel;
    uint8_t lba0, lba1, lba2, device;
    uint8_t lba3, lba4, lba5, featureh;
    uint8_t countl, counth, icc, control;
    uint8_t rsv[4];
} FisRegH2D;

static void *ahci_alloc_aligned(size_t sz, size_t align) {
    uint8_t *raw = calloc(1, sz + align + 16);
    uintptr_t a = ((uintptr_t)raw + align - 1) & ~(uintptr_t)(align - 1);
    return (void *)a;
}

typedef struct {
    HbaPort *port;
    HbaCmdHdr *cmd_list;
    HbaCmdTbl *cmd_tbl;
    uint8_t *bounce;
} AhciSlotCtx;

static AhciSlotCtx g_ahci_ctx[MAX_DISKS];

static void ahci_stop_cmd(HbaPort *p) {
    p->cmd &= ~0x0001U; /* ST */
    p->cmd &= ~0x0010U; /* FRE */
    for (int i = 0; i < 100000; i++) {
        if (!(p->cmd & 0x4000U) && !(p->cmd & 0x8000U)) break;
    }
}

static void ahci_start_cmd(HbaPort *p) {
    for (int i = 0; i < 100000 && (p->cmd & 0x8000U); i++) {}
    p->cmd |= 0x0010U; /* FRE */
    p->cmd |= 0x0001U; /* ST */
}

static bool ahci_exec(AhciSlotCtx *ctx, uint8_t cmd, uint64_t lba, uint16_t sectors, void *buf, bool write) {
    HbaPort *p = ctx->port;
    p->is = 0xFFFFFFFFU;
    for (int i = 0; i < 200000 && ((p->tfd & 0x88U) != 0); i++) {}
    if ((p->tfd & 0x88U) != 0) return false;

    uint32_t bytes = (uint32_t)sectors * 512U;
    if (write && buf && bytes) memcpy(ctx->bounce, buf, bytes);

    HbaCmdHdr *h = &ctx->cmd_list[0];
    memset((void *)h, 0, sizeof(*h));
    h->cfl = sizeof(FisRegH2D) / 4;
    h->w = write ? 1 : 0;
    h->prdtl = (bytes > 0) ? 1 : 0;
    h->ctba = (uint32_t)(uint64_t)(uintptr_t)ctx->cmd_tbl;
    h->ctbau = 0;

    HbaCmdTbl *tbl = ctx->cmd_tbl;
    memset(tbl, 0, sizeof(*tbl));
    if (bytes > 0) {
        tbl->prdt[0].dba = (uint32_t)(uint64_t)(uintptr_t)ctx->bounce;
        tbl->prdt[0].dbau = 0;
        tbl->prdt[0].dbc = (bytes - 1) | (1U << 31);
    }

    FisRegH2D *fis = (FisRegH2D *)tbl->cfis;
    fis->fis_type = 0x27; /* Reg H2D */
    fis->pmport_c = 0x80; /* Command */
    fis->command  = cmd;
    fis->device   = (cmd == 0xEC || cmd == 0xEA) ? 0 : (1U << 6); /* LBA mode */
    fis->lba0     = (uint8_t)(lba & 0xFF);
    fis->lba1     = (uint8_t)((lba >> 8) & 0xFF);
    fis->lba2     = (uint8_t)((lba >> 16) & 0xFF);
    fis->lba3     = (uint8_t)((lba >> 24) & 0xFF);
    fis->lba4     = (uint8_t)((lba >> 32) & 0xFF);
    fis->lba5     = (uint8_t)((lba >> 40) & 0xFF);
    fis->countl   = (uint8_t)(sectors & 0xFF);
    fis->counth   = (uint8_t)((sectors >> 8) & 0xFF);

    p->ci = 1U;
    for (int i = 0; i < 2000000; i++) {
        if ((p->ci & 1U) == 0) break;
        if (p->is & (1U << 30)) return false;
    }
    if (p->ci & 1U || (p->is & (1U << 30))) return false;
    if (!write && buf && bytes) memcpy(buf, ctx->bounce, bytes);
    return true;
}

static void ahci_probe_controller(const NovaPciDev *pci) {
    uint32_t abar = pci->bar[5] & ~0xFU;
    if (!abar) return;
    /* Enable PCI memory space & bus master */
    uint32_t cmd = pci_read32(pci->bus, pci->slot, pci->func, 0x04);
    pci_write32(pci->bus, pci->slot, pci->func, 0x04, cmd | 0x06U);

    HbaMem *hba = (HbaMem *)(uintptr_t)abar;
    hba->ghc |= (1U << 31); /* AE = AHCI Enable */
    uint32_t pi = hba->pi;
    for (int port = 0; port < 32 && g_disk_cnt < MAX_DISKS; port++) {
        if (!(pi & (1U << port))) continue;
        HbaPort *hp = &hba->ports[port];
        uint32_t ssts = hp->ssts;
        if ((ssts & 0x0FU) != 3U) continue; /* Device present & phy ok */
        if (((ssts >> 8) & 0x0FU) != 1U) continue; /* Active */
        if (hp->sig != 0x00000101U) continue; /* SATA drive only (skip ATAPI 0xEB140101) */

        ahci_stop_cmd(hp);
        HbaCmdHdr *cl = (HbaCmdHdr *)ahci_alloc_aligned(1024, 1024);
        uint8_t   *fb = (uint8_t *)ahci_alloc_aligned(256, 256);
        HbaCmdTbl *ct = (HbaCmdTbl *)ahci_alloc_aligned(sizeof(HbaCmdTbl) + 256, 128);
        uint8_t   *bnc = (uint8_t *)ahci_alloc_aligned(65536, 4096);
        hp->clb  = (uint32_t)(uint64_t)(uintptr_t)cl; hp->clbu = 0;
        hp->fb   = (uint32_t)(uint64_t)(uintptr_t)fb; hp->fbu = 0;
        hp->serr = 0xFFFFFFFFU;
        ahci_start_cmd(hp);

        AhciSlotCtx *ctx = &g_ahci_ctx[g_disk_cnt];
        ctx->port = hp; ctx->cmd_list = cl; ctx->cmd_tbl = ct; ctx->bounce = bnc;

        uint16_t id[256];
        if (!ahci_exec(ctx, 0xEC /* IDENTIFY */, 0, 1, id, false)) continue;
        uint64_t secs = 0;
        if (id[83] & (1 << 10)) {
            secs = (uint64_t)id[100] | ((uint64_t)id[101] << 16) |
                   ((uint64_t)id[102] << 32) | ((uint64_t)id[103] << 48);
        } else {
            secs = (uint64_t)id[60] | ((uint64_t)id[61] << 16);
        }
        if (secs < 2048) continue;

        NovaDiskDev *d = &g_disks[g_disk_cnt];
        memset(d, 0, sizeof(*d));
        d->id = g_disk_cnt;
        d->type = DISK_TYPE_AHCI;
        d->sectors = secs;
        d->size_mb = (secs * 512ULL) >> 20;
        d->ahci_port = (uint8_t)port;
        d->ahci_abar = abar;
        ata_swap_str(d->model, &id[27], 20);
        snprintf(d->dev_name, sizeof(d->dev_name), "/dev/sd%c", 'a' + g_disk_cnt);
        serial_printf("[DISK] AHCI %s (port %d): %s (%llu MB)\n",
                      d->dev_name, port, d->model, (unsigned long long)d->size_mb);
        g_disk_cnt++;
    }
}

int disk_init(void) {
    g_disk_cnt = 0;
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    for (int i = 0; i < nd; i++) {
        if (devs[i].class_code == 0x01 && devs[i].subclass == 0x06) {
            ahci_probe_controller(&devs[i]);
        }
    }
    /* Also probe Legacy IDE Primary & Secondary channels */
    ata_probe_channel(0x1F0, 0x3F6, 0);
    ata_probe_channel(0x1F0, 0x3F6, 1);
    ata_probe_channel(0x170, 0x376, 0);
    ata_probe_channel(0x170, 0x376, 1);
    serial_printf("[DISK] Total physical/virtual disks detected: %d\n", g_disk_cnt);
    return g_disk_cnt;
}

int disk_count(void) { return g_disk_cnt; }

const NovaDiskDev *disk_get(int idx) {
    if (idx < 0 || idx >= g_disk_cnt) return NULL;
    return &g_disks[idx];
}

bool disk_read(int idx, uint64_t lba, uint32_t count, void *buf) {
    if (idx == -1) {
        if (!g_ramdisk || lba + count > g_ramdisk_sectors) return false;
        memcpy(buf, g_ramdisk + lba * 512ULL, (size_t)count * 512ULL);
        return true;
    }
    if (idx < 0 || idx >= g_disk_cnt) return false;
    const NovaDiskDev *d = &g_disks[idx];
    if (lba + count > d->sectors) return false;
    if (d->type == DISK_TYPE_IDE) return ide_rw(d, lba, count, buf, false);
    if (d->type == DISK_TYPE_AHCI) {
        uint8_t *p = (uint8_t *)buf;
        while (count > 0) {
            uint16_t ch = (count > 128) ? 128 : (uint16_t)count;
            if (!ahci_exec(&g_ahci_ctx[idx], 0x25 /* READ DMA EXT */, lba, ch, p, false)) return false;
            p += (size_t)ch * 512ULL;
            lba += ch;
            count -= ch;
        }
        return true;
    }
    return false;
}

bool disk_write(int idx, uint64_t lba, uint32_t count, const void *buf) {
    if (idx == -1) {
        if (!g_ramdisk || lba + count > g_ramdisk_sectors) return false;
        memcpy(g_ramdisk + lba * 512ULL, buf, (size_t)count * 512ULL);
        return true;
    }
    if (idx < 0 || idx >= g_disk_cnt) return false;
    const NovaDiskDev *d = &g_disks[idx];
    if (lba + count > d->sectors) return false;
    if (d->type == DISK_TYPE_IDE) return ide_rw(d, lba, count, (void *)buf, true);
    if (d->type == DISK_TYPE_AHCI) {
        const uint8_t *p = (const uint8_t *)buf;
        while (count > 0) {
            uint16_t ch = (count > 128) ? 128 : (uint16_t)count;
            if (!ahci_exec(&g_ahci_ctx[idx], 0x35 /* WRITE DMA EXT */, lba, ch, (void *)p, true)) return false;
            p += (size_t)ch * 512ULL;
            lba += ch;
            count -= ch;
        }
        ahci_exec(&g_ahci_ctx[idx], 0xEA /* FLUSH CACHE EXT */, 0, 0, NULL, false);
        return true;
    }
    return false;
}

void disk_flush(int idx) {
    if (idx >= 0 && idx < g_disk_cnt && g_disks[idx].type == DISK_TYPE_AHCI) {
        ahci_exec(&g_ahci_ctx[idx], 0xEA, 0, 0, NULL, false);
    }
}
