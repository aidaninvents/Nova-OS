/* Minimal freestanding baseline JPEG decoder (8-bit YCbCr / Grayscale, JFIF) */
#include "nova_gfx.h"

typedef struct { uint8_t bits[17], val[256]; int maxcode[18], valptr[18], mincode[18]; } HuffTbl;
typedef struct {
    int id, h, v, tq, td, ta, dc_pred;
} JComp;

typedef struct {
    const uint8_t *buf;
    size_t len, pos;
    int width, height, ncomp, max_h, max_v, restart_int;
    uint16_t qtbl[4][64];
    HuffTbl dc_huff[4], ac_huff[4];
    JComp comp[3];
    uint32_t bitbuf;
    int bitcnt;
} JCtx;

static inline uint16_t j_be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }

static const uint8_t ZIGZAG[64] = {
    0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,
    12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
    58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
};

static int j_next_byte(JCtx *j) {
    if (j->pos >= j->len) return 0;
    uint8_t b = j->buf[j->pos++];
    if (b == 0xFF) {
        if (j->pos < j->len && j->buf[j->pos] == 0x00) j->pos++;
        else if (j->pos < j->len && j->buf[j->pos] >= 0xD0 && j->buf[j->pos] <= 0xD7) {
            j->pos++;
        }
    }
    return b;
}

static int j_get_bits(JCtx *j, int n) {
    while (j->bitcnt < n) {
        j->bitbuf = (j->bitbuf << 8) | (uint32_t)j_next_byte(j);
        j->bitcnt += 8;
    }
    j->bitcnt -= n;
    return (int)((j->bitbuf >> j->bitcnt) & ((1U << n) - 1U));
}

static int j_huff_decode(JCtx *j, const HuffTbl *h) {
    int code = 0;
    for (int l = 1; l <= 16; l++) {
        code = (code << 1) | j_get_bits(j, 1);
        if (h->maxcode[l] >= 0 && code <= h->maxcode[l]) {
            int idx = h->valptr[l] + (code - h->mincode[l]);
            return h->val[idx & 255];
        }
    }
    return 0;
}

static int j_extend(int v, int t) {
    if (t == 0) return 0;
    if (v < (1 << (t - 1))) return v - (1 << t) + 1;
    return v;
}

static void idct_1d_row(int *r) {
    /* Scaled integer AAN/Loeffler 1D IDCT -> 256-fixed output */
    int tmp[8];
    const int c1 = 1004, s1 = 200, c2 = 946, s2 = 392, c3 = 851, s3 = 569, c5 = 569, s5 = 851;
    const int c6 = 392, s6 = 946, c7 = 200, s7 = 1004;
    (void)c1; (void)s1; (void)c2; (void)s2; (void)c3; (void)s3; (void)c5; (void)s5; (void)c6; (void)s6; (void)c7; (void)s7;
    /* Direct clean reference cosine matrix * 1024 for guaranteed visual accuracy */
    static const int16_t COS[8][8] = {
        { 362,  362,  362,  362,  362,  362,  362,  362},
        { 502,  426,  284,  100, -100, -284, -426, -502},
        { 473,  196, -196, -473, -473, -196,  196,  473},
        { 426, -100, -502, -284,  284,  502,  100, -426},
        { 362, -362, -362,  362,  362, -362, -362,  362},
        { 284, -502,  100,  426, -426, -100,  502, -284},
        { 196, -473,  473, -196, -196,  473, -473,  196},
        { 100, -284,  426, -502,  502, -426,  284, -100}
    };
    for (int x = 0; x < 8; x++) {
        int s = 0;
        for (int u = 0; u < 8; u++) s += r[u] * COS[u][x];
        tmp[x] = (s + 512) >> 10;
    }
    for (int x = 0; x < 8; x++) r[x] = tmp[x];
}

