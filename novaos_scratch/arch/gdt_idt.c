#include "nova_arch.h"

/* ---------------- GDT & IDT ---------------- */
typedef struct __attribute__((packed)) {
    uint16_t limit_lo, base_lo;
    uint8_t  base_mid, access, gran, base_hi;
} GdtEntry;

#ifdef __i386__
typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint32_t base;
} GdtPtr;

typedef struct __attribute__((packed)) {
    uint16_t offset_lo, selector;
    uint8_t  zero, type_attr;
    uint16_t offset_hi;
} IdtEntry;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint32_t base;
} IdtPtr;

typedef struct __attribute__((packed)) {
    uint32_t esi, edi, ebp, edx, ecx, ebx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags;
} CpuFrame;

extern void tls_reload_gs32(void);
#else
typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} GdtPtr;

typedef struct __attribute__((packed)) {
    uint16_t offset_lo, selector;
    uint8_t  ist, type_attr;
    uint16_t offset_mid;
    uint32_t offset_hi, zero;
} IdtEntry;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} IdtPtr;

typedef struct __attribute__((packed)) {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rsi, rdi, rbp, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} CpuFrame;
#endif

extern void gdt_load_asm(GdtPtr *ptr);
extern void idt_load_asm(IdtPtr *ptr);

#define DECL_ISR(n) extern void isr##n(void);
DECL_ISR(0)  DECL_ISR(1)  DECL_ISR(2)  DECL_ISR(3)  DECL_ISR(4)  DECL_ISR(5)  DECL_ISR(6)  DECL_ISR(7)
DECL_ISR(8)  DECL_ISR(9)  DECL_ISR(10) DECL_ISR(11) DECL_ISR(12) DECL_ISR(13) DECL_ISR(14) DECL_ISR(15)
DECL_ISR(16) DECL_ISR(17) DECL_ISR(18) DECL_ISR(19) DECL_ISR(20) DECL_ISR(21) DECL_ISR(22) DECL_ISR(23)
DECL_ISR(24) DECL_ISR(25) DECL_ISR(26) DECL_ISR(27) DECL_ISR(28) DECL_ISR(29) DECL_ISR(30) DECL_ISR(31)
DECL_ISR(32) DECL_ISR(33) DECL_ISR(34) DECL_ISR(35) DECL_ISR(36) DECL_ISR(37) DECL_ISR(38) DECL_ISR(39)
DECL_ISR(40) DECL_ISR(41) DECL_ISR(42) DECL_ISR(43) DECL_ISR(44) DECL_ISR(45) DECL_ISR(46) DECL_ISR(47)
DECL_ISR(128)

static GdtEntry g_gdt[4];
static GdtPtr   g_gdtp;
static IdtEntry g_idt[256];
static IdtPtr   g_idtp;
static uint8_t  g_k_tls_blk[4096] __attribute__((aligned(64)));

static volatile uint64_t g_ticks = 0;

static void idt_set(int vec, void (*fn)(void), uint8_t flags) {
    uintptr_t addr = (uintptr_t)fn;
    g_idt[vec].offset_lo  = (uint16_t)(addr & 0xFFFFU);
    g_idt[vec].selector   = 0x08;
    g_idt[vec].type_attr  = flags;
#ifdef __i386__
    g_idt[vec].zero       = 0;
    g_idt[vec].offset_hi  = (uint16_t)((addr >> 16) & 0xFFFFU);
#else
    g_idt[vec].ist        = 0;
    g_idt[vec].offset_mid = (uint16_t)((addr >> 16) & 0xFFFFU);
    g_idt[vec].offset_hi  = (uint32_t)(((uint64_t)addr >> 32) & 0xFFFFFFFFU);
    g_idt[vec].zero       = 0;
#endif
}

