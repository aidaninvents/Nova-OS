#include "nova_net.h"
#include "nova_arch.h"

/* Intel PRO/1000 e1000 NIC Registers */
#define E1000_REG_CTRL   0x0000
#define E1000_REG_STATUS 0x0008
#define E1000_REG_EERD   0x0014
#define E1000_REG_ICR    0x00C0
#define E1000_REG_IMC    0x00D8
#define E1000_REG_RCTL   0x0100
#define E1000_REG_TCTL   0x0400
#define E1000_REG_RDBAL  0x2800
#define E1000_REG_RDBAH  0x2804
#define E1000_REG_RDLEN  0x2808
#define E1000_REG_RDH    0x2810
#define E1000_REG_RDT    0x2818
#define E1000_REG_TDBAL  0x3800
#define E1000_REG_TDBAH  0x3804
#define E1000_REG_TDLEN  0x3808
#define E1000_REG_TDH    0x3810
#define E1000_REG_TDT    0x3818
#define E1000_REG_RAL0   0x5400
#define E1000_REG_RAH0   0x5404

#define RX_DESC_CNT 32
#define TX_DESC_CNT 16

typedef struct __attribute__((packed)) {
    volatile uint64_t addr;
    volatile uint16_t length;
    volatile uint16_t checksum;
    volatile uint8_t  status;
    volatile uint8_t  errors;
    volatile uint16_t special;
} E1000RxDesc;

typedef struct __attribute__((packed)) {
    volatile uint64_t addr;
    volatile uint16_t length;
    volatile uint8_t  cso;
    volatile uint8_t  cmd;
    volatile uint8_t  status;
    volatile uint8_t  css;
    volatile uint16_t special;
} E1000TxDesc;

static volatile uint8_t *g_mmio = NULL;
static E1000RxDesc *g_rx_ring = NULL;
static E1000TxDesc *g_tx_ring = NULL;
static uint8_t     *g_rx_bufs[RX_DESC_CNT];
static uint8_t     *g_tx_bufs[TX_DESC_CNT];
static uint32_t     g_rx_cur = 0, g_tx_cur = 0;
static uint8_t      g_mac[6] = {0};
static bool         g_e1000_up = false;

static inline uint32_t e_read(uint32_t reg) {
    return *(volatile uint32_t *)(g_mmio + reg);
}
static inline void e_write(uint32_t reg, uint32_t val) {
    *(volatile uint32_t *)(g_mmio + reg) = val;
}

static void *alloc_page_aligned(size_t sz) {
    uint8_t *raw = calloc(1, sz + 4096);
    uintptr_t a = ((uintptr_t)raw + 4095) & ~(uintptr_t)4095;
    return (void *)a;
}

static uint16_t eeprom_read(uint8_t addr) {
    e_write(E1000_REG_EERD, 1U | ((uint32_t)addr << 8));
    for (int i = 0; i < 10000; i++) {
        uint32_t v = e_read(E1000_REG_EERD);
        if (v & (1U << 4)) return (uint16_t)(v >> 16);
    }
    return 0;
}

