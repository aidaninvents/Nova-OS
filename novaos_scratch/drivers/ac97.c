#include "nova_audio.h"
#include "nova_arch.h"

/* Dual Hardware Audio Driver:
 *   1) Intel ICH AC'97 (PCI Class 04:01, e.g. 8086:2415)
 *   2) Intel High Definition Audio / HDA (PCI Class 04:03, e.g. HP fd-0000x 2024 8086:51c8/54c8/a0c8, QEMU 8086:2668/293e)
 */
typedef struct __attribute__((packed)) {
    uint32_t addr;
    uint16_t samples; /* Number of 16-bit samples */
    uint16_t flags;   /* bit 15 = IOC, bit 14 = BUP */
} Ac97Bdl;

typedef struct __attribute__((packed)) {
    uint64_t addr;
    uint32_t len;
    uint32_t ioc;
} HdaBdl;

static uint16_t g_nambar = 0, g_nabmbar = 0;
static bool     g_ac97_ok = false;
static Ac97Bdl *g_bdl = NULL;

static volatile uint8_t *g_hdabar = NULL;
static bool     g_hda_ok = false;
static uint32_t *g_corb = NULL;
static uint64_t *g_rirb = NULL;
static HdaBdl   *g_hda_bdl = NULL;
static uint32_t  g_hda_osd = 0x100; /* Output Stream 0 register offset */
static uint16_t  g_corb_wp = 0;
static uint16_t  g_rirb_rp = 0;

static char     g_aud_name[64] = "None";

static inline uint32_t hda_r32(uint32_t off) { return *(volatile uint32_t *)(g_hdabar + off); }
static inline uint16_t hda_r16(uint32_t off) { return *(volatile uint16_t *)(g_hdabar + off); }
static inline uint8_t  hda_r8(uint32_t off)  { return *(volatile uint8_t  *)(g_hdabar + off); }
static inline void hda_w32(uint32_t off, uint32_t v) { *(volatile uint32_t *)(g_hdabar + off) = v; }
static inline void hda_w16(uint32_t off, uint16_t v) { *(volatile uint16_t *)(g_hdabar + off) = v; }
static inline void hda_w8(uint32_t off, uint8_t v)   { *(volatile uint8_t  *)(g_hdabar + off) = v; }

static uint32_t hda_verb(uint8_t cad, uint8_t nid, uint16_t verb, uint16_t payload) {
    if (!g_corb || !g_rirb) return 0;
    uint32_t cmd = ((uint32_t)(cad & 0x0F) << 28) | ((uint32_t)nid << 20);
    if (verb & 0xF00) cmd |= ((uint32_t)(verb & 0xFFF) << 8) | (payload & 0xFF);
    else cmd |= ((uint32_t)(verb & 0x0F) << 16) | (payload & 0xFFFF);

    g_corb_wp = (uint16_t)((g_corb_wp + 1) & 0xFFU);
    g_corb[g_corb_wp] = cmd;
    hda_w16(0x48, g_corb_wp); /* CORBWP */

    for (int t = 0; t < 200; t++) {
        uint16_t rwp = (uint16_t)(hda_r16(0x58) & 0xFFU);
        if (rwp != g_rirb_rp) {
            g_rirb_rp = (uint16_t)((g_rirb_rp + 1) & 0xFFU);
            return (uint32_t)(g_rirb[g_rirb_rp] & 0xFFFFFFFFULL);
        }
        sleep_ms(1);
    }
    return 0;
}