static void pic_remap(void) {
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait();
    outb(0xA1, 0x28); io_wait();
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();
    /* Unmask IRQ0 (PIT), IRQ1 (KBD), IRQ2 (cascade), IRQ12 (PS2 mouse) */
    outb(0x21, 0xF8);
    outb(0xA1, 0xEF);
}

static void pit_init(uint32_t hz) {
    uint32_t div = 1193180U / hz;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(div & 0xFF));
    outb(0x40, (uint8_t)((div >> 8) & 0xFF));
}

/* ---------------- Event Queue ---------------- */
#define EVQ_CAP 256
static NovaEvent g_evq[EVQ_CAP];
static volatile int g_ev_head = 0, g_ev_tail = 0;

static void evq_push(const NovaEvent *e) {
    int nxt = (g_ev_head + 1) % EVQ_CAP;
    if (nxt == g_ev_tail) return;
    g_evq[g_ev_head] = *e;
    g_ev_head = nxt;
}

/* ---------------- Multi-Layout PS/2 Keyboard ---------------- */
static char g_kb1[16] = "us";
static char g_kb2[16] = "";
static int  g_kb_cur  = 0; /* 0 -> kb1, 1 -> kb2 */
static bool g_lshift = false, g_rshift = false, g_ctrl = false, g_alt = false, g_caps = false;
static bool g_e0 = false;

static const char MAP_US[128] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,'\\','z','x','c','v','b','n','m',',','.','/',0,
    '*',0,' ',0,0,0,0,0,0,0,0,0,0,0,0,0,
    '7','8','9','-','4','5','6','+','1','2','3','0','.',0,0,0
};
static const char MAP_US_SH[128] = {
    0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,'A','S','D','F','G','H','J','K','L',':','"','~',
    0,'|','Z','X','C','V','B','N','M','<','>','?',0,
    '*',0,' ',0,0,0,0,0,0,0,0,0,0,0,0,0,
    '7','8','9','-','4','5','6','+','1','2','3','0','.',0,0,0
};
static const char MAP_IT[128] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','\'','i','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','e','+','\n',
    0,'a','s','d','f','g','h','j','k','l','o','a','\\',
    0,'u','z','x','c','v','b','n','m',',','.','-',0,
    '*',0,' ',0,0,0,0,0,0,0,0,0,0,0,0,0,
    '7','8','9','-','4','5','6','+','1','2','3','0','.',0,0,0
};
static const char MAP_IT_SH[128] = {
    0,27,'!','"','$','%','&','/','(',')','=','?','^','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','*','\n',
    0,'A','S','D','F','G','H','J','K','L','C','@','|',
    0,'S','Z','X','C','V','B','N','M',';',':','_',0,
    '*',0,' ',0,0,0,0,0,0,0,0,0,0,0,0,0,
    '7','8','9','-','4','5','6','+','1','2','3','0','.',0,0,0
};

static char translate_key(uint8_t sc, bool shift) {
    if (sc >= 128) return 0;
    const char *lay = input_active_layout();
    char base = 0;
    if (strcmp(lay, "it") == 0 || strcmp(lay, "es") == 0) {
        /* Close European QWERTY punctuation for IT/ES */
        if (strcmp(lay, "it") == 0 && !shift && sc == 13) return '=';
        base = shift ? MAP_IT_SH[sc] : MAP_IT[sc];
    } else if (strcmp(lay, "de") == 0) {
        base = shift ? MAP_US_SH[sc] : MAP_US[sc];
        if (base == 'y') base = 'z'; else if (base == 'z') base = 'y';
        else if (base == 'Y') base = 'Z'; else if (base == 'Z') base = 'Y';
    } else if (strcmp(lay, "fr") == 0) {
        base = shift ? MAP_US_SH[sc] : MAP_US[sc];
        if (base == 'q') base = 'a'; else if (base == 'a') base = 'q';
        else if (base == 'w') base = 'z'; else if (base == 'z') base = 'w';
    } else {
        base = shift ? MAP_US_SH[sc] : MAP_US[sc];
    }
    if (g_caps && base >= 'a' && base <= 'z') base -= 32;
    else if (g_caps && base >= 'A' && base <= 'Z') base += 32;
    return base;
}

