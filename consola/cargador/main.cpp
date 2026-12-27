// Brings data.skyward from the Mac to the console's card over Wi-Fi: only the blocks that differ. FTP needs sixteen hours
// for the whole file (35 KB/s); this keeps several connections open and writes a megabyte at a time.
#include <3ds.h>
#include <initializer_list>
#include <arpa/inet.h>
#include <malloc.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <zlib.h>
extern "C" {
#include "port.h"
Result swForjaRed(void) { return 0; }
const char *swForjaMac(void);
unsigned ft_game_progress(void);
}
namespace {
constexpr u32 kTrozo = 1u << 20;
constexpr unsigned kPuerto = 17990, kSocBytes = 0x800000, kMax = 8, kCola = 12;
unsigned kHilos = 4;
constexpr const char *kDatos = "/3ds/Skyward/data.skyward", *kLista = "/3ds/Skyward/data.lista";
struct Cabeza { u32 marca, bloque; u64 total; u32 cuantos, primero; }; // primero: where to begin; what comes before it can wait
struct Suma { u32 crc, adler; };
Cabeza cab; Suma *quiero, *tengo; u32 *faltan, nFaltan;
char mac[16];
volatile unsigned siguiente, hechos, malos; volatile bool roto, acabado; volatile u64 recibidos; volatile int ventana;
u8 *memoria[kCola]; LightLock cerrojo; LightSemaphore libres, listos;
struct Lleno { u32 bloque, bytes; u8 *datos; } cola[kCola]; unsigned mete, saca; u8 *pilaLibres[kCola]; unsigned nLibres;

char motivo[180] = "parado por el Mac"; void falla(const char *f, ...) { static char t[180]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); printf("\n%s\n", t); roto = true; strcpy(motivo, t); }
int conecta() {
    int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return -1;
    int n = ventana; if (n) setsockopt(s, SOL_SOCKET, SO_RCVBUF, &n, sizeof n); n = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &n, sizeof n);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(kPuerto); inet_aton(mac, &a.sin_addr);
    if (connect(s, (sockaddr *)&a, sizeof a) < 0) { close(s); return -1; }
    return s;
}
bool manda(int s, const void *p, u32 n) { const u8 *b = (const u8 *)p; while (n) { int k = send(s, b, n, 0); if (k <= 0) return false; b += k; n -= k; } return true; }
volatile u64 plazo; // 0: none
bool recibe(int s, void *p, u32 n) { // never waits for more than a fifth of a second at a time, so that it can always be told to stop
    u8 *b = (u8 *)p; u64 ultimo = svcGetSystemTick();
    while (n) {
        pollfd q = {s, POLLIN, 0}; const int hay = poll(&q, 1, 200); const u64 ya = svcGetSystemTick();
        if (roto || (plazo && ya > plazo) || ya - ultimo > 20000ull * CPU_TICKS_PER_MSEC) return false;
        if (hay <= 0) continue;
        const int k = recv(s, b, n > 0x8000 ? 0x8000 : n, 0); if (k <= 0) return false;
        b += k; n -= k; __atomic_fetch_add(&recibidos, k, __ATOMIC_RELAXED); ultimo = ya;
    }
    return true;
}
void trae(void *) {
    int s = -1;
    for (;;) {
        const unsigned i = __atomic_fetch_add(&siguiente, 1, __ATOMIC_RELAXED); if (i >= nFaltan || roto) break;
        const u32 b = faltan[i], n = b + 1 == cab.cuantos ? u32(cab.total - u64(b) * cab.bloque) : cab.bloque;
        LightSemaphore_Acquire(&libres, 1);
        LightLock_Lock(&cerrojo); u8 *m = pilaLibres[--nLibres]; LightLock_Unlock(&cerrojo);
        bool bien = false;
        for (int v = 0; v < 6 && !bien && !roto; ++v) {
            if (s < 0 && (s = conecta()) < 0) { svcSleepThread(500000000LL); continue; }
            const u32 pide[2] = {2, b};
            if (!manda(s, pide, 8) || !recibe(s, m, n)) { close(s); s = -1; continue; }
            bien = crc32(crc32(0, nullptr, 0), m, n) == quiero[b].crc && adler32(adler32(0, nullptr, 0), m, n) == quiero[b].adler;
            if (!bien) ++malos;
        }
        if (!bien) { falla("bloque %lu: no llega bien", b); LightSemaphore_Release(&listos, 1); break; }
        LightLock_Lock(&cerrojo); cola[mete++ % kCola] = {b, n, m}; LightLock_Unlock(&cerrojo);
        LightSemaphore_Release(&listos, 1);
    }
    if (s >= 0) { const u32 fin[2] = {0, 0}; manda(s, fin, 8); close(s); }
}
Result abre(Handle *h, const char *ruta, u32 como) { return FSUSER_OpenFileDirectly(h, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""), fsMakePath(PATH_ASCII, ruta), como, 0); }
void apunta() { // which blocks are right on the card, so that a later run goes on from here
    Handle h; if (R_FAILED(abre(&h, kLista, FS_OPEN_WRITE | FS_OPEN_CREATE))) return;
    u32 w; FSFILE_Write(h, &w, 0, &cab, sizeof cab, 0); FSFILE_Write(h, &w, sizeof cab, tengo, cab.cuantos * sizeof(Suma), FS_WRITE_FLUSH); FSFILE_Close(h);
}
void nota(const char *f, ...) { // a line for the Mac's log
    char t[200]; va_list a; va_start(a, f); const u32 n = vsnprintf(t, sizeof t, f, a); va_end(a); printf("%s\n", t);
    const int s = conecta(); if (s < 0) return; const u32 pide[2] = {4, n}; manda(s, pide, 8); manda(s, t, n); const u32 fin[2] = {0, 0}; manda(s, fin, 8); close(s);
}
volatile unsigned mideHechos; unsigned mideTope;
void mide(void *n) { int s = conecta(); if (s < 0) return; for (;;) { const unsigned i = __atomic_fetch_add(&mideHechos, 1, __ATOMIC_RELAXED); if (i >= mideTope) break; const u32 pide[2] = {5, i}; if (!manda(s, pide, 8) || !recibe(s, memoria[(unsigned)n], 0x20000)) break; } const u32 fin[2] = {0, 0}; manda(s, fin, 8); close(s); }
u32 prueba(unsigned n, int v) { // KB/s with n connections and this window, in at most four seconds
    ventana = v; mideHechos = 0; mideTope = 1000; Thread h[kMax]; const u64 t = svcGetSystemTick(), antes = recibidos; plazo = t + 4000ull * CPU_TICKS_PER_MSEC;
    for (unsigned i = 0; i < n; ++i) h[i] = threadCreate(mide, (void *)i, 0x4000, 0x31, i & 1 ? 2 : 0, false);
    for (unsigned i = 0; i < n; ++i) { threadJoin(h[i], U64_MAX); threadFree(h[i]); }
    const u32 k = u32((recibidos - antes) * 1000 / 1024 / (u32((svcGetSystemTick() - t) / CPU_TICKS_PER_MSEC) + 1)); plazo = 0;
    nota("medida: %u conexiones, ventana %d: %lu KB/s", n, v, k); return k;
}
unsigned mejor() {
    unsigned bien = 4, tope = 0; int buena = 0;
    for (int v : {0, 0x4000, 0x8000}) for (unsigned n : {1u, 4u}) { if (roto) return bien; const u32 k = prueba(n, v); if (k > tope + tope / 12) tope = k, bien = n, buena = v; }
    if (!roto && prueba(8, buena) > tope + tope / 12) bien = 8;
    ventana = buena; return bien;
}
} // namespace
// The Mac asks to end: everything stops by itself and main() leaves in order (leaving from here froze the console).
extern "C" int ft_close_hook(const char *) { roto = true; LightSemaphore_Release(&listos, 1); svcSleepThread(25000000000LL); return 0; }
unsigned ft_game_progress(void) { return hechos + unsigned(recibidos >> 20); }
int main() {
    osSetSpeedupEnable(true); gfxInitDefault(); consoleInit(GFX_BOTTOM, nullptr); fsInit(); aptSetSleepAllowed(false);
    Result nd = ndmuInit(); if (R_SUCCEEDED(nd)) { nd = NDMU_EnterExclusiveState(NDM_EXCLUSIVE_STATE_INFRASTRUCTURE); if (R_SUCCEEDED(nd)) nd = NDMU_LockState(); }
    u32 *soc = (u32 *)memalign(0x1000, kSocBytes); const Result r = socInit(soc, kSocBytes);
    if (FILE *f = fopen(FT_ACTIVE, "rb")) { char run[40]; unsigned a, b, c; if (fscanf(f, "%39s %u %u %15[0-9.] %u", run, &a, &b, mac, &c) < 4) mac[0] = 0; fclose(f); }
    const bool forja = ft_begin(); if (!mac[0]) strcpy(mac, SW_MAC);
    printf("\x1b[2J\x1b[1;1HSkyward: datos del Mac (%s)\nred %08lX forja %d\n", mac, r, forja);
    FS_ArchiveResource sd{}; FSUSER_GetSdmcArchiveResource(&sd); const u64 grupo = sd.clusterSize, libre = grupo * sd.freeClusters;
    nota("red %08lX exclusiva %08lX", r, nd); nota("tarjeta: %llu MB libres de %llu, grupos de %llu KB", libre >> 20, grupo * sd.totalClusters >> 20, grupo >> 10);
    int s = R_SUCCEEDED(r) ? conecta() : -1; if (s < 0) falla("no hay conexion con el Mac (%s)", mac);
    if (!roto) { const u32 pide[2] = {1, 0}; if (!manda(s, pide, 8) || !recibe(s, &cab, sizeof cab)) falla("el Mac no da la lista"); }
    if (!roto) {
        quiero = (Suma *)malloc(cab.cuantos * 8); tengo = (Suma *)calloc(cab.cuantos, 8); faltan = (u32 *)malloc(cab.cuantos * 4);
        if (!recibe(s, quiero, cab.cuantos * 8)) falla("la lista llega cortada");
        const u32 fin[2] = {0, 0}; manda(s, fin, 8); close(s);
    }
    Handle datos = 0;
    if (!roto) {
        FS_Archive a; FSUSER_OpenArchive(&a, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")); FSUSER_CreateDirectory(a, fsMakePath(PATH_ASCII, "/3ds/Skyward"), 0); FSUSER_CloseArchive(a);
        Handle h; Cabeza vieja{}; u64 hay = 0;
        if (R_SUCCEEDED(abre(&datos, kDatos, FS_OPEN_READ | FS_OPEN_WRITE | FS_OPEN_CREATE))) FSFILE_GetSize(datos, &hay); else falla("no se puede crear data.skyward");
        if (R_SUCCEEDED(abre(&h, kLista, FS_OPEN_READ))) { u32 n; FSFILE_Read(h, &n, 0, &vieja, sizeof vieja); if (vieja.marca == cab.marca && vieja.bloque == cab.bloque && hay) FSFILE_Read(h, &n, sizeof vieja, tengo, (vieja.cuantos < cab.cuantos ? vieja.cuantos : cab.cuantos) * 8); FSFILE_Close(h); }
        if (!roto && hay != cab.total) {
            if (cab.total > hay && cab.total - hay + (64u << 20) > libre) falla("no cabe: faltan %llu MB libres", (cab.total - hay + (64u << 20) - libre) >> 20);
            else { printf("reservo %llu MB...\n", cab.total >> 20); const u64 t = svcGetSystemTick(); const Result e = FSFILE_SetSize(datos, cab.total); printf("  %lu ms (%08lX)\n", u32((svcGetSystemTick() - t) / CPU_TICKS_PER_MSEC), e); if (R_FAILED(e)) falla("no se puede reservar: %08lX", e); }
        }
        for (u32 k = 0; k < cab.cuantos; ++k) { const u32 i = !k ? 0 : (k + cab.primero + cab.cuantos - 3) % (cab.cuantos - 1) + 1; if (memcmp(&tengo[i], &quiero[i], 8)) faltan[nFaltan++] = i; } // the index first
        printf("%lu bloques de %lu KB, faltan %lu\n", cab.cuantos, cab.bloque >> 10, nFaltan);
    }
    if (!roto) {
        LightLock_Init(&cerrojo); LightSemaphore_Init(&libres, kCola, kCola); LightSemaphore_Init(&listos, 0, kCola + kMax);
        for (u8 *&m : memoria) { m = (u8 *)memalign(0x1000, cab.bloque); if (!m) { falla("memoria"); break; } pilaLibres[nLibres++] = m; }
        kHilos = mejor(); nota("uso %u conexiones", kHilos); Thread h[kMax]{}; for (unsigned i = 0; i < kHilos; ++i) h[i] = threadCreate(trae, nullptr, 0x4000, 0x31, i & 1 ? 2 : 0, false);
        const u64 t0 = svcGetSystemTick(); u64 escribe = 0; u32 desdeLista = 0; u64 pinta = 0;
        while (hechos < nFaltan && !roto) {
            LightSemaphore_Acquire(&listos, 1); if (roto) break;
            LightLock_Lock(&cerrojo); const Lleno l = cola[saca++ % kCola]; LightLock_Unlock(&cerrojo);
            u32 w = 0; const u64 a = svcGetSystemTick(); const Result e = FSFILE_Write(datos, &w, u64(l.bloque) * cab.bloque, l.datos, l.bytes, 0); escribe += svcGetSystemTick() - a;
            if (R_FAILED(e) || w != l.bytes) { falla("al escribir el bloque %lu: %08lX", l.bloque, e); break; }
            tengo[l.bloque] = quiero[l.bloque]; ++hechos;
            LightLock_Lock(&cerrojo); pilaLibres[nLibres++] = l.datos; LightLock_Unlock(&cerrojo); LightSemaphore_Release(&libres, 1);
            if (++desdeLista == 32) { FSFILE_Flush(datos); apunta(); desdeLista = 0; }
            const u64 ya = svcGetSystemTick(); if (ya - pinta < 500 * CPU_TICKS_PER_MSEC && hechos % 32) continue; pinta = ya;
            const u32 ms = u32((ya - t0) / CPU_TICKS_PER_MSEC) + 1, kbs = u32(u64(hechos) * (cab.bloque >> 10) * 1000 / ms);
            printf("\x1b[12;1H%u de %lu bloques, %u malos   \n%lu KB/s, quedan %lu s    \nla tarjeta: %lu KB/s     \n", hechos, nFaltan, malos, kbs, kbs ? u32(u64(nFaltan - hechos) * (cab.bloque >> 10) / kbs) : 0, u32(u64(hechos) * (cab.bloque >> 10) * 1000 / (u32(escribe / CPU_TICKS_PER_MSEC) + 1)));
            gfxFlushBuffers();
            if (hechos % 32 == 0) nota("%u de %lu: %lu KB/s; la tarjeta %lu KB/s", hechos, nFaltan, kbs, u32(u64(hechos) * (cab.bloque >> 10) * 1000 / (u32(escribe / CPU_TICKS_PER_MSEC) + 1)));
        }
        const u32 ms = u32((svcGetSystemTick() - t0) / CPU_TICKS_PER_MSEC) + 1;
        for (Thread x : h) if (x) { threadJoin(x, 4000000000ULL); threadFree(x); }
        if (!roto) {
            FSFILE_Flush(datos); apunta();
            // What the card gives back: one of every sixteen new blocks.
            unsigned mirados = 0, mal = 0; const u64 t = svcGetSystemTick();
            for (u32 i = 0; i < nFaltan; i += 16) { u32 n; const u32 b = faltan[i], q = b + 1 == cab.cuantos ? u32(cab.total - u64(b) * cab.bloque) : cab.bloque; FSFILE_Read(datos, &n, u64(b) * cab.bloque, memoria[0], q); ++mirados; if (n != q || crc32(crc32(0, nullptr, 0), memoria[0], q) != quiero[b].crc) { ++mal; memset(&tengo[b], 0, 8); } }
            const u32 lee = u32((svcGetSystemTick() - t) / CPU_TICKS_PER_MSEC) + 1; if (mal) apunta();
            char f[180]; snprintf(f, sizeof f, "%u MB en %lu s (%lu KB/s), leidos %u bloques a %lu KB/s, %u mal, %llu MB libres", hechos * (cab.bloque >> 10) >> 10, ms / 1000, u32(u64(hechos) * (cab.bloque >> 10) * 1000 / ms), mirados, u32(u64(mirados) * (cab.bloque >> 10) * 1000 / lee), mal, libre >> 20);
            nota("%s", f); FSFILE_Flush(datos); acabado = mal == 0; strcpy(motivo, f);
        }
    }
    if (datos) FSFILE_Close(datos);
    printf("%s\n", motivo); if (forja) ft_finish(acabado, motivo); if (R_SUCCEEDED(nd)) { NDMU_UnlockState(); NDMU_LeaveExclusiveState(); } ndmuExit();
    for (int i = 0; i < 60 && aptMainLoop(); ++i) { gfxFlushBuffers(); gspWaitForVBlank(); }
    if (forja) { aptSetChainloader(FT_RECEIVER_ID, MEDIATYPE_SD); }
    socExit(); gfxExit(); return 0;
}
