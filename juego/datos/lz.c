// LZ of the Wii/DS (0x10 and 0x11): decompress and compress (type 0x11, shortest possible: cheapest way from each byte to the end).
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
long lz_tam(const uint8_t *s) { long n = s[1] | s[2] << 8 | s[3] << 16; return n ? n : (long)(s[4] | s[5] << 8 | s[6] << 16) | (long)s[7] << 24; }
long lz_abre(const uint8_t *s, long ns, uint8_t *d) {
    const int ext = s[0] & 15; long n = lz_tam(s), o = 0; const uint8_t *f = s + ns; s += (s[1] | s[2] | s[3]) ? 4 : 8;
    while (o < n) {
        if (s >= f) return -1;
        int b = *s++;
        for (int i = 0; i < 8 && o < n; i++, b <<= 1) {
            if (s >= f) return -1;
            if (!(b & 0x80)) { d[o++] = *s++; continue; }
            long l, p; int t = s[0] >> 4;
            if (!ext) { l = t + 3; p = (s[0] & 15) << 8 | s[1]; s += 2; }
            else if (t == 0) { l = ((s[0] & 15) << 4 | s[1] >> 4) + 0x11; p = (s[1] & 15) << 8 | s[2]; s += 3; }
            else if (t == 1) { l = ((s[0] & 15) << 12 | s[1] << 4 | s[2] >> 4) + 0x111; p = (s[2] & 15) << 8 | s[3]; s += 4; }
            else { l = t + 1; p = (s[0] & 15) << 8 | s[1]; s += 2; }
            if (p + 1 > o) return -2;
            if (l > n - o) l = n - o;
            for (const uint8_t *r = d + o - p - 1; l--;) d[o++] = *r++;
        }
    }
    return n;
}
#define V 4096
#define H(p) ((s[p] * 0x9E5F + s[p + 1] * 0x1F35 + s[p + 2] * 0x3D9) & 0x7FFF)
static inline int bits(long l) { return l <= 0x10 ? 17 : l <= 0x110 ? 25 : 33; }
long lz_cierra(const uint8_t *s, long n, uint8_t *d) { // d: at least n + n/8 + 16
    int32_t *cab = malloc(4 << 15), *ant = malloc(4 * (n + 1)), *lar = malloc(4 * (n + 1)); uint16_t *atras = malloc(2 * (n + 1)); uint32_t *coste = malloc(4 * (n + 1));
    memset(cab, 0xFF, 4 << 15);
    uint8_t *o = d; *o++ = 0x11;
    if (n < 1 << 24) { *o++ = n; *o++ = n >> 8; *o++ = n >> 16; } else { *o++ = 0; *o++ = 0; *o++ = 0; *o++ = n; *o++ = n >> 8; *o++ = n >> 16; *o++ = n >> 24; }
    for (long i = 0; i < n; i++) { // the longest repeat at each byte
        long tope = n - i < 0x10110 ? n - i : 0x10110, ml = 0, mp = 0;
        if (tope < 3) { lar[i] = 0; continue; }
        if (i && lar[i - 1] > 0x200) ml = lar[i - 1] - 1, mp = atras[i - 1]; // inside a long one: go on with it
        else for (int32_t c = cab[H(i)]; c >= 0 && i - c <= V; c = ant[c]) {
            if (s[c + ml] != s[i + ml]) continue;
            long l = 0; while (l < tope && s[c + l] == s[i + l]) l++;
            if (l > ml) { ml = l; mp = i - c - 1; if (l == tope) break; }
        }
        lar[i] = ml; atras[i] = mp;
        int h = H(i); ant[i] = cab[h]; cab[h] = i;
    }
    coste[n] = 0;
    for (long i = n - 1; i >= 0; i--) {
        uint32_t m = coste[i + 1] + 9; int32_t e = 0; long L = lar[i];
        for (long l = 3; l <= L; l = l < 0x120 ? l + 1 : L > l ? L : l + 1) { uint32_t c = coste[i + l] + bits(l); if (c <= m) m = c, e = l; }
        coste[i] = m; lar[i] = e;
    }
    for (long i = 0; i < n;) {
        uint8_t *b = o++; *b = 0;
        for (int k = 0; k < 8 && i < n; k++) {
            long ml = lar[i], mp = atras[i];
            if (ml < 3) { *o++ = s[i++]; continue; }
            *b |= 0x80 >> k;
            if (ml <= 0x10) { *o++ = (ml - 1) << 4 | mp >> 8; *o++ = mp; }
            else if (ml <= 0x110) { long l = ml - 0x11; *o++ = l >> 4; *o++ = l << 4 | mp >> 8; *o++ = mp; }
            else { long l = ml - 0x111; *o++ = 0x10 | l >> 12; *o++ = l >> 4; *o++ = l << 4 | mp >> 8; *o++ = mp; }
            i += ml;
        }
    }
    free(cab); free(ant); free(lar); free(atras); free(coste); return o - d;
}