void input_set_layouts(const char *kb1, const char *kb2) {
    if (kb1 && *kb1) snprintf(g_kb1, sizeof(g_kb1), "%s", kb1);
    else snprintf(g_kb1, sizeof(g_kb1), "us");
    if (kb2 && *kb2) snprintf(g_kb2, sizeof(g_kb2), "%s", kb2);
    else g_kb2[0] = '\0';
    g_kb_cur = 0;
}

const char *input_active_layout(void) {
    if (g_kb_cur == 1 && g_kb2[0]) return g_kb2;
    return g_kb1;
}

static void handle_kbd_byte(uint8_t sc) {
    if (sc == 0xE0) { g_e0 = true; return; }
    bool rel = (sc & 0x80) != 0;
    uint8_t code = sc & 0x7F;
    bool was_e0 = g_e0;
    g_e0 = false;

    if (was_e0) {
        /* Print Screen (make 0xE0 0x37 or 0xE0 0x2A E0 0x37) */
        if (code == 0x37 && !rel) {
            NovaEvent e = {0};
            e.type = EV_PRTSC;
            evq_push(&e);
            return;
        }
        if (code == 0x2A || code == 0x36) return; /* fake shift around PrtSc */
        if (code == 0x1D) { g_ctrl = !rel; return; }
        if (code == 0x38) { g_alt  = !rel; return; }
        NovaEvent e = {0};
        e.type = rel ? EV_KEY_UP : EV_KEY_DOWN;
        e.scancode = (uint16_t)(0x100 | code);
        e.shift = g_lshift || g_rshift;
        e.ctrl = g_ctrl;
        e.alt = g_alt;
        evq_push(&e);
        return;
    }

    if (code == 0x2A) { g_lshift = !rel; return; }
    if (code == 0x36) { g_rshift = !rel; return; }
    if (code == 0x1D) { g_ctrl   = !rel; return; }
    if (code == 0x38) { g_alt    = !rel; return; }
    if (code == 0x3A && !rel) { g_caps = !g_caps; return; }

    /* Alt+Shift layout toggle */
    if (!rel && g_alt && (g_lshift || g_rshift) && g_kb2[0]) {
        g_kb_cur = 1 - g_kb_cur;
    }

    NovaEvent e = {0};
    e.type = rel ? EV_KEY_UP : EV_KEY_DOWN;
    e.scancode = code;
    e.shift = g_lshift || g_rshift;
    e.ctrl = g_ctrl;
    e.alt = g_alt;
    if (!rel) e.ch = translate_key(code, e.shift);
    evq_push(&e);
}

/* ---------------- PS/2 Mouse + VMMouse (Absolute QEMU/VBox) ---------------- */
static int g_scr_w = 1280, g_scr_h = 800;
static volatile int g_mx = 640, g_my = 400, g_mbtn = 0;
static uint8_t g_mcycle = 0, g_mpkt[4];
static bool g_vmmouse_ok = false;

static void vmmouse_cmd(uint32_t cmd, uint32_t arg, uint32_t *eax, uint32_t *ebx, uint32_t *ecx, uint32_t *edx) {
    uint32_t a = 0x564D5868U; /* "VMXh" */
    uint32_t b = arg, c = cmd, d = 0x5658U;
    __asm__ volatile("inl %%dx, %%eax"
                     : "=a"(a), "=b"(b), "=c"(c), "=d"(d)
                     : "a"(a), "b"(b), "c"(c), "d"(d));
    if (eax) *eax = a;
    if (ebx) *ebx = b;
    if (ecx) *ecx = c;
    if (edx) *edx = d;
}

