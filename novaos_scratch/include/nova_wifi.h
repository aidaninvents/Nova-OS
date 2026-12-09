#ifndef NOVA_WIFI_H
#define NOVA_WIFI_H

#include "nova_types.h"

typedef struct {
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t  subclass;
    char     vendor_name[32];
    char     device_name[64];
    char     bus_slot[16];
    bool     is_wireless;
} NovaNetHw;

typedef struct {
    char     id[48];
    char     filename[64];
    char     chipset[64];
    uint16_t vendor_id;
    uint16_t device_id;
    char     standard[24];
    uint32_t max_mbps;
    bool     active;
    bool     is_ethernet;
} NovaWifiDrv;

typedef struct {
    char ssid[40];
    int  rssi_pct;      /* 20..100 */
    bool secured;
    char band[16];      /* "2.4 GHz" / "5 GHz" / "6 GHz" */
    char channel[12];
} NovaWifiNet;

void wifi_init(void);
bool wifi_has_hw_radio(void);
int  wifi_scan_hw(NovaNetHw *out, int max_n);
int  wifi_list_drivers(NovaWifiDrv *out, int max_n);
int  wifi_offline_driver_count(int *eth_out, int *wifi_out);
int  wifi_list_offline_pack(NovaWifiDrv *out, int max_n, int filter_mode, const char *q, int offset, int *total_matches_out);
bool wifi_install_driver_nosp(const uint8_t *pkg, size_t plen, const char *filename,
                              char *id_out, size_t isz, char *err, size_t esz);
int  wifi_scan_ssids(NovaWifiNet *out, int max_n);
bool wifi_connect_ssid(const char *ssid);
void wifi_disconnect(void);
const char *wifi_active_driver_name(void);

#endif
