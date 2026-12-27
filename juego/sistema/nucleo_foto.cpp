// Pictures of the upper screen as PNG, like the original's (referencia/original.py): a third of what a BMP writes.
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
extern "C" bool swGuardaFoto(const char *ruta, const u8 *p) { // p: 400 x 240, blue green red, the lowest row first
    constexpr u32 W = 400, H = 240, kFila = W * 3; const u32 crudo = (kFila + 1) * H; uLongf n = compressBound(crudo);
    u8 *f = static_cast<u8 *>(malloc(crudo)), *z = static_cast<u8 *>(malloc(n + 100)); bool bien = false;
    if (f && z) {
        u8 *d = f;
        for (u32 y = 0; y < H; ++y) { // each colour as its difference from the one of its three neighbours that foretells it best (Paeth)
            const u8 *s = p + (H - 1 - y) * kFila, *sobre = y ? s + kFila : nullptr; *d++ = 4;
            for (u32 i = 0; i < kFila; ++i) {
                const u32 q = i - i % 3 + 2 - i % 3; const int a = i >= 3 ? s[q - 3] : 0, b = sobre ? sobre[q] : 0, c = sobre && i >= 3 ? sobre[q - 3] : 0;
                const int pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c); *d++ = u8(s[q] - (pa <= pb && pa <= pc ? a : pb <= pc ? b : c));
            }
        }
        if (compress2(z + 41, &n, f, crudo, 2) == Z_OK) {
            const auto pon = [](u8 *a, u32 v) { v = __builtin_bswap32(v); memcpy(a, &v, 4); };
            const auto cierra = [&](u8 *a, u32 largo) { pon(a, largo); pon(a + 8 + largo, crc32(0, a + 4, largo + 4)); };
            memcpy(z, "\x89PNG\r\n\x1a\n", 8); memcpy(z + 12, "IHDR", 4); pon(z + 16, W); pon(z + 20, H); memcpy(z + 24, "\x08\x02\0\0\0", 5); cierra(z + 8, 13);
            memcpy(z + 37, "IDAT", 4); cierra(z + 33, n); u8 *e = z + 45 + n; memcpy(e + 4, "IEND", 4); cierra(e, 0);
            if (FILE *q = fopen(ruta, "wb")) { setvbuf(q, nullptr, _IONBF, 0); const size_t todo = e + 12 - z; bien = fwrite(z, 1, todo, q) == todo; bien &= fclose(q) == 0; }
        }
    }
    free(f); free(z); return bien;
}