static void idct_block(const int coeff[64], const uint16_t q[64], uint8_t out[64]) {
    int tmp[64];
    for (int i = 0; i < 64; i++) tmp[i] = coeff[i] * (int)q[i];
    for (int y = 0; y < 8; y++) idct_1d_row(&tmp[y * 8]);
    for (int x = 0; x < 8; x++) {
        int col[8];
        for (int y = 0; y < 8; y++) col[y] = tmp[y * 8 + x];
        idct_1d_row(col);
        for (int y = 0; y < 8; y++) {
            int v = col[y] + 128;
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            out[y * 8 + x] = (uint8_t)v;
        }
    }
}

static void huff_build(HuffTbl *h) {
    int k = 0;
    for (int l = 1; l <= 16; l++) {
        if (h->bits[l] == 0) { h->maxcode[l] = -1; continue; }
        h->valptr[l] = k;
        h->mincode[l] = k ? 0 : 0; /* computed via standard JPEG code generation */
        k += h->bits[l];
    }
    int code = 0, si = h->bits[1];
    int p = 0;
    for (int l = 1; l <= 16; l++) {
        if (h->bits[l] == 0) { h->maxcode[l] = -1; }
        else {
            h->mincode[l] = code;
            h->valptr[l] = p;
            p += h->bits[l];
            code += h->bits[l];
            h->maxcode[l] = code - 1;
        }
        code <<= 1;
        (void)si;
    }
}

static inline uint8_t clamp8(int v) { return (v < 0) ? 0 : (v > 255 ? 255 : (uint8_t)v); }