static void vmmouse_init(void) {
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    vmmouse_cmd(10 /* GETVERSION */, 0, &eax, &ebx, &ecx, &edx);
    if (ebx != 0x564D5868U) return;
    /* Enable VMMouse absolute mode (CMD_ABSPOINTER_COMMAND = 41, REQ_ABS = 0x45414552) */
    vmmouse_cmd(41, 0x45414552U, &eax, &ebx, &ecx, &edx);
    vmmouse_cmd(39 /* STATUS */, 0, &eax, &ebx, &ecx, &edx);
    if ((eax & 0xFFFFU) == 0xFFFFU) return;
    vmmouse_cmd(40 /* DATA */, 1, &eax, &ebx, &ecx, &edx);
    if (eax == 0x3442554AU) {
        vmmouse_cmd(41, 0x53424152U /* REQUEST_ABSOLUTE */, &eax, &ebx, &ecx, &edx);
        g_vmmouse_ok = true;
        serial_puts("[INPUT] VMMouse absolute pointer active!\n");
    }
}

static bool vmmouse_poll_once(void) {
    if (!g_vmmouse_ok) return false;
    uint32_t st = 0, b = 0, c = 0, d = 0;
    vmmouse_cmd(39, 0, &st, &b, &c, &d);
    if ((st & 0xFFFFU) == 0xFFFFU) { g_vmmouse_ok = false; return false; }
    int avail = (int)(st & 0xFFFFU);
    if (avail < 4) return false;
    bool moved = false;
    while (avail >= 4) {
        uint32_t flags = 0, x = 0, y = 0, z = 0;
        vmmouse_cmd(40, 4, &flags, &x, &y, &z);
        int nx = (int)(((uint64_t)x * (uint64_t)(g_scr_w - 1)) / 65535ULL);
        int ny = (int)(((uint64_t)y * (uint64_t)(g_scr_h - 1)) / 65535ULL);
        int nb = 0;
        if (flags & 0x20) nb |= 1; /* Left */
        if (flags & 0x10) nb |= 2; /* Right */
        if (flags & 0x08) nb |= 4; /* Middle */

        if (nx != g_mx || ny != g_my) {
            g_mx = nx; g_my = ny;
            NovaEvent e = {0};
            e.type = EV_MOUSE_MOVE; e.mx = g_mx; e.my = g_my; e.btn = nb;
            evq_push(&e);
            moved = true;
        }
        int diff = nb ^ g_mbtn;
        for (int bit = 0; bit < 3; bit++) {
            int mask = 1 << bit;
            if (diff & mask) {
                NovaEvent e = {0};
                e.type = (nb & mask) ? EV_MOUSE_DOWN : EV_MOUSE_UP;
                e.mx = g_mx; e.my = g_my;
                e.btn = bit + 1;
                evq_push(&e);
                moved = true;
            }
        }
        g_mbtn = nb;
        vmmouse_cmd(39, 0, &st, &b, &c, &d);
        avail = (int)(st & 0xFFFFU);
    }
    return moved;
}

static void handle_mouse_byte(uint8_t b) {
    if (g_vmmouse_ok) {
        vmmouse_poll_once();
        return;
    }
    if (g_mcycle == 0 && !(b & 0x08)) return;
    g_mpkt[g_mcycle++] = b;
    if (g_mcycle < 3) return;
    g_mcycle = 0;

    int dx = (int)g_mpkt[1];
    int dy = (int)g_mpkt[2];
    if (g_mpkt[0] & 0x10) dx -= 256;
    if (g_mpkt[0] & 0x20) dy -= 256;
    int nx = g_mx + dx;
    int ny = g_my - dy;
    if (nx < 0) nx = 0;
    if (nx >= g_scr_w) nx = g_scr_w - 1;
    if (ny < 0) ny = 0;
    if (ny >= g_scr_h) ny = g_scr_h - 1;
    int nb = g_mpkt[0] & 0x07;

    if (nx != g_mx || ny != g_my) {
        g_mx = nx; g_my = ny;
        NovaEvent e = {0};
        e.type = EV_MOUSE_MOVE; e.mx = g_mx; e.my = g_my; e.btn = nb;
        evq_push(&e);
    }
    int diff = nb ^ g_mbtn;
    for (int bit = 0; bit < 3; bit++) {
        int mask = 1 << bit;
        if (diff & mask) {
            NovaEvent e = {0};
            e.type = (nb & mask) ? EV_MOUSE_DOWN : EV_MOUSE_UP;
            e.mx = g_mx; e.my = g_my;
            e.btn = bit + 1;
            evq_push(&e);
        }
    }
    g_mbtn = nb;
}

