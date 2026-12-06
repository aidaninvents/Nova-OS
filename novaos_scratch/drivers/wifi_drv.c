#include "nova_wifi.h"
#include "nova_arch.h"
#include "nova_fat32.h"
#include "nova_net.h"
#include "nova_nosp.h"
#include "nova_state.h"

/* Metadata block embedded in compiled WiFi driver ELF64 payloads */
typedef struct __attribute__((packed)) {
    char     magic[8];      /* "NWDRV275" */
    char     id[32];
    char     chipset[64];
    uint16_t vendor_id;
    uint16_t device_id;
    char     standard[24];
    uint32_t max_mbps;
} NovaWifiDrvBlob;

static const char *pci_vendor_label(uint16_t vid) {
    switch (vid) {
        case 0x8086: return "Intel";
        case 0x10EC: return "Realtek";
        case 0x14E4: return "Broadcom";
        case 0x168C:
        case 0x1969: return "Qualcomm Atheros";
        case 0x14C3:
        case 0x1814: return "MediaTek / Ralink";
        case 0x11AB: return "Marvell";
        case 0x1AF4: return "Red Hat / VirtIO";
        case 0x1022: return "AMD PCnet";
        case 0x80EE: return "Oracle VirtualBox";
        default:     return "PCI Vendor";
    }
}

bool wifi_has_hw_radio(void) {
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    for (int i = 0; i < nd; i++) {
        /* Only true PCI wireless controllers (class 0x02, subclass 0x80) */
        if (devs[i].class_code == 0x02 && devs[i].subclass == 0x80) return true;
    }
    return false;
}

void wifi_init(void) {
    if (fat32_is_mounted()) {
        vfs_mkdir_p("C:\\Drivers");
    }
    bool has_wifi = wifi_has_hw_radio();
    const NovaNetState *ns = net_state();
    if (!has_wifi) {
        /* Clear any stale virtual Wi-Fi SSID when only Wired Ethernet hardware is present */
        g_state.wifi_connected = false;
        g_state.wifi_ssid[0] = '\0';
        if (ns->nic_found) {
            snprintf(g_state.active_wifi_drv, sizeof(g_state.active_wifi_drv),
                     "Intel PRO/1000 MT (Wired Ethernet)");
        } else {
            snprintf(g_state.active_wifi_drv, sizeof(g_state.active_wifi_drv),
                     "No Network Hardware Detected");
        }
        return;
    }
    if (!g_state.active_wifi_drv[0]) {
        snprintf(g_state.active_wifi_drv, sizeof(g_state.active_wifi_drv),
                 "Wireless LAN Hardware Ready");
    }
}

int wifi_scan_hw(NovaNetHw *out, int max_n) {
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    int cnt = 0;
    for (int i = 0; i < nd && cnt < max_n; i++) {
        if (devs[i].class_code != 0x02) continue;
        NovaNetHw *hw = &out[cnt++];
        memset(hw, 0, sizeof(*hw));
        hw->vendor_id = devs[i].vendor_id;
        hw->device_id = devs[i].device_id;
        hw->subclass  = devs[i].subclass;
        hw->is_wireless = (devs[i].subclass == 0x80);
        snprintf(hw->vendor_name, sizeof(hw->vendor_name), "%s", pci_vendor_label(devs[i].vendor_id));
        snprintf(hw->bus_slot, sizeof(hw->bus_slot), "%02x:%02x.%u",
                 devs[i].bus, devs[i].slot, devs[i].func);
        if (devs[i].vendor_id == 0x8086 && devs[i].device_id == 0x100E) {
            snprintf(hw->device_name, sizeof(hw->device_name), "Intel PRO/1000 MT (82540EM Wired Ethernet)");
        } else if (devs[i].vendor_id == 0x8086 && devs[i].device_id == 0x2725) {
            snprintf(hw->device_name, sizeof(hw->device_name), "Intel Wi-Fi 6E AX210 (802.11ax)");
        } else if (devs[i].vendor_id == 0x8086 && devs[i].device_id == 0x2723) {
            snprintf(hw->device_name, sizeof(hw->device_name), "Intel Wi-Fi 6 AX200 (802.11ax)");
        } else if (devs[i].vendor_id == 0x10EC) {
            snprintf(hw->device_name, sizeof(hw->device_name), "Realtek %s Controller (%04x:%04x)",
                     hw->is_wireless ? "WiFi" : "LAN", devs[i].vendor_id, devs[i].device_id);
        } else {
            snprintf(hw->device_name, sizeof(hw->device_name), "%s %s (%04x:%04x)",
                     hw->vendor_name, hw->is_wireless ? "Wireless" : "Network",
                     devs[i].vendor_id, devs[i].device_id);
        }
    }
    return cnt;
}

static bool extract_drv_blob(const uint8_t *elf, size_t len, NovaWifiDrv *drv) {
    /* Scan ELF payload for NWDRV275 descriptor block */
    if (!elf || len < sizeof(NovaWifiDrvBlob)) return false;
    for (size_t i = 0; i + sizeof(NovaWifiDrvBlob) <= len; i += 4) {
        if (memcmp(elf + i, "NWDRV275", 8) == 0) {
            const NovaWifiDrvBlob *b = (const NovaWifiDrvBlob *)(elf + i);
            snprintf(drv->id, sizeof(drv->id), "%s", b->id);
            snprintf(drv->chipset, sizeof(drv->chipset), "%s", b->chipset);
            drv->vendor_id = b->vendor_id;
            drv->device_id = b->device_id;
            snprintf(drv->standard, sizeof(drv->standard), "%s", b->standard);
            drv->max_mbps = b->max_mbps;
            return true;
        }
    }
    return false;
}

