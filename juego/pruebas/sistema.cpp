// Runs on the 3DS (pruebas/sistema.sh builds it): the game's thread, clock and memory calls, checked with real threads.
#include "rvl/MEM.h"
#include "rvl/OS.h"
#include "rvl/DVD.h"
#include "rvl/VI.h"
#include "rvl/KPAD.h"
#include "rvl/WPAD.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" { void swIniciaSistema(void); void anota(const char *que, int bien, int valor); }
static u8 pilas[6][0x2000] __attribute__((aligned(8)));
static OSThread hilos[6];
static OSMutex mutex; static OSMessageQueue cola, vuelta; static OSMessage buzon[4], buzon2[4]; static OSThreadQueue espera;
static volatile int suma, orden[8], norden, alarmas, dormidos;
static OSThread *lanza(int i, OSThreadFunc f, int arg, int prio, u16 flags = 0) {
    OSCreateThread(&hilos[i], f, (void *)arg, pilas[i] + sizeof pilas[i], sizeof pilas[i], prio, flags); OSResumeThread(&hilos[i]); return &hilos[i];
}
static void *sumador(void *) {
    for (int i = 0; i < 500; ++i) { OSLockMutex(&mutex); OSLockMutex(&mutex); const int v = suma; if (i % 5 == 0) OSYieldThread(); suma = v + 1; OSUnlockMutex(&mutex); OSUnlockMutex(&mutex); if (i % 7 == 0) OSSleepTicks(6000); }
    return (void *)500;
}
static void *cartero(void *) { for (int i = 1; i <= 1000; ++i) OSSendMessage(&cola, (OSMessage)i, OS_MESSAGE_FLAG_PERSISTENT); return 0; }
static void *durmiente(void *n) { BOOL b = OSDisableInterrupts(); ++dormidos; OSSleepThread(&espera); orden[norden++] = (int)n; OSRestoreInterrupts(b); return n; }
static void suena(OSAlarm *a, OSContext *) { ++alarmas; if (OSGetAlarmUserData(a)) OSSendMessage((OSMessageQueue *)OSGetAlarmUserData(a), (OSMessage)77, 0); }
static MEMiHeapHead *monton;
static void *gastador(void *s) {
    unsigned r = (unsigned)s; u8 *p[24]; memset(p, 0, sizeof p); int mal = 0;
    for (int i = 0; i < 3000; ++i) {
        r = r * 1103515245 + 12345; const int k = (r >> 16) % 24;
        if (p[k]) { const u32 n = *(u32 *)p[k]; for (u32 j = 4; j < n; ++j) mal += p[k][j] != u8(n + k); MEMFreeToExpHeap(monton, p[k]); p[k] = 0; }
        else { const u32 n = 8 + (r >> 8) % 700; p[k] = (u8 *)MEMAllocFromExpHeapEx(monton, n, (r & 64) ? 32 : -32); if (p[k]) { mal += (u32)p[k] & 31; *(u32 *)p[k] = n; memset(p[k] + 4, u8(n + k), n - 4); } }
        if (i % 40 == 0) OSYieldThread();
    }
    for (int k = 0; k < 24; ++k) if (p[k]) MEMFreeToExpHeap(monton, p[k]);
    return (void *)mal;
}
extern "C" BOOL swAbreDisco(const char *);
static u32 suma32(const u8 *p, u32 n) { u32 c = ~0u; while (n--) { c ^= *p++; for (int k = 0; k < 8; ++k) c = c >> 1 ^ (0xEDB88320 & -(c & 1)); } return ~c; }
static char *lista; static volatile int leidos, malos, vueltas, llamadas;
static void acabado(s32 n, DVDFileInfo *f) { ++llamadas; if (n < 0) ++malos; f->block.userData = (void *)n; }
static void *lectorDe(void *quien) { // each thread reads one file of every three, in its own way
    int i = 0;
    for (char *l = lista; *l; ++i) {
        char n[80]; unsigned tam, c; sscanf(l, "%79s %u %u", n, &tam, &c); l = strchr(l, 10) + 1;
        if (i % 3 != (int)quien) continue;
        DVDFileInfo f; char con[82] = "/"; strcat(con, n); if (!DVDOpen(con, &f) || f.size != tam) { ++malos; continue; }
        const u32 red = (tam + 31) & ~31; u8 *b = (u8 *)malloc(red + 32); memset(b, 0xEE, red + 32); int bien = 1;
        if (quien) { DVDReadAsyncPrio(&f, b, red, 0, acabado, (int)quien); while (DVDGetCommandBlockStatus(&f.block) != DVD_STATE_IDLE) OSSleepTicks(OS_USEC_TO_TICKS(500LL)); bien = (u32)f.block.userData == red; }
        else for (u32 o = 0; o < red; o += 0x8000) { const u32 k = red - o < 0x8000 ? red - o : 0x8000; bien &= DVDReadPrio(&f, b + o, k, o, 2) == (s32)k; }
        for (u32 j = tam; j < red + 32; ++j) bien &= b[j] == (j < red ? 0 : 0xEE);
        if (!bien || suma32(b, tam) != c) ++malos;
        ++leidos; DVDClose(&f); free(b);
    }
    return 0;
}
static int cuentaDir(const char *ruta, int *carpetas) { DVDDir d; DVDDirEntry e; int n = 0; *carpetas = 0; if (!DVDOpenDir(ruta, &d)) return -1; while (DVDReadDir(&d, &e)) e.isDir ? ++*carpetas : ++n; return n; }
static void cuadro(u32) { ++vueltas; }
extern "C" void prueba(void) {
    swIniciaSistema();
    OSThread *yo = OSGetCurrentThread(); u32 v;
    { const OSTime a = OSGetTime(); const OSTick t = OSGetTick(); OSSleepTicks(OS_MSEC_TO_TICKS(100)); const int ms = OS_TICKS_TO_MSEC(OSGetTime() - a), m2 = OS_TICKS_TO_MSEC(OSGetTick() - t);
      anota("reloj: 100 ms", ms >= 99 && ms < 125 && m2 >= 99, ms); }
    OSInitMutex(&mutex); for (int i = 0; i < 4; ++i) lanza(i, sumador, 0, 16 + i % 3);
    { int j = 0; for (int i = 0; i < 4; ++i) { OSJoinThread(&hilos[i], &v); j += v; } anota("mutex: 4 hilos, 2000", suma == 2000 && j == 2000 && !mutex.thread, suma); }
    OSInitMessageQueue(&cola, buzon, 4); lanza(0, cartero, 0, 17);
    { int s = 0, bien = 1; OSMessage m; for (int i = 1; i <= 1000; ++i) { OSReceiveMessage(&cola, &m, OS_MESSAGE_FLAG_PERSISTENT); bien &= (int)m == i; s += (int)m; } OSJoinThread(&hilos[0], 0); anota("mensajes: 1000 en orden", bien && s == 500500, s);
      bien = !OSReceiveMessage(&cola, &m, 0); for (int i = 0; i < 4; ++i) bien &= OSSendMessage(&cola, (OSMessage)i, 0); bien &= !OSSendMessage(&cola, 0, 0); OSReceiveMessage(&cola, &m, 0); bien &= OSJamMessage(&cola, (OSMessage)9, 0); OSReceiveMessage(&cola, &m, 0); anota("cola llena, vacia y colada", bien && (int)m == 9, (int)m); }
    OSInitThreadQueue(&espera); lanza(0, durmiente, 20, 20); lanza(1, durmiente, 10, 10); lanza(2, durmiente, 14, 14);
    while (dormidos < 3) OSSleepTicks(OS_MSEC_TO_TICKS(1));
    OSSleepTicks(OS_MSEC_TO_TICKS(5)); { const int antes = norden; OSWakeupThread(&espera); for (int i = 0; i < 3; ++i) OSJoinThread(&hilos[i], 0); anota("despertar: por prioridad", antes == 0 && norden == 3 && orden[0] == 10 && orden[1] == 14 && orden[2] == 20, orden[0]); }
    { OSAlarm a, b; OSMessage m; OSInitMessageQueue(&vuelta, buzon2, 4); OSCreateAlarm(&a); OSSetAlarmUserData(&a, &vuelta); const OSTime t = OSGetTime(); OSSetAlarm(&a, OS_MSEC_TO_TICKS(30), suena); OSReceiveMessage(&vuelta, &m, OS_MESSAGE_FLAG_PERSISTENT); const int ms = OS_TICKS_TO_MSEC(OSGetTime() - t); anota("alarma: 30 ms", (int)m == 77 && ms >= 29 && ms < 45, ms);
      alarmas = 0; OSCreateAlarm(&b); OSSetPeriodicAlarm(&b, OSGetTime(), OS_MSEC_TO_TICKS(10), suena); OSSleepTicks(OS_MSEC_TO_TICKS(205)); OSCancelAlarm(&b); const int n = alarmas; OSSleepTicks(OS_MSEC_TO_TICKS(40)); anota("alarma cada 10 ms, y parada", n >= 17 && n <= 21 && alarmas == n, n); }
    { u8 *mem = (u8 *)malloc(0x80000); MEMiHeapHead *h = MEMCreateExpHeapEx(mem, 0x80000, 4); const u32 libre = MEMGetTotalFreeSizeForExpHeap(h);
      void *dentro = MEMAllocFromExpHeapEx(h, 0x60000, 32); monton = MEMCreateExpHeapEx(dentro, 0x60000, 4); void *x = MEMAllocFromExpHeapEx(monton, 100, 4), *y = MEMAllocFromExpHeapEx(h, 100, 4);
      anota("montones anidados", MEMFindContainHeap(x) == monton && MEMFindContainHeap(y) == h && MEMFindParentHeap(monton) == h && !MEMFindContainHeap(yo), 0); MEMFreeToExpHeap(monton, x); MEMFreeToExpHeap(h, y);
      const u32 l2 = MEMGetTotalFreeSizeForExpHeap(monton); for (int i = 0; i < 4; ++i) lanza(i, gastador, 1234 + i, 16); int mal = 0; for (int i = 0; i < 4; ++i) { OSJoinThread(&hilos[i], &v); mal += v; } anota("monton: 4 hilos a la vez", !mal && MEMGetTotalFreeSizeForExpHeap(monton) == l2, mal);
      MEMDestroyExpHeap(monton); MEMFreeToExpHeap(h, dentro); anota("todo devuelto", MEMGetTotalFreeSizeForExpHeap(h) == libre && MEMFindContainHeap(dentro) == h, libre);
      MEMiHeapHead *f = MEMCreateFrmHeapEx(MEMAllocFromExpHeapEx(h, 0x4000, 32), 0x4000, 1); const u32 m0 = MEMGetAllocatableSizeForFrmHeapEx(f, 4); MEMRecordStateForFrmHeap(f, 5); u8 *p = (u8 *)MEMAllocFromFrmHeapEx(f, 1000, 32), *q = (u8 *)MEMAllocFromFrmHeapEx(f, 1000, -32); int cero = 1; for (int i = 0; i < 1000; ++i) cero &= !p[i] && !q[i]; MEMFreeByStateToFrmHeap(f, 5); anota("pila con marcas", cero && q > p && MEMGetAllocatableSizeForFrmHeapEx(f, 4) == m0, m0); MEMDestroyFrmHeap(f); MEMDestroyExpHeap(h); free(mem); }
    { DVDInit(); const int abierto = swAbreDisco("romfs:/prueba.swd"); DVDFileInfo f; int bien = abierto && DVDOpen("LISTA.txt", &f); lista = (char *)calloc(1, f.size + 32); DVDReadPrio(&f, lista, f.size, 0, 2);
      bien &= DVDConvertPathToEntrynum("/no/existe") < 0 && DVDConvertPathToEntrynum("//Uno/") < 0; anota("disco: indice", bien, f.size);
      for (int i = 0; i < 3; ++i) lanza(i, lectorDe, i, 15 + i); for (int i = 0; i < 3; ++i) OSJoinThread(&hilos[i], 0); anota("disco: 120 archivos, 3 hilos", leidos == 120 && !malos && llamadas == 80, leidos * 1000 + malos);
      int c0, c1, c2; const int n0 = cuentaDir("/", &c0), n1 = cuentaDir("/uno", &c1), n2 = cuentaDir("tres/cuatro/", &c2); anota("disco: carpetas", n0 == 2 && c0 == 3 && n1 > 5 && c1 == 1 && n2 == 0 && c2 == 1, n1); }
    { VIInit(); VISetPreRetraceCallback(cuadro); const OSTime t = OSGetTime(); for (int i = 0; i < 60; ++i) VIWaitForRetrace(); const int ms = OS_TICKS_TO_MSEC(OSGetTime() - t); anota("video: 60 cuadros", ms > 960 && ms < 1050 && vueltas >= 59 && vueltas <= 62, ms); }
    { KPADStatus s; s32 r, r1; WPADDeviceType d; const int n = KPADReadEx(0, &s, 1, &r), n1 = KPADReadEx(1, &s, 1, &r1); anota("mando", n == 1 && r == 0 && n1 == 0 && r1 == WPAD_ERR_NO_CONTROLLER && !WPADProbe(0, &d) && d == WPAD_DEV_MPLS_PT_FS, s.hold); }
}
