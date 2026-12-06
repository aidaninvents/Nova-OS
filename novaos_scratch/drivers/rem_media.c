#include "nova_media.h"
#include "nova_arch.h"
#include "nova_disk.h"

/* ============================================================================
 * 1. ATAPI Optical CD/DVD Driver (IDE 0x1F0/0x170 PACKET + ISO9660)
 * ============================================================================ */
typedef struct {
    bool     present;
    uint16_t io;
    uint16_t ctrl;
    uint8_t  slave;
    char     vol_label[36];
    uint32_t root_lba;
    uint32_t root_sz;
} AtapiDvd;

static AtapiDvd g_dvd = {0};

static bool atapi_wait_drq(uint16_t io) {
    for (int i = 0; i < 200000; i++) {
        uint8_t st = inb(io + 7);
        if (st & 0x01) return false;
        if (!(st & 0x80) && (st & 0x08)) return true;
    }
    return false;
}

static bool atapi_probe_unit(uint16_t io, uint16_t ctrl, uint8_t slave) {
    outb(io + 6, (uint8_t)(0xA0U | (slave << 4)));
    for (int i = 0; i < 8; i++) inb(ctrl);
    outb(io + 2, 0); outb(io + 3, 0); outb(io + 4, 0); outb(io + 5, 0);
    outb(io + 7, 0xA1); /* IDENTIFY PACKET DEVICE */
    uint8_t st = inb(io + 7);
    if (st == 0 || st == 0xFF) return false;
    for (int w = 0; w < 50000; w++) {
        st = inb(io + 7);
        if (st & 0x01) return false;
        if (!(st & 0x80) && (st & 0x08)) break;
    }
    if (inb(io + 7) & 0x01) return false;
    if (!(inb(io + 7) & 0x08)) return false;
    uint16_t id[256];
    for (int i = 0; i < 256; i++) id[i] = inw(io);
    return (id[0] & 0xC000U) == 0x8000U;
}

static bool atapi_read_sector(uint32_t lba, void *buf2048) {
    if (!g_dvd.present) return false;
    uint16_t io = g_dvd.io;
    outb(io + 6, (uint8_t)(g_dvd.slave << 4));
    for (int i = 0; i < 4; i++) inb(g_dvd.ctrl);
    outb(io + 1, 0x00);       /* PIO mode */
    outb(io + 4, 2048 & 0xFF);
    outb(io + 5, (2048 >> 8) & 0xFF);
    outb(io + 7, 0xA0);       /* PACKET */
    if (!atapi_wait_drq(io)) return false;

    uint8_t cdb[12] = {0};
    cdb[0] = 0x28; /* SCSI READ(10) */
    cdb[2] = (uint8_t)(lba >> 24);
    cdb[3] = (uint8_t)(lba >> 16);
    cdb[4] = (uint8_t)(lba >> 8);
    cdb[5] = (uint8_t)(lba & 0xFF);
    cdb[8] = 1;    /* 1 sector = 2048 bytes */
    for (int i = 0; i < 6; i++) {
        uint16_t w = (uint16_t)cdb[i * 2] | ((uint16_t)cdb[i * 2 + 1] << 8);
        outw(io, w);
    }

    for (int i = 0; i < 200000; i++) {
        uint8_t st = inb(io + 7);
        if (st & 0x01) return false;
        if (!(st & 0x80)) {
            if (st & 0x08) break;
            return false;
        }
    }
    uint16_t *dst = (uint16_t *)buf2048;
    for (int i = 0; i < 1024; i++) dst[i] = inw(io);
    return true;
}

