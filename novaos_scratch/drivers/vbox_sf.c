#include "nova_vbox.h"
#include "nova_arch.h"

/* VirtualBox VMMDev PCI 80EE:CAFE + HGCM "VBoxSharedFolders" Protocol */
#define VMMDEV_REQ_VERSION          0x10001U
#define VMMDEV_REQ_REPORT_GUEST     50U
#define VMMDEV_REQ_HGCM_CONNECT     60U
#define VMMDEV_REQ_HGCM_CALL64      63U
#define VINF_HGCM_ASYNC_EXECUTE     2903
#define HGCM_LOC_LOCALHOST          2U

#define HGCM_PARM_32BIT             1U
#define HGCM_PARM_64BIT             2U
#define HGCM_PARM_LINADDR           4U
#define HGCM_PARM_LINADDR_IN        5U
#define HGCM_PARM_LINADDR_OUT       6U

#define SHFL_FN_QUERY_MAPPINGS      1U
#define SHFL_FN_QUERY_MAP_NAME      2U
#define SHFL_FN_CREATE              3U
#define SHFL_FN_CLOSE               4U
#define SHFL_FN_READ                5U
#define SHFL_FN_WRITE               6U
#define SHFL_FN_LIST                8U
#define SHFL_FN_SET_UTF8            16U
#define SHFL_FN_MAP_FOLDER          17U

#define SHFL_CF_DIRECTORY           0x00000004U
#define SHFL_CF_ACT_OPEN_IF_EXISTS  0x00000000U
#define SHFL_CF_ACT_CREATE_IF_NEW   0x00000000U
#define SHFL_CF_ACT_REPLACE_IF_EX   0x00000020U
#define SHFL_CF_ACT_FAIL_IF_NEW     0x00000100U
#define SHFL_CF_ACCESS_READ         0x00001000U
#define SHFL_CF_ACCESS_WRITE        0x00002000U
#define SHFL_CF_ACCESS_READWRITE    0x00003000U

typedef struct __attribute__((packed)) {
    uint32_t size;
    uint32_t version;
    uint32_t requestType;
    int32_t  rc;
    uint32_t reserved1;
    uint32_t reserved2;
} VmmHdr;

typedef struct __attribute__((packed)) {
    VmmHdr   header;
    uint32_t fu32Flags;
    int32_t  result;
} VmmHgcmHdr;

typedef struct __attribute__((packed)) {
    VmmHgcmHdr hdr;
    uint32_t   locType;
    char       locName[128];
    uint32_t   u32ClientID;
} VmmHgcmConnect;

typedef struct __attribute__((packed)) {
    uint32_t type;
    union __attribute__((packed)) {
        uint32_t value32;
        uint64_t value64;
        struct __attribute__((packed)) { uint32_t size; uint64_t linearAddr; } ptr;
    } u;
} HgcmParm64;
_Static_assert(sizeof(HgcmParm64) == 16, "HgcmParm64 must be 16 bytes");

typedef struct __attribute__((packed)) {
    VmmHgcmHdr hdr;
    uint32_t   clientId;
    uint32_t   function;
    uint32_t   cParms;
    HgcmParm64 parms[8];
} VmmHgcmCall;

typedef struct __attribute__((packed)) {
    uint16_t u16Size;
    uint16_t u16Length;
    char     ach[260];
} ShflStr;

typedef struct __attribute__((packed)) {
    uint64_t cbObject;
    uint64_t cbAllocated;
    int64_t  AccessTime;
    int64_t  ModificationTime;
    int64_t  ChangeTime;
    int64_t  BirthTime;
    uint32_t fMode;
    uint32_t enmAdditional;
    uint32_t u32User;
    uint32_t u32Group;
    uint32_t hardlinks;
    uint32_t inode_id_device;
    uint64_t inode_id;
    uint32_t flags;
    uint32_t generation_id;
    uint32_t device;
} ShflFsObjInfo;
_Static_assert(sizeof(ShflFsObjInfo) == 92, "ShflFsObjInfo must be 92 bytes");

typedef struct __attribute__((packed)) {
    uint64_t      Handle;
    uint32_t      Result;
    uint32_t      CreateFlags;
    ShflFsObjInfo Info;
} ShflCreateParms;
_Static_assert(sizeof(ShflCreateParms) == 108, "ShflCreateParms must be 108 bytes");

typedef struct __attribute__((packed)) {
    ShflFsObjInfo Info;
    uint16_t      cchShortName;
    uint16_t      uszShortName[14];
    ShflStr       name;
} ShflDirInfo;

