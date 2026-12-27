// The program's first thread. It opens the console, starts the game on a thread of its own and from then on watches: HOME,
// the lid, the Mac's orders, faults, and a game that stands still. There is only one way out, cierraTodo(): a program that
// leaves with the card, the connection, the GPU or the sound in use stops the whole console.
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <unistd.h>
#include "nucleo_dentro.h"
#include "nucleo_terminal.h"
#include "nucleo_volcado.h"
#include "dibujo.h"
#include "recorrido.h"

// What the port itself takes with malloc: stacks, the disc's list of files, looks. The rest is linear memory, for the
// game's heaps and for all that the GPU reads.
u32 __stacksize__ = 0x10000, __ctru_heap_size = 9 << 20, __ctru_linear_heap_size = 0;
extern "C" {
// In place of libctru's, which stops the program at once when the rest cannot be had in one piece: this one asks for less
// until it can, and leaves a little for the system.
extern char *fake_heap_start, *fake_heap_end; extern u32 __ctru_heap, __ctru_linear_heap; void mappableInit(u32, u32);
// The stack of the game's own thread is the lowest memory of all. Nothing is mapped below it: a function that calls itself
// without end faults there, and the log says where, instead of writing over everybody else's memory.
constexpr u32 kPilaJuego = 0x40000;
void __system_allocateHeaps(void) {
    Handle limite = 0; s64 tope = 0, usado = 0; ResourceLimitType cual = RESLIMIT_COMMIT;
    if (R_FAILED(svcGetResourceLimit(&limite, CUR_PROCESS_HANDLE))) svcBreak(USERBREAK_PANIC);
    svcGetResourceLimitLimitValues(&tope, limite, &cual, 1); svcGetResourceLimitCurrentValues(&usado, limite, &cual, 1); svcCloseHandle(limite);
    if (R_FAILED(svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0, __ctru_heap_size, MEMOP_ALLOC, MemPerm(MEMPERM_READ | MEMPERM_WRITE)))) svcBreak(USERBREAK_PANIC);
    u32 n = (u32(tope - usado) & ~0xFFFu) - __ctru_heap_size - 0x40000;
    while (R_FAILED(svcControlMemory(&__ctru_linear_heap, 0, 0, n, MEMOP_ALLOC_LINEAR, MemPerm(MEMPERM_READ | MEMPERM_WRITE)))) if ((n -= 0x80000) < 32u << 20) svcBreak(USERBREAK_PANIC);
    __ctru_linear_heap_size = n; mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
    fake_heap_start = (char *)__ctru_heap + kPilaJuego; fake_heap_end = (char *)__ctru_heap + __ctru_heap_size;
}
void swArranca(void *); void swRastroEmpieza(); extern void *swMemoria[2];
// Only a test program has these (consola/forja.c).
int ft_begin(void) __attribute__((weak)); unsigned ft_frames(void) __attribute__((weak)); int swForjaAcaba(int bien, const char *detalle) __attribute__((weak)); // without detalle: nothing is told yet, the run goes on in the program's next start
}
__attribute__((naked)) static void enPila(void (*)(void *), u32) { asm("push {r4, lr}\n mov r4, sp\n mov sp, r1\n blx r0\n mov sp, r4\n pop {r4, pc}"); }
namespace nucleo {
Fin fin; LightEvent despierta;
namespace {
void juego(void *) { Hilo *h = esteHilo(); h->baja = __ctru_heap; h->alta = __ctru_heap + kPilaJuego; enPila(swArranca, h->alta); }
constexpr unsigned kVolcados = 6, kArranques = 60; // in a run of forge.test: only the first failures leave a dump (30 MB each)
bool forja, emulador, conexion; volatile bool deFuera, aSuHora; aptHookCookie gancho; u64 movido; // deFuera: the Mac ends the run, or its time is over; aSuHora: a test did all it had to do; movido: when the game last went on
u32 menosLineal = ~0u; unsigned arranque; // arranque: of a run of forge.test that has needed more than one start

// For what may never return: false when it has not, and then its thread stays where it is.
bool conPlazo(void (*f)(void *), unsigned ms) {
    Thread t = threadCreate(f, nullptr, 0x2000, 0x20, -2, false); if (!t) { f(nullptr); return true; }
    if (threadJoin(t, u64(ms) * 1000000) != 0) return false;
    threadFree(t); return true;
}

// ---- HOME, the lid and the keyboard ---- The console takes the screen and the GPU must have nothing of ours left to do.
// The screen's rhythm stops (vblank), so the game's own thread falls asleep where it always waits for it.
void para() {
    pausa = true;
    for (int i = 0, quieto = 0; principal && !principal->acabado && i < 300 && quieto < 5; ++i) { quieto = principal->sp ? quieto + 1 : 0; svcSleepThread(10000000); }
    if (!conPlazo([](void *) { esperaDibujo(); }, 3000)) registro::linea("pausa: la GPU no ha acabado\n");
}
void sigueJuego() { pausa = false; movido = svcGetSystemTick(); LightEvent_Signal(&sigue); terminal::repinta(); }
void avisoApt(APT_HookType q, void *) { if (q == APTHOOK_ONSUSPEND || q == APTHOOK_ONSLEEP) para(); else if (q == APTHOOK_ONRESTORE || q == APTHOOK_ONWAKEUP) sigueJuego(); }

// ---- A game that stands still ---- Ten seconds without a step (forty for the first one): where every thread is goes to
// the log. Ten more and the program ends.
void vigila() {
    static unsigned visto; static int veces; const u64 ya = svcGetSystemTick(); if (volcado::ocupado()) { movido = ya; return; }
    if (swPasos != visto) { if (veces) registro::linea("sigue: paso %u\n", swPasos); visto = swPasos; movido = ya; veces = 0; return; }
    const unsigned s = unsigned((ya - movido) / SYSCLOCK_ARM11), plazo = visto ? 10 : 40;
    if (s < plazo * (veces + 1) || veces > 1) return;
    ++veces; registro::linea("\nPARADO: %u s sin un paso nuevo, despues del %u\n", s, visto); describeHilos(); registro::vacia();
    if (veces == 2) pideFin(false, "parado: %u s sin un paso nuevo, despues del %u", s, visto);
}

// ---- The hero's name, with the console's own keyboard ---- Asked for by the game's thread, shown by this one.
struct { u16 *a; int cabe; bool bien; volatile bool pide; Aviso hecho; } nombre;
void teclado() {
    static SwkbdState k; char t[64]; swkbdInit(&k, SWKBD_TYPE_WESTERN, 2, nombre.cabe - 1); swkbdSetInitialText(&k, "Link"); swkbdSetValidation(&k, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    para(); const bool si = swkbdInputText(&k, t, sizeof t) == SWKBD_BUTTON_RIGHT; sigueJuego();
    const ssize_t n = si ? utf8_to_utf16(nombre.a, reinterpret_cast<const u8 *>(t), nombre.cabe - 1) : 0;
    nombre.bien = n > 0; if (nombre.bien) nombre.a[n < nombre.cabe ? n : nombre.cabe - 1] = 0;
    nombre.pide = false; avisa(nombre.hecho);
}

// ---- The end ----
void resumen(char *b, size_t cabe) { // of the last steps
    double e = 0, l = 0, m = 0, g = 0; float peor = 0; const unsigned n = nPasos < kPasos ? nPasos : kPasos;
    for (unsigned i = 0; i < n; ++i) { const Paso &p = historia[i]; e += p.entero; l += p.logica; m += p.montaje; g += p.gpu; if (p.logica > peor) peor = p.logica; }
    const double q = n ? 1.0 / n : 0; snprintf(b, cabe, "paso %u; ultimos %u: %.1f FPS, logica %.1f ms (peor %.0f), montaje %.1f, GPU %.1f; lineal libre %lu KB; %u sin hacer", swPasos, n, e > 0 ? 1000 * n / e : 0, l * q, double(peor), m * q, g * q, menosLineal / 1024, swFaltas);
}
bool hilosAcaban() { // each one of the game's ends the next time it asks the system for something
    cerrando = true; pausa = false; LightEvent_Signal(&sigue);
    for (int i = 0; i < 400; ++i) {
        bool todos = true;
        for (unsigned k = 0; k < nHilos && k < kHilos; ++k) { Hilo &h = hilos[k]; if (h.ajeno || h.acabado || !h.t) continue; todos = false; if (Aviso *a = h.aviso) avisa(*a); }
        if (todos) return true;
        svcSleepThread(10000000);
    }
    return false;
}
void ensena() { // what went wrong, until somebody reads it
    char t[600]; snprintf(t, sizeof t, "%s\n\nEl registro tiene mas:\n/3ds/Skyward/registro.txt\n\nSTART: salir", fin.porque); terminal::mensaje("El juego ha tenido que parar", t);
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); }
}
[[noreturn]] void cierraTodo() {
    char b[190]; resumen(b, sizeof b); registro::linea("\nFIN (%s): %s\n%s\n", fin.bien ? "bien" : "mal", fin.porque, b);
    if (!fin.bien && !deFuera && !aSuHora && swMemoria[0] && arranque < kVolcados) terminal::cierra(), terminal::mensaje("El juego ha tenido que parar", "Guardando todo lo que se sabe..."), volcado::haz(fin.porque); // while the threads are where they were
    const bool hilos = hilosAcaban(); if (!hilos) { registro::linea("hilos que no acaban:\n"); describeHilos(); }
    const bool dibujo = conPlazo([](void *) { paraDibujo(); }, 6000), sonido = conPlazo([](void *) { ndspExit(); }, 3000);
    const SwRecorrido prueba = swRecorrido(); if (hilos) swRecorridoAcaba(fin.bien || deFuera || aSuHora, fin.porque); // only then nobody else has the game's files
    terminal::cierra(); if (hilos) cierraDisco();
    const bool otraVez = !fin.bien && prueba.cual >= 0 && !deFuera && !envIsHomebrew() && arranque < kArranques; // a test goes on with its next scene
    bool red = true; if (forja) { char t[190]; snprintf(t, sizeof t, fin.bien ? "%s" : "%s; %.60s", fin.bien ? b : fin.porque, b); red = swForjaAcaba(fin.bien, otraVez ? nullptr : t); }
    registro::linea("cerrado: hilos %d, dibujo %d, sonido %d, red %d\n", hilos, dibujo, sonido, red); registro::vacia();
    if (otraVez) aptSetChainloaderToSelf(); else if (!fin.bien && prueba.cual < 0 && !forja && !aptShouldClose()) ensena();
    registro::cierra(); if (conexion && red) socExit();
    irrstExit(); gfxExit();
    aptExit(); svcExitProcess(); // not exit(): it takes the memory away while some of the renderer's threads still sleep in it
}
ssize_t escrito(struct _reent *, void *, const char *t, size_t n) { registro::bytes(t, n); return ssize_t(n); }
} // namespace
void cierraPorEl(void *) { describeHilos(); cierraTodo(); }
}