static void dvd_probe(void) {
    memset(&g_dvd, 0, sizeof(g_dvd));
    static const struct { uint16_t io, ctrl; uint8_t sl; } ch[4] = {
        {0x1F0, 0x3F6, 1}, {0x170, 0x376, 0}, {0x170, 0x376, 1}, {0x1F0, 0x3F6, 0}
    };
    uint8_t pvd[2048];
    for (int i = 0; i < 4; i++) {
        if (!atapi_probe_unit(ch[i].io, ch[i].ctrl, ch[i].sl)) continue;
        g_dvd.present = true; g_dvd.io = ch[i].io; g_dvd.ctrl = ch[i].ctrl; g_dvd.slave = ch[i].sl;
        for (int sec = 16; sec < 24; sec++) {
            if (!atapi_read_sector((uint32_t)sec, pvd)) break;
            if (pvd[0] == 1 && memcmp(pvd + 1, "CD001", 5) == 0) {
                memcpy(g_dvd.vol_label, pvd + 40, 32);
                g_dvd.vol_label[32] = '\0';
                for (int k = 31; k >= 0 && g_dvd.vol_label[k] == ' '; k--) g_dvd.vol_label[k] = '\0';
                /* Root directory record starts at PVD offset 156 */
                memcpy(&g_dvd.root_lba, pvd + 156 + 2, 4);
                memcpy(&g_dvd.root_sz,  pvd + 156 + 10, 4);
                serial_printf("[DVD] ATAPI ISO9660 mounted '%s' root_lba=%u\n", g_dvd.vol_label, g_dvd.root_lba);
                return;
            }
            if (pvd[0] == 255) break;
        }
        g_dvd.present = false;
    }
}

static void iso_extract_rr_nm(const uint8_t *rec, uint8_t rec_len, uint8_t id_len, char *out, size_t osz) {
    out[0] = '\0';
    uint32_t sua = 33U + id_len + ((id_len & 1U) == 0 ? 1U : 0U);
    if (sua >= rec_len) return;
    size_t pos = 0;
    uint32_t p = sua;
    while (p + 4U <= rec_len) {
        uint8_t s0 = rec[p], s1 = rec[p + 1], elen = rec[p + 2];
        if (elen < 4U || p + elen > rec_len) break;
        if (s0 == 'N' && s1 == 'M' && elen > 5U) {
            uint8_t nflags = rec[p + 4];
            if ((nflags & 0x06U) == 0) {
                for (uint32_t k = 5U; k < elen && pos + 1U < osz; k++) {
                    out[pos++] = (char)rec[p + k];
                }
                out[pos] = '\0';
                if ((nflags & 0x01U) == 0) break;
            }
        }
        p += elen;
    }
}

static int iso_parse_dir(uint32_t lba, uint32_t sz, const char *prefix, NovaMediaFile *out, int max_n) {
    if (!g_dvd.present || !lba || !sz) return 0;
    uint32_t secs = (sz + 2047U) / 2048U;
    if (secs > 16) secs = 16;
    uint8_t secbuf[2048];
    int cnt = 0;
    for (uint32_t s = 0; s < secs && cnt < max_n; s++) {
        if (!atapi_read_sector(lba + s, secbuf)) break;
        uint32_t pos = 0;
        while (pos < 2048 && cnt < max_n) {
            uint8_t rec_len = secbuf[pos];
            if (rec_len == 0) break;
            uint32_t ext_lba = 0, ext_sz = 0;
            memcpy(&ext_lba, secbuf + pos + 2, 4);
            memcpy(&ext_sz,  secbuf + pos + 10, 4);
            uint8_t flags = secbuf[pos + 25];
            uint8_t id_len = secbuf[pos + 32];
            if (pos + 33 + id_len <= 2048 && id_len > 0) {
                char nm[96];
                /* Skip '.' (0x00) and '..' (0x01) */
                if (!(id_len == 1 && (secbuf[pos + 33] == 0 || secbuf[pos + 33] == 1))) {
                    iso_extract_rr_nm(secbuf + pos, rec_len, id_len, nm, sizeof(nm));
                    if (!nm[0]) {
                        int nl = id_len < 95 ? id_len : 95;
                        memcpy(nm, secbuf + pos + 33, (size_t)nl);
                        nm[nl] = '\0';
                        char *sc = strchr(nm, ';');
                        if (sc) *sc = '\0';
                        int ln = (int)strlen(nm);
                        if (ln > 0 && nm[ln - 1] == '.') nm[ln - 1] = '\0';
                    }
                    NovaMediaFile *f = &out[cnt++];
                    memset(f, 0, sizeof(*f));
                    snprintf(f->name, sizeof(f->name), "%s", nm);
                    if (prefix && *prefix) snprintf(f->path, sizeof(f->path), "%s/%s", prefix, nm);
                    else snprintf(f->path, sizeof(f->path), "%s", nm);
                    f->is_dir = (flags & 0x02) != 0;
                    f->size   = ext_sz;
                    (void)ext_lba;
                }
            }
            pos += rec_len;
        }
    }
    return cnt;
}

