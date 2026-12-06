#include "nova_audio.h"
#include "nova_arch.h"

/* Intel ICH AC'97 Hardware Audio Controller (PCI 8086:2415 / Class 04:01) */
typedef struct __attribute__((packed)) {
    uint32_t addr;
    uint16_t samples; /* Number of 16-bit samples */
    uint16_t flags;   /* bit 15 = IOC, bit 14 = BUP */
} Ac97Bdl;

static uint16_t g_nambar = 0, g_nabmbar = 0;
static bool     g_ac97_ok = false;
static Ac97Bdl *g_bdl = NULL;
static char     g_aud_name[48] = "None";

bool audio_init(void) {
    g_ac97_ok = false;
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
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
    return false;
}

bool audio_available(void) { return g_ac97_ok; }
const char *audio_device_name(void) { return g_aud_name; }

void audio_stop(void) {
    if (!g_ac97_ok) return;
    outb(g_nabmbar + 0x1B, 0x02); /* Reset PCM OUT */
    sleep_ms(2);
    outb(g_nabmbar + 0x1B, 0x00);
}

bool audio_play_pcm16(const int16_t *samples, size_t num_frames, uint32_t sample_rate, int channels) {
    if (!g_ac97_ok || !samples || num_frames == 0) return false;
    audio_stop();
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

void audio_play_chime(int freq_hz, int ms) {
    if (!g_ac97_ok || freq_hz <= 0 || ms <= 0) return;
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