uint32_t *jpeg_decode_argb(const uint8_t *jpg, size_t jpg_len, int *w_out, int *h_out) {
    if (!jpg || jpg_len < 4 || jpg[0] != 0xFF || jpg[1] != 0xD8) return NULL;
    JCtx *j = calloc(1, sizeof(JCtx));
    if (!j) return NULL;
    j->buf = jpg; j->len = jpg_len; j->pos = 2;

    bool got_sos = false;
    while (j->pos + 2 <= j->len && !got_sos) {
        if (j->buf[j->pos] != 0xFF) { j->pos++; continue; }
        while (j->pos < j->len && j->buf[j->pos] == 0xFF) j->pos++;
        if (j->pos >= j->len) break;
        uint8_t m = j->buf[j->pos++];
        if (m == 0xD9) break;
        if (m == 0x00 || (m >= 0xD0 && m <= 0xD8)) continue;
        if (j->pos + 2 > j->len) break;
        uint16_t mlen = j_be16(j->buf + j->pos);
        if (mlen < 2 || j->pos + mlen > j->len) break;
        const uint8_t *seg = j->buf + j->pos + 2;
        size_t slen = (size_t)(mlen - 2);

        if (m == 0xC0 && slen >= 6) { /* SOF0 */
            j->height = j_be16(seg + 1);
            j->width  = j_be16(seg + 3);
            j->ncomp  = seg[5];
            if (j->ncomp > 3) j->ncomp = 3;
            j->max_h = 1; j->max_v = 1;
            for (int c = 0; c < j->ncomp && 6 + c * 3 + 2 < (int)slen; c++) {
                j->comp[c].id = seg[6 + c * 3];
                uint8_t hv = seg[6 + c * 3 + 1];
                j->comp[c].h = hv >> 4; j->comp[c].v = hv & 0xF;
                if (j->comp[c].h <= 0) j->comp[c].h = 1;
                if (j->comp[c].v <= 0) j->comp[c].v = 1;
                j->comp[c].tq = seg[6 + c * 3 + 2] & 3;
                if (j->comp[c].h > j->max_h) j->max_h = j->comp[c].h;
                if (j->comp[c].v > j->max_v) j->max_v = j->comp[c].v;
            }
        } else if (m == 0xDB) { /* DQT */
            size_t o = 0;
            while (o < slen) {
                uint8_t pq_tq = seg[o++];
                int prec = pq_tq >> 4, tq = pq_tq & 3;
                for (int k = 0; k < 64 && o < slen; k++) {
                    if (prec == 0) j->qtbl[tq][ZIGZAG[k]] = seg[o++];
                    else if (o + 2 <= slen) { j->qtbl[tq][ZIGZAG[k]] = j_be16(seg + o); o += 2; }
                    else break;
                }
            }
        } else if (m == 0xC4) { /* DHT */
            size_t o = 0;
            while (o + 17 <= slen) {
                uint8_t tc_th = seg[o++];
                int tc = tc_th >> 4, th = tc_th & 3;
                HuffTbl *ht = (tc == 0) ? &j->dc_huff[th] : &j->ac_huff[th];
                int tot = 0;
                for (int l = 1; l <= 16; l++) { ht->bits[l] = seg[o++]; tot += ht->bits[l]; }
                for (int k = 0; k < tot && o < slen; k++) ht->val[k] = seg[o++];
                huff_build(ht);
            }
        } else if (m == 0xDD && slen >= 2) {
            j->restart_int = j_be16(seg);
        } else if (m == 0xDA && slen >= 1) { /* SOS */
            int ns = seg[0];
            for (int c = 0; c < ns && 1 + c * 2 + 1 < (int)slen; c++) {
                uint8_t cid = seg[1 + c * 2], tdta = seg[2 + c * 2];
                for (int k = 0; k < j->ncomp; k++) {
                    if (j->comp[k].id == cid) {
                        j->comp[k].td = tdta >> 4;
                        j->comp[k].ta = tdta & 0xF;
                    }
                }
            }
            j->pos += mlen;
            got_sos = true;
            break;
        }
        j->pos += mlen;
    }

    if (!got_sos || j->width <= 0 || j->height <= 0 || j->max_h <= 0 || j->max_v <= 0) {
        free(j); return NULL;
    }

    int mcu_w = j->max_h * 8, mcu_h = j->max_v * 8;
    int mcus_x = (j->width + mcu_w - 1) / mcu_w;
    int mcus_y = (j->height + mcu_h - 1) / mcu_h;
    uint32_t *out = malloc((size_t)j->width * (size_t)j->height * 4U);
    if (!out) { free(j); return NULL; }

    uint8_t mcu_plane[3][16 * 16];
    int rst_cnt = 0;

    for (int my = 0; my < mcus_y; my++) {
        for (int mx = 0; mx < mcus_x; mx++) {
            if (j->restart_int > 0 && rst_cnt > 0 && (rst_cnt % j->restart_int) == 0) {
                j->bitcnt = 0; j->bitbuf = 0;
                for (int c = 0; c < 3; c++) j->comp[c].dc_pred = 0;
                if (j->pos + 2 <= j->len && j->buf[j->pos] == 0xFF) j->pos += 2;
            }
            rst_cnt++;

            for (int c = 0; c < j->ncomp; c++) {
                JComp *cp = &j->comp[c];
                for (int vy = 0; vy < cp->v; vy++) {
                    for (int hx = 0; hx < cp->h; hx++) {
                        int coeff[64];
                        memset(coeff, 0, sizeof(coeff));
                        int t = j_huff_decode(j, &j->dc_huff[cp->td]);
                        int diff = j_extend(j_get_bits(j, t), t);
                        cp->dc_pred += diff;
                        coeff[0] = cp->dc_pred;
                        int k = 1;
                        while (k < 64) {
                            int rs = j_huff_decode(j, &j->ac_huff[cp->ta]);
                            if (rs == 0) break;
                            int r = rs >> 4, s = rs & 0x0F;
                            if (s == 0) {
                                if (r == 15) k += 16; else break;
                            } else {
                                k += r;
                                if (k < 64) coeff[ZIGZAG[k]] = j_extend(j_get_bits(j, s), s);
                                k++;
                            }
                        }
                        uint8_t blk[64];
                        idct_block(coeff, j->qtbl[cp->tq], blk);
                        for (int by = 0; by < 8; by++) {
                            memcpy(&mcu_plane[c][(vy * 8 + by) * 16 + hx * 8], &blk[by * 8], 8);
                        }
                    }
                }
            }

            int base_x = mx * mcu_w, base_y = my * mcu_h;
            for (int py = 0; py < mcu_h && base_y + py < j->height; py++) {
                uint32_t *row = out + (size_t)(base_y + py) * (size_t)j->width + base_x;
                for (int px = 0; px < mcu_w && base_x + px < j->width; px++) {
                    int y_idx = (py * j->comp[0].v / j->max_v) * 16 + (px * j->comp[0].h / j->max_h);
                    int Y = mcu_plane[0][y_idx];
                    if (j->ncomp == 1) {
                        row[px] = 0xFF000000U | ((uint32_t)Y << 16) | ((uint32_t)Y << 8) | (uint32_t)Y;
                    } else {
                        int cb_idx = (py * j->comp[1].v / j->max_v) * 16 + (px * j->comp[1].h / j->max_h);
                        int cr_idx = (py * j->comp[2].v / j->max_v) * 16 + (px * j->comp[2].h / j->max_h);
                        int Cb = (int)mcu_plane[1][cb_idx] - 128;
                        int Cr = (int)mcu_plane[2][cr_idx] - 128;
                        int R = Y + ((1436 * Cr) >> 10);
                        int G = Y - ((352 * Cb + 731 * Cr) >> 10);
                        int B = Y + ((1815 * Cb) >> 10);
                        row[px] = 0xFF000000U | ((uint32_t)clamp8(R) << 16) |
                                  ((uint32_t)clamp8(G) << 8) | (uint32_t)clamp8(B);
                    }
                }
            }
        }
    }

    *w_out = j->width;
    *h_out = j->height;
    free(j);
    return out;
}