typedef struct __attribute__((packed)) {
    uint32_t u32Flags;
    uint32_t root;
} ShflMapping;

static uint16_t g_vmm_io = 0;
static uint32_t g_shfl_cid = 0;
static bool     g_sf_ok = false;
static char     g_sf_status[96] = "Not VirtualBox VMMDev";

typedef struct __attribute__((packed)) {
    VmmHdr   header;
    uint32_t interfaceVersion;
    uint32_t osType;
} VmmReportGuest;

static void vmm_issue(void *req) {
    uint32_t pa = (uint32_t)(uintptr_t)req;
    outl(g_vmm_io, pa);
}

static void vmm_wait_hgcm(volatile VmmHgcmHdr *hdr) {
    if (hdr->header.rc == VINF_HGCM_ASYNC_EXECUTE || !(hdr->fu32Flags & 1U)) {
        for (int i = 0; i < 400 && !(hdr->fu32Flags & 1U); i++) sleep_ms(1);
    }
}

static int hgcm_call(uint32_t fn, uint32_t nparms, HgcmParm64 *parms) {
    if (!g_sf_ok) return -1;
    VmmHgcmCall *c = calloc(1, sizeof(*c));
    c->hdr.header.size = 44U + nparms * (uint32_t)sizeof(HgcmParm64);
    c->hdr.header.version = VMMDEV_REQ_VERSION;
    c->hdr.header.requestType = VMMDEV_REQ_HGCM_CALL64;
    c->clientId = g_shfl_cid;
    c->function = fn;
    c->cParms   = nparms;
    for (uint32_t i = 0; i < nparms && i < 8; i++) c->parms[i] = parms[i];
    vmm_issue(c);
    vmm_wait_hgcm(&c->hdr);
    for (uint32_t i = 0; i < nparms && i < 8; i++) parms[i] = c->parms[i];
    int rc = c->hdr.header.rc;
    int res = c->hdr.result;
    free(c);
    return (rc >= 0) ? res : rc;
}

static void fill_shfl_str(ShflStr *s, const char *str) {
    size_t l = strlen(str);
    if (l >= 256) l = 255;
    s->u16Size = (uint16_t)(l + 1);
    s->u16Length = (uint16_t)l;
    memcpy(s->ach, str, l);
    s->ach[l] = '\0';
}

bool vbox_sf_init(void) {
    g_sf_ok = false; g_shfl_cid = 0;
    NovaPciDev devs[32];
    int nd = pci_scan(devs, 32);
    for (int i = 0; i < nd; i++) {
        if (devs[i].vendor_id == 0x80EE && devs[i].device_id == 0xCAFE) {
            uint32_t b0 = devs[i].bar[0];
            if (b0 & 1U) g_vmm_io = (uint16_t)(b0 & ~3U);
            uint32_t cmd = pci_read32(devs[i].bus, devs[i].slot, devs[i].func, 0x04);
            pci_write32(devs[i].bus, devs[i].slot, devs[i].func, 0x04, cmd | 0x07U);
            break;
        }
    }
    if (!g_vmm_io) {
        snprintf(g_sf_status, sizeof(g_sf_status), "No VMMDev (80EE:CAFE) - using C:\\Shared");
        return false;
    }

    /* Tell VMMDev we are a 64-bit guest capable of VMMDev HGCM */
    VmmReportGuest *rg = calloc(1, sizeof(*rg));
    rg->header.size = sizeof(*rg);
    rg->header.version = VMMDEV_REQ_VERSION;
    rg->header.requestType = VMMDEV_REQ_REPORT_GUEST;
    rg->interfaceVersion = 0x00010001U;
    rg->osType = 0x10000U;
    vmm_issue(rg);
    serial_printf("[VBOXSF] VMMDev io=0x%x report_rc=%d\n", g_vmm_io, rg->header.rc);
    free(rg);

    VmmHgcmConnect *con = calloc(1, sizeof(*con));
    con->hdr.header.size = sizeof(*con);
    con->hdr.header.version = VMMDEV_REQ_VERSION;
    con->hdr.header.requestType = VMMDEV_REQ_HGCM_CONNECT;
    con->locType = HGCM_LOC_LOCALHOST;
    snprintf(con->locName, sizeof(con->locName), "VBoxSharedFolders");
    vmm_issue(con);
    vmm_wait_hgcm(&con->hdr);
    serial_printf("[VBOXSF] HGCM connect rc=%d res=%d flags=0x%x cid=%u\n",
                  con->hdr.header.rc, con->hdr.result, con->hdr.fu32Flags, con->u32ClientID);
    if (con->hdr.header.rc >= 0 && con->hdr.result >= 0 && con->u32ClientID != 0) {
        g_shfl_cid = con->u32ClientID;
        g_sf_ok = true;
        free(con);
        HgcmParm64 p[1]; memset(p, 0, sizeof(p));
        hgcm_call(SHFL_FN_SET_UTF8, 0, p);
        snprintf(g_sf_status, sizeof(g_sf_status), "VirtualBox Shared Folders Connected (cid=%u)", g_shfl_cid);
        serial_printf("[VBOXSF] %s\n", g_sf_status);
        return true;
    }
    free(con);
    snprintf(g_sf_status, sizeof(g_sf_status), "VBoxSF connect unavailable (using C:\\Shared)");
    return false;
}

