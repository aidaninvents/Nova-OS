#include "nova_iso.h"
#include "nova_fat32.h"
#include "nova_arch.h"

typedef struct {
    bool     mounted;
    bool     from_mem;
    char     source_name[192];
    char     vol_label[36];
    const uint8_t *mem_buf;
    size_t   mem_len;
    bool     owns_mem;
    uint32_t root_lba;
    uint32_t root_sz;
    bool     is_joliet;
} IsoMountState;

static IsoMountState g_iso = {0};

static bool iso_read_sector(uint32_t lba, void *buf2048) {
    if (!g_iso.mounted || !buf2048) return false;
    uint64_t off = (uint64_t)lba * 2048ULL;
    if (g_iso.from_mem) {
        if (!g_iso.mem_buf || off + 2048ULL > g_iso.mem_len) {
            if (!g_iso.mem_buf || off >= g_iso.mem_len) return false;
            size_t avail = g_iso.mem_len - (size_t)off;
            memset(buf2048, 0, 2048);
            memcpy(buf2048, g_iso.mem_buf + off, avail);
            return true;
        }
        memcpy(buf2048, g_iso.mem_buf + off, 2048);
        return true;
    }
    size_t got = 0;
    return vfs_read_range(g_iso.source_name, off, 2048, buf2048, &got) && got == 2048;
}

static void iso_extract_rr_name(const uint8_t *rec, uint8_t rec_len, uint8_t id_len, char *out, size_t osz) {
    size_t su_off = 33U + id_len + ((id_len & 1U) == 0 ? 1U : 0U);
    out[0] = '\0';
    size_t op = 0;
    while (su_off + 4 <= rec_len) {
        uint8_t s0 = rec[su_off], s1 = rec[su_off + 1];
        uint8_t slen = rec[su_off + 2];
        if (slen < 4 || su_off + slen > rec_len) break;
        if (s0 == 'N' && s1 == 'M' && slen > 5) {
            uint8_t nlen = slen - 5U;
            if (op + nlen + 1 < osz) {
                memcpy(out + op, rec + su_off + 5, nlen);
                op += nlen;
                out[op] = '\0';
            }
            if (!(rec[su_off + 4] & 0x01)) break;
        }
        su_off += slen;
    }
}

static void iso_decode_joliet_name(const uint8_t *id, uint8_t id_len, char *out, size_t osz) {
    size_t k = 0;
    for (uint8_t i = 0; i + 1 < id_len && k + 1 < osz; i += 2) {
        uint16_t ch = ((uint16_t)id[i] << 8) | id[i + 1];
        if (ch == ';') break;
        out[k++] = (ch >= 0x20 && ch < 0x7F) ? (char)ch : '_';
    }
    out[k] = '\0';
}

static void iso_parse_rec_name(const uint8_t *rec, uint8_t rec_len, char *nm, size_t nsz) {
    uint8_t id_len = rec[32];
    iso_extract_rr_name(rec, rec_len, id_len, nm, nsz);
    if (nm[0]) return;
    if (g_iso.is_joliet) {
        iso_decode_joliet_name(rec + 33, id_len, nm, nsz);
    } else {
        int nl = (int)id_len < (int)nsz - 1 ? (int)id_len : (int)nsz - 1;
        memcpy(nm, rec + 33, (size_t)nl);
        nm[nl] = '\0';
        char *sc = strchr(nm, ';');
        if (sc) *sc = '\0';
        int ln = (int)strlen(nm);
        if (ln > 0 && nm[ln - 1] == '.') nm[ln - 1] = '\0';
    }
}