static void ps2_wait_write(void) {
    for (int i = 0; i < 100000; i++) if ((inb(0x64) & 0x02) == 0) return;
}
static void ps2_wait_read(void) {
    for (int i = 0; i < 100000; i++) if ((inb(0x64) & 0x01) != 0) return;
}

static void ps2_mouse_init(void) {
    /* Flush any pending bytes */
    for (int i = 0; i < 64 && (inb(0x64) & 1); i++) inb(0x60);
    ps2_wait_write(); outb(0x64, 0xA8); /* Enable aux mouse */
    ps2_wait_write(); outb(0x64, 0x20); /* Read compaq status */
    ps2_wait_read();
    uint8_t status = inb(0x60);
    status |= 0x02; /* Enable IRQ12 */
    status &= ~0x20; /* Enable mouse clock */
    ps2_wait_write(); outb(0x64, 0x60);
    ps2_wait_write(); outb(0x60, status);
    /* Set defaults & enable data reporting */
    ps2_wait_write(); outb(0x64, 0xD4);
    ps2_wait_write(); outb(0x60, 0xF6);
    ps2_wait_read(); inb(0x60);
    ps2_wait_write(); outb(0x64, 0xD4);
    ps2_wait_write(); outb(0x60, 0xF4);
    ps2_wait_read(); inb(0x60);
    vmmouse_init();
}

/* ---------------- Common ISR Dispatcher ---------------- */
void isr_common_handler(CpuFrame *f) {
    if (f->int_no < 32) {
#ifdef __i386__
        serial_printf("\n[PANIC] CPU32 Exception #%u err=0x%x eip=0x%x esp=0x%x\n",
                      (unsigned)f->int_no, (unsigned)f->err_code,
                      (unsigned)f->eip, (unsigned)(uintptr_t)f);
#else
        serial_printf("\n[PANIC] CPU Exception #%llu err=0x%llx rip=0x%llx rsp=0x%llx\n",
                      (unsigned long long)f->int_no, (unsigned long long)f->err_code,
                      (unsigned long long)f->rip, (unsigned long long)f->rsp);
#endif
        for (;;) cpu_hlt();
    }
    if (f->int_no >= 32 && f->int_no < 48) {
        int irq = (int)(f->int_no - 32);
        if (irq == 0) {
            g_ticks++;
        } else if (irq == 1) {
            while (inb(0x64) & 1) {
                uint8_t st = inb(0x64);
                uint8_t b  = inb(0x60);
                if (st & 0x20) handle_mouse_byte(b);
                else handle_kbd_byte(b);
            }
        } else if (irq == 12) {
            while (inb(0x64) & 1) {
                uint8_t st = inb(0x64);
                uint8_t b  = inb(0x60);
                if (st & 0x20) handle_mouse_byte(b);
                else handle_kbd_byte(b);
            }
        }
        if (irq >= 8) outb(0xA0, 0x20);
        outb(0x20, 0x20);
    }
}

