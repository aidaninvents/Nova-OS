#ifndef NOVA_NET_H
#define NOVA_NET_H

#include "nova_types.h"

typedef struct {
    bool     nic_found;
    bool     link_up;
    bool     dhcp_ok;
    uint8_t  mac[6];
    uint32_t ip;      /* host order? Wait: store network-byte-order or BE uint32; we store IPv4 bytes a.b.c.d as (a<<24)|(b<<16)|(c<<8)|d */
    uint32_t netmask;
    uint32_t gateway;
    uint32_t dns;
    char     nic_name[48];
} NovaNetState;

bool net_init(void);
void net_poll(void);
bool net_dhcp_renew(void);
const NovaNetState *net_state(void);

bool net_dns_resolve(const char *host, uint32_t *ip_out);
bool net_ping(uint32_t ip, int *rtt_ms_out);

typedef void (*NetProgressFn)(uint64_t done, uint64_t total, void *ud);

/* HTTP & HTTPS (BearSSL) client with redirect following */
bool net_http_get(const char *url, uint8_t **data_out, size_t *len_out, int *status_out,
                  NetProgressFn prog, void *ud, char *err_out, size_t esz);
bool net_http_post(const char *url, const void *body, size_t body_len, const char *content_type,
                   uint8_t **data_out, size_t *len_out, int *status_out, char *err_out, size_t esz);
bool net_http_download_to_vfs(const char *url, const char *dest_path_or_null,
                              char *saved_path_out, size_t ssz, uint64_t *bytes_out,
                              NetProgressFn prog, void *ud, char *err_out, size_t esz);

void net_fmt_ip(uint32_t ip, char *out, size_t sz);

#endif