bool vbox_sf_available(void) { return g_sf_ok; }
const char *vbox_sf_status_str(void) { return g_sf_status; }

static uint32_t shfl_map_name(const char *name) {
    ShflStr *fn = calloc(1, sizeof(*fn));
    fill_shfl_str(fn, name);
    HgcmParm64 mp[4]; memset(mp, 0, sizeof(mp));
    mp[0].type = HGCM_PARM_LINADDR; mp[0].u.ptr.size = 4U + fn->u16Size; mp[0].u.ptr.linearAddr = (uint64_t)(uintptr_t)fn;
    mp[1].type = HGCM_PARM_32BIT;   mp[1].u.value32 = 0;
    mp[2].type = HGCM_PARM_32BIT;   mp[2].u.value32 = (uint32_t)'/';
    mp[3].type = HGCM_PARM_32BIT;   mp[3].u.value32 = 0;
    int mrc = hgcm_call(SHFL_FN_MAP_FOLDER, 4, mp);
    serial_printf("[VBOXSF] MAP_FOLDER('%s') rc=%d root=%u\n", name, mrc, mp[1].u.value32);
    free(fn);
    return (mrc >= 0) ? mp[1].u.value32 : 0;
}

int vbox_sf_list_shares(NovaSfShare *out, int max_n) {
    if (!g_sf_ok) return 0;
    ShflMapping maps[16]; memset(maps, 0, sizeof(maps));
    HgcmParm64 p[3]; memset(p, 0, sizeof(p));
    p[0].type = HGCM_PARM_32BIT; p[0].u.value32 = 0; /* flags */
    p[1].type = HGCM_PARM_32BIT; p[1].u.value32 = 16; /* max count */
    p[2].type = HGCM_PARM_LINADDR_OUT; p[2].u.ptr.size = sizeof(maps); p[2].u.ptr.linearAddr = (uint64_t)(uintptr_t)maps;
    int qrc = hgcm_call(SHFL_FN_QUERY_MAPPINGS, 3, p);
    uint32_t cnt_m = p[1].u.value32;
    serial_printf("[VBOXSF] QUERY_MAPPINGS rc=%d cnt=%u\n", qrc, cnt_m);
    if (qrc < 0) cnt_m = 0;

    int cnt = 0;
    for (uint32_t i = 0; i < cnt_m && cnt < max_n; i++) {
        ShflStr *nm = calloc(1, sizeof(*nm));
        nm->u16Size = 256;
        HgcmParm64 mp[2]; memset(mp, 0, sizeof(mp));
        mp[0].type = HGCM_PARM_32BIT; mp[0].u.value32 = maps[i].root;
        mp[1].type = HGCM_PARM_LINADDR; mp[1].u.ptr.size = sizeof(*nm); mp[1].u.ptr.linearAddr = (uint64_t)(uintptr_t)nm;
        int mrc = hgcm_call(SHFL_FN_QUERY_MAP_NAME, 2, mp);
        serial_printf("[VBOXSF] MAP_NAME[%u] root=%u rc=%d name='%s'\n", i, maps[i].root, mrc, nm->ach);
        if (mrc >= 0 && nm->ach[0]) {
            uint32_t mapped_root = shfl_map_name(nm->ach);
            out[cnt].root_handle = mapped_root ? mapped_root : maps[i].root;
            snprintf(out[cnt].name, sizeof(out[cnt].name), "%s", nm->ach);
            cnt++;
        }
        free(nm);
    }
    if (cnt == 0 && max_n > 0) {
        uint32_t r = shfl_map_name("NovaShare");
        if (r != 0) {
            out[0].root_handle = r;
            snprintf(out[0].name, sizeof(out[0].name), "NovaShare");
            cnt = 1;
        }
    }
    return cnt;
}