extern "C" {
// Forge.test's part of the program (consola/forja.c) asks these. Its orders arrive on a thread of its own, which ends here.
Result swForjaRed(void) { static Result r = -1; if (!nucleo::conexion) { if (void *p = memalign(0x1000, 0x20000)) r = socInit((u32 *)p, 0x20000); nucleo::conexion = R_SUCCEEDED(r); } return r; }
unsigned ft_game_progress(void) { return swPasos + nucleo::arranque * 1000000; } // after the first start it is never 0, which the Mac would take for a game that does not begin
const char *swSalida(bool fotos) { return nucleo::forja ? "sdmc:/3ds/forge.test/out/" : fotos ? CARPETA "fotos/" : CARPETA; } // forge.test takes no folders
void swAcaba(bool bien, const char *porque) { nucleo::aSuHora = true; nucleo::pideFin(bien, "%s", porque); }
unsigned swLinealLibre(void) { return linearSpaceFree(); }
int ft_close_hook(const char *porque) { nucleo::deFuera = true; nucleo::pideFin(false, "%s", porque); threadExit(0); return 0; }
bool swNombre(u16 *a, int cabe) { // false: cancelled
    if (swHayPrueba()) { static const char kNombre[] = "Link"; for (int i = 0; i < 5 && i < cabe; ++i) a[i] = kNombre[i]; return true; } // nobody is there to write it
    using namespace nucleo; prepara(nombre.hecho); nombre.a = a; nombre.cabe = cabe; nombre.pide = true; LightEvent_Signal(&despierta);
    while (nombre.pide && !cerrando) esperaNs(nombre.hecho, 100000000);
    return nombre.bien;
}
}