static bool iso_find_in_dir(uint32_t dir_lba, uint32_t dir_sz, const char *name,
                            uint32_t *out_lba, uint32_t *out_sz, bool *out_dir) {
    uint32_t secs = (dir_sz + 2047U) / 2048U;
    if (secs > 32) secs = 32;
    uint8_t secbuf[2048];
    for (uint32_t s = 0; s < secs; s++) {
        if (!iso_read_sector(dir_lba + s, secbuf)) break;
        uint32_t pos = 0;
        while (pos + 33 < 2048) {
            uint8_t rec_len = secbuf[pos];
            if (rec_len == 0) break;
            if (pos + rec_len > 2048) break;
            uint8_t id_len = secbuf[pos + 32];
            if (id_len > 0 && !(id_len == 1 && (secbuf[pos + 33] == 0 || secbuf[pos + 33] == 1))) {
                char nm[128];
                iso_parse_rec_name(secbuf + pos, rec_len, nm, sizeof(nm));
                if (strcasecmp(nm, name) == 0) {
                    memcpy(out_lba, secbuf + pos + 2, 4);
                    memcpy(out_sz,  secbuf + pos + 10, 4);
                    if (out_dir) *out_dir = (secbuf[pos + 25] & 0x02) != 0;
                    return true;
                }
            }
            pos += rec_len;
        }
    }
    return false;
}

static bool iso_resolve_path(const char *path, uint32_t *out_lba, uint32_t *out_sz, bool *out_dir) {
    if (!g_iso.mounted) return false;
    uint32_t lba = g_iso.root_lba, sz = g_iso.root_sz;
    bool is_d = true;
    const char *p = path ? path : "";
    while (*p == '/' || *p == '\\') p++;
    while (*p) {
        char comp[128];
        int k = 0;
        while (*p && *p != '/' && *p != '\\' && k < 127) comp[k++] = *p++;
        comp[k] = '\0';
        while (*p == '/' || *p == '\\') p++;
        if (!comp[0]) continue;
        if (!is_d || !iso_find_in_dir(lba, sz, comp, &lba, &sz, &is_d)) return false;
    }
    if (out_lba) *out_lba = lba;
    if (out_sz) *out_sz = sz;
    if (out_dir) *out_dir = is_d;
    return true;
}

void iso_mount_close(void) {
    if (g_iso.owns_mem && g_iso.mem_buf) free((void *)(uintptr_t)g_iso.mem_buf);
    memset(&g_iso, 0, sizeof(g_iso));
}

bool iso_mount_open(const char *fat_path, const uint8_t *opt_buf, size_t opt_len, char *vol_out, size_t vsz) {
    iso_mount_close();
    g_iso.mounted = true;
    if (opt_buf && opt_len >= 18 * 2048) {
        g_iso.from_mem = true;
        uint8_t *cp = malloc(opt_len);
        if (!cp) { g_iso.mounted = false; return false; }
        memcpy(cp, opt_buf, opt_len);
        g_iso.mem_buf = cp;
        g_iso.mem_len = opt_len;
        g_iso.owns_mem = true;
        snprintf(g_iso.source_name, sizeof(g_iso.source_name), "%s", fat_path ? fat_path : "ISO Image");
    } else if (fat_path && *fat_path) {
        g_iso.from_mem = false;
        snprintf(g_iso.source_name, sizeof(g_iso.source_name), "%s", fat_path);
    } else {
        g_iso.mounted = false;
        return false;
    }

    uint8_t sec[2048];
    bool got_pvd = false;
    for (int s = 16; s < 32; s++) {
        if (!iso_read_sector((uint32_t)s, sec)) break;
        if (memcmp(sec + 1, "CD001", 5) != 0) continue;
        if (sec[0] == 1 && !got_pvd) {
            got_pvd = true;
            memcpy(g_iso.vol_label, sec + 40, 32);
            g_iso.vol_label[32] = '\0';
            for (int k = 31; k >= 0 && g_iso.vol_label[k] == ' '; k--) g_iso.vol_label[k] = '\0';
            memcpy(&g_iso.root_lba, sec + 156 + 2, 4);
            memcpy(&g_iso.root_sz,  sec + 156 + 10, 4);
            g_iso.is_joliet = false;
        } else if (sec[0] == 2) {
            /* Prefer Joliet if present and no Rock Ridge needed, or keep PVD root if RR exists */
            if (sec[88] == 0x25 && sec[89] == 0x2F &&
                (sec[90] == 0x40 || sec[90] == 0x43 || sec[90] == 0x45)) {
                uint32_t jl = 0, js = 0;
                memcpy(&jl, sec + 156 + 2, 4);
                memcpy(&js, sec + 156 + 10, 4);
                if (jl > 0 && js > 0) {
                    /* Only switch to Joliet if PVD doesn't have Rock Ridge 'NM' entries */
                    uint8_t rsec[2048];
                    bool has_rr = false;
                    if (g_iso.root_lba && iso_read_sector(g_iso.root_lba, rsec)) {
                        for (uint32_t p = 0; p + 33 < 2048 && rsec[p]; p += rsec[p]) {
                            char rr[128];
                            iso_extract_rr_name(rsec + p, rsec[p], rsec[p + 32], rr, sizeof(rr));
                            if (rr[0]) { has_rr = true; break; }
                        }
                    }
                    if (!has_rr) {
                        g_iso.root_lba = jl;
                        g_iso.root_sz = js;
                        g_iso.is_joliet = true;
                    }
                }
            }
        } else if (sec[0] == 255) {
            break;
        }
    }
    if (!got_pvd) {
        iso_mount_close();
        return false;
    }
    if (vol_out && vsz > 0) snprintf(vol_out, vsz, "%s", g_iso.vol_label[0] ? g_iso.vol_label : "NOVA_ISO");
    serial_printf("[ISO] Mounted '%s' (%s, root_lba=%u, joliet=%d)\n",
                  g_iso.source_name, g_iso.vol_label, g_iso.root_lba, g_iso.is_joliet ? 1 : 0);
    return true;
}

