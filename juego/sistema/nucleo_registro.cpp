// The log (registro.txt, or log.txt in a forge.test run) and what happens when a thread faults. The method is Wind Waker's
// (system/log.cpp): lines go to a ring in memory and a thread of low priority writes them to the card, many at a time.
#include <algorithm>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "nucleo_dentro.h"
extern "C" { void swRastro(const char *); void swSueltaCerrojo(); extern volatile unsigned swPasos; }
namespace nucleo::registro {
namespace {
constexpr size_t kAnillo = 128 * 1024, kTrozo = 16 * 1024;
char anillo[kAnillo], trozo[kTrozo]; size_t puesto, escrito; // bytes since the start
LightLock cerrojoAnillo = 1, cerrojoArchivo = 1; LightEvent hay; Thread escritor; volatile bool acaba; Handle archivo; u64 sitio;

// Through the FS service itself: what is written is on the card when it returns, and a fault can still use it.
bool escribe(const char *t, size_t n) { u32 k = 0; if (!archivo || R_FAILED(FSFILE_Write(archivo, &k, sitio, t, n, FS_WRITE_FLUSH))) return false; sitio += k; return k == n; }
void saca(size_t desde, char *a, size_t n) { const size_t i = desde % kAnillo, b = std::min(n, kAnillo - i); memcpy(a, anillo + i, b); memcpy(a + b, anillo, n - b); }
void trabaja(void *) { while (!acaba) { LightEvent_Wait(&hay); svcSleepThread(500000000); vacia(); } } // lines that come together are written together
}
bool abre(const char *ruta) {
    LightEvent_Init(&hay, RESET_ONESHOT);
    char antes[160]; const char *punto = strrchr(ruta, '.'); snprintf(antes, sizeof antes, "%.*s.anterior.txt", int(punto - ruta), ruta); remove(antes); rename(ruta, antes);
    if (R_FAILED(FSUSER_OpenFileDirectly(&archivo, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, ruta + 5), FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) archivo = 0; // without "sdmc:"
    escritor = threadCreate(trabaja, nullptr, 0x2000, 0x3F, -2, false);
    return archivo && escritor;
}
void vacia() {
    LightLock_Lock(&cerrojoArchivo);
    for (;;) {
        LightLock_Lock(&cerrojoAnillo); if (puesto - escrito > kAnillo) escrito = puesto - kAnillo;
        const size_t desde = escrito, n = std::min(kTrozo, puesto - desde); if (n) saca(desde, trozo, n);
        LightLock_Unlock(&cerrojoAnillo);
        if (!n || !escribe(trozo, n)) break;
        LightLock_Lock(&cerrojoAnillo); escrito = desde + n; LightLock_Unlock(&cerrojoAnillo);
    }
    LightLock_Unlock(&cerrojoArchivo);
}
void cierra() {
    if (escritor) { acaba = true; LightEvent_Signal(&hay); if (threadJoin(escritor, 3000000000ll) == 0) threadFree(escritor); escritor = nullptr; }
    vacia(); if (archivo) FSFILE_Close(archivo); archivo = 0;
}
void bytes(const char *t, size_t n) {
    svcOutputDebugString(t, n);
    LightLock_Lock(&cerrojoAnillo); for (size_t i = 0; i < n; ++i) anillo[(puesto + i) % kAnillo] = t[i]; puesto += n; LightLock_Unlock(&cerrojoAnillo);
    if (escritor) LightEvent_Signal(&hay);
}
void linea(const char *f, ...) { char b[512]; va_list a; va_start(a, f); const int n = vsnprintf(b, sizeof b, f, a); va_end(a); if (n > 0) bytes(b, std::min<size_t>(n, sizeof b - 1)); }
unsigned ultimo(char *b, unsigned cabe) { LightLock_Lock(&cerrojoAnillo); const unsigned n = std::min<size_t>({cabe, puesto, kAnillo}); saca(puesto - n, b, n); LightLock_Unlock(&cerrojoAnillo); return n; }
void urgente(const char *t, size_t n) { // no lock: the thread that failed may hold it
    svcOutputDebugString(t, n);
    while (escrito < puesto) { if (puesto - escrito > kAnillo) escrito = puesto - kAnillo; const size_t k = std::min(kTrozo, puesto - escrito); saca(escrito, trozo, k); if (!escribe(trozo, k)) break; escrito += k; }
    escribe(t, n);
}
}

namespace nucleo {
static u32 finCodigo() { static u32 fin; if (!fin) { MemInfo m{}; PageInfo p{}; fin = R_SUCCEEDED(svcQueryMemory(&m, &p, 0x100000)) ? m.base_addr + m.size : 0x100000; } return fin; }
u32 huella() { u32 h = 2166136261u; for (u32 a = 0x100000; a < finCodigo() - 4096; a += 1024) h = (h ^ *reinterpret_cast<const u32 *>(a)) * 16777619u; return h; } // tools/lee_volcado.py finds the .elf by it
static bool esCodigo(u32 v) { return v > 0x100000 && v < finCodigo() && !(v & 3); }

// Return addresses on the threads' stacks. A thread that waits is read from its place up; one that runs, from the top down:
// the oldest calls are right, and the rest may be left over from before. tools/lee_volcado.py turns them into names.
void describeHilos() {
    char b[900];
    for (unsigned i = 0; i < nHilos && i < kHilos; ++i) {
        const Hilo &h = hilos[i]; if (h.acabado || (!h.f && !h.ajeno)) continue;
        const u32 sp = h.sp & ~3u; const bool quieto = sp > h.baja && sp < h.alta; s32 pr = 0; if (h.t) svcGetThreadPriority(&pr, threadGetHandle(h.t));
        int k = snprintf(b, sizeof b, "hilo %u funcion %08lx prioridad %02lx %s pila %08lx-%08lx", i, u32(h.f), pr, quieto ? "espera" : h.ajeno ? "ajeno" : "corre", h.baja, h.alta);
        if (quieto) k += snprintf(b + k, sizeof b - k, " en %08lx sp %08lx:", h.lr, sp); else k += snprintf(b + k, sizeof b - k, ", de arriba abajo:");
        unsigned n = 0;
        if (quieto) for (u32 a = sp; a < h.alta && n < 48; a += 4) { const u32 v = *(const volatile u32 *)a; if (esCodigo(v)) k += snprintf(b + k, sizeof b - k, " %lx", v), ++n; }
        else for (u32 a = h.alta & ~3u; a > h.baja && n < 48; a -= 4) { const u32 v = *(const volatile u32 *)a; if (esCodigo(v)) k += snprintf(b + k, sizeof b - k, " %lx", v), ++n; }
        b[std::min<int>(k, sizeof b - 2)] = '\n'; registro::bytes(b, std::min<size_t>(k + 1, sizeof b - 1));
    }
}

// ---- Faults ----
// The structure libctru passes holds an enum whose size depends on how it was built: read by offset, as in Wind Waker.
static void fallo(ERRF_ExceptionInfo *info, CpuRegisters *r) {
    static volatile int veces; if (__atomic_fetch_add(&veces, 1, __ATOMIC_SEQ_CST)) while (true) svcSleepThread(1000000000); // a second one: the first is being told
    static char t[3072]; size_t n = 0; const auto pon = [&](const char *f, auto... v) { const int k = snprintf(t + n, sizeof t - n, f, v...); if (k > 0) n = std::min(sizeof t - 1, n + size_t(k)); };
    const u32 *q = (const u32 *)info; static const char *const que[] = {"codigo", "datos", "instruccion", "coma flotante"};
    pon("\nFALLO de %s en %08lx (desde %08lx), direccion %08lx, estado %08lx, paso %u\n", que[q[0] & 3], r->pc, r->lr, q[2], q[1], swPasos);
    for (int i = 0; i < 13; ++i) pon("r%d %08lx%s", i, r->r[i], i % 6 == 5 ? "\n" : "  ");
    pon("sp %08lx  cpsr %08lx\npila:", r->sp, r->cpsr);
    MemInfo m{}; PageInfo p{}; const u32 sp = r->sp & ~3u;
    if (R_SUCCEEDED(svcQueryMemory(&m, &p, sp)) && m.perm & MEMPERM_READ) { unsigned k = 0; for (u32 a = sp; a + 4 <= m.base_addr + m.size && a - sp < 0x4000 && k < 64; a += 4) { const u32 v = *(const u32 *)a; if (esCodigo(v)) pon(" %lx", v), ++k; } }
    pon("\n"); registro::urgente(t, n);
    snprintf(fin.porque, sizeof fin.porque, "fallo de %s en %08lx (desde %08lx), direccion %08lx", que[q[0] & 3], r->pc, r->lr, q[2]);
    fin.bien = false; fin.fallo = true; fin.pedido = true; swSueltaCerrojo(); LightEvent_Signal(&despierta);
    if (esPrimero() && !threadCreate(cierraPorEl, nullptr, 0x10000, 0x1C, -2, true)) svcExitProcess(); // the one that closes is the one that failed
    if (Hilo *h = esteHilo()) h->acabado = true;
    while (true) svcSleepThread(1000000000);
}
void vigilaEste() { static u8 pilas[4][0x1800] __attribute__((aligned(8))); static unsigned cual; const unsigned i = __atomic_fetch_add(&cual, 1, __ATOMIC_SEQ_CST) & 3; threadOnException(fallo, pilas[i] + sizeof pilas[i], WRITE_DATA_TO_HANDLER_STACK); }

// ---- Asked for from any thread ----
static void pide(bool bien, bool fallo, const char *f, va_list a) {
    static LightLock uno = 1; LightLock_Lock(&uno);
    if (!fin.pedido) { vsnprintf(fin.porque, sizeof fin.porque, f, a); fin.bien = bien; fin.fallo = fallo; __sync_synchronize(); fin.pedido = true; }
    LightLock_Unlock(&uno); LightEvent_Signal(&despierta);
}
void pideFin(bool bien, const char *f, ...) { va_list a; va_start(a, f); pide(bien, false, f, a); va_end(a); }
void falla(const char *f, ...) {
    char t[400]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a);
    registro::linea("\nALTO: %s\npila:", t); const u32 sp = u32(__builtin_frame_address(0)) & ~3u; Hilo *h = esteHilo(); const u32 alta = h && sp >= h->baja && sp < h->alta ? h->alta : sp + 0x400; // GX's reader has a stack of its own
    unsigned n = 0; for (u32 d = sp; d < alta && n < 48; d += 4) { const u32 v = *(const u32 *)d; if (esCodigo(v)) registro::linea(" %lx", v), ++n; }
    registro::linea("\n"); va_start(a, f); pide(false, true, f, a); va_end(a);
    swSueltaCerrojo(); if (delJuego()) sal(); while (true) svcSleepThread(1000000000);
}
}

extern "C" void OSVReport(const char *f, va_list a) { char b[512]; const int n = vsnprintf(b, sizeof b, f, a); if (n > 0) nucleo::registro::bytes(b, std::min<size_t>(n, sizeof b - 1)); swRastro(b); }
extern "C" void OSReport(const char *f, ...) { va_list a; va_start(a, f); OSVReport(f, a); va_end(a); }
extern "C" void OSPanic(const char *archivo, int linea, const char *f, ...) { char b[300]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); nucleo::falla("%s:%d: %s", archivo, linea, b); }
