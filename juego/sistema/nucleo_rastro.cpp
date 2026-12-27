// For looking for faults (enlaza.py -t): every game function notes when it starts and ends, and a thread of its own
// writes to the card, every second, where each thread is. rastro.py turns the addresses into names.
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef RASTRO
extern "C" { extern const bool swConRastro; const bool swConRastro = true; } // photographs and lists of what is drawn, now and then
#define SIN __attribute__((no_instrument_function))
namespace {
struct Pila { int n, veces; void *f[200]; };
Pila pilas[24]; int cuantas; __thread Pila *mia;
u32 vistas[32768], nNuevas; // the functions already called
int detalle = 1 << 30; // from this many functions on, every call is written (sdmc:/3ds/Skyward/desde.txt)
u32 *imagen, nImagen; volatile bool mirando; constexpr u32 kImagen = 400000; // every call of one picture (swImagen)
FILE *salida; LightLock turno = 1; volatile u32 llamadas;
SIN Pila *pila() { if (!mia) { const int i = __atomic_fetch_add(&cuantas, 1, __ATOMIC_SEQ_CST); mia = &pilas[i < 23 ? i : 23]; } return mia; }
SIN void escribe(const char *t) { LightLock_Lock(&turno); if (salida) { fputs(t, salida); fflush(salida); } LightLock_Unlock(&turno); }
SIN void vigila(void *) { // every second; and at once when nothing has been called for 10 ms in a place not seen before
    static char b[8192]; u32 antes = 0, justoAntes = 0, vistos[16] = {}; int nVistos = 0;
    for (int t = 1;; ++t) {
        svcSleepThread(10000000ll);
        const bool segundo = t % 100 == 0 && (t <= 2000 || t % 500 == 0), quieto = llamadas == justoAntes;
        justoAntes = llamadas;
        if (!segundo && !quieto) continue;
        if (!segundo) {
            u32 h = 0; for (int i = 0; i < cuantas && i < 24; ++i) for (int j = 0; j < pilas[i].n && j < 200; ++j) h = h * 31 + u32(pilas[i].f[j]) + i;
            bool ya = false; for (int i = 0; i < 16; ++i) ya |= vistos[i] == h;
            if (ya) continue;
            vistos[nVistos++ & 15] = h;
        }
        int k = snprintf(b, sizeof b, segundo ? "@%d.%02d %lu llamadas\n" : "!%d.%02d quieto\n", t / 100, t % 100, llamadas - antes); if (segundo) antes = llamadas;
        for (int i = 0; i < cuantas && i < 24; ++i) {
            const int n = pilas[i].n; k += snprintf(b + k, sizeof b - k, "#%d", i);
            for (int j = n > 40 ? n - 40 : 0; j < n && j < 200 && k < 8000; ++j) k += snprintf(b + k, sizeof b - k, " %lx", u32(pilas[i].f[j]));
            k += snprintf(b + k, sizeof b - k, "\n");
        }
        escribe(b);
    }
}
}
extern "C" {
SIN void __cyg_profile_func_enter(void *f, void *) { Pila *p = pila(); if (p->n < 200) p->f[p->n] = f; ++p->n; ++llamadas;
    if (mirando && p == pilas + 1 && nImagen < kImagen) imagen[nImagen++] = u32(f) | u32(p->n < 63 ? p->n : 63) << 26;
    if (int(nNuevas) >= detalle) { char b[24]; escribe((snprintf(b, sizeof b, "%d> %lx\n", int(p - pilas), u32(f)), b)); }
    u32 h = u32(f) >> 2 & 32767; while (vistas[h] && vistas[h] != u32(f)) h = (h + 1) & 32767;
    if (!vistas[h]) { vistas[h] = u32(f); if (salida) ++nNuevas; char b[16]; escribe((snprintf(b, sizeof b, "+ %lx\n", u32(f)), b)); } } // written at once: the last ones tell where it died
SIN void __cyg_profile_func_exit(void *, void *) { Pila *p = pila(); if (p->n > 0) --p->n; }
SIN void swRastro(const char *t) { escribe(t); }
SIN void swFoto(const void *p, unsigned n, unsigned paso) { // rows from the bottom, blue green red (fotos.py)
    char b[64]; mkdir("sdmc:/3ds/Skyward/fotos", 0777); snprintf(b, sizeof b, "sdmc:/3ds/Skyward/fotos/%05u.raw", paso);
    if (FILE *f = fopen(b, "wb")) { fwrite(p, 1, n, f); fclose(f); }
}
SIN void swImagen(bool si) {
    if (si) { if (!imagen) imagen = static_cast<u32 *>(malloc(kImagen * 4)); nImagen = 0; mirando = imagen != 0; return; }
    if (!mirando) return;
    mirando = false; FILE *f = fopen("sdmc:/3ds/Skyward/imagen.bin", "wb"); if (f) { fwrite(imagen, 4, nImagen, f); fclose(f); }
}
SIN void swRastroEmpieza() {
    mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/Skyward", 0777);
    salida = fopen("sdmc:/3ds/Skyward/rastro.txt", "w"); escribe("empieza\n");
    if (FILE *f = fopen("sdmc:/3ds/Skyward/desde.txt", "r")) { if (fscanf(f, "%d", &detalle) != 1) detalle = 1 << 30; fclose(f); }
    threadCreate(vigila, 0, 0x4000, 0x18, 0, true);
}
}
#else
extern "C" { extern const bool swConRastro; const bool swConRastro = false; void swRastro(const char *) {} void swImagen(bool) {} void swFoto(const void *, unsigned, unsigned) {} void swRastroEmpieza() {} }
#endif