bool iso_is_mounted(void) { return g_iso.mounted; }
const char *iso_mount_source_name(void) { return g_iso.source_name; }

int iso_mount_list_dir(const char *path, NovaMediaFile *out, int max_n) {
    if (!g_iso.mounted || !out || max_n <= 0) return 0;
    uint32_t dlba = 0, dsz = 0; bool is_d = false;
    if (!iso_resolve_path(path, &dlba, &dsz, &is_d) || !is_d) return 0;

    uint32_t secs = (dsz + 2047U) / 2048U;
    if (secs > 32) secs = 32;
    uint8_t secbuf[2048];
    int cnt = 0;
    const char *pref = path ? path : "";
    while (*pref == '/' || *pref == '\\') pref++;

    for (uint32_t s = 0; s < secs && cnt < max_n; s++) {
        if (!iso_read_sector(dlba + s, secbuf)) break;
        uint32_t pos = 0;
        while (pos + 33 < 2048 && cnt < max_n) {
            uint8_t rec_len = secbuf[pos];
            if (rec_len == 0 || pos + rec_len > 2048) break;
            uint8_t id_len = secbuf[pos + 32];
            if (id_len > 0 && !(id_len == 1 && (secbuf[pos + 33] == 0 || secbuf[pos + 33] == 1))) {
                char nm[128];
                iso_parse_rec_name(secbuf + pos, rec_len, nm, sizeof(nm));
                if (nm[0]) {
                    uint32_t ext_sz = 0;
                    memcpy(&ext_sz, secbuf + pos + 10, 4);
                    NovaMediaFile *f = &out[cnt++];
                    memset(f, 0, sizeof(*f));
                    snprintf(f->name, sizeof(f->name), "%s", nm);
                    if (*pref) snprintf(f->path, sizeof(f->path), "%s/%s", pref, nm);
                    else snprintf(f->path, sizeof(f->path), "%s", nm);
                    f->is_dir = (secbuf[pos + 25] & 0x02) != 0;
                    f->size = ext_sz;
                }
            }
            pos += rec_len;
        }
    }
    return cnt;
}

bool iso_mount_read_file(const char *path, uint8_t **data_out, size_t *size_out) {
    uint32_t lba = 0, sz = 0; bool is_d = false;
    if (!iso_resolve_path(path, &lba, &sz, &is_d) || is_d || sz == 0) return false;
    uint32_t secs = (sz + 2047U) / 2048U;
    uint8_t *buf = malloc((size_t)secs * 2048U + 1U);
    if (!buf) return false;
    for (uint32_t s = 0; s < secs; s++) {
        if (!iso_read_sector(lba + s, buf + (size_t)s * 2048U)) { free(buf); return false; }
    }
    buf[sz] = '\0';
    *data_out = buf;
    if (size_out) *size_out = sz;
    return true;
}