void arch_set_tls_base32(uint32_t base) {
#ifdef __i386__
    g_gdt[3].limit_lo = 0xFFFFU;
    g_gdt[3].base_lo  = (uint16_t)(base & 0xFFFFU);
    g_gdt[3].base_mid = (uint8_t)((base >> 16) & 0xFFU);
    g_gdt[3].access   = 0x92;
    g_gdt[3].gran     = 0xCF;
    g_gdt[3].base_hi  = (uint8_t)((base >> 24) & 0xFFU);
    tls_reload_gs32();
#else
    (void)base;
#endif
}

void arch_init(void) {
    memset(g_gdt, 0, sizeof(g_gdt));
    memset(g_k_tls_blk, 0, sizeof(g_k_tls_blk));
    uintptr_t ktp = (uintptr_t)(g_k_tls_blk + 2048);
    *(uintptr_t *)ktp = ktp;
#ifdef __i386__
    /* 0x08 32-bit code, 0x10 32-bit data, 0x18 32-bit TLS GS */
    g_gdt[1].limit_lo = 0xFFFFU; g_gdt[1].access = 0x9A; g_gdt[1].gran = 0xCF;
    g_gdt[2].limit_lo = 0xFFFFU; g_gdt[2].access = 0x92; g_gdt[2].gran = 0xCF;
    g_gdt[3].limit_lo = 0xFFFFU;
    g_gdt[3].base_lo  = (uint16_t)(ktp & 0xFFFFU);
    g_gdt[3].base_mid = (uint8_t)((ktp >> 16) & 0xFFU);
    g_gdt[3].access   = 0x92; g_gdt[3].gran = 0xCF;
    g_gdt[3].base_hi  = (uint8_t)((ktp >> 24) & 0xFFU);
    g_gdtp.limit = sizeof(g_gdt) - 1;
    g_gdtp.base  = (uint32_t)(uintptr_t)g_gdt;
    gdt_load_asm(&g_gdtp);
#else
    /* 0x08 64-bit code */
    g_gdt[1].access = 0x9A; g_gdt[1].gran = 0xAF;
    /* 0x10 64-bit data */
    g_gdt[2].access = 0x92; g_gdt[2].gran = 0xAF;
    g_gdtp.limit = sizeof(g_gdt) - 1;
    g_gdtp.base  = (uint64_t)(uintptr_t)g_gdt;
    gdt_load_asm(&g_gdtp);
    {
        uint32_t lo = (uint32_t)((uint64_t)ktp & 0xFFFFFFFFULL);
        uint32_t hi = (uint32_t)((uint64_t)ktp >> 32);
        __asm__ volatile("wrmsr" :: "c"(0xC0000100U), "a"(lo), "d"(hi));
    }
#endif

    memset(g_idt, 0, sizeof(g_idt));
    idt_set(0, isr0, 0x8E);   idt_set(1, isr1, 0x8E);   idt_set(2, isr2, 0x8E);   idt_set(3, isr3, 0x8E);
    idt_set(4, isr4, 0x8E);   idt_set(5, isr5, 0x8E);   idt_set(6, isr6, 0x8E);   idt_set(7, isr7, 0x8E);
    idt_set(8, isr8, 0x8E);   idt_set(9, isr9, 0x8E);   idt_set(10, isr10, 0x8E); idt_set(11, isr11, 0x8E);
    idt_set(12, isr12, 0x8E); idt_set(13, isr13, 0x8E); idt_set(14, isr14, 0x8E); idt_set(15, isr15, 0x8E);
    idt_set(16, isr16, 0x8E); idt_set(17, isr17, 0x8E); idt_set(18, isr18, 0x8E); idt_set(19, isr19, 0x8E);
    idt_set(20, isr20, 0x8E); idt_set(21, isr21, 0x8E); idt_set(22, isr22, 0x8E); idt_set(23, isr23, 0x8E);
    idt_set(24, isr24, 0x8E); idt_set(25, isr25, 0x8E); idt_set(26, isr26, 0x8E); idt_set(27, isr27, 0x8E);
    idt_set(28, isr28, 0x8E); idt_set(29, isr29, 0x8E); idt_set(30, isr30, 0x8E); idt_set(31, isr31, 0x8E);
    idt_set(32, isr32, 0x8E); idt_set(33, isr33, 0x8E); idt_set(34, isr34, 0x8E); idt_set(35, isr35, 0x8E);
    idt_set(36, isr36, 0x8E); idt_set(37, isr37, 0x8E); idt_set(38, isr38, 0x8E); idt_set(39, isr39, 0x8E);
    idt_set(40, isr40, 0x8E); idt_set(41, isr41, 0x8E); idt_set(42, isr42, 0x8E); idt_set(43, isr43, 0x8E);
    idt_set(44, isr44, 0x8E); idt_set(45, isr45, 0x8E); idt_set(46, isr46, 0x8E); idt_set(47, isr47, 0x8E);
    idt_set(128, isr128, 0xEE);

    g_idtp.limit = sizeof(g_idt) - 1;
#ifdef __i386__
    g_idtp.base  = (uint32_t)(uintptr_t)g_idt;
#else
    g_idtp.base  = (uint64_t)(uintptr_t)g_idt;
#endif
    pic_remap();
    pit_init(100); /* 10 ms tick */
    idt_load_asm(&g_idtp);
    ps2_mouse_init();
    cpu_sti();
}

