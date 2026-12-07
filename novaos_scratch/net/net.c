#include "nova_net.h"
#include "nova_arch.h"
#include "bearssl.h"

extern bool e1000_hw_init(uint8_t mac_out[6], char *name_out, size_t nsz);
extern bool e1000_hw_link(void);
extern bool e1000_hw_send(const void *frame, size_t len);
extern int  e1000_hw_recv(uint8_t *out, size_t max_len);

static inline uint16_t bswap16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }
static inline uint32_t bswap32(uint32_t v) {
    return ((v >> 24) & 0xFFU) | ((v >> 8) & 0xFF00U) | ((v << 8) & 0xFF0000U) | ((v << 24) & 0xFF000000U);
}
#define htons bswap16
#define ntohs bswap16
#define htonl bswap32
#define ntohl bswap32

static NovaNetState g_ns = {0};

void net_fmt_ip(uint32_t ip, char *out, size_t sz) {
    snprintf(out, sz, "%u.%u.%u.%u", (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
}

static uint16_t ip_checksum(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t sum = 0;
    for (size_t i = 0; i + 1 < len; i += 2) sum += ((uint32_t)p[i] << 8) | p[i + 1];
    if (len & 1) sum += ((uint32_t)p[len - 1] << 8);
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return (uint16_t)(~sum);
}

/* ---------------- Ethernet + ARP ---------------- */
typedef struct {
    uint32_t ip;
    uint8_t  mac[6];
    bool     valid;
} ArpEnt;

static ArpEnt g_arp[16];
static uint16_t g_ip_id = 1;

typedef struct {
    bool     active;
    uint8_t  buf[2048];
    size_t   len;
    uint16_t listen_port;
    uint32_t src_ip;
} UdpSlot;
static UdpSlot g_udp = {0};

typedef struct {
    volatile bool waiting;
    uint16_t id, seq;
    uint64_t t_sent, t_recv;
    volatile bool got;
} PingSlot;
static PingSlot g_ping = {0};

/* Single active TCP stream */
typedef enum { TCP_CLOSED = 0, TCP_SYN_SENT, TCP_ESTABLISHED, TCP_FIN_WAIT } TcpState;
typedef struct {
    TcpState state;
    uint32_t remote_ip;
    uint16_t remote_port;
    uint16_t local_port;
    uint32_t snd_nxt, snd_una, rcv_nxt;
    uint8_t *rx_buf;
    size_t   rx_len, rx_cap;
    bool     remote_fin;
    bool     rst;
} TcpConn;
static TcpConn g_tcp = {0};

static void arp_put(uint32_t ip, const uint8_t mac[6]) {
    for (int i = 0; i < 16; i++) {
        if (g_arp[i].valid && g_arp[i].ip == ip) { memcpy(g_arp[i].mac, mac, 6); return; }
    }
    for (int i = 0; i < 16; i++) {
        if (!g_arp[i].valid) { g_arp[i].valid = true; g_arp[i].ip = ip; memcpy(g_arp[i].mac, mac, 6); return; }
    }
    g_arp[0].ip = ip; memcpy(g_arp[0].mac, mac, 6);
}

static bool arp_get(uint32_t ip, uint8_t mac_out[6]) {
    if (ip == 0xFFFFFFFFU) { memset(mac_out, 0xFF, 6); return true; }
    uint32_t hop = ((ip & g_ns.netmask) == (g_ns.ip & g_ns.netmask) || g_ns.ip == 0) ? ip : g_ns.gateway;
    for (int i = 0; i < 16; i++) {
        if (g_arp[i].valid && g_arp[i].ip == hop) { memcpy(mac_out, g_arp[i].mac, 6); return true; }
    }
    return false;
}

static void arp_send_req(uint32_t target_ip) {
    uint8_t pkt[42];
    memset(pkt, 0, sizeof(pkt));
    memset(pkt, 0xFF, 6);
    memcpy(pkt + 6, g_ns.mac, 6);
    pkt[12] = 0x08; pkt[13] = 0x06;
    pkt[14] = 0x00; pkt[15] = 0x01; /* Eth */
    pkt[16] = 0x08; pkt[17] = 0x00; /* IPv4 */
    pkt[18] = 6; pkt[19] = 4;
    pkt[20] = 0; pkt[21] = 1;       /* Request */
    memcpy(pkt + 22, g_ns.mac, 6);
    uint32_t sip = htonl(g_ns.ip), tip = htonl(target_ip);
    memcpy(pkt + 28, &sip, 4);
    memcpy(pkt + 38, &tip, 4);
    e1000_hw_send(pkt, 42);
}

static bool arp_resolve(uint32_t target_ip, uint8_t mac_out[6]) {
    if (arp_get(target_ip, mac_out)) return true;
    uint32_t hop = ((target_ip & g_ns.netmask) == (g_ns.ip & g_ns.netmask) || g_ns.ip == 0) ? target_ip : g_ns.gateway;
    for (int r = 0; r < 6; r++) {
        arp_send_req(hop);
        uint64_t end = timer_ms() + 250;
        while (timer_ms() < end) {
            net_poll();
            if (arp_get(target_ip, mac_out)) return true;
        }
    }
    return false;
}

static bool ipv4_send(uint32_t dst_ip, uint8_t proto, const void *payload, size_t plen) {
    if (14 + 20 + plen > 1518) return false;
    uint8_t dmac[6];
    if (!arp_resolve(dst_ip, dmac)) return false;

    uint8_t pkt[1520];
    memcpy(pkt + 0, dmac, 6);
    memcpy(pkt + 6, g_ns.mac, 6);
    pkt[12] = 0x08; pkt[13] = 0x00;

    uint8_t *ip = pkt + 14;
    memset(ip, 0, 20);
    ip[0] = 0x45;
    uint16_t tot = htons((uint16_t)(20 + plen));
    memcpy(ip + 2, &tot, 2);
    uint16_t id = htons(g_ip_id++);
    memcpy(ip + 4, &id, 2);
    ip[6] = 0x40; /* DF */
    ip[8] = 64;   /* TTL */
    ip[9] = proto;
    uint32_t sip = htonl(g_ns.ip), dip = htonl(dst_ip);
    memcpy(ip + 12, &sip, 4);
    memcpy(ip + 16, &dip, 4);
    uint16_t csum = htons(ip_checksum(ip, 20));
    memcpy(ip + 10, &csum, 2);
    memcpy(ip + 20, payload, plen);
    return e1000_hw_send(pkt, 14 + 20 + plen);
}

static uint16_t transport_csum(uint32_t sip, uint32_t dip, uint8_t proto, const void *seg, size_t len) {
    uint32_t sum = 0;
    sum += (sip >> 16) & 0xFFFFU; sum += sip & 0xFFFFU;
    sum += (dip >> 16) & 0xFFFFU; sum += dip & 0xFFFFU;
    sum += proto;
    sum += (uint32_t)len;
    const uint8_t *p = (const uint8_t *)seg;
    for (size_t i = 0; i + 1 < len; i += 2) sum += ((uint32_t)p[i] << 8) | p[i + 1];
    if (len & 1) sum += ((uint32_t)p[len - 1] << 8);
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return (uint16_t)(~sum);
}

static bool udp_send(uint32_t dst_ip, uint16_t src_port, uint16_t dst_port, const void *data, size_t len) {
    uint8_t buf[1480];
    if (8 + len > sizeof(buf)) return false;
    uint16_t sp = htons(src_port), dp = htons(dst_port), ulen = htons((uint16_t)(8 + len));
    memcpy(buf + 0, &sp, 2);
    memcpy(buf + 2, &dp, 2);
    memcpy(buf + 4, &ulen, 2);
    buf[6] = 0; buf[7] = 0;
    memcpy(buf + 8, data, len);
    uint16_t cs = htons(transport_csum(g_ns.ip, dst_ip, 17, buf, 8 + len));
    if (cs == 0) cs = 0xFFFF;
    memcpy(buf + 6, &cs, 2);
    return ipv4_send(dst_ip, 17, buf, 8 + len);
}

static bool tcp_send_seg(uint8_t flags, const void *data, size_t dlen) {
    uint8_t seg[1460];
    if (20 + dlen > sizeof(seg)) return false;
    memset(seg, 0, 20);
    uint16_t sp = htons(g_tcp.local_port), dp = htons(g_tcp.remote_port);
    uint32_t seq = htonl(g_tcp.snd_nxt), ack = htonl(g_tcp.rcv_nxt);
    uint16_t win = htons(32768);
    memcpy(seg + 0, &sp, 2);
    memcpy(seg + 2, &dp, 2);
    memcpy(seg + 4, &seq, 4);
    memcpy(seg + 8, &ack, 4);
    seg[12] = (5 << 4);
    seg[13] = flags;
    memcpy(seg + 14, &win, 2);
    if (dlen > 0) memcpy(seg + 20, data, dlen);
    uint16_t cs = htons(transport_csum(g_ns.ip, g_tcp.remote_ip, 6, seg, 20 + dlen));
    memcpy(seg + 16, &cs, 2);
    if (flags & 0x02) g_tcp.snd_nxt += 1;
    if (flags & 0x01) g_tcp.snd_nxt += 1;
    g_tcp.snd_nxt += (uint32_t)dlen;
    return ipv4_send(g_tcp.remote_ip, 6, seg, 20 + dlen);
}

static void handle_rx_frame(const uint8_t *f, size_t len) {
    if (len < 14) return;
    uint16_t et = (uint16_t)(((uint16_t)f[12] << 8) | f[13]);
    if (et == 0x0806 && len >= 42) {
        uint16_t op = (uint16_t)(((uint16_t)f[20] << 8) | f[21]);
        uint32_t sip, tip;
        memcpy(&sip, f + 28, 4); sip = ntohl(sip);
        memcpy(&tip, f + 38, 4); tip = ntohl(tip);
        arp_put(sip, f + 22);
        if (op == 1 && g_ns.ip != 0 && tip == g_ns.ip) {
            uint8_t rep[42];
            memcpy(rep, f + 6, 6);
            memcpy(rep + 6, g_ns.mac, 6);
            rep[12] = 0x08; rep[13] = 0x06;
            rep[14] = 0x00; rep[15] = 0x01;
            rep[16] = 0x08; rep[17] = 0x00;
            rep[18] = 6; rep[19] = 4;
            rep[20] = 0; rep[21] = 2;
            memcpy(rep + 22, g_ns.mac, 6);
            uint32_t myip = htonl(g_ns.ip), dst = htonl(sip);
            memcpy(rep + 28, &myip, 4);
            memcpy(rep + 32, f + 22, 6);
            memcpy(rep + 38, &dst, 4);
            e1000_hw_send(rep, 42);
        }
        return;
    }
    if (et != 0x0800 || len < 34) return;
    const uint8_t *ip = f + 14;
    size_t ihl = (size_t)(ip[0] & 0x0F) * 4;
    uint16_t tot = (uint16_t)(((uint16_t)ip[2] << 8) | ip[3]);
    if (ihl < 20 || (size_t)(14U + tot) > len) tot = (uint16_t)(len - 14);
    if (tot < ihl) return;
    uint8_t proto = ip[9];
    uint32_t sip, dip;
    memcpy(&sip, ip + 12, 4); sip = ntohl(sip);
    memcpy(&dip, ip + 16, 4); dip = ntohl(dip);
    arp_put(sip, f + 6);
    const uint8_t *pay = ip + ihl;
    size_t plen = tot - ihl;

    if (proto == 1 && plen >= 8) {
        if (pay[0] == 0 && g_ping.waiting) {
            uint16_t id, sq;
            memcpy(&id, pay + 4, 2); id = ntohs(id);
            memcpy(&sq, pay + 6, 2); sq = ntohs(sq);
            if (id == g_ping.id && sq == g_ping.seq) {
                g_ping.t_recv = timer_ms();
                g_ping.got = true;
            }
        }
    } else if (proto == 17 && plen >= 8) {
        uint16_t dp;
        memcpy(&dp, pay + 2, 2); dp = ntohs(dp);
        if (g_udp.active && dp == g_udp.listen_port && plen - 8 <= sizeof(g_udp.buf)) {
            g_udp.len = plen - 8;
            g_udp.src_ip = sip;
            memcpy(g_udp.buf, pay + 8, g_udp.len);
            g_udp.active = false;
        }
    } else if (proto == 6 && plen >= 20 && g_tcp.state != TCP_CLOSED) {
        uint16_t sp, dp;
        memcpy(&sp, pay + 0, 2); sp = ntohs(sp);
        memcpy(&dp, pay + 2, 2); dp = ntohs(dp);
        if (sip != g_tcp.remote_ip || sp != g_tcp.remote_port || dp != g_tcp.local_port) return;
        uint32_t seq, ack;
        memcpy(&seq, pay + 4, 4); seq = ntohl(seq);
        memcpy(&ack, pay + 8, 4); ack = ntohl(ack);
        size_t thl = (size_t)((pay[12] >> 4) & 0x0F) * 4;
        if (thl < 20 || thl > plen) return;
        uint8_t flags = pay[13];
        const uint8_t *td = pay + thl;
        size_t tlen = plen - thl;

        if (flags & 0x04) { g_tcp.rst = true; g_tcp.state = TCP_CLOSED; return; }
        if (g_tcp.state == TCP_SYN_SENT && (flags & 0x12) == 0x12) {
            g_tcp.rcv_nxt = seq + 1;
            g_tcp.snd_una = ack;
            g_tcp.state = TCP_ESTABLISHED;
            tcp_send_seg(0x10, NULL, 0); /* ACK */
            return;
        }
        if (g_tcp.state == TCP_ESTABLISHED || g_tcp.state == TCP_FIN_WAIT) {
            if (flags & 0x10) g_tcp.snd_una = ack;
            if (tlen > 0) {
                if (seq == g_tcp.rcv_nxt) {
                    if (g_tcp.rx_len + tlen > g_tcp.rx_cap) {
                        size_t ncap = (g_tcp.rx_cap ? g_tcp.rx_cap * 2 : 65536);
                        while (ncap < g_tcp.rx_len + tlen) ncap *= 2;
                        uint8_t *nb = realloc(g_tcp.rx_buf, ncap);
                        if (nb) { g_tcp.rx_buf = nb; g_tcp.rx_cap = ncap; }
                    }
                    if (g_tcp.rx_buf && g_tcp.rx_len + tlen <= g_tcp.rx_cap) {
                        memcpy(g_tcp.rx_buf + g_tcp.rx_len, td, tlen);
                        g_tcp.rx_len += tlen;
                        g_tcp.rcv_nxt += (uint32_t)tlen;
                    }
                }
                tcp_send_seg(0x10, NULL, 0);
            }
            if (flags & 0x01) {
                g_tcp.rcv_nxt += 1;
                g_tcp.remote_fin = true;
                tcp_send_seg(0x10, NULL, 0);
            }
        }
    }
}

void net_poll(void) {
    uint8_t buf[1600];
    for (int k = 0; k < 32; k++) {
        int n = e1000_hw_recv(buf, sizeof(buf));
        if (n <= 0) break;
        handle_rx_frame(buf, (size_t)n);
    }
}

/* ---------------- DHCP ---------------- */
bool net_dhcp_renew(void) {
    if (!g_ns.nic_found) return false;
    g_ns.link_up = e1000_hw_link();
    g_ns.ip = 0; g_ns.dhcp_ok = false;

    typedef struct __attribute__((packed)) {
        uint8_t  op, htype, hlen, hops;
        uint32_t xid;
        uint16_t secs, flags;
        uint32_t ciaddr, yiaddr, siaddr, giaddr;
        uint8_t  chaddr[16];
        uint8_t  sname[64], file[128];
        uint32_t magic;
        uint8_t  opts[64];
    } DhcpPkt;

    DhcpPkt pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.op = 1; pkt.htype = 1; pkt.hlen = 6;
    pkt.xid = htonl(0x4E562750U);
    pkt.flags = htons(0x8000);
    memcpy(pkt.chaddr, g_ns.mac, 6);
    pkt.magic = htonl(0x63825363U);
    int oi = 0;
    pkt.opts[oi++] = 53; pkt.opts[oi++] = 1; pkt.opts[oi++] = 1; /* DISCOVER */
    pkt.opts[oi++] = 55; pkt.opts[oi++] = 3; pkt.opts[oi++] = 1; pkt.opts[oi++] = 3; pkt.opts[oi++] = 6;
    pkt.opts[oi++] = 255;

    g_udp.active = true; g_udp.listen_port = 68;
    udp_send(0xFFFFFFFFU, 68, 67, &pkt, sizeof(pkt) - 64 + oi);
    uint64_t end = timer_ms() + 2200;
    while (timer_ms() < end && g_udp.active) { net_poll(); cpu_hlt(); }
    if (g_udp.active || g_udp.len < 240) return false;

    DhcpPkt offer;
    size_t cpy = (g_udp.len < sizeof(offer)) ? g_udp.len : sizeof(offer);
    memcpy(&offer, g_udp.buf, cpy);
    uint32_t offered_ip = ntohl(offer.yiaddr);
    uint32_t srv_ip = 0, gw = 0, mask = 0xFFFFFF00U, dns = 0x08080808U;
    for (int i = 240; i + 2 < (int)g_udp.len; ) {
        uint8_t t = g_udp.buf[i++];
        if (t == 255) break;
        if (t == 0) continue;
        uint8_t l = g_udp.buf[i++];
        if (i + l > (int)g_udp.len) break;
        if (t == 1 && l == 4) { memcpy(&mask, g_udp.buf + i, 4); mask = ntohl(mask); }
        else if (t == 3 && l >= 4) { memcpy(&gw, g_udp.buf + i, 4); gw = ntohl(gw); }
        else if (t == 6 && l >= 4) { memcpy(&dns, g_udp.buf + i, 4); dns = ntohl(dns); }
        else if (t == 54 && l == 4) { memcpy(&srv_ip, g_udp.buf + i, 4); srv_ip = ntohl(srv_ip); }
        i += l;
    }

    /* Send REQUEST */
    memset(&pkt, 0, sizeof(pkt));
    pkt.op = 1; pkt.htype = 1; pkt.hlen = 6;
    pkt.xid = htonl(0x4E562750U);
    pkt.flags = htons(0x8000);
    memcpy(pkt.chaddr, g_ns.mac, 6);
    pkt.magic = htonl(0x63825363U);
    oi = 0;
    pkt.opts[oi++] = 53; pkt.opts[oi++] = 1; pkt.opts[oi++] = 3; /* REQUEST */
    uint32_t req_be = htonl(offered_ip), srv_be = htonl(srv_ip);
    pkt.opts[oi++] = 50; pkt.opts[oi++] = 4; memcpy(&pkt.opts[oi], &req_be, 4); oi += 4;
    if (srv_ip) { pkt.opts[oi++] = 54; pkt.opts[oi++] = 4; memcpy(&pkt.opts[oi], &srv_be, 4); oi += 4; }
    pkt.opts[oi++] = 255;

    g_udp.active = true; g_udp.listen_port = 68;
    udp_send(0xFFFFFFFFU, 68, 67, &pkt, sizeof(pkt) - 64 + oi);
    end = timer_ms() + 1800;
    while (timer_ms() < end && g_udp.active) { net_poll(); cpu_hlt(); }

    g_ns.ip = offered_ip;
    g_ns.netmask = mask;
    g_ns.gateway = gw ? gw : ((offered_ip & 0xFFFFFF00U) | 2U);
    g_ns.dns = dns;
    g_ns.dhcp_ok = (offered_ip != 0);
    char ip_s[24], gw_s[24], dns_s[24];
    net_fmt_ip(g_ns.ip, ip_s, sizeof(ip_s));
    net_fmt_ip(g_ns.gateway, gw_s, sizeof(gw_s));
    net_fmt_ip(g_ns.dns, dns_s, sizeof(dns_s));
    serial_printf("[NET] DHCP IP=%s GW=%s DNS=%s\n", ip_s, gw_s, dns_s);
    return g_ns.dhcp_ok;
}

bool net_init(void) {
    memset(&g_ns, 0, sizeof(g_ns));
    if (!e1000_hw_init(g_ns.mac, g_ns.nic_name, sizeof(g_ns.nic_name))) return false;
    g_ns.nic_found = true;
    g_ns.link_up = e1000_hw_link();
    net_dhcp_renew();
    return true;
}

const NovaNetState *net_state(void) { return &g_ns; }

bool net_ping(uint32_t ip, int *rtt_ms_out) {
    if (!g_ns.dhcp_ok) return false;
    uint8_t icmp[40];
    memset(icmp, 0, sizeof(icmp));
    icmp[0] = 8; icmp[1] = 0;
    uint16_t id = htons(0x2750), sq = htons(1);
    memcpy(icmp + 4, &id, 2);
    memcpy(icmp + 6, &sq, 2);
    for (int i = 8; i < 40; i++) icmp[i] = (uint8_t)i;
    uint16_t cs = htons(ip_checksum(icmp, sizeof(icmp)));
    memcpy(icmp + 2, &cs, 2);
    g_ping.waiting = true; g_ping.got = false;
    g_ping.id = 0x2750; g_ping.seq = 1;
    g_ping.t_sent = timer_ms();
    if (!ipv4_send(ip, 1, icmp, sizeof(icmp))) { g_ping.waiting = false; return false; }
    uint64_t end = timer_ms() + 1500;
    while (timer_ms() < end && !g_ping.got) { net_poll(); cpu_hlt(); }
    g_ping.waiting = false;
    if (g_ping.got && rtt_ms_out) *rtt_ms_out = (int)(g_ping.t_recv - g_ping.t_sent);
    return g_ping.got;
}

static bool parse_ipv4(const char *s, uint32_t *out) {
    int p[4] = {0};
    int idx = 0;
    for (const char *q = s; *q; q++) {
        if (*q >= '0' && *q <= '9') {
            p[idx] = p[idx] * 10 + (*q - '0');
            if (p[idx] > 255) return false;
        } else if (*q == '.' && idx < 3) {
            idx++;
        } else {
            return false;
        }
    }
    if (idx != 3) return false;
    *out = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
    return true;
}

bool net_dns_resolve(const char *host, uint32_t *ip_out) {
    if (!host || !*host) return false;
    if (parse_ipv4(host, ip_out)) return true;
    if (!g_ns.dhcp_ok || g_ns.dns == 0) return false;

    uint8_t q[256];
    memset(q, 0, sizeof(q));
    q[0] = 0x27; q[1] = 0x50;
    q[2] = 0x01; q[3] = 0x00; /* RD */
    q[5] = 1;                 /* QDCOUNT = 1 */
    int pos = 12;
    const char *s = host;
    while (*s && pos < 200) {
        const char *dot = strchr(s, '.');
        int len = dot ? (int)(dot - s) : (int)strlen(s);
        q[pos++] = (uint8_t)len;
        memcpy(q + pos, s, (size_t)len);
        pos += len;
        if (!dot) break;
        s = dot + 1;
    }
    q[pos++] = 0;
    q[pos++] = 0; q[pos++] = 1; /* Type A */
    q[pos++] = 0; q[pos++] = 1; /* Class IN */

    uint16_t lp = (uint16_t)(40000 + (timer_ms() & 0x3FFF));
    g_udp.active = true; g_udp.listen_port = lp;
    udp_send(g_ns.dns, lp, 53, q, (size_t)pos);
    uint64_t end = timer_ms() + 3000;
    while (timer_ms() < end && g_udp.active) { net_poll(); cpu_hlt(); }
    if (g_udp.active || g_udp.len < 12) return false;

    uint16_t anc = (uint16_t)(((uint16_t)g_udp.buf[6] << 8) | g_udp.buf[7]);
    int off = pos;
    for (int a = 0; a < anc && off + 12 <= (int)g_udp.len; a++) {
        if ((g_udp.buf[off] & 0xC0) == 0xC0) off += 2;
        else { while (off < (int)g_udp.len && g_udp.buf[off]) off += g_udp.buf[off] + 1; off++; }
        if (off + 10 > (int)g_udp.len) break;
        uint16_t typ = (uint16_t)(((uint16_t)g_udp.buf[off] << 8) | g_udp.buf[off + 1]);
        uint16_t rdl = (uint16_t)(((uint16_t)g_udp.buf[off + 8] << 8) | g_udp.buf[off + 9]);
        off += 10;
        if (typ == 1 && rdl == 4 && off + 4 <= (int)g_udp.len) {
            uint32_t res; memcpy(&res, g_udp.buf + off, 4);
            *ip_out = ntohl(res);
            return true;
        }
        off += rdl;
    }
    return false;
}

/* ---------------- TCP Stream + BearSSL TLS 1.2 ---------------- */
static bool tcp_connect(uint32_t ip, uint16_t port, uint32_t timeout_ms) {
    if (g_tcp.rx_buf) free(g_tcp.rx_buf);
    memset(&g_tcp, 0, sizeof(g_tcp));
    g_tcp.remote_ip = ip;
    g_tcp.remote_port = port;
    g_tcp.local_port = (uint16_t)(41000 + (rdtsc() & 0x1FFF));
    g_tcp.snd_nxt = (uint32_t)(rdtsc() ^ (timer_ms() * 2654435761U));
    g_tcp.snd_una = g_tcp.snd_nxt;
    g_tcp.state = TCP_SYN_SENT;

    /* Fast connect probe for host relay (10.0.2.2) so absent relay does not stall UTM SE / VBox UI */
    int retries = (ip == 0x0A000202U || ip == g_ns.gateway) ? 1 : 3;
    uint32_t per_try = (ip == 0x0A000202U || ip == g_ns.gateway) ? 500U : (timeout_ms / 3U);
    if (per_try < 350U) per_try = 350U;

    for (int retry = 0; retry < retries; retry++) {
        uint32_t save = g_tcp.snd_nxt;
        if (!tcp_send_seg(0x02, NULL, 0)) { g_tcp.state = TCP_CLOSED; return false; }
        uint64_t end = timer_ms() + per_try;
        while (timer_ms() < end) {
            net_poll();
            if (g_tcp.state == TCP_ESTABLISHED) return true;
            if (g_tcp.rst) { g_tcp.state = TCP_CLOSED; return false; }
            cpu_hlt();
        }
        g_tcp.snd_nxt = save;
    }
    g_tcp.state = TCP_CLOSED;
    return false;
}

static bool tcp_write_raw(const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        size_t ch = len - sent;
        if (ch > 1400) ch = 1400;
        if (!tcp_send_seg(0x18 /* PSH|ACK */, p + sent, ch)) return false;
        sent += ch;
        uint64_t t0 = timer_ms();
        while (g_tcp.snd_una != g_tcp.snd_nxt && timer_ms() - t0 < 1800) { net_poll(); cpu_hlt(); }
    }
    return true;
}

static int tcp_read_raw(uint8_t *out, size_t max_len, uint32_t timeout_ms) {
    uint64_t end = timer_ms() + timeout_ms;
    while (g_tcp.rx_len == 0 && !g_tcp.remote_fin && !g_tcp.rst && timer_ms() < end) {
        net_poll();
        if (g_tcp.rx_len == 0 && !g_tcp.remote_fin && !g_tcp.rst) cpu_hlt();
    }
    if (g_tcp.rx_len == 0) return g_tcp.remote_fin || g_tcp.rst ? 0 : -1;
    size_t take = (g_tcp.rx_len > max_len) ? max_len : g_tcp.rx_len;
    memcpy(out, g_tcp.rx_buf, take);
    if (take < g_tcp.rx_len) memmove(g_tcp.rx_buf, g_tcp.rx_buf + take, g_tcp.rx_len - take);
    g_tcp.rx_len -= take;
    return (int)take;
}

static void tcp_close(void) {
    if (g_tcp.state == TCP_ESTABLISHED) {
        tcp_send_seg(0x11 /* FIN|ACK */, NULL, 0);
        uint64_t end = timer_ms() + 300;
        while (timer_ms() < end) net_poll();
    }
    g_tcp.state = TCP_CLOSED;
    if (g_tcp.rx_buf) { free(g_tcp.rx_buf); g_tcp.rx_buf = NULL; }
    g_tcp.rx_len = g_tcp.rx_cap = 0;
}

/* Minimal permissive X.509 verifier for BearSSL TLS 1.2 leaf key extraction */
typedef struct {
    const br_x509_class *vtable;
    br_x509_decoder_context dec;
    bool is_leaf;
    int  cert_idx;
    bool got_pkey;
} NovaTlsX509;

static void nx_start_chain(const br_x509_class **ctx, const char *server_name) {
    (void)server_name;
    NovaTlsX509 *x = (NovaTlsX509 *)ctx;
    x->cert_idx = 0; x->got_pkey = false;
}
static void nx_start_cert(const br_x509_class **ctx, uint32_t length) {
    (void)length;
    NovaTlsX509 *x = (NovaTlsX509 *)ctx;
    x->is_leaf = (x->cert_idx++ == 0);
    if (x->is_leaf) br_x509_decoder_init(&x->dec, NULL, NULL);
}
static void nx_append(const br_x509_class **ctx, const unsigned char *buf, size_t len) {
    NovaTlsX509 *x = (NovaTlsX509 *)ctx;
    if (x->is_leaf) br_x509_decoder_push(&x->dec, buf, len);
}
static void nx_end_cert(const br_x509_class **ctx) {
    NovaTlsX509 *x = (NovaTlsX509 *)ctx;
    if (x->is_leaf && br_x509_decoder_last_error(&x->dec) == 0) {
        if (br_x509_decoder_get_pkey(&x->dec) != NULL) x->got_pkey = true;
    }
}
static unsigned nx_end_chain(const br_x509_class **ctx) {
    NovaTlsX509 *x = (NovaTlsX509 *)ctx;
    return x->got_pkey ? 0 : BR_ERR_X509_NOT_TRUSTED;
}
static const br_x509_pkey *nx_get_pkey(const br_x509_class *const *ctx, unsigned *usages) {
    NovaTlsX509 *x = (NovaTlsX509 *)(uintptr_t)ctx;
    if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
    return br_x509_decoder_get_pkey(&x->dec);
}
static const br_x509_class g_nx_vtable = {
    sizeof(NovaTlsX509), nx_start_chain, nx_start_cert, nx_append, nx_end_cert, nx_end_chain, nx_get_pkey
};

static int sock_read_cb(void *ctx, unsigned char *buf, size_t len) {
    (void)ctx;
    int r = tcp_read_raw(buf, len, 6000);
    return (r > 0) ? r : -1;
}
static int sock_write_cb(void *ctx, const unsigned char *buf, size_t len) {
    (void)ctx;
    return tcp_write_raw(buf, len) ? (int)len : -1;
}

static bool parse_url(const char *url, bool *https, char *host, size_t hsz, uint16_t *port, char *path, size_t psz) {
    if (strncmp(url, "https://", 8) == 0) { *https = true; url += 8; *port = 443; }
    else if (strncmp(url, "http://", 7) == 0) { *https = false; url += 7; *port = 80; }
    else return false;

    const char *sl = strchr(url, '/');
    size_t hlen = sl ? (size_t)(sl - url) : strlen(url);
    char hp[192];
    if (hlen >= sizeof(hp)) hlen = sizeof(hp) - 1;
    memcpy(hp, url, hlen); hp[hlen] = '\0';
    char *col = strchr(hp, ':');
    if (col) { *col = '\0'; *port = (uint16_t)atoi(col + 1); }
    snprintf(host, hsz, "%s", hp);
    snprintf(path, psz, "%s", sl ? sl : "/");
    return host[0] != '\0';
}

static uint8_t *decode_chunked(const uint8_t *raw, size_t rlen, size_t *out_len) {
    uint8_t *out = malloc(rlen + 1);
    if (!out) return NULL;
    size_t pos = 0, op = 0;
    while (pos < rlen) {
        size_t ls = pos;
        while (pos < rlen && raw[pos] != '\n') pos++;
        if (pos >= rlen) break;
        char hex[32];
        size_t hl = (pos - ls < 31) ? (pos - ls) : 31;
        memcpy(hex, raw + ls, hl); hex[hl] = '\0';
        uint32_t csz = (uint32_t)strtol_simple(hex, NULL, 16);
        pos++; /* skip \n */
        if (csz == 0) break;
        if (pos + csz > rlen) csz = (uint32_t)(rlen - pos);
        memcpy(out + op, raw + pos, csz);
        op += csz; pos += csz;
        if (pos + 2 <= rlen && raw[pos] == '\r' && raw[pos + 1] == '\n') pos += 2;
        else if (pos < rlen && raw[pos] == '\n') pos++;
    }
    out[op] = '\0';
    *out_len = op;
    return out;
}

static size_t parse_clen(const char *s) {
    size_t v = 0;
    while (*s == ' ' || *s == '\t') s++;
    while (*s >= '0' && *s <= '9') { v = v * 10U + (size_t)(*s - '0'); s++; }
    return v;
}

static bool http_get_once(const char *url, uint8_t **data_out, size_t *len_out, int *status_out,
                          char *redir_out, size_t rsz, NetProgressFn prog, void *ud, char *err_out, size_t esz) {
    bool is_https = false;
    char host[160], path[1024];
    uint16_t port = 80;
    if (!parse_url(url, &is_https, host, sizeof(host), &port, path, sizeof(path))) {
        snprintf(err_out, esz, "Invalid URL");
        return false;
    }
    if (!g_ns.dhcp_ok && !net_dhcp_renew()) {
        snprintf(err_out, esz, "Network not configured (no DHCP)");
        return false;
    }
    uint32_t ip = 0;
    if (!net_dns_resolve(host, &ip)) {
        snprintf(err_out, esz, "DNS resolve failed: %s", host);
        return false;
    }
    if (!tcp_connect(ip, port, 6000)) {
        snprintf(err_out, esz, "TCP connect failed: %s:%u", host, port);
        return false;
    }

    char req[1536];
    int rlen = snprintf(req, sizeof(req),
                        "GET %s HTTP/1.1\r\n"
                        "Host: %s\r\n"
                        "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36\r\n"
                        "Accept: text/html,application/json,*/*;q=0.8\r\n"
                        "Accept-Encoding: identity\r\n"
                        "Accept-Language: en-US,en;q=0.9\r\n"
                        "Connection: close\r\n\r\n",
                        path, host);

    uint8_t *raw = NULL;
    size_t raw_len = 0, raw_cap = 0;
    const size_t MAX_HTTP_BYTES = 16U * 1024U * 1024U; /* Dec 2026 security cap */

    if (is_https) {
        br_ssl_client_context *sc = calloc(1, sizeof(*sc));
        br_x509_minimal_context *dummy_xc = calloc(1, sizeof(*dummy_xc));
        NovaTlsX509 *nx = calloc(1, sizeof(*nx));
        uint8_t *iobuf = malloc(BR_SSL_BUFSIZE_BIDI);
        uint8_t *tmp = malloc(4096);
        if (!sc || !dummy_xc || !nx || !iobuf || !tmp) {
            free(sc); free(dummy_xc); free(nx); free(iobuf); free(tmp); tcp_close();
            snprintf(err_out, esz, "OOM allocating TLS context");
            return false;
        }
        /* Init full client ciphers + TLS 1.2 floor + X.509 leaf key extractor */
        br_ssl_client_init_full(sc, dummy_xc, NULL, 0);
        br_ssl_engine_set_versions(&sc->eng, BR_TLS12, BR_TLS12);
        nx->vtable = &g_nx_vtable;
        br_ssl_engine_set_x509(&sc->eng, &nx->vtable);
        br_ssl_engine_set_buffer(&sc->eng, iobuf, BR_SSL_BUFSIZE_BIDI, 1);

        uint8_t seed[32];
        for (int i = 0; i < 32; i++) seed[i] = (uint8_t)((rdtsc() >> (i & 7)) ^ (timer_ms() + i * 37));
        br_ssl_engine_inject_entropy(&sc->eng, seed, sizeof(seed));
        br_ssl_client_reset(sc, host, 0);

        br_sslio_context ioc;
        br_sslio_init(&ioc, &sc->eng, sock_read_cb, NULL, sock_write_cb, NULL);
        if (br_sslio_write_all(&ioc, req, (size_t)rlen) < 0 || br_sslio_flush(&ioc) < 0) {
            int err = br_ssl_engine_last_error(&sc->eng);
            snprintf(err_out, esz, "TLS handshake/send error (%d)", err);
            free(sc); free(dummy_xc); free(nx); free(iobuf); free(tmp); tcp_close();
            return false;
        }
        size_t expected_total = 0;
        bool is_chunked_rx = false;
        for (;;) {
            if (br_ssl_engine_current_state(&sc->eng) == BR_SSL_CLOSED) break;
            int n = br_sslio_read(&ioc, tmp, 4096);
            if (n <= 0) break;
            if (raw_len + (size_t)n + 1 > MAX_HTTP_BYTES) break;
            if (raw_len + (size_t)n + 1 > raw_cap) {
                size_t nc = raw_cap ? raw_cap * 2 : 65536;
                while (nc < raw_len + (size_t)n + 1) nc *= 2;
                uint8_t *nb = realloc(raw, nc);
                if (!nb) break;
                raw = nb; raw_cap = nc;
            }
            memcpy(raw + raw_len, tmp, (size_t)n);
            raw_len += (size_t)n;
            raw[raw_len] = '\0';
            if (prog) prog(raw_len, expected_total, ud);
            if (!expected_total && !is_chunked_rx) {
                const char *he = strstr((const char *)raw, "\r\n\r\n");
                if (he) {
                    size_t hl = (size_t)(he - (const char *)raw) + 4;
                    for (const char *p = (const char *)raw; p < he; ) {
                        if (strncasecmp(p, "Content-Length:", 15) == 0) {
                            expected_total = hl + parse_clen(p + 15);
                        } else if (strncasecmp(p, "Transfer-Encoding:", 18) == 0 && strstr(p, "chunked") && strstr(p, "chunked") < he) {
                            is_chunked_rx = true;
                        }
                        const char *nl = strstr(p, "\r\n");
                        if (!nl || nl >= he) break;
                        p = nl + 2;
                    }
                }
            }
            if (expected_total && raw_len >= expected_total) break;
            if (is_chunked_rx && raw_len >= 5 && memcmp(raw + raw_len - 5, "0\r\n\r\n", 5) == 0) break;
        }
        free(sc); free(dummy_xc); free(nx); free(iobuf); free(tmp);
    } else {
        if (!tcp_write_raw(req, (size_t)rlen)) {
            tcp_close(); snprintf(err_out, esz, "HTTP send failed"); return false;
        }
        uint8_t *tmp = malloc(4096);
        if (!tmp) { tcp_close(); snprintf(err_out, esz, "OOM HTTP rx"); return false; }
        size_t expected_total = 0;
        for (;;) {
            int n = tcp_read_raw(tmp, 4096, raw_len > 0 ? 2500 : 8000);
            if (n <= 0) break;
            if (raw_len + (size_t)n + 1 > MAX_HTTP_BYTES) break;
            if (raw_len + (size_t)n + 1 > raw_cap) {
                size_t nc = raw_cap ? raw_cap * 2 : 65536;
                while (nc < raw_len + (size_t)n + 1) nc *= 2;
                uint8_t *nb = realloc(raw, nc);
                if (!nb) break;
                raw = nb; raw_cap = nc;
            }
            memcpy(raw + raw_len, tmp, (size_t)n);
            raw_len += (size_t)n;
            raw[raw_len] = '\0';
            if (prog) prog(raw_len, expected_total, ud);
            if (!expected_total) {
                const char *he = strstr((const char *)raw, "\r\n\r\n");
                if (he) {
                    size_t hl = (size_t)(he - (const char *)raw) + 4;
                    for (const char *p = (const char *)raw; p < he; ) {
                        if (strncasecmp(p, "Content-Length:", 15) == 0) {
                            expected_total = hl + parse_clen(p + 15);
                        }
                        const char *nl = strstr(p, "\r\n");
                        if (!nl || nl >= he) break;
                        p = nl + 2;
                    }
                }
            }
            if (expected_total && raw_len >= expected_total) break;
        }
        free(tmp);
    }
    tcp_close();

    if (!raw || raw_len < 12) {
        free(raw);
        snprintf(err_out, esz, "Empty HTTP response");
        return false;
    }
    raw[raw_len] = '\0';
    const char *hdr_end = strstr((const char *)raw, "\r\n\r\n");
    if (!hdr_end) {
        free(raw);
        snprintf(err_out, esz, "Malformed HTTP response");
        return false;
    }
    size_t hdr_len = (size_t)(hdr_end - (const char *)raw) + 4;
    char *hdr = malloc(hdr_len + 1);
    if (!hdr) { free(raw); snprintf(err_out, esz, "OOM HTTP header"); return false; }
    memcpy(hdr, raw, hdr_len); hdr[hdr_len] = '\0';

    int code = 0;
    const char *sp = strchr(hdr, ' ');
    if (sp) code = atoi(sp + 1);
    if (status_out) *status_out = code;

    if (redir_out && rsz > 0) redir_out[0] = '\0';
    bool chunked = false;
    for (char *line = hdr; line && *line; ) {
        char *eol = strstr(line, "\r\n");
        if (eol) *eol = '\0';
        if (strncasecmp(line, "Transfer-Encoding:", 18) == 0 && strstr(line + 18, "chunked")) chunked = true;
        if (redir_out && strncasecmp(line, "Location:", 9) == 0) {
            const char *loc = line + 9;
            while (*loc == ' ') loc++;
            snprintf(redir_out, rsz, "%s", loc);
        }
        if (!eol) break;
        line = eol + 2;
    }
    free(hdr);

    size_t blen = raw_len - hdr_len;
    if (chunked) {
        uint8_t *dec = decode_chunked(raw + hdr_len, blen, len_out);
        free(raw);
        *data_out = dec;
        return dec != NULL;
    }
    memmove(raw, raw + hdr_len, blen);
    raw[blen] = '\0';
    *data_out = raw;
    *len_out = blen;
    return true;
}

bool net_http_get(const char *url, uint8_t **data_out, size_t *len_out, int *status_out,
                  NetProgressFn prog, void *ud, char *err_out, size_t esz) {
    char cur[1024];
    snprintf(cur, sizeof(cur), "%s", url);
    for (int hop = 0; hop < 5; hop++) {
        char redir[1024] = {0};
        int st = 0;
        if (!http_get_once(cur, data_out, len_out, &st, redir, sizeof(redir), prog, ud, err_out, esz)) {
            return false;
        }
        if (status_out) *status_out = st;
        if ((st == 301 || st == 302 || st == 307 || st == 308) && redir[0]) {
            free(*data_out); *data_out = NULL;
            if (strncmp(redir, "http://", 7) == 0 || strncmp(redir, "https://", 8) == 0) {
                snprintf(cur, sizeof(cur), "%s", redir);
            } else if (strncmp(redir, "//", 2) == 0) {
                bool was_s = (strncmp(cur, "https://", 8) == 0);
                char next[512];
                snprintf(next, sizeof(next), "%s:%s", was_s ? "https" : "http", redir);
                snprintf(cur, sizeof(cur), "%s", next);
            } else {
                bool dummy = false; char h[160], pa[512]; uint16_t po = 0;
                if (parse_url(cur, &dummy, h, sizeof(h), &po, pa, sizeof(pa))) {
                    char next[512];
                    snprintf(next, sizeof(next), "%s://%s%s%s",
                             dummy ? "https" : "http", h, redir[0] == '/' ? "" : "/", redir);
                    snprintf(cur, sizeof(cur), "%s", next);
                }
            }
            continue;
        }
        return st >= 200 && st < 400;
    }
    snprintf(err_out, esz, "Too many HTTP redirects");
    return false;
}
