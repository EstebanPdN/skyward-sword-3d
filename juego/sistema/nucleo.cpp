#include <algorithm>
#include <fcntl.h>
#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include "nucleo_dentro.h"
#include "nucleo_terminal.h"
#include "dibujo.h"
#include "recorrido.h"
// Two worlds share one program: the game's threads take memory from the game's heaps, ours from malloc (operator new, in d_heap.cpp).
static __thread bool juego;
static __thread nucleo::Hilo *mio;
static __thread bool conocido;
extern "C" bool swEsJuego(bool pon, bool valor) {
    if (!conocido) { conocido = true; if (!mio && !nucleo::esPrimero()) nucleo::apuntaAjeno(); }
    const bool antes = juego; if (pon) juego = valor; return antes;
}
namespace nucleo {
static_assert(sizeof(Aviso) >= sizeof(LightEvent) && sizeof(Cerrojo) >= sizeof(LightLock), "too small");
static inline LightEvent *e(Aviso &a) { return (LightEvent *)&a; }
static inline LightLock *l(Cerrojo &c) { return (LightLock *)&c; }
// 0 to 31 on the Wii, 16 for the main thread. Here 0x34, behind libctru's own threads (HOME is seen at 0x31): the console
// answers even when the game does not.
static int aqui(int p) { return 0x34 + (p - 16) / 2; }

// ---- Threads ----
Hilo hilos[kHilos]; volatile unsigned nHilos;
volatile bool cerrando, pausa; LightEvent sigue;
Hilo *esteHilo() { return mio; }
bool delJuego() { return mio && !mio->ajeno; }
bool esPrimero() { return threadGetCurrent() == nullptr; }
static Hilo *nuevo() { const unsigned i = __atomic_fetch_add(&nHilos, 1, __ATOMIC_SEQ_CST); return i < kHilos ? &hilos[i] : &hilos[kHilos - 1]; }
void apuntaAjeno() { Hilo *h = nuevo(); h->t = threadGetCurrent(); h->ajeno = true; h->alta = u32(__builtin_frame_address(0)) + 0x100; h->baja = h->alta - 0x4000; mio = h; vigilaEste(); }

// While a thread waits, its place on the stack is known: that is what the log shows when the program stands still. And
// the waits of the thread that runs the game's steps, taken from a step's length, leave what the step itself costs.
Hilo *volatile principal; Paso historia[kPasos]; volatile unsigned nPasos;
extern "C" volatile unsigned swSonidoPulsos; // ax.cpp
static u64 desde, dormido, duermeDesde; static unsigned pasoVisto, sonidoVisto;
static void seDuerme() {
    const u64 a = svcGetSystemTick(); duermeDesde = a; if (swPasos == pasoVisto) return;
    SwNumeros r{}; swNumeros(&r); const float ms = 1 / 268111.856f; Paso &p = historia[nPasos % kPasos]; pasoVisto = swPasos;
    p = {pasoVisto, float(a - desde) * ms, float(a - desde - dormido) * ms, r.montaje, r.gpu, u16(r.dibujos), u16(r.triangulos / 4), float(swSonidoPulsos - sonidoVisto) * ms}; if (desde) nPasos = nPasos + 1;
    desde = a; dormido = 0; sonidoVisto = swSonidoPulsos;
}
static u64 aparteDesde, dormidoAntes;
static unsigned sonidoAntes;
extern "C" unsigned swMide(SwMedida *m, unsigned n) {
    SwMedida s{}; double e = 0, l = 0, d = 0, g = 0, o = 0; const unsigned todos = nPasos; if (n > todos) n = todos; if (n > kPasos) n = kPasos;
    for (unsigned i = todos - n; i != todos; ++i) {
        const Paso &p = historia[i % kPasos]; e += p.entero; l += p.logica; d += p.montaje; g += p.gpu; o += p.sonido;
        if (p.logica > s.logicaPeor) s.logicaPeor = p.logica; if (p.montaje > s.montajePeor) s.montajePeor = p.montaje; if (p.gpu > s.gpuPeor) s.gpuPeor = p.gpu; if (p.sonido > s.sonidoPeor) s.sonidoPeor = p.sonido;
    }
    if (n) s.pasos = n, s.fps = e > 0 ? 1000 * n / e : 0, s.logica = l / n, s.montaje = d / n, s.gpu = g / n, s.sonido = o / n;
    if (m) *m = s;
    return todos;
}
extern "C" SwMargen swMargen(unsigned n) {
    const unsigned todos = nPasos;
    if (n > todos) n = todos;
    if (n > kPasos) n = kPasos;
    if (!n) return {};
    float coste[kPasos], intervalo[kPasos];
    unsigned fuera = 0;
    for (unsigned i = 0; i < n; ++i) {
        const Paso& p = historia[(todos - n + i) % kPasos];
        coste[i] = std::max({p.logica, p.montaje, p.gpu, p.sonido});
        intervalo[i] = p.entero;
        if (coste[i] > 20.0f) ++fuera;
    }
    const unsigned k = (95 * n - 1) / 100;
    std::nth_element(coste, coste + k, coste + n);
    std::nth_element(intervalo, intervalo + k, intervalo + n);
    return {coste[k], intervalo[k], fuera};
}
extern "C" void swAparte(bool empieza) { // on the game's thread
    if (mio != principal) return; const u64 a = svcGetSystemTick();
    if (empieza) {
        aparteDesde = a;
        dormidoAntes = dormido;
        sonidoAntes = swSonidoPulsos;
    } else {
        desde += a - aparteDesde;
        dormido = dormidoAntes;
        // The mixer keeps running while a diagnostic PNG is encoded.
        sonidoVisto += swSonidoPulsos - sonidoAntes;
    }
}
struct Espera {
    __attribute__((always_inline)) Espera() { if (!mio) return; mio->lr = u32(__builtin_return_address(0)); mio->sp = u32(__builtin_frame_address(0)); if (mio == principal) seDuerme(); }
    __attribute__((always_inline)) ~Espera() { if (!mio) return; mio->sp = 0; if (mio == principal) dormido += svcGetSystemTick() - duermeDesde; }
};
void soy(void *f, bool elPrincipal) { if (!mio) return; mio->f = (void (*)(void *))f; if (elPrincipal) principal = mio; }
void prepara(Aviso &a) { LightEvent_Init(e(a), RESET_ONESHOT); }
void avisa(Aviso &a) { LightEvent_Signal(e(a)); }
// What a thread waits for is noted: when the program ends, its first thread wakes it up (hilosAcaban).
void espera(Aviso &a) { Espera q; if (mio) mio->aviso = &a; LightEvent_Wait(e(a)); if (mio) mio->aviso = nullptr; }
void esperaNs(Aviso &a, long long ns) { if (ns <= 0) return; Espera q; if (mio) mio->aviso = &a; LightEvent_WaitTimeout(e(a), ns); if (mio) mio->aviso = nullptr; }
void coge(Cerrojo &c) { LightLock_Lock(l(c)); }
void suelta(Cerrojo &c) { LightLock_Unlock(l(c)); }
static void entra(void *p) {
    Hilo *h = (Hilo *)p; mio = h; conocido = juego = true;
    h->alta = (u32(__builtin_frame_address(0)) + 0x40) & ~7u; h->baja += h->alta;
    vigilaEste(); h->f(h->arg); h->acabado = true;
}
Id lanza(void (*f)(void *), void *arg, unsigned pila, int p, int nucleo) {
    pila = pila < 0x4000 ? 0x8000 : pila * 2; // text and file functions of this console need more than the Wii's
    Hilo *h = nuevo(); h->f = f; h->arg = arg; h->baja = 0u - pila;
    h->t = threadCreate(entra, h, pila, aqui(p), nucleo, false);
    if (!h->t && nucleo != -2) h->t = threadCreate(entra, h, pila, aqui(p), -2, false); // the third core is only in the New 3DS
    if (!h->t) falla("no hay memoria para un hilo de %u KB", pila / 1024);
    return h->t;
}
void prioridad(Id id, int p) { svcSetThreadPriority(threadGetHandle((Thread)id), aqui(p)); }
void cede() { svcSleepThread(0); }
void sal() { if (mio) mio->acabado = true; threadExit(0); }
void duermeNs(long long ns) { Espera q; svcSleepThread(ns); }
unsigned long long pulsos() { return svcGetSystemTick(); }

// ---- Disc ----
static int abiertos[2] = {-1, -1}; static LightLock turno = 1; // 1: free
bool abreDisco(const char *ruta, int cual) { int &fd = abiertos[cual]; if (fd >= 0) close(fd); fd = open(ruta, O_RDONLY); return fd >= 0; }
void cierraDisco() { for (int &fd : abiertos) if (fd >= 0) close(fd), fd = -1; }
bool leeDisco(unsigned long long desde, void *dst, unsigned n, int cual) {
    const int fd = abiertos[cual];
    LightLock_Lock(&turno);
    bool bien = lseek(fd, off_t(desde), SEEK_SET) == off_t(desde);
    for (char *p = (char *)dst; bien && n;) { const int k = read(fd, p, n); if (k <= 0) bien = false; else p += k, n -= k; }
    LightLock_Unlock(&turno);
    return bien;
}

// ---- Screen and controls ----
void vblank() { while (pausa && !cerrando) { Espera q; LightEvent_WaitTimeout(&sigue, 100000000); } if (cerrando) return; if (swRapido) svcSleepThread(1000000); else gspWaitForVBlank0(); }
static volatile bool apagada;
void apaga(bool negro) { apagada = negro; } // the renderer looks at it
static void palanca(const circlePosition &c, float &x, float &y) { // a dead centre, then an even slope up to 1
    const float d = sqrtf(float(c.dx) * c.dx + float(c.dy) * c.dy), n = d < 20 ? 0 : (d > 145 ? 1 : (d - 20) / 125);
    x = d ? c.dx / d * n : 0; y = d ? c.dy / d * n : 0;
}
// The first thread reads the console sixty times a second (nucleo_main.cpp); the game takes what there is. A button
// pressed and let go between two steps of the game still counts for one.
static Mando leido; static unsigned apretados; static LightLock turnoMando = 1;
// The gyroscope, on only while it is asked for. Its axes, by the emulator's: x to the left, z (libctru's) out of the touch
// screen; it turns to the left of each. NOT seen on a console yet: the terminal shows the three numbers.
volatile bool conGiro; float giro[3];
static void miraGiro(float &lado, float &alto) {
    static bool puesto; static float porGrado = 14.375f; lado = alto = 0;
    if (conGiro != puesto) { puesto = conGiro; if (puesto) HIDUSER_EnableGyroscope(), HIDUSER_GetGyroscopeRawToDpsCoefficient(&porGrado); else HIDUSER_DisableGyroscope(); return; }
    if (!puesto) return;
    angularRate g; hidGyroRead(&g); const short v[] = {g.x, g.y, g.z}; for (int i = 0; i < 3; ++i) { giro[i] = v[i] / porGrado; if (fabsf(giro[i]) < 1.5f) giro[i] = 0; } // a hand that is still
    lado = -giro[2] / 60 * 3.14159265f / 180; alto = -giro[0] / 60 * 3.14159265f / 180;
}
void miraMando(bool paraElJuego) {
    static Trazo trazo;
    Mando m{}; circlePosition c;
    touchPosition t{}; hidTouchRead(&t);
    m.corte = trazo.lee(hidKeysHeld() & KEY_TOUCH, paraElJuego && t.py >= terminal::kAltoBarra,
                       t.px, t.py, unsigned(svcGetSystemTick() / (kPulsos / 1000)));
    if (paraElJuego) {
        m.botones = hidKeysHeld() & 0xFFFF;
        hidCircleRead(&c); palanca(c, m.x, m.y);
        irrstCstickRead(&c); palanca(c, m.cx, m.cy);
        m.toca = trazo.apunta(); // above it the terminal has its pages
        m.tx = m.toca ? t.px / 160.0f - 1 : 0; m.ty = m.toca ? (t.py - terminal::kAltoBarra) / float(120 - terminal::kAltoBarra / 2) - 1 : 0;
        if (const u32 h = m.botones; ((h & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && h & KEY_SELECT) || (h & (KEY_START | KEY_SELECT)) == (KEY_START | KEY_SELECT)) m.botones = 0, paraElJuego = false; // a dump, the way out
    }
    float lado, alto; miraGiro(lado, alto);
    LightLock_Lock(&turnoMando);
    if (paraElJuego) {
        m.lado = leido.lado + lado; m.alto = leido.alto + alto;
        // Un trazo puede terminar entre dos pasos de logica.
        if (!m.corte.hay()) m.corte = leido.corte;
        apretados |= hidKeysDown() & 0xFFFF;
    } else { apretados = 0; m.corte = {}; }
    leido = m;
    LightLock_Unlock(&turnoMando);
}
void leeMando(Mando &m) { LightLock_Lock(&turnoMando); m = leido; m.botones |= apretados; apretados = 0; leido.corte = {}; leido.lado = leido.alto = 0; LightLock_Unlock(&turnoMando); }
}
