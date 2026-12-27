// Reads of whole words from a place that is not a multiple of 4, in a program built for it (objetos.py -a, enlaza.py -a).
// The console stops at those done with floats or with several words at once, and the emulator at none. Each one is told once.
#include "rvl/OS.h"
struct Sitio { const char *archivo; u32 linea, columna; };
struct Tipo { u16 clase, info; char nombre[1]; };
struct Dato { Sitio donde; const Tipo *tipo; u8 log2, acceso; };
extern "C" void __ubsan_handle_type_mismatch_v1(Dato *d, uintptr_t p) {
    if (!d->donde.linea || d->log2 < 2 || !(p & 3)) return;
    const char *a = d->donde.archivo; for (const char *c = a; *c; ++c) if (*c == '/' && c[1] && c > a + 40) { a = c + 1; break; }
    OSReport("DESALINEADO %s:%u %s en %08x, multiplo de %u (%s)\n", a, unsigned(d->donde.linea), d->tipo->nombre, unsigned(p), 1u << d->log2, d->acceso ? "escribe" : "lee"); d->donde.linea = 0;
}