static bool hda_init_dev(const NovaPciDev *dev) {
    uint64_t bar0 = dev->bar[0] & ~0xFULL;
    if ((dev->bar[0] & 0x06U) == 0x04U) {
        bar0 |= ((uint64_t)dev->bar[1] << 32);
    }
    if (!bar0) return false;

    uint32_t cmd = pci_read32(dev->bus, dev->slot, dev->func, 0x04);
    pci_write32(dev->bus, dev->slot, dev->func, 0x04, cmd | 0x06U); /* Memory Space + Bus Master */

    g_hdabar = (volatile uint8_t *)(uintptr_t)bar0;

    /* Controller Reset */
    hda_w32(0x08, hda_r32(0x08) & ~1U); /* GCTL.CRST = 0 */
    for (int t = 0; t < 50 && (hda_r32(0x08) & 1U); t++) sleep_ms(1);
    hda_w32(0x08, hda_r32(0x08) | 1U);  /* GCTL.CRST = 1 */
    for (int t = 0; t < 50 && !(hda_r32(0x08) & 1U); t++) sleep_ms(1);
    sleep_ms(5);

    uint16_t gcap = hda_r16(0x00);
    int iss = (gcap >> 8) & 0x0F;
    g_hda_osd = 0x80U + (uint32_t)iss * 0x20U;

    /* Allocate 128-byte aligned CORB (1KB), RIRB (2KB), and BDL (4KB) */
    uint8_t *mem = calloc(1, 16384);
    if (!mem) return false;
    uintptr_t base = ((uintptr_t)mem + 4095) & ~(uintptr_t)4095;
    g_corb = (uint32_t *)base;
    g_rirb = (uint64_t *)(base + 4096);
    g_hda_bdl = (HdaBdl *)(base + 8192);

    /* Stop CORB/RIRB, set bases, reset WP/RP, start */
    hda_w8(0x4C, 0x00); hda_w8(0x5C, 0x00);
    sleep_ms(1);
    hda_w32(0x40, (uint32_t)(uint64_t)(uintptr_t)g_corb);
    hda_w32(0x44, (uint32_t)((uint64_t)(uintptr_t)g_corb >> 32));
    hda_w32(0x50, (uint32_t)(uint64_t)(uintptr_t)g_rirb);
    hda_w32(0x54, (uint32_t)((uint64_t)(uintptr_t)g_rirb >> 32));
    hda_w16(0x4A, 0x8000); /* CORBRP reset */
    sleep_ms(1);
    hda_w16(0x4A, 0x0000);
    hda_w16(0x5A, 0x8000); /* RIRBWP reset */
    hda_w16(0x5A, 0x0001); /* RINTCNT = 1 */
    g_corb_wp = 0; g_rirb_rp = 0;
    hda_w8(0x4C, 0x02); /* CORB RUN */
    hda_w8(0x5C, 0x02); /* RIRB RUN */

    /* Configure first active codec (STATESTS bitmask at 0x0E) */
    uint16_t st = hda_r16(0x0E);
    for (int cad = 0; cad < 15; cad++) {
        if (!(st & (1U << cad))) continue;
        /* Power up AFG (NID 1), common DACs (NID 2..4), and Output Pins (NID 0x14, 0x15, 0x17, 0x21) */
        hda_verb((uint8_t)cad, 0x01, 0x705, 0x00);
        static const uint8_t dacs[3] = {0x02, 0x03, 0x04};
        for (int k = 0; k < 3; k++) {
            hda_verb((uint8_t)cad, dacs[k], 0x705, 0x00);
            hda_verb((uint8_t)cad, dacs[k], 0x706, 0x10); /* Stream 1, Chan 0 */
            hda_verb((uint8_t)cad, dacs[k], 0x200, 0x4011); /* 44.1 kHz 16-bit stereo */
            hda_verb((uint8_t)cad, dacs[k], 0x300, 0xB07F); /* Unmute + max gain */
        }
        static const uint8_t pins[4] = {0x14, 0x15, 0x17, 0x21};
        for (int k = 0; k < 4; k++) {
            hda_verb((uint8_t)cad, pins[k], 0x705, 0x00);
            hda_verb((uint8_t)cad, pins[k], 0x707, 0x40); /* Pin Out Enable */
            hda_verb((uint8_t)cad, pins[k], 0x70C, 0x02); /* EAPD Enable (HP laptops!) */
            hda_verb((uint8_t)cad, pins[k], 0x300, 0xB07F);
        }
        break;
    }

    g_hda_ok = true;
    const char *tag = (dev->device_id == 0x51C8 || dev->device_id == 0x54C8 || dev->device_id == 0xA0C8)
                      ? "Intel PCH HDA (HP fd-0000x)" : "Intel HD Audio";
    snprintf(g_aud_name, sizeof(g_aud_name), "%s (%04x:%04x)", tag, dev->vendor_id, dev->device_id);
    serial_printf("[AUDIO] %s MMIO=0x%llx OSD=0x%x STATESTS=0x%x\n",
                  g_aud_name, (unsigned long long)bar0, g_hda_osd, st);
    return true;
}