static bool iso_find_file(uint32_t dir_lba, uint32_t dir_sz, const char *name, uint32_t *out_lba, uint32_t *out_sz, bool *out_dir) {
    uint32_t secs = (dir_sz + 2047U) / 2048U;
    if (secs > 16) secs = 16;
    uint8_t secbuf[2048];
    for (uint32_t s = 0; s < secs; s++) {
        if (!atapi_read_sector(dir_lba + s, secbuf)) break;
        uint32_t pos = 0;
        while (pos < 2048) {
            uint8_t rec_len = secbuf[pos];
            if (rec_len == 0) break;
            uint8_t id_len = secbuf[pos + 32];
            if (pos + 33 + id_len <= 2048 && id_len > 0 &&
                !(id_len == 1 && (secbuf[pos + 33] == 0 || secbuf[pos + 33] == 1))) {
                char nm[96], rr[96];
                iso_extract_rr_nm(secbuf + pos, rec_len, id_len, rr, sizeof(rr));
                int nl = id_len < 95 ? id_len : 95;
                memcpy(nm, secbuf + pos + 33, (size_t)nl); nm[nl] = '\0';
                char *sc = strchr(nm, ';'); if (sc) *sc = '\0';
                int ln = (int)strlen(nm); if (ln > 0 && nm[ln - 1] == '.') nm[ln - 1] = '\0';
                if ((rr[0] && strcasecmp(rr, name) == 0) || strcasecmp(nm, name) == 0) {
                    memcpy(out_lba, secbuf + pos + 2, 4);
                    memcpy(out_sz,  secbuf + pos + 10, 4);
                    if (out_dir) *out_dir = (secbuf[pos + 25] & 0x02) != 0;
                    return true;
                }
            }
            pos += rec_len;
        }
    }
    return false;
}

/* ============================================================================
 * 2. 1.44 MB Floppy Disk Controller (82077AA 0x3F0 + ISA DMA Ch 2 @ 0x8000)
 * ============================================================================ */
#define FDC_DOR  0x3F2
#define FDC_MSR  0x3F4
#define FDC_FIFO 0x3F5
#define FDC_CCR  0x3F7
#define FDC_DMA_PHYS 0x8000U

static bool g_fdc_present = false;
static uint8_t *const g_fdc_dma = (uint8_t *)(uintptr_t)FDC_DMA_PHYS;

static bool fdc_wait_rw(bool write_mode) {
    for (int i = 0; i < 100000; i++) {
        uint8_t msr = inb(FDC_MSR);
        if (msr & 0x80U) {
            bool dio = (msr & 0x40U) != 0;
            if ((write_mode && !dio) || (!write_mode && dio)) return true;
        }
    }
    return false;
}
static bool fdc_cmd(uint8_t b) {
    if (!fdc_wait_rw(true)) return false;
    outb(FDC_FIFO, b);
    return true;
}
static int fdc_res(void) {
    if (!fdc_wait_rw(false)) return -1;
    return (int)inb(FDC_FIFO);
}

static void fdc_dma_read512(void) {
    outb(0x0A, 0x06); /* Mask DMA2 */
    outb(0x0C, 0xFF); /* Reset flip-flop */
    outb(0x04, (uint8_t)(FDC_DMA_PHYS & 0xFF));
    outb(0x04, (uint8_t)((FDC_DMA_PHYS >> 8) & 0xFF));
    outb(0x81, (uint8_t)((FDC_DMA_PHYS >> 16) & 0xFF));
    outb(0x0C, 0xFF);
    outb(0x05, (511) & 0xFF);
    outb(0x05, (511 >> 8) & 0xFF);
    outb(0x0B, 0x46); /* Single, Write-to-mem, Ch 2 */
    outb(0x0A, 0x02); /* Unmask DMA2 */
}