static uint64_t shfl_open_obj(uint32_t root, const char *path, bool is_dir, bool create_write) {
    ShflStr *ps = calloc(1, sizeof(*ps));
    ShflCreateParms *cp = calloc(1, sizeof(*cp));
    char norm[260];
    if (!path || !*path || strcmp(path, "\\") == 0 || strcmp(path, "/") == 0) snprintf(norm, sizeof(norm), "/");
    else if (path[0] == '/') snprintf(norm, sizeof(norm), "%s", path);
    else snprintf(norm, sizeof(norm), "/%s", path);
    for (int i = 0; norm[i]; i++) if (norm[i] == '\\') norm[i] = '/';
    fill_shfl_str(ps, norm);
    cp->Handle = ~0ULL;
    cp->CreateFlags = (is_dir ? SHFL_CF_DIRECTORY : 0) |
                      (create_write ? (SHFL_CF_ACT_CREATE_IF_NEW | SHFL_CF_ACT_REPLACE_IF_EX | SHFL_CF_ACCESS_READWRITE)
                                    : (SHFL_CF_ACT_OPEN_IF_EXISTS | SHFL_CF_ACT_FAIL_IF_NEW | SHFL_CF_ACCESS_READ));
    cp->Info.fMode = is_dir ? 0x4000U : 0;
    HgcmParm64 p[3]; memset(p, 0, sizeof(p));
    p[0].type = HGCM_PARM_32BIT; p[0].u.value32 = root;
    p[1].type = HGCM_PARM_LINADDR; p[1].u.ptr.size = 4U + ps->u16Size; p[1].u.ptr.linearAddr = (uint64_t)(uintptr_t)ps;
    p[2].type = HGCM_PARM_LINADDR; p[2].u.ptr.size = sizeof(*cp); p[2].u.ptr.linearAddr = (uint64_t)(uintptr_t)cp;
    int rc = hgcm_call(SHFL_FN_CREATE, 3, p);
    uint64_t h = cp->Handle;
    uint32_t res = cp->Result;
    serial_printf("[VBOXSF] open('%s', dir=%d) rc=%d res=%u h=%llu\n",
                  (path && *path) ? path : "\\", is_dir, rc, res, (unsigned long long)h);
    free(ps); free(cp);
    return (rc >= 0 && h != 0 && h != ~0ULL) ? h : 0;
}

static void shfl_close_obj(uint32_t root, uint64_t handle) {
    if (!handle) return;
    HgcmParm64 p[2]; memset(p, 0, sizeof(p));
    p[0].type = HGCM_PARM_32BIT; p[0].u.value32 = root;
    p[1].type = HGCM_PARM_64BIT; p[1].u.value64 = handle;
    hgcm_call(SHFL_FN_CLOSE, 2, p);
}