uint64_t timer_ms(void) {
    return g_ticks * 10ULL;
}

void sleep_ms(uint32_t ms) {
    uint64_t end = timer_ms() + ms;
    while (timer_ms() < end) cpu_hlt();
}

static int bcd2bin(uint8_t v) { return ((v >> 4) * 10) + (v & 0x0F); }

static uint8_t cmos_read(uint8_t reg) {
    outb(0x70, reg);
    return inb(0x71);
}

void rtc_read(NovaRtcTime *t) {
    if (!t) return;
    while (cmos_read(0x0A) & 0x80) {}
    uint8_t sec = cmos_read(0x00), min = cmos_read(0x02), hr = cmos_read(0x04);
    uint8_t day = cmos_read(0x07), mon = cmos_read(0x08), yr = cmos_read(0x09);
    uint8_t regb = cmos_read(0x0B);
    if (!(regb & 0x04)) {
        sec = (uint8_t)bcd2bin(sec); min = (uint8_t)bcd2bin(min);
        hr = (uint8_t)(bcd2bin(hr & 0x7F) | (hr & 0x80));
        day = (uint8_t)bcd2bin(day); mon = (uint8_t)bcd2bin(mon); yr = (uint8_t)bcd2bin(yr);
    }
    if (!(regb & 0x02) && (hr & 0x80)) hr = (uint8_t)(((hr & 0x7F) + 12) % 24);
    t->second = sec; t->minute = min; t->hour = hr;
    t->day = day; t->month = mon; t->year = 2000 + yr;
}

void input_set_screen_bounds(int w, int h) {
    g_scr_w = (w > 0) ? w : 1280;
    g_scr_h = (h > 0) ? h : 800;
    if (g_mx >= g_scr_w) g_mx = g_scr_w - 1;
    if (g_my >= g_scr_h) g_my = g_scr_h - 1;
}

bool input_poll(NovaEvent *ev) {
    if (g_vmmouse_ok) vmmouse_poll_once();
    /* Drain PS/2 controller defensively if IRQ missed */
    while (inb(0x64) & 1) {
        uint8_t st = inb(0x64);
        uint8_t b  = inb(0x60);
        if (st & 0x20) handle_mouse_byte(b);
        else handle_kbd_byte(b);
    }
    if (g_ev_tail == g_ev_head) return false;
    *ev = g_evq[g_ev_tail];
    g_ev_tail = (g_ev_tail + 1) % EVQ_CAP;
    return true;
}

void input_get_mouse(int *x, int *y, int *buttons) {
    if (x) *x = g_mx;
    if (y) *y = g_my;
    if (buttons) *buttons = g_mbtn;
}