static bool fdc_read_lba(uint32_t lba, void *out512) {
    if (!g_fdc_present || lba >= 2880) return false;
    uint32_t cyl = lba / 36;
    uint32_t rem = lba % 36;
    uint32_t head = rem / 18;
    uint32_t sec = (rem % 18) + 1;

    outb(FDC_DOR, 0x1C); /* Motor A on, DMA+reset off */
    outb(FDC_CCR, 0x00); /* 500 kbps */
    sleep_ms(5);

    /* Seek */
    fdc_cmd(0x0F);
    fdc_cmd((uint8_t)((head << 2) | 0));
    fdc_cmd((uint8_t)cyl);
    sleep_ms(12);
    fdc_cmd(0x08); (void)fdc_res(); (void)fdc_res();

    memset(g_fdc_dma, 0, 512);
    fdc_dma_read512();
    fdc_cmd(0x46 | 0x80); /* READ DATA MT+MFM */
    fdc_cmd((uint8_t)((head << 2) | 0));
    fdc_cmd((uint8_t)cyl);
    fdc_cmd((uint8_t)head);
    fdc_cmd((uint8_t)sec);
    fdc_cmd(2);  /* 512 B */
    fdc_cmd(18); /* EOT */
    fdc_cmd(0x1B);
    fdc_cmd(0xFF);

    sleep_ms(20);
    for (int i = 0; i < 7; i++) (void)fdc_res();
    memcpy(out512, g_fdc_dma, 512);
    return true;
}

static void fdc_probe(void) {
    g_fdc_present = false;
    outb(0x70, 0x10);
    uint8_t cmos = inb(0x71);
    if ((cmos >> 4) == 0) return;

    /* Controller reset + Specify + Recalibrate */
    outb(FDC_DOR, 0x00);
    sleep_ms(5);
    outb(FDC_DOR, 0x0C);
    sleep_ms(10);
    for (int i = 0; i < 4; i++) { fdc_cmd(0x08); (void)fdc_res(); (void)fdc_res(); }
    fdc_cmd(0x03); fdc_cmd(0xDF); fdc_cmd(0x02); /* SPECIFY */
    outb(FDC_DOR, 0x1C);
    sleep_ms(15);
    fdc_cmd(0x07); fdc_cmd(0x00); /* RECALIBRATE */
    sleep_ms(25);
    fdc_cmd(0x08); (void)fdc_res(); (void)fdc_res();

    g_fdc_present = true;
    uint8_t boot[512];
    if (!fdc_read_lba(0, boot) || boot[510] != 0x55 || boot[511] != 0xAA) {
        g_fdc_present = false;
        outb(FDC_DOR, 0x0C);
        return;
    }
    serial_printf("[FDC] 1.44 MB Floppy A: detected (FAT12 BPB ok)\n");
}

