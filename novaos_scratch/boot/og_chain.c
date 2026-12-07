#include <stdint.h>
#include <stddef.h>
#include "nova_boot.h"

extern const uint8_t _binary_kernel_bin_start[];
extern const uint8_t _binary_kernel_bin_end[];
extern const uint8_t _binary_novafs_bin_start[];
extern const uint8_t _binary_novafs_bin_end[];

/* Ensure total ELF > 520 KiB so legacy >500KB updaters accept every OG binary */
const uint8_t g_og_size_pad[98304] __attribute__((section(".rodata"))) = { 1 };

void isr_common_handler(void) {}

typedef struct __attribute__((packed)) {
    uint32_t type, size;
    uint64_t fb_addr;
    uint32_t fb_pitch, fb_width, fb_height;
    uint8_t  fb_bpp, fb_type;
} OgMb2FbTag;

#ifndef OGF_ADDR
#define OGF_ADDR 0x26000ULL
#endif

static void og_launch_64(uint64_t fb, uint32_t pitch, uint32_t w, uint32_t h, uint32_t is_bgr) {
    /* Copy real OG KERNEL.BIN -> 0x10000 and NOVAFS.BIN -> OGF_ADDR (0x20000/0x30000/0x26000) */
    const size_t klen = (size_t)(_binary_kernel_bin_end - _binary_kernel_bin_start);
    const size_t flen = (size_t)(_binary_novafs_bin_end - _binary_novafs_bin_start);
    volatile uint8_t *kdst = (volatile uint8_t *)(uintptr_t)0x10000ULL;
    volatile uint8_t *fdst = (volatile uint8_t *)(uintptr_t)OGF_ADDR;
    for (size_t i = 0; i < klen; i++) kdst[i] = _binary_kernel_bin_start[i];
    size_t gap = (size_t)(OGF_ADDR - 0x10000ULL);
    for (size_t i = klen; i < gap; i++) kdst[i] = 0;
    for (size_t i = 0; i < flen; i++) fdst[i] = _binary_novafs_bin_start[i];

    /* Write exact OG 0x9000 NGOP handoff block expected by 1.00..1.03.5000 KERNEL.BIN */
    volatile uint8_t *ho = (volatile uint8_t *)(uintptr_t)0x9000ULL;
    for (size_t i = 0; i < 128; i++) ho[i] = 0;
    *(volatile uint32_t *)(ho + 0)  = (uint32_t)fb;
    *(volatile uint32_t *)(ho + 4)  = pitch;
    *(volatile uint32_t *)(ho + 8)  = w;
    *(volatile uint32_t *)(ho + 12) = h;
    *(volatile uint32_t *)(ho + 16) = 32;
    *(volatile uint32_t *)(ho + 20) = 0x504F474EU; /* 'NGOP' */
    *(volatile uint64_t *)(ho + 24) = (uint64_t)w;
    *(volatile uint64_t *)(ho + 32) = (uint64_t)h;
    *(volatile uint64_t *)(ho + 40) = (uint64_t)pitch;
    *(volatile uint64_t *)(ho + 48) = fb;
    *(volatile uint64_t *)(ho + 56) = (uint64_t)((is_bgr ? 1U : 0U) | 2U);

    /* Keep 4 GiB identity page tables safely at 0xA000..0xF000 just like stage2.asm/loader.asm */
    volatile uint64_t *pt = (volatile uint64_t *)(uintptr_t)0xA000ULL;
    for (size_t i = 0; i < 3072; i++) pt[i] = 0;
    pt[0] = 0xB003ULL; /* PML4[0] -> PDPT @ 0xB000 */
    volatile uint64_t *pdpt = (volatile uint64_t *)(uintptr_t)0xB000ULL;
    pdpt[0] = 0xC003ULL;
    pdpt[1] = 0xD003ULL;
    pdpt[2] = 0xE003ULL;
    pdpt[3] = 0xF003ULL;
    volatile uint64_t *pd0 = (volatile uint64_t *)(uintptr_t)0xC000ULL;
    for (uint64_t i = 0; i < 2048; i++) pd0[i] = (i << 21) | 0x83ULL;

    /* Switch CR3 -> 0xA000, set RSP -> 0x400000, jump to OG 0x10000 */
    __asm__ volatile(
        "cli\n\t"
        "movq %0, %%cr3\n\t"
        "movq $0x400000, %%rsp\n\t"
        "movq $0x10000, %%rax\n\t"
        "jmp *%%rax\n\t"
        :
        : "r"((uint64_t)0xA000ULL), "m"(g_og_size_pad[0])
        : "rax", "memory"
    );
    for (;;) __asm__ volatile("hlt");
}

void kmain_direct(const NovaBootInfo *bi) {
    uint64_t fb = (bi && bi->fb_addr) ? bi->fb_addr : 0xE0000000ULL;
    uint32_t w  = (bi && bi->fb_width) ? bi->fb_width : 1024;
    uint32_t h  = (bi && bi->fb_height) ? bi->fb_height : 768;
    uint32_t p  = (bi && bi->fb_pitch) ? bi->fb_pitch : (w * 4);
    uint32_t b  = bi ? bi->fb_is_bgr : 1;
    og_launch_64(fb, p, w, h, b);
}

void kmain_mb2(uint32_t magic, uint32_t addr) {
    (void)magic;
    uint64_t fb = 0xE0000000ULL;
    uint32_t w = 1024, h = 768, p = 4096;
    if (addr) {
        const uint8_t *base = (const uint8_t *)(uintptr_t)addr;
        uint32_t total = *(const uint32_t *)base;
        uint32_t off = 8;
        while (off + 8 <= total) {
            uint32_t tp = *(const uint32_t *)(base + off);
            uint32_t sz = *(const uint32_t *)(base + off + 4);
            if (tp == 0 || sz < 8) break;
            if (tp == 8 && sz >= sizeof(OgMb2FbTag)) {
                const OgMb2FbTag *ft = (const OgMb2FbTag *)(base + off);
                fb = ft->fb_addr; w = ft->fb_width; h = ft->fb_height; p = ft->fb_pitch;
            }
            off += (sz + 7U) & ~7U;
        }
    }
    og_launch_64(fb, p, w, h, 1);
}