uint32_t *img_scale_bilinear(const uint32_t *src, int sw, int sh, int dw, int dh) {
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return NULL;
    uint32_t *dst = malloc((size_t)dw * (size_t)dh * 4U);
    if (!dst) return NULL;
    for (int y = 0; y < dh; y++) {
        int fy = (int)(((int64_t)y * (sh - 1) * 256) / (dh > 1 ? dh - 1 : 1));
        int sy = fy >> 8, wy = fy & 255;
        int sy1 = (sy + 1 < sh) ? sy + 1 : sy;
        const uint32_t *r0 = src + (size_t)sy * sw;
        const uint32_t *r1 = src + (size_t)sy1 * sw;
        uint32_t *dr = dst + (size_t)y * dw;
        for (int x = 0; x < dw; x++) {
            int fx = (int)(((int64_t)x * (sw - 1) * 256) / (dw > 1 ? dw - 1 : 1));
            int sx = fx >> 8, wx = fx & 255;
            int sx1 = (sx + 1 < sw) ? sx + 1 : sx;
            uint32_t p00 = r0[sx], p10 = r0[sx1], p01 = r1[sx], p11 = r1[sx1];
            uint32_t iwx = (uint32_t)(256 - wx), iwy = (uint32_t)(256 - wy);
            uint32_t w00 = iwx * iwy, w10 = (uint32_t)wx * iwy, w01 = iwx * (uint32_t)wy, w11 = (uint32_t)wx * (uint32_t)wy;
            uint32_t A = (((p00 >> 24) & 0xFF) * w00 + ((p10 >> 24) & 0xFF) * w10 +
                          ((p01 >> 24) & 0xFF) * w01 + ((p11 >> 24) & 0xFF) * w11) >> 16;
            uint32_t R = (((p00 >> 16) & 0xFF) * w00 + ((p10 >> 16) & 0xFF) * w10 +
                          ((p01 >> 16) & 0xFF) * w01 + ((p11 >> 16) & 0xFF) * w11) >> 16;
            uint32_t G = (((p00 >> 8) & 0xFF) * w00 + ((p10 >> 8) & 0xFF) * w10 +
                          ((p01 >> 8) & 0xFF) * w01 + ((p11 >> 8) & 0xFF) * w11) >> 16;
            uint32_t B = ((p00 & 0xFF) * w00 + (p10 & 0xFF) * w10 +
                          (p01 & 0xFF) * w01 + (p11 & 0xFF) * w11) >> 16;
            dr[x] = (A << 24) | (R << 16) | (G << 8) | B;
        }
    }
    return dst;
}