static void vfat_lfn_piece(const uint8_t *de, char lfn_buf[128]) {
    uint8_t ord = de[0] & 0x1FU;
    if (ord == 0 || ord > 9) return;
    if (de[0] & 0x40U) memset(lfn_buf, 0, 128);
    int base = (ord - 1) * 13;
    static const uint8_t offs[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    for (int j = 0; j < 13; j++) {
        if (base + j >= 127) break;
        uint16_t ch = (uint16_t)de[offs[j]] | ((uint16_t)de[offs[j] + 1] << 8);
        if (ch == 0 || ch == 0xFFFFU) break;
        lfn_buf[base + j] = (ch < 128) ? (char)ch : '_';
    }
}

static void fat_short_name(const uint8_t *de, char *out, size_t max) {
    size_t k = 0;
    for (int j = 0; j < 8 && de[j] != ' ' && k + 1 < max; j++) out[k++] = (char)de[j];
    if (de[8] != ' ' && k + 1 < max) {
        out[k++] = '.';
        for (int j = 8; j < 11 && de[j] != ' ' && k + 1 < max; j++) out[k++] = (char)de[j];
    }
    out[k] = '\0';
}

static int fat12_list_root(NovaMediaFile *out, int max_n) {
    uint8_t bpb[512];
    if (!fdc_read_lba(0, bpb)) return 0;
    uint16_t res = 1; memcpy(&res, bpb + 14, 2);
    uint8_t nfats = bpb[16];
    uint16_t root_ents = 224; memcpy(&root_ents, bpb + 17, 2);
    uint16_t fatsz = 9; memcpy(&fatsz, bpb + 22, 2);
    uint32_t root_lba = res + (uint32_t)nfats * fatsz;
    uint32_t root_secs = ((uint32_t)root_ents * 32U + 511U) / 512U;

    int cnt = 0;
    uint8_t sec[512];
    char lfn[128] = {0};
    for (uint32_t s = 0; s < root_secs && cnt < max_n; s++) {
        if (!fdc_read_lba(root_lba + s, sec)) break;
        for (int i = 0; i < 16 && cnt < max_n; i++) {
            const uint8_t *de = sec + i * 32;
            if (de[0] == 0x00) return cnt;
            if (de[0] == 0xE5) { lfn[0] = '\0'; continue; }
            if (de[11] == 0x0F) { vfat_lfn_piece(de, lfn); continue; }
            if (de[11] & 0x08) { lfn[0] = '\0'; continue; }
            char nm[96];
            if (lfn[0]) snprintf(nm, sizeof(nm), "%s", lfn);
            else fat_short_name(de, nm, sizeof(nm));
            lfn[0] = '\0';
            NovaMediaFile *f = &out[cnt++];
            memset(f, 0, sizeof(*f));
            snprintf(f->name, sizeof(f->name), "%s", nm);
            snprintf(f->path, sizeof(f->path), "%s", nm);
            f->is_dir = (de[11] & 0x10) != 0;
            memcpy(&f->size, de + 28, 4);
        }
    }
    return cnt;
}

static bool fat12_read_file(const char *target, uint8_t **data_out, size_t *sz_out) {
    uint8_t bpb[512];
    if (!fdc_read_lba(0, bpb)) return false;
    uint16_t res = 1; memcpy(&res, bpb + 14, 2);
    uint8_t nfats = bpb[16], spc = bpb[13] ? bpb[13] : 1;
    uint16_t root_ents = 224; memcpy(&root_ents, bpb + 17, 2);
    uint16_t fatsz = 9; memcpy(&fatsz, bpb + 22, 2);
    uint32_t root_lba = res + (uint32_t)nfats * fatsz;
    uint32_t root_secs = ((uint32_t)root_ents * 32U + 511U) / 512U;
    uint32_t data_lba = root_lba + root_secs;

    uint16_t clus = 0; uint32_t fsz = 0; bool found = false;
    uint8_t sec[512];
    char lfn[128] = {0};
    for (uint32_t s = 0; s < root_secs && !found; s++) {
        if (!fdc_read_lba(root_lba + s, sec)) break;
        for (int i = 0; i < 16; i++) {
            const uint8_t *de = sec + i * 32;
            if (de[0] == 0) break;
            if (de[0] == 0xE5) { lfn[0] = '\0'; continue; }
            if (de[11] == 0x0F) { vfat_lfn_piece(de, lfn); continue; }
            if (de[11] & 0x18) { lfn[0] = '\0'; continue; }
            char snm[32]; fat_short_name(de, snm, sizeof(snm));
            if ((lfn[0] && strcasecmp(lfn, target) == 0) || strcasecmp(snm, target) == 0) {
                memcpy(&clus, de + 26, 2); memcpy(&fsz, de + 28, 4);
                found = true; break;
            }
            lfn[0] = '\0';
        }
    }
    if (!found || fsz > 1474560U) return false;
    uint8_t fat[4608];
    for (uint16_t f = 0; f < fatsz && f < 9; f++) fdc_read_lba(res + f, fat + f * 512U);

    uint8_t *buf = malloc(fsz + 512U);
    if (!buf) return false;
    size_t got = 0;
    while (clus >= 2 && clus < 0xFF8 && got < fsz) {
        uint32_t lba = data_lba + (uint32_t)(clus - 2) * spc;
        for (uint8_t k = 0; k < spc && got < fsz; k++) {
            if (!fdc_read_lba(lba + k, buf + got)) { free(buf); return false; }
            got += 512;
        }
        uint32_t fo = (uint32_t)clus + (uint32_t)(clus / 2);
        uint16_t nxt = (uint16_t)fat[fo] | ((uint16_t)fat[fo + 1] << 8);
        clus = (clus & 1) ? (nxt >> 4) : (nxt & 0x0FFFU);
    }
    *data_out = buf; *sz_out = fsz;
    return true;
}

/* ============================================================================
 * 3. USB / Secondary Removable Disks (PCI 0C:03 + Secondary FAT16/FAT32 Drive)
 * ============================================================================ */
static char g_usb_ctrl_str[64] = "USB Host Scan";
static int  g_usb_disk_idx = -1;

static void usb_probe(void) {
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    snprintf(g_usb_ctrl_str, sizeof(g_usb_ctrl_str), "No USB Disk Attached");
    for (int i = 0; i < nd; i++) {
        if (devs[i].class_code == 0x0C && devs[i].subclass == 0x03) {
            const char *t = devs[i].prog_if == 0x30 ? "xHCI USB 3.0" :
                            (devs[i].prog_if == 0x20 ? "EHCI USB 2.0" : "UHCI/OHCI USB");
            snprintf(g_usb_ctrl_str, sizeof(g_usb_ctrl_str), "%s (%04x:%04x)", t, devs[i].vendor_id, devs[i].device_id);
            break;
        }
    }
    g_usb_disk_idx = (disk_count() > 1) ? 1 : -1;
}

static bool usb_read_sec(uint32_t lba, void *out512) {
    if (g_usb_disk_idx < 0) return false;
    return disk_read(g_usb_disk_idx, lba, 1, out512);
}

static uint32_t usb_part_base(void) {
    uint8_t mbr[512];
    if (!usb_read_sec(0, mbr)) return 0;
    if (memcmp(mbr + 54, "FAT", 3) == 0 || memcmp(mbr + 82, "FAT32", 5) == 0) return 0;
    uint32_t p1_lba = 0; memcpy(&p1_lba, mbr + 446 + 8, 4);
    return p1_lba;
}

static int usb_list_root(NovaMediaFile *out, int max_n) {
    if (g_usb_disk_idx < 0) return 0;
    uint32_t base = usb_part_base();
    uint8_t bpb[512];
    if (!usb_read_sec(base, bpb)) return 0;
    uint16_t res = 1; memcpy(&res, bpb + 14, 2);
    uint8_t nfats = bpb[16], spc = bpb[13] ? bpb[13] : 1;
    uint16_t root_ents = 0; memcpy(&root_ents, bpb + 17, 2);
    uint16_t fatsz16 = 0; memcpy(&fatsz16, bpb + 22, 2);
    uint32_t fatsz32 = 0; memcpy(&fatsz32, bpb + 36, 4);
    uint32_t fatsz = fatsz16 ? fatsz16 : fatsz32;
    uint32_t root_lba = base + res + (uint32_t)nfats * fatsz;
    uint32_t root_secs = root_ents ? ((uint32_t)root_ents * 32U + 511U) / 512U : spc;
    if (fatsz16 == 0) {
        uint32_t rc = 2; memcpy(&rc, bpb + 44, 4);
        root_lba += (rc >= 2 ? (rc - 2) * spc : 0);
    }

    int cnt = 0; uint8_t sec[512];
    char lfn[128] = {0};
    for (uint32_t s = 0; s < root_secs && cnt < max_n; s++) {
        if (!usb_read_sec(root_lba + s, sec)) break;
        for (int i = 0; i < 16 && cnt < max_n; i++) {
            const uint8_t *de = sec + i * 32;
            if (de[0] == 0x00) return cnt;
            if (de[0] == 0xE5) { lfn[0] = '\0'; continue; }
            if (de[11] == 0x0F) { vfat_lfn_piece(de, lfn); continue; }
            if (de[11] & 0x08) { lfn[0] = '\0'; continue; }
            char nm[96];
            if (lfn[0]) snprintf(nm, sizeof(nm), "%s", lfn);
            else fat_short_name(de, nm, sizeof(nm));
            lfn[0] = '\0';
            NovaMediaFile *f = &out[cnt++];
            memset(f, 0, sizeof(*f));
            snprintf(f->name, sizeof(f->name), "%s", nm);
            snprintf(f->path, sizeof(f->path), "%s", nm);
            f->is_dir = (de[11] & 0x10) != 0;
            memcpy(&f->size, de + 28, 4);
        }
    }
    return cnt;
}

static bool usb_read_file(const char *target, uint8_t **data_out, size_t *sz_out) {
    if (g_usb_disk_idx < 0) return false;
    uint32_t base = usb_part_base();
    uint8_t bpb[512];
    if (!usb_read_sec(base, bpb)) return false;
    uint16_t res = 1; memcpy(&res, bpb + 14, 2);
    uint8_t nfats = bpb[16], spc = bpb[13] ? bpb[13] : 1;
    uint16_t root_ents = 0; memcpy(&root_ents, bpb + 17, 2);
    uint16_t fatsz16 = 0; memcpy(&fatsz16, bpb + 22, 2);
    uint32_t fatsz32 = 0; memcpy(&fatsz32, bpb + 36, 4);
    uint32_t fatsz = fatsz16 ? fatsz16 : fatsz32;
    uint32_t fat_lba = base + res;
    uint32_t root_lba = fat_lba + (uint32_t)nfats * fatsz;
    if (fatsz16 == 0) {
        uint32_t rc = 2; memcpy(&rc, bpb + 44, 4);
        root_lba += (rc >= 2 ? (rc - 2) * spc : 0);
    }
    uint32_t root_secs = root_ents ? ((uint32_t)root_ents * 32U + 511U) / 512U : spc;
    uint32_t data_lba = fat_lba + (uint32_t)nfats * fatsz + (root_ents ? root_secs : 0);

    uint32_t clus = 0, fsz = 0; bool found = false; uint8_t sec[512];
    char lfn[128] = {0};
    for (uint32_t s = 0; s < root_secs && !found; s++) {
        if (!usb_read_sec(root_lba + s, sec)) break;
        for (int i = 0; i < 16; i++) {
            const uint8_t *de = sec + i * 32;
            if (de[0] == 0) break;
            if (de[0] == 0xE5) { lfn[0] = '\0'; continue; }
            if (de[11] == 0x0F) { vfat_lfn_piece(de, lfn); continue; }
            if (de[11] & 0x18) { lfn[0] = '\0'; continue; }
            char snm[32]; fat_short_name(de, snm, sizeof(snm));
            if ((lfn[0] && strcasecmp(lfn, target) == 0) || strcasecmp(snm, target) == 0) {
                uint16_t hi = 0, lo = 0; memcpy(&hi, de + 20, 2); memcpy(&lo, de + 26, 2);
                clus = ((uint32_t)hi << 16) | lo;
                if (fatsz16) clus &= 0xFFFFU;
                memcpy(&fsz, de + 28, 4); found = true; break;
            }
            lfn[0] = '\0';
        }
    }
    if (!found || fsz > 16U * 1024U * 1024U) return false;
    uint8_t *buf = malloc(fsz + 512U);
    if (!buf) return false;
    size_t got = 0;
    while (clus >= 2 && got < fsz) {
        if (fatsz16 ? (clus >= 0xFFF8U) : (clus >= 0x0FFFFFF8U)) break;
        uint32_t lba = data_lba + (clus - 2) * spc;
        for (uint8_t k = 0; k < spc && got < fsz; k++) {
            if (!usb_read_sec(lba + k, buf + got)) { free(buf); return false; }
            got += 512;
        }
        if (fatsz16) {
            uint8_t fs[512]; usb_read_sec(fat_lba + (clus * 2) / 512, fs);
            uint16_t nxt = 0; memcpy(&nxt, fs + (clus * 2) % 512, 2);
            clus = nxt;
        } else {
            uint8_t fs[512]; usb_read_sec(fat_lba + (clus * 4) / 512, fs);
            uint32_t nxt = 0; memcpy(&nxt, fs + (clus * 4) % 512, 4);
            clus = nxt & 0x0FFFFFFFU;
        }
    }
    *data_out = buf; *sz_out = fsz;
    return true;
}

void media_init(void) {
    dvd_probe();
    usb_probe();
    fdc_probe();
}

void media_scan_all(NovaMediaDev devs_out[3]) {
    media_init();
    devs_out[0] = (NovaMediaDev){MEDIA_DVD, g_dvd.present, "DVD Drive (D:)", ""};
    snprintf(devs_out[0].hw_info, sizeof(devs_out[0].hw_info), "%s",
             g_dvd.present ? (g_dvd.vol_label[0] ? g_dvd.vol_label : "ISO9660 Optical") : "No Disc Inserted");

    const NovaDiskDev *ud = (g_usb_disk_idx >= 0) ? disk_get(g_usb_disk_idx) : NULL;
    devs_out[1] = (NovaMediaDev){MEDIA_USB, ud != NULL, "USB Drive (U:)", ""};
    if (ud) snprintf(devs_out[1].hw_info, sizeof(devs_out[1].hw_info), "%s (%llu MB)", ud->model, (unsigned long long)ud->size_mb);
    else snprintf(devs_out[1].hw_info, sizeof(devs_out[1].hw_info), "%s", g_usb_ctrl_str);

    devs_out[2] = (NovaMediaDev){MEDIA_FLOPPY, g_fdc_present, "Floppy Drive (A:)", ""};
    snprintf(devs_out[2].hw_info, sizeof(devs_out[2].hw_info), "%s",
             g_fdc_present ? "1.44 MB FAT12 (FDC 0x3F0)" : "No Floppy Inserted");
}

int media_list_dir(NovaMediaKind kind, const char *subpath, NovaMediaFile *out, int max_n) {
    if (kind == MEDIA_DVD) {
        if (!g_dvd.present) return 0;
        if (subpath && *subpath) {
            const char *nm = subpath;
            while (*nm == '/' || *nm == '\\') nm++;
            if (*nm) {
                uint32_t lba = 0, sz = 0; bool isd = false;
                if (iso_find_file(g_dvd.root_lba, g_dvd.root_sz, nm, &lba, &sz, &isd) && isd) {
                    return iso_parse_dir(lba, sz, nm, out, max_n);
                }
                return 0;
            }
        }
        return iso_parse_dir(g_dvd.root_lba, g_dvd.root_sz, "", out, max_n);
    }
    if (kind == MEDIA_USB) return usb_list_root(out, max_n);
    if (kind == MEDIA_FLOPPY) return fat12_list_root(out, max_n);
    return 0;
}

bool media_read_file(NovaMediaKind kind, const char *path, uint8_t **data_out, size_t *sz_out) {
    if (!path || !*path) return false;
    if (kind == MEDIA_DVD) {
        if (!g_dvd.present) return false;
        uint32_t cur_lba = g_dvd.root_lba, cur_sz = g_dvd.root_sz;
        while (*path == '/' || *path == '\\') path++;
        char tmp[160]; snprintf(tmp, sizeof(tmp), "%s", path);
        for (int k = 0; tmp[k]; k++) if (tmp[k] == '\\') tmp[k] = '/';
        char *sl = strchr(tmp, '/');
        if (sl) {
            *sl = '\0';
            bool isd = false;
            if (!iso_find_file(cur_lba, cur_sz, tmp, &cur_lba, &cur_sz, &isd) || !isd) return false;
            snprintf(tmp, sizeof(tmp), "%s", sl + 1);
        }
        uint32_t flba = 0, fsz = 0; bool isd = false;
        if (!iso_find_file(cur_lba, cur_sz, tmp, &flba, &fsz, &isd) || isd || fsz > 16U * 1024U * 1024U) return false;
        uint32_t secs = (fsz + 2047U) / 2048U;
        uint8_t *buf = malloc(secs * 2048U + 16U);
        if (!buf) return false;
        for (uint32_t s = 0; s < secs; s++) {
            if (!atapi_read_sector(flba + s, buf + s * 2048U)) { free(buf); return false; }
        }
        *data_out = buf; *sz_out = fsz;
        return true;
    }
    if (kind == MEDIA_USB) return usb_read_file(path, data_out, sz_out);
    if (kind == MEDIA_FLOPPY) return fat12_read_file(path, data_out, sz_out);
    return false;
}