int vbox_sf_list_dir(uint32_t root, const char *subpath, NovaSfEntry *out, int max_n) {
    if (!g_sf_ok) return 0;
    uint64_t dh = shfl_open_obj(root, subpath, true, false);
    if (!dh) return 0;

    uint32_t bufsz = 16384;
    uint8_t *buf = calloc(1, bufsz);
    ShflStr *mask = calloc(1, sizeof(*mask));
    char mpat[260];
    if (subpath && *subpath) snprintf(mpat, sizeof(mpat), "/%s/*", (*subpath == '/' || *subpath == '\\') ? subpath + 1 : subpath);
    else snprintf(mpat, sizeof(mpat), "/*");
    fill_shfl_str(mask, mpat);

    int cnt = 0;
    uint32_t resume = 0;
    for (int round = 0; round < 8 && cnt < max_n; round++) {
        HgcmParm64 p[8]; memset(p, 0, sizeof(p));
        p[0].type = HGCM_PARM_32BIT; p[0].u.value32 = root;
        p[1].type = HGCM_PARM_64BIT; p[1].u.value64 = dh;
        p[2].type = HGCM_PARM_32BIT; p[2].u.value32 = 0; /* SHFL_LIST_NONE */
        p[3].type = HGCM_PARM_32BIT; p[3].u.value32 = bufsz;
        p[4].type = HGCM_PARM_LINADDR; p[4].u.ptr.size = 4U + mask->u16Size; p[4].u.ptr.linearAddr = (uint64_t)(uintptr_t)mask;
        p[5].type = HGCM_PARM_LINADDR; p[5].u.ptr.size = bufsz; p[5].u.ptr.linearAddr = (uint64_t)(uintptr_t)buf;
        p[6].type = HGCM_PARM_32BIT; p[6].u.value32 = resume;
        p[7].type = HGCM_PARM_32BIT; p[7].u.value32 = 0; /* cFiles out */
        int lrc = hgcm_call(SHFL_FN_LIST, 8, p);
        uint32_t used = p[3].u.value32;
        serial_printf("[VBOXSF] list rc=%d used=%u cFiles=%u\n", lrc, used, p[7].u.value32);
        if (lrc < 0) break;
        if (used == 0) break;

        uint32_t pos = 0;
        while (pos + __builtin_offsetof(ShflDirInfo, name.ach) <= used && cnt < max_n) {
            const ShflDirInfo *di = (const ShflDirInfo *)(buf + pos);
            uint32_t step = (uint32_t)__builtin_offsetof(ShflDirInfo, name.ach) + (uint32_t)di->name.u16Size;
            if (di->name.ach[0] && strcmp(di->name.ach, ".") != 0 && strcmp(di->name.ach, "..") != 0) {
                snprintf(out[cnt].name, sizeof(out[cnt].name), "%s", di->name.ach);
                out[cnt].size = di->Info.cbObject;
                out[cnt].is_dir = ((di->Info.fMode & 0xF000U) == 0x4000U);
                cnt++;
            }
            if (step == 0 || pos + step > used) break;
            pos += step;
        }
        resume = p[6].u.value32;
        if (resume == 0) break;
    }

    free(mask); free(buf);
    shfl_close_obj(root, dh);
    return cnt;
}

bool vbox_sf_read_file(uint32_t root, const char *path, uint8_t **data_out, size_t *sz_out) {
    if (!g_sf_ok || !path) return false;
    uint64_t fh = shfl_open_obj(root, path, false, false);
    if (!fh) return false;
    size_t cap = 65536, len = 0;
    uint8_t *buf = malloc(cap);
    uint8_t chunk[8192];
    for (;;) {
        HgcmParm64 p[5]; memset(p, 0, sizeof(p));
        p[0].type = HGCM_PARM_32BIT; p[0].u.value32 = root;
        p[1].type = HGCM_PARM_64BIT; p[1].u.value64 = fh;
        p[2].type = HGCM_PARM_64BIT; p[2].u.value64 = len;
        p[3].type = HGCM_PARM_32BIT; p[3].u.value32 = sizeof(chunk);
        p[4].type = HGCM_PARM_LINADDR_OUT; p[4].u.ptr.size = sizeof(chunk); p[4].u.ptr.linearAddr = (uint64_t)(uintptr_t)chunk;
        if (hgcm_call(SHFL_FN_READ, 5, p) < 0) break;
        uint32_t n = p[3].u.value32;
        if (n == 0) break;
        if (len + n + 1 > cap) {
            cap *= 2;
            uint8_t *nb = realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
        memcpy(buf + len, chunk, n);
        len += n;
        if (n < sizeof(chunk)) break;
    }
    shfl_close_obj(root, fh);
    buf[len] = '\0';
    *data_out = buf; *sz_out = len;
    return true;
}

bool vbox_sf_write_file(uint32_t root, const char *path, const void *data, size_t sz) {
    if (!g_sf_ok || !path) return false;
    uint64_t fh = shfl_open_obj(root, path, false, true);
    if (!fh) return false;
    const uint8_t *src = (const uint8_t *)data;
    size_t off = 0;
    while (off < sz) {
        uint32_t ch = (uint32_t)((sz - off > 8192) ? 8192 : (sz - off));
        HgcmParm64 p[5]; memset(p, 0, sizeof(p));
        p[0].type = HGCM_PARM_32BIT; p[0].u.value32 = root;
        p[1].type = HGCM_PARM_64BIT; p[1].u.value64 = fh;
        p[2].type = HGCM_PARM_64BIT; p[2].u.value64 = off;
        p[3].type = HGCM_PARM_32BIT; p[3].u.value32 = ch;
        p[4].type = HGCM_PARM_LINADDR_IN; p[4].u.ptr.size = ch; p[4].u.ptr.linearAddr = (uint64_t)(uintptr_t)(src + off);
        if (hgcm_call(SHFL_FN_WRITE, 5, p) < 0) { shfl_close_obj(root, fh); return false; }
        off += ch;
    }
    shfl_close_obj(root, fh);
    return true;
}
