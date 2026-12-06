#ifndef NOVA_ARCH_H
#define NOVA_ARCH_H

#include "nova_types.h"
#include "nova_boot.h"

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile("outw %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ volatile("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile("outl %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ volatile("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
static inline void io_wait(void) {
    outb(0x80, 0);
}
static inline uint64_t rdtsc(void) {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}
static inline void cpu_cli(void) { __asm__ volatile("cli"); }
static inline void cpu_sti(void) { __asm__ volatile("sti"); }
static inline void cpu_hlt(void) { __asm__ volatile("hlt"); }

/* Serial debug log */
void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);
void serial_printf(const char *fmt, ...);

/* GDT / IDT / Timer / RTC */
void arch_init(void);
void arch_set_tls_base32(uint32_t base);
uint64_t timer_ms(void);
void sleep_ms(uint32_t ms);

typedef struct {
    int year, month, day, hour, minute, second;
} NovaRtcTime;
void rtc_read(NovaRtcTime *t);

/* Keyboard & Mouse events */
typedef enum {
    EV_NONE = 0,
    EV_KEY_DOWN,
    EV_KEY_UP,
    EV_PRTSC,
    EV_MOUSE_MOVE,
    EV_MOUSE_DOWN,
    EV_MOUSE_UP,
    EV_MOUSE_WHEEL
} NovaEvType;

typedef struct {
    NovaEvType type;
    uint16_t   scancode;
    char       ch;       /* ASCII / Latin character if printable */
    bool       shift;
    bool       ctrl;
    bool       alt;
    int        mx, my;
    int        btn;      /* 1=left, 2=right, 3=middle */
    int        wheel;
} NovaEvent;

void input_set_layouts(const char *kb1, const char *kb2);
const char *input_active_layout(void);
void input_set_screen_bounds(int w, int h);
bool input_poll(NovaEvent *ev);
void input_get_mouse(int *x, int *y, int *buttons);

/* PCI enumeration & Bochs/VBE Display Switcher */
typedef struct {
    uint8_t bus, slot, func;
    uint16_t vendor_id, device_id;
    uint8_t class_code, subclass, prog_if;
    uint32_t bar[6];
    uint8_t irq_line;
} NovaPciDev;

int pci_scan(NovaPciDev *out, int max_devs);
uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off);
void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off, uint32_t val);

typedef struct {
    int w, h;
    char label[48];
} NovaDispMode;

int  display_list_modes(NovaDispMode *modes, int max_modes, char *adapter_out, size_t asz);
bool display_set_mode(int w, int h, NovaBootInfo *bi);

/* ACPI / PS2 reboot & poweroff */
void machine_reboot(void);
void machine_poweroff(void);

#endif