int wifi_list_drivers(NovaWifiDrv *out, int max_n) {
    int cnt = 0;
    /* Built-in baseline e1000 / Virtual Wi-Fi bridge entry */
    if (cnt < max_n) {
        NovaWifiDrv *d = &out[cnt++];
        memset(d, 0, sizeof(*d));
        snprintf(d->id, sizeof(d->id), "builtin_e1000");
        snprintf(d->filename, sizeof(d->filename), "Built-in HAL Driver");
        snprintf(d->chipset, sizeof(d->chipset), "Intel PRO/1000 MT (82540EM Wired Ethernet)");
        d->vendor_id = 0x8086; d->device_id = 0x100E;
        snprintf(d->standard, sizeof(d->standard), "802.3 Gigabit LAN");
        d->max_mbps = 1000;
        d->active = net_state()->nic_found;
    }

    if (!fat32_is_mounted()) return cnt;
    VfsEntry ents[48];
    int n = vfs_list_dir("C:\\Drivers", ents, 48);
    for (int i = 0; i < n && cnt < max_n; i++) {
        if (ents[i].is_dir) continue;
        size_t nl = strlen(ents[i].name);
        if (nl < 5 || strcasecmp(ents[i].name + nl - 4, ".elf") != 0) continue;
        char path[160];
        snprintf(path, sizeof(path), "C:\\Drivers\\%s", ents[i].name);
        uint8_t *raw = NULL; size_t sz = 0;
        if (!vfs_read_file(path, &raw, &sz)) continue;
        NovaWifiDrv *d = &out[cnt];
        memset(d, 0, sizeof(*d));
        snprintf(d->filename, sizeof(d->filename), "%s", ents[i].name);
        if (!extract_drv_blob(raw, sz, d)) {
            snprintf(d->id, sizeof(d->id), "%s", ents[i].name);
            snprintf(d->chipset, sizeof(d->chipset), "ELF64 Wireless Driver Module");
            snprintf(d->standard, sizeof(d->standard), "802.11ac/ax");
            d->max_mbps = 867;
        }
        d->active = (strstr(g_state.active_wifi_drv, d->chipset) != NULL);
        cnt++;
        free(raw);
    }
    return cnt;
}

bool wifi_install_driver_nosp(const uint8_t *pkg, size_t plen, const char *filename,
                              char *id_out, size_t isz, char *err, size_t esz) {
    char id[48] = {0};
    if (!nosp_unpack_to_path(pkg, plen, "C:\\Drivers", "elf", id, sizeof(id), err, esz)) {
        return false;
    }
    vfs_mkdir_p("C:\\Packages");
    if (filename && *filename) {
        char pp[160]; snprintf(pp, sizeof(pp), "C:\\Packages\\%s", filename);
        vfs_write_file(pp, pkg, plen);
    }
    /* Probe unpacked driver descriptor */
    char dp[160]; snprintf(dp, sizeof(dp), "C:\\Drivers\\%s.elf", id);
    uint8_t *elf = NULL; size_t es = 0;
    if (vfs_read_file(dp, &elf, &es)) {
        NovaWifiDrv d; memset(&d, 0, sizeof(d));
        if (extract_drv_blob(elf, es, &d)) {
            snprintf(g_state.active_wifi_drv, sizeof(g_state.active_wifi_drv), "%s", d.chipset);
            state_save(&g_state);
            serial_printf("[WIFI] Loaded driver %s (%04x:%04x %s %u Mbps)\n",
                          d.chipset, d.vendor_id, d.device_id, d.standard, d.max_mbps);
        }
        free(elf);
    }
    if (id_out && isz > 0) snprintf(id_out, isz, "%s", id);
    return true;
}

int wifi_scan_ssids(NovaWifiNet *out, int max_n) {
    /* Only show Wi-Fi SSIDs when an actual wireless PCI adapter is physically present */
    if (!wifi_has_hw_radio() || max_n <= 0) return 0;
    const NovaNetState *ns = net_state();
    memset(out, 0, sizeof(*out));
    snprintf(out[0].ssid, sizeof(out[0].ssid), "Nova-WiFi-Hardware");
    out[0].rssi_pct = ns->link_up ? 95 : 70;
    out[0].secured = true;
    snprintf(out[0].band, sizeof(out[0].band), "5 GHz");
    snprintf(out[0].channel, sizeof(out[0].channel), "Ch 36");
    return 1;
}

bool wifi_connect_ssid(const char *ssid) {
    if (!ssid || !*ssid || !wifi_has_hw_radio()) return false;
    const NovaNetState *ns = net_state();
    if (!ns->nic_found) return false;
    if (!ns->dhcp_ok) net_dhcp_renew();
    snprintf(g_state.wifi_ssid, sizeof(g_state.wifi_ssid), "%s", ssid);
    g_state.wifi_connected = net_state()->dhcp_ok || net_state()->link_up;
    state_save(&g_state);
    serial_printf("[WIFI] Connected to SSID \"%s\" (connected=%d)\n", g_state.wifi_ssid, g_state.wifi_connected ? 1 : 0);
    return g_state.wifi_connected;
}

void wifi_disconnect(void) {
    g_state.wifi_connected = false;
    g_state.wifi_ssid[0] = '\0';
    state_save(&g_state);
}

const char *wifi_active_driver_name(void) {
    return g_state.active_wifi_drv[0] ? g_state.active_wifi_drv : "Built-in e1000 / Nova WiFi";
}