bool e1000_hw_init(uint8_t mac_out[6], char *name_out, size_t nsz) {
    g_e1000_up = false;
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    for (int i = 0; i < nd; i++) {
        if (devs[i].class_code == 0x02 && devs[i].subclass == 0x00 && devs[i].vendor_id == 0x8086) {
            uint32_t bar0 = devs[i].bar[0] & ~0xFU;
            if (!bar0) continue;
            uint32_t cmd = pci_read32(devs[i].bus, devs[i].slot, devs[i].func, 0x04);
            pci_write32(devs[i].bus, devs[i].slot, devs[i].func, 0x04, cmd | 0x06U);
            g_mmio = (volatile uint8_t *)(uintptr_t)bar0;

            /* Device reset */
            e_write(E1000_REG_CTRL, e_read(E1000_REG_CTRL) | (1U << 26));
            sleep_ms(10);
            e_write(E1000_REG_IMC, 0xFFFFFFFFU);
            (void)e_read(E1000_REG_ICR);
            e_write(E1000_REG_CTRL, e_read(E1000_REG_CTRL) | (1U << 6) /* SLU */);

            uint32_t ral = e_read(E1000_REG_RAL0);
            uint32_t rah = e_read(E1000_REG_RAH0);
            if (ral != 0) {
                g_mac[0] = (uint8_t)(ral & 0xFF);
                g_mac[1] = (uint8_t)((ral >> 8) & 0xFF);
                g_mac[2] = (uint8_t)((ral >> 16) & 0xFF);
                g_mac[3] = (uint8_t)((ral >> 24) & 0xFF);
                g_mac[4] = (uint8_t)(rah & 0xFF);
                g_mac[5] = (uint8_t)((rah >> 8) & 0xFF);
            } else {
                uint16_t m0 = eeprom_read(0), m1 = eeprom_read(1), m2 = eeprom_read(2);
                g_mac[0] = (uint8_t)(m0 & 0xFF); g_mac[1] = (uint8_t)(m0 >> 8);
                g_mac[2] = (uint8_t)(m1 & 0xFF); g_mac[3] = (uint8_t)(m1 >> 8);
                g_mac[4] = (uint8_t)(m2 & 0xFF); g_mac[5] = (uint8_t)(m2 >> 8);
            }

            /* Setup RX ring */
            g_rx_ring = (E1000RxDesc *)alloc_page_aligned(RX_DESC_CNT * sizeof(E1000RxDesc));
            for (int r = 0; r < RX_DESC_CNT; r++) {
                g_rx_bufs[r] = (uint8_t *)alloc_page_aligned(2048);
                g_rx_ring[r].addr = (uint64_t)(uintptr_t)g_rx_bufs[r];
                g_rx_ring[r].status = 0;
            }
            e_write(E1000_REG_RDBAL, (uint32_t)(uint64_t)(uintptr_t)g_rx_ring);
            e_write(E1000_REG_RDBAH, 0);
            e_write(E1000_REG_RDLEN, RX_DESC_CNT * sizeof(E1000RxDesc));
            e_write(E1000_REG_RDH, 0);
            e_write(E1000_REG_RDT, RX_DESC_CNT - 1);
            g_rx_cur = 0;

            /* Setup TX ring */
            g_tx_ring = (E1000TxDesc *)alloc_page_aligned(TX_DESC_CNT * sizeof(E1000TxDesc));
            for (int t = 0; t < TX_DESC_CNT; t++) {
                g_tx_bufs[t] = (uint8_t *)alloc_page_aligned(2048);
                g_tx_ring[t].addr = (uint64_t)(uintptr_t)g_tx_bufs[t];
                g_tx_ring[t].status = 1; /* DD */
            }
            e_write(E1000_REG_TDBAL, (uint32_t)(uint64_t)(uintptr_t)g_tx_ring);
            e_write(E1000_REG_TDBAH, 0);
            e_write(E1000_REG_TDLEN, TX_DESC_CNT * sizeof(E1000TxDesc));
            e_write(E1000_REG_TDH, 0);
            e_write(E1000_REG_TDT, 0);
            g_tx_cur = 0;

            /* Enable RX & TX */
            e_write(E1000_REG_RCTL, (1U << 1) | (1U << 3) | (1U << 4) | (1U << 15) | (1U << 26));
            e_write(E1000_REG_TCTL, (1U << 1) | (1U << 3) | (0x10U << 4) | (0x40U << 12));

            memcpy(mac_out, g_mac, 6);
            snprintf(name_out, nsz, "Intel PRO/1000 (PCI 8086:%04x)", devs[i].device_id);
            g_e1000_up = true;
            serial_printf("[NET] %s MAC=%02x:%02x:%02x:%02x:%02x:%02x link=%d\n",
                          name_out, g_mac[0], g_mac[1], g_mac[2], g_mac[3], g_mac[4], g_mac[5],
                          (int)(e_read(E1000_REG_STATUS) & 2 ? 1 : 0));
            return true;
        }
    }
    return false;
}

bool e1000_hw_link(void) {
    if (!g_e1000_up) return false;
    return (e_read(E1000_REG_STATUS) & 2U) != 0;
}

bool e1000_hw_send(const void *frame, size_t len) {
    if (!g_e1000_up || len > 1520) return false;
    E1000TxDesc *d = &g_tx_ring[g_tx_cur];
    for (int w = 0; w < 50000 && !(d->status & 1); w++) {}
    memcpy(g_tx_bufs[g_tx_cur], frame, len);
    d->length = (uint16_t)len;
    d->cmd = 0x0B; /* EOP | IFCS | RS */
    d->status = 0;
    g_tx_cur = (g_tx_cur + 1) % TX_DESC_CNT;
    e_write(E1000_REG_TDT, g_tx_cur);
    return true;
}

int e1000_hw_recv(uint8_t *out, size_t max_len) {
    if (!g_e1000_up) return 0;
    E1000RxDesc *d = &g_rx_ring[g_rx_cur];
    if (!(d->status & 1)) return 0;
    int len = (int)d->length;
    if (len > (int)max_len) len = (int)max_len;
    memcpy(out, g_rx_bufs[g_rx_cur], (size_t)len);
    d->status = 0;
    uint32_t old = g_rx_cur;
    g_rx_cur = (g_rx_cur + 1) % RX_DESC_CNT;
    e_write(E1000_REG_RDT, old);
    return len;
}