bool audio_init(void) {
    g_ac97_ok = false;
    g_hda_ok = false;
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);

    /* Pass 1: Prefer Intel ICH AC'97 if present (VirtualBox / QEMU ac97) */
    for (int i = 0; i < nd; i++) {
        if (devs[i].class_code == 0x04 && devs[i].subclass == 0x01) {
            g_nambar  = (uint16_t)(devs[i].bar[0] & ~3U);
            g_nabmbar = (uint16_t)(devs[i].bar[1] & ~3U);
            if (!g_nambar || !g_nabmbar) continue;
            uint32_t cmd = pci_read32(devs[i].bus, devs[i].slot, devs[i].func, 0x04);
            pci_write32(devs[i].bus, devs[i].slot, devs[i].func, 0x04, cmd | 0x05U);

            /* Global reset + cold reset + unmute Master/PCM */
            outl(g_nabmbar + 0x2C, 0x02U);
            sleep_ms(10);
            outw(g_nambar + 0x00, 0x0000); /* Codec reset */
            outw(g_nambar + 0x02, 0x0000); /* Master Vol 0 dB */
            outw(g_nambar + 0x18, 0x0808); /* PCM Out Vol */
            outw(g_nambar + 0x2A, inw(g_nambar + 0x2A) | 0x0001); /* VRA enable */
            outw(g_nambar + 0x2C, 22050);  /* Default DAC rate */

            uint8_t *raw = calloc(1, 32 * sizeof(Ac97Bdl) + 4096);
            g_bdl = (Ac97Bdl *)(((uintptr_t)raw + 4095) & ~(uintptr_t)4095);
            g_ac97_ok = true;
            snprintf(g_aud_name, sizeof(g_aud_name), "Intel ICH AC'97 (%04x:%04x)", devs[i].vendor_id, devs[i].device_id);
            serial_printf("[AUDIO] %s NAM=0x%x NABM=0x%x\n", g_aud_name, g_nambar, g_nabmbar);
            return true;
        }
    }

    /* Pass 2: Intel HD Audio (PCI Class 04:03 — Real Hardware / HP fd-0000x 2024 / QEMU HDA) */
    for (int i = 0; i < nd; i++) {
        if (devs[i].class_code == 0x04 && devs[i].subclass == 0x03) {
            if (hda_init_dev(&devs[i])) return true;
        }
    }
    return false;
}

bool audio_available(void) { return g_ac97_ok || g_hda_ok; }
const char *audio_device_name(void) { return g_aud_name; }

void audio_stop(void) {
    if (g_ac97_ok) {
        outb(g_nabmbar + 0x1B, 0x02); /* Reset PCM OUT */
        sleep_ms(2);
        outb(g_nabmbar + 0x1B, 0x00);
    }
    if (g_hda_ok) {
        hda_w32(g_hda_osd + 0x00, hda_r32(g_hda_osd + 0x00) & ~0x02U); /* STOP */
        hda_w32(g_hda_osd + 0x00, 0x01U); /* SRST */
        sleep_ms(1);
        hda_w32(g_hda_osd + 0x00, 0x00U);
    }
}