extern "C" bool swArranquePrueba() {
#ifdef RASTRO
    return true;
#else
    extern const char swListaDentro[] __attribute__((weak));
    return nucleo::forja || swListaDentro != nullptr;
#endif
}

int main() {
    using namespace nucleo;
    osSetSpeedupEnable(true); svcSetThreadPriority(CUR_THREAD_HANDLE, 0x1C); LightEvent_Init(&despierta, RESET_ONESHOT); LightEvent_Init(&sigue, RESET_ONESHOT);
    mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/Skyward", 0777); mkdir(CARPETA "fotos", 0777);
    forja = ft_begin && ft_begin(); s64 v = 0; emulador = R_SUCCEEDED(svcGetSystemInfo(&v, 0x20000, 0)) && v;
    char diario[64] = CARPETA "registro.txt"; struct stat hay; // forge.test takes every file of its folder, and empties it before a run: a log for each start
    if (forja) do snprintf(diario, sizeof diario, "sdmc:/3ds/forge.test/out/log_%u.txt", ++arranque); while (stat(diario, &hay) == 0);
    if (arranque) --arranque;
    registro::abre(diario); vigilaEste();
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false); terminal::abre(); irrstInit(); aptHook(&gancho, avisoApt, nullptr);
    static devoptab_t alRegistro{}; alRegistro.name = "log"; alRegistro.write_r = escrito; devoptab_list[STD_OUT] = devoptab_list[STD_ERR] = &alRegistro; setvbuf(stdout, nullptr, _IOLBF, 512);
    // Never osGetMemRegionFree: that question can stop the console's kernel.
    bool nueva = false; APT_CheckNew3DS(&nueva); const u32 lineal = linearSpaceFree();
    registro::linea("Skyward Sword para New 3DS, %s %s%s%s. Programa en %08lx, huella %08lx, monton propio %lu KB, lineal %lu KB en %08lx\n", __DATE__, __TIME__, nueva ? "" : ", NO ES NEW 3DS", emulador ? ", emulador" : forja ? ", forge.test" : "", u32(swArranca), huella(), __ctru_heap_size / 1024, lineal / 1024, __ctru_linear_heap);
    registro::linea("Arranque: %s\n", swArranquePrueba() ? "prueba" : "manual");
    swRastroEmpieza(); movido = svcGetSystemTick();
    if (nueva || emulador) lanza(juego, nullptr, 0x2000, 16, -2); else pideFin(false, "Esto no es una New 3DS: el juego necesita su\nmemoria y su procesador.");
    terminal::empieza();
    const unsigned pasos = forja ? ft_frames() : 0; u64 cuenta = 0;
    while (!fin.pedido) {
        if (!aptMainLoop()) { pideFin(true, "cerrado desde HOME"); break; }
        hidScanInput(); if (terminal::turno()) pideFin(true, "salida pedida en la terminal"); miraMando(!terminal::tieneMando());
        if (nombre.pide) teclado();
        if (!(++cuenta & 31)) { const u32 q = linearSpaceFree(); if (q < menosLineal) menosLineal = q; vigila(); }
        if (pasos && swPasos >= pasos && !swRecorrido().cuantas) pideFin(true, "%u pasos hechos", pasos); // a tour ends by itself
        LightEvent_WaitTimeout(&despierta, 16000000);
    }
    if (fin.fallo) describeHilos();
    cierraTodo();
}
