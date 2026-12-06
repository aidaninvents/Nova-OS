#include "nosp_sdk.h"

/* Freestanding PIE ELF64 WiFi Hardware Driver Template for Nova OS 27500 / 1.03.5000.1 */
typedef struct __attribute__((packed)) {
    char     magic[8];
    char     id[32];
    char     chipset[64];
    uint16_t vendor_id;
    uint16_t device_id;
    char     standard[24];
    uint32_t max_mbps;
} NovaWifiDrvBlob;

__attribute__((used, section(".rodata")))
static const NovaWifiDrvBlob g_drv_desc = {
    "NWDRV275",
    "WIFI_DRV_ID_PLACEHOLDER_0000000",
    "WIFI_DRV_CHIPSET_PLACEHOLDER_0000000000000000000000000000000000",
    0x8086,
    0x2725,
    "WIFI_STD_PLACEHOLDER_00",
    2400
};

int driver_probe(uint16_t ven, uint16_t dev) {
    if (ven == g_drv_desc.vendor_id && dev == g_drv_desc.device_id) {
        return 1;
    }
    return 0;
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    if (api && api->log_fn) {
        api->log_fn("[WIFI-DRV] %s (%04x:%04x %s %u Mbps) loaded.\n",
                    g_drv_desc.chipset, g_drv_desc.vendor_id, g_drv_desc.device_id,
                    g_drv_desc.standard, g_drv_desc.max_mbps);
    }
}