bool audio_play_pcm16(const int16_t *samples, size_t num_frames, uint32_t sample_rate, int channels) {
    if (!samples || num_frames == 0) return false;
    if (!g_ac97_ok && !g_hda_ok) return false;
    audio_stop();

    if (g_ac97_ok) {
        if (sample_rate >= 8000 && sample_rate <= 48000) outw(g_nambar + 0x2C, (uint16_t)sample_rate);

        static int16_t *pcm_buf = NULL;
        static size_t pcm_cap = 0;
        size_t total_samp = num_frames * 2;
        if (total_samp > 16384 * 24) total_samp = 16384 * 24;
        if (total_samp > pcm_cap) {
            free(pcm_buf);
            pcm_buf = calloc(total_samp + 2048, sizeof(int16_t));
            pcm_cap = total_samp;
        }
        if (channels == 1) {
            for (size_t i = 0; i < total_samp / 2; i++) {
                pcm_buf[i * 2] = pcm_buf[i * 2 + 1] = samples[i];
            }
        } else {
            memcpy(pcm_buf, samples, total_samp * sizeof(int16_t));
        }

        int bdl_cnt = 0;
        size_t off = 0;
        while (off < total_samp && bdl_cnt < 30) {
            size_t chunk = total_samp - off;
            if (chunk > 16384) chunk = 16384;
            g_bdl[bdl_cnt].addr = (uint32_t)(uintptr_t)(pcm_buf + off);
            g_bdl[bdl_cnt].samples = (uint16_t)chunk;
            g_bdl[bdl_cnt].flags = (off + chunk >= total_samp) ? 0x4000 : 0;
            off += chunk;
            bdl_cnt++;
        }
        outl(g_nabmbar + 0x10, (uint32_t)(uintptr_t)g_bdl); /* PO_BDBAR */
        outb(g_nabmbar + 0x15, (uint8_t)(bdl_cnt - 1));      /* PO_LVI */
        outb(g_nabmbar + 0x1B, 0x01);                        /* RUN DMA */
        return true;
    }

    /* Intel HDA Output Stream 0 DMA (44.1 kHz 16-bit stereo) */
    static int16_t *hda_buf = NULL;
    static size_t hda_cap = 0;
    size_t up = (sample_rate <= 24000) ? 2 : 1;
    size_t out_frames = num_frames * up;
    if (out_frames > 44100 * 6) out_frames = 44100 * 6;
    size_t need_samp = out_frames * 2;
    if (need_samp > hda_cap) {
        free(hda_buf);
        hda_buf = calloc(need_samp + 2048, sizeof(int16_t));
        hda_cap = need_samp;
    }
    for (size_t i = 0; i < out_frames; i++) {
        size_t si = i / up;
        int16_t l = (channels == 1) ? samples[si] : samples[si * 2];
        int16_t r = (channels == 1) ? samples[si] : samples[si * 2 + 1];
        hda_buf[i * 2] = l;
        hda_buf[i * 2 + 1] = r;
    }
    uint32_t bytes = (uint32_t)(out_frames * 4);
    g_hda_bdl[0].addr = (uint64_t)(uintptr_t)hda_buf;
    g_hda_bdl[0].len  = bytes;
    g_hda_bdl[0].ioc  = 1;

    hda_w32(g_hda_osd + 0x08, bytes);           /* CBL */
    hda_w16(g_hda_osd + 0x0C, 0);               /* LVI = 0 (1 BDL entry) */
    hda_w16(g_hda_osd + 0x12, 0x4011);          /* FMT: 44.1 kHz, 16-bit, 2ch */
    hda_w32(g_hda_osd + 0x18, (uint32_t)(uint64_t)(uintptr_t)g_hda_bdl);
    hda_w32(g_hda_osd + 0x1C, (uint32_t)((uint64_t)(uintptr_t)g_hda_bdl >> 32));
    hda_w32(g_hda_osd + 0x00, (1U << 20) | 0x02U); /* Stream 1 | RUN */
    return true;
}

void audio_play_chime(int freq_hz, int ms) {
    if ((!g_ac97_ok && !g_hda_ok) || freq_hz <= 0 || ms <= 0) return;
    uint32_t rate = 22050;
    size_t frames = (rate * (size_t)ms) / 1000;
    if (frames > 22050) frames = 22050;
    int16_t *pcm = malloc(frames * sizeof(int16_t));
    if (!pcm) return;
    int period = (int)(rate / (uint32_t)freq_hz);
    if (period < 4) period = 4;
    for (size_t i = 0; i < frames; i++) {
        int env = (int)(((frames - i) * 6000) / frames);
        int ph = (int)(i % (size_t)period);
        pcm[i] = (int16_t)(ph < period / 2 ? env : -env);
    }
    audio_play_pcm16(pcm, frames, rate, 1);
    free(pcm);
}
