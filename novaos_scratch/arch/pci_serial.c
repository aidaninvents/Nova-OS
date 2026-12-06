#include "nova_arch.h"

#define COM1 0x3F8

void serial_init(void) {
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x01); /* 115200 baud */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}

void serial_putc(char c) {
    if (c == '\n') {
        while ((inb(COM1 + 5) & 0x20) == 0) {}
        outb(COM1, '\r');
    }
    while ((inb(COM1 + 5) & 0x20) == 0) {}
    outb(COM1, (uint8_t)c);
}

void serial_puts(const char *s) {
    while (s && *s) serial_putc(*s++);
}

void serial_printf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    serial_puts(buf);
}

uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
                    ((uint32_t)func << 8) | (off & 0xFCU);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off, uint32_t val) {
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
                    ((uint32_t)func << 8) | (off & 0xFCU);
    outl(0xCF8, addr);
    outl(0xCFC, val);
}

int pci_scan(NovaPciDev *out, int max_devs) {
    int cnt = 0;
    for (int bus = 0; bus < 16 && cnt < max_devs; bus++) {
        for (int slot = 0; slot < 32 && cnt < max_devs; slot++) {
            uint32_t id = pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0);
            if ((id & 0xFFFFU) == 0xFFFFU) continue;
            uint32_t hdr = pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0x0C);
            int mf = ((hdr >> 16) & 0x80) ? 8 : 1;
            for (int func = 0; func < mf && cnt < max_devs; func++) {
                uint32_t fid = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0);
                if ((fid & 0xFFFFU) == 0xFFFFU) continue;
                uint32_t cls = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x08);
                NovaPciDev *d = &out[cnt++];
                d->bus = (uint8_t)bus;
                d->slot = (uint8_t)slot;
                d->func = (uint8_t)func;
                d->vendor_id = (uint16_t)(fid & 0xFFFFU);
                d->device_id = (uint16_t)(fid >> 16);
                d->class_code = (uint8_t)(cls >> 24);
                d->subclass = (uint8_t)((cls >> 16) & 0xFF);
                d->prog_if = (uint8_t)((cls >> 8) & 0xFF);
                for (int b = 0; b < 6; b++) {
                    d->bar[b] = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, (uint8_t)(0x10 + b * 4));
                }
                d->irq_line = (uint8_t)(pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x3C) & 0xFF);
            }
        }
    }
    return cnt;
}

/* Bochs / QEMU / VBox VBE Dispi registers */
#define VBE_IOPORT_INDEX 0x01CE
#define VBE_IOPORT_DATA  0x01CF
#define VBE_IDX_ID       0x00
#define VBE_IDX_XRES     0x01
#define VBE_IDX_YRES     0x02
#define VBE_IDX_BPP      0x03
#define VBE_IDX_ENABLE   0x04
#define VBE_IDX_VIRT_W   0x06
#define VBE_IDX_VIRT_H   0x07

static void vbe_write(uint16_t idx, uint16_t val) {
    outw(VBE_IOPORT_INDEX, idx);
    outw(VBE_IOPORT_DATA, val);
}
static uint16_t vbe_read(uint16_t idx) {
    outw(VBE_IOPORT_INDEX, idx);
    return inw(VBE_IOPORT_DATA);
}
static bool vbe_dispi_present(void) {
    uint16_t id = vbe_read(VBE_IDX_ID);
    return (id >= 0xB0C0 && id <= 0xB0C5);
}

int display_list_modes(NovaDispMode *modes, int max_modes, char *adapter_out, size_t asz) {
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    snprintf(adapter_out, asz, "Linear Framebuffer Adapter");
    for (int i = 0; i < nd; i++) {
        if (devs[i].class_code == 0x03) {
            if (devs[i].vendor_id == 0x15AD) snprintf(adapter_out, asz, "VMware SVGA II (PCI 15ad:%04x)", devs[i].device_id);
            else if (devs[i].vendor_id == 0x1234) snprintf(adapter_out, asz, "Bochs/QEMU VGA (PCI 1234:%04x)", devs[i].device_id);
            else if (devs[i].vendor_id == 0x80EE) snprintf(adapter_out, asz, "VirtualBox Graphics (PCI 80ee:%04x)", devs[i].device_id);
            else snprintf(adapter_out, asz, "PCI Display %04x:%04x", devs[i].vendor_id, devs[i].device_id);
            break;
        }
    }
    static const int cand[][2] = {
        {1920, 1080}, {1600, 900}, {1440, 900}, {1280, 800},
        {1280, 720},  {1024, 768}, {800, 600}
    };
    int n = 0;
    if (vbe_dispi_present()) {
        for (int i = 0; i < (int)(sizeof(cand)/sizeof(cand[0])) && n < max_modes; i++) {
            modes[n].w = cand[i][0];
            modes[n].h = cand[i][1];
            snprintf(modes[n].label, sizeof(modes[n].label), "%dx%d (32-bit)", modes[n].w, modes[n].h);
            n++;
        }
    }
    return n;
}

bool display_set_mode(int w, int h, NovaBootInfo *bi) {
    if (!bi || w < 640 || h < 480 || w > 1920 || h > 1200) return false;
    if (!vbe_dispi_present()) return false;
    vbe_write(VBE_IDX_ENABLE, 0x00);
    vbe_write(VBE_IDX_XRES, (uint16_t)w);
    vbe_write(VBE_IDX_YRES, (uint16_t)h);
    vbe_write(VBE_IDX_VIRT_W, (uint16_t)w);
    vbe_write(VBE_IDX_VIRT_H, (uint16_t)h);
    vbe_write(VBE_IDX_BPP, 32);
    vbe_write(VBE_IDX_ENABLE, 0x41); /* ENABLED | LFB_ENABLED */
    if (vbe_read(VBE_IDX_XRES) != (uint16_t)w || vbe_read(VBE_IDX_YRES) != (uint16_t)h) {
        return false;
    }
    /* Query PCI BAR0 just in case firmware left BAR0 unchanged */
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    for (int i = 0; i < nd; i++) {
        if (devs[i].class_code == 0x03 && (devs[i].bar[0] & ~0xFU) != 0) {
            if (bi->fb_addr == 0) bi->fb_addr = (uint64_t)(devs[i].bar[0] & ~0xFU);
            break;
        }
    }
    bi->fb_width = (uint32_t)w;
    bi->fb_height = (uint32_t)h;
    bi->fb_pitch = (uint32_t)w * 4U;
    bi->fb_bpp = 32;
    bi->fb_is_bgr = 1;
    input_set_screen_bounds(w, h);
    return true;
}

void machine_reboot(void) {
    cpu_cli();
    /* 8042 keyboard reset */
    for (int i = 0; i < 10000 && (inb(0x64) & 0x02); i++) io_wait();
    outb(0x64, 0xFE);
    /* Triple fault fallback */
    uint8_t zero[10] = {0};
    __asm__ volatile("lidt %0; int $3" : : "m"(zero));
    for (;;) cpu_hlt();
}

void machine_poweroff(void) {
    /* QEMU / Bochs / VirtualBox ACPI poweroff ports */
    outw(0x604, 0x2000);   /* QEMU PIIX4 */
    outw(0xB004, 0x2000);  /* Bochs / old QEMU */
    outw(0x4004, 0x3400);  /* VirtualBox ACPI */
    cpu_cli();
    for (;;) cpu_hlt();
}
