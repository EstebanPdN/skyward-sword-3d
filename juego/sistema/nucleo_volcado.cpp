// See nucleo_volcado.h. The file is a row of parts: four letters, a number (an address), the size, the size in the file.
// Memory goes in pieces of 64 KB, each packed with the block format of LZ4 (as fast as the card or faster) or, when it is
// one word over and over, as that word. What matters most comes first: a file that was cut short still tells the rest.
#include <algorithm>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "nucleo_dentro.h"
#include "nucleo_volcado.h"
#include "dibujo.h"
#include "recorrido.h"
extern "C" { extern void *swMemoria[2]; extern u32 swMemoriaTam[2]; unsigned swActores(char *b, unsigned cabe); void swListas(void (*)(unsigned, unsigned, const u32 *, size_t), unsigned); }
namespace volcado {
using namespace nucleo;
namespace {
constexpr u32 kTrozo = 64 * 1024, kAlmacen = 384 * 1024, kListas = 768 * 1024;

// ---- LZ4 ----
inline u32 lee4(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
u8 *numero(u8 *s, u32 n) { for (; n >= 255; n -= 255) *s++ = 255; *s++ = u8(n); return s; }
u32 comprime(const u8 *t, u32 n, u8 *a, u32 cabe) { // 0: it does not get smaller
    static u16 donde[4096]; memset(donde, 0, sizeof donde);
    const u8 *p = t, *ancla = t, *const fin = t + n, *const limite = fin - 12; u8 *s = a, *const tope = a + cabe; u32 falla = 0;
    if (n > 16) for (++p; p < limite;) {
        const u32 v = lee4(p), h = v * 2654435761u >> 20; const u8 *q = t + donde[h]; donde[h] = u16(p - t);
        if (q >= p || lee4(q) != v) { p += 1 + (falla++ >> 5); continue; } // what does not repeat is soon left behind
        falla = 0; u32 largo = 4; while (p + largo < fin - 5 && p[largo] == q[largo]) ++largo;
        const u32 sueltos = u32(p - ancla), mas = largo - 4; if (s + sueltos + sueltos / 255 + mas / 255 + 8 > tope) return 0;
        *s++ = u8(std::min<u32>(sueltos, 15) << 4 | std::min<u32>(mas, 15)); if (sueltos >= 15) s = numero(s, sueltos - 15);
        memcpy(s, ancla, sueltos); s += sueltos; const u32 atras = u32(p - q); *s++ = u8(atras); *s++ = u8(atras >> 8); if (mas >= 15) s = numero(s, mas - 15);
        p += largo; ancla = p;
    }
    const u32 sueltos = u32(fin - ancla); if (s + sueltos + sueltos / 255 + 8 > tope) return 0;
    *s++ = u8(std::min<u32>(sueltos, 15) << 4); if (sueltos >= 15) s = numero(s, sueltos - 15);
    memcpy(s, ancla, sueltos); return u32(s + sueltos - a);
}

// ---- The file ---- Two buffers: one is filled while a thread writes the other to the card.
struct Parte { char nombre[4]; u32 extra, largo, guardado; };
Handle archivo; u64 sitio; u8 *almacen[2]; u32 lleno[2]; int cual; volatile bool mal, acaba; LightEvent hay, libre; Thread escritor; u64 crudo;
void escribe(void *) {
    for (int i = 0;; i ^= 1) {
        LightEvent_Wait(&hay); if (acaba) break;
        u32 k = 0; if (!mal && (R_FAILED(FSFILE_Write(archivo, &k, sitio, almacen[i], lleno[i], 0)) || k != lleno[i])) mal = true;
        sitio += k; LightEvent_Signal(&libre);
    }
}
void entrega() { if (!lleno[cual]) return; LightEvent_Wait(&libre); LightEvent_Signal(&hay); cual ^= 1; lleno[cual] = 0; } // libre: the other one has been written
void parte(const char *nombre, u32 extra, const void *p, u32 n) {
    const u8 *t = static_cast<const u8 *>(p);
    for (u32 de = 0; de < n && !mal; de += kTrozo) {
        const u32 m = std::min(kTrozo, n - de); if (lleno[cual] + sizeof(Parte) + m + 16 > kAlmacen) entrega();
        Parte *c = reinterpret_cast<Parte *>(almacen[cual] + lleno[cual]); u8 *d = reinterpret_cast<u8 *>(c + 1); u32 g = 0;
        const u32 *w = reinterpret_cast<const u32 *>(t + de), v = m >= 8 ? *w : 0; u32 i = 0; if (m >= 8) while (i < m / 4 && w[i] == v) ++i;
        if (m >= 8 && i == m / 4) memcpy(d, &v, 4), g = 4; else g = comprime(t + de, m, d, m);
        if (!g || g >= m) memcpy(d, t + de, m), g = m;
        memcpy(c->nombre, nombre, 4); c->extra = extra + de; c->largo = m; c->guardado = g; lleno[cual] += (sizeof(Parte) + g + 3) & ~3u; crudo += m;
    }
}
struct Texto { char b[24 * 1024]; u32 n; void operator()(const char *f, ...) __attribute__((format(printf, 2, 3))) { va_list a; va_start(a, f); const int k = vsnprintf(b + n, sizeof b - n, f, a); va_end(a); if (k > 0) n = std::min<u32>(sizeof b - 1, n + k); } };

// ---- The lists of the last picture ---- Kept for one picture when a dump is asked for.
u32 *listas; volatile u32 enListas; // each one: its part, its words, the words
void guardaLista(unsigned, unsigned p, const u32 *w, size_t n) { if (!listas) return; if (enListas + n + 2 > kListas / 4) { registro::linea("volcado: la lista %u no cabe, %u palabras\n", p, unsigned(n)); return; } u32 k = enListas; listas[k] = p; listas[k + 1] = n; memcpy(listas + k + 2, w, n * 4); enListas = k + 2 + n; }
void sueltaListas() { swListas(nullptr, 0); free(listas); listas = nullptr; enListas = 0; }

char porque[96]; volatile int estado; bool soloListas; // 1: asked for, 2 and 3: the lists of a picture are being kept
}
void pide(const char *motivo, bool listasYa) { if (estado || fin.pedido) return; strncpy(porque, motivo, sizeof porque - 1); soloListas = listasYa; __sync_synchronize(); estado = 1; }
bool ocupado() { return estado != 0; }

bool haz(const char *motivo) {
    const bool corto = soloListas && !fin.pedido; const u64 t0 = svcGetSystemTick(); char ruta[96]; const time_t ya = time(nullptr); const tm *h = localtime(&ya);
    if (swSalida(false) == strstr(swSalida(false), CARPETA)) mkdir(CARPETA "volcados", 0777), snprintf(ruta, sizeof ruta, CARPETA "volcados/%02d%02d-%02d%02d%02d.swv", h->tm_mon + 1, h->tm_mday, h->tm_hour, h->tm_min, h->tm_sec);
    else snprintf(ruta, sizeof ruta, "%svolcado-%02d%02d%02d.swv", swSalida(false), h->tm_hour, h->tm_min, h->tm_sec);
    char prov[104]; snprintf(prov, sizeof prov, "%s.a_medias", ruta); remove(prov);
    Texto *t = static_cast<Texto *>(malloc(sizeof(Texto))); for (u8 *&a : almacen) a = static_cast<u8 *>(memalign(32, kAlmacen));
    if (!t || !almacen[0] || !almacen[1] || R_FAILED(FSUSER_OpenFileDirectly(&archivo, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, prov + 5), FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) { free(t); free(almacen[0]); free(almacen[1]); registro::linea("volcado: no hay memoria o tarjeta\n"); return false; }
    LightEvent_Init(&hay, RESET_ONESHOT); LightEvent_Init(&libre, RESET_ONESHOT); LightEvent_Signal(&libre); mal = acaba = false; cual = 0; sitio = 0; crudo = 0; memcpy(almacen[0], "SWDUMP1\n", 8); lleno[0] = 8; lleno[1] = 0;
    escritor = threadCreate(escribe, nullptr, 0x2000, 0x19, -2, false);

    // What it was
    t->n = 0; const SwLugar l = swLugar; SwNumeros r; swNumeros(&r); SwMedida m; swMide(&m, 60);
    (*t)("motivo %s\nfecha %04d-%02d-%02d %02d:%02d:%02d\nhecho %s %s\nhuella %08lx\npaso %u\nlugar %s sala %d capa %d entrada %d noche %d paso %d\nlink %d %f %f %f giro %d\nactores %d\n", motivo, h->tm_year + 1900, h->tm_mon + 1, h->tm_mday, h->tm_hour, h->tm_min, h->tm_sec, __DATE__, __TIME__, huella(), swPasos, l.escenario, l.sala, l.capa, l.entrada, l.noche, l.paso, l.hayLink, double(l.link[0]), double(l.link[1]), double(l.link[2]), l.giro, l.actores);
    (*t)("medida fps %.1f logica %.1f %.1f montaje %.1f %.1f gpu %.1f %.1f\ndibujo dibujos %u triangulos %u fuera %u sinSitio %u\n", double(m.fps), double(m.logica), double(m.logicaPeor), double(m.montaje), double(m.montajePeor), double(m.gpu), double(m.gpuPeor), r.dibujos, r.triangulos, r.fuera, r.sinSitio);
    const struct mallinfo q = mallinfo(); (*t)("memoria lineal %lu de %lu en %08lx\nmemoria propio %lu de %lu\n", linearSpaceFree(), __ctru_linear_heap_size, __ctru_linear_heap, __ctru_heap_size - q.arena + q.fordblks, __ctru_heap_size);
    for (const SwMonton &s : swMontones) if (s.total) (*t)("monton %u de %u %s\n", s.libre, s.total, s.nombre);
    for (unsigned i = 0; i < swFaltas; ++i) (*t)("falta %s\n", swFalta(i));
    if (fin.pedido) (*t)("fin %d %s\n", fin.bien, fin.porque);
    parte("INFO", 0, t->b, t->n);
    if (corto) { if (listas) parte("GPU ", 0, listas, enListas * 4); goto final; }
    if (u8 *foto = static_cast<u8 *>(malloc(400 * 240 * 3))) { if (swCapta(foto)) parte("FOTO", 0, foto, 400 * 240 * 3); free(foto); }
    t->n = 0; for (unsigned i = 0; i < nHilos && i < kHilos; ++i) { const Hilo &x = hilos[i]; s32 pr = -1; if (x.t && !x.acabado) svcGetThreadPriority(&pr, threadGetHandle(x.t)); (*t)("%u %08lx %ld %d %d %08lx %08lx %08lx %08lx\n", i, u32(x.f), pr, int(x.acabado), int(x.ajeno), x.baja, x.alta, x.sp, x.lr); }
    parte("HILO", 0, t->b, t->n);
    t->n = swActores(t->b, sizeof t->b); parte("ACTO", 0, t->b, t->n);
    parte("HIST", nPasos, historia, sizeof historia);
    if (char *b = static_cast<char *>(malloc(96 * 1024))) { parte("LOG ", 0, b, registro::ultimo(b, 96 * 1024)); free(b); }
    if (listas) parte("GPU ", 0, listas, enListas * 4);

    // Memory: the program's own, and the game's heaps; not the renderer's copies of images and meshes
    for (u32 a = 0x100000; a < 0x10000000 && !mal;) {
        MemInfo i{}; PageInfo p{}; if (R_FAILED(svcQueryMemory(&i, &p, a)) || !i.size) break;
        if ((i.perm & 3) == 3 && i.state != MEMSTATE_IO && i.state != MEMSTATE_SHARED) parte("MEMO", i.base_addr, reinterpret_cast<const void *>(i.base_addr), i.size);
        const u32 sig = i.base_addr + i.size; if (sig <= a) break; a = sig;
    }
    for (int i = 0; i < 2 && !mal; ++i) if (swMemoria[i]) parte("MEMO", u32(swMemoria[i]), swMemoria[i], swMemoriaTam[i]);
final:
    parte("FIN ", 0, "bien", 4); entrega(); LightEvent_Wait(&libre); acaba = true; LightEvent_Signal(&hay); threadJoin(escritor, U64_MAX); threadFree(escritor);
    FSFILE_Flush(archivo); FSFILE_Close(archivo); archivo = 0; free(t); for (u8 *&a : almacen) free(a), a = nullptr;
    const bool bien = !mal && rename(prov, ruta) == 0; const float s = float(svcGetSystemTick() - t0) / SYSCLOCK_ARM11;
    registro::linea("volcado %s: %lu KB de %lu en %.1f s, %s\n", ruta, u32(sitio / 1024), u32(crudo / 1024), double(s), bien ? "bien" : "MAL (tarjeta llena?)"); return bien;
}
}
extern "C" void swPideVolcado(bool soloListas) { volcado::pide("la lista de escenas", soloListas); }
extern "C" void swVolcadoPaso(void) {
    using namespace volcado; if (!estado) return;
    if (estado == 1) { listas = static_cast<u32 *>(malloc(kListas)); enListas = 0; swListas(guardaLista, 1); estado = 2; return; }
    if (estado < 4) { estado = estado + 1; return; } // the picture that is being drawn now, and its way to the screen
    swAparte(true); haz(porque); sueltaListas(); swAparte(false); estado = 0;
}
