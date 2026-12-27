// The player of the films, under the names the game calls (THPPlayer of the SDK).
//
// A thread on the New 3DS's third core reads ahead, one block after the other: it unpacks the pictures into four images
// of the GPU's and the sound into a ring, from which the mixer (sistema/ax.cpp) takes it. What has been heard is the
// time: a picture shows with its sound, whatever the game does. A silent film goes by the screen's refreshes, two for a
// picture, as the game's own steps do.
#include "rvl/GX.h"
#include "THPPlayer/THPPlayer.h"

#include "port/cine.hpp"
#include "port/imagen.hpp"
#include "port/lapiz.hpp"
#include "render/hand.hpp"
#include "rvl/DVD.h"
#include "rvl/OS.h"
#include "rvl/VI.h"

extern "C" {
void swNucleo(OSThread* t, int nucleo); // sistema/nucleo.h
void swCine(s16* lr, int n);            // sistema/ax.cpp calls it
}

namespace {

using namespace port::cine;

enum Estado { kParado, kListo, kAndando, kAcabado, kPausa }; // The SDK's numbers
constexpr s32 kFichas = 4, kNunca = -1000, kHaciendo = 0x7FFFFFFF;
constexpr u32 kAnillo = 16384;       // Pairs of sound: half a second

struct Seccion { // The game's one lock
    BOOL antes = OSDisableInterrupts();
    ~Seccion() { OSRestoreInterrupts(antes); }
};

DVDFileInfo gArchivo;
Cabeza gCabeza;
Descifrador gOjo;
bool gAbierto, gSalir, gHilo;
volatile s32 gEstado;

struct Ficha {
    native::Image imagen;
    u8* pixeles;                     // Of the whole tile sheet; only its last rows are there
    s32 cuadro;                      // kNunca: empty
    u32 paso;                        // The last step that showed it
} gFichas[kFichas];
u8 *gMemoria, *gBloque;
s16* gAnillo;
s32 gMostrado, gHechos;              // The picture on the screen; how many blocks have been read
u32 gEscrito, gOido;                 // Pairs of sound since the start
u32 gDesde, gLlevo;                  // Refreshes: since when it runs, and what it had run before that
f32 gVolumen = 127, gMeta = 127, gSube;

OSThread gLector;
OSThreadQueue gCola;                 // Both sides wait here for the other
u8 gPila[0x4000] __attribute__((aligned(8)));

inline u32 redondo(u32 n) { return (n + 127) & ~127u; }
inline u32 filas() { return gCabeza.alto * kFichaAncho; } // Bytes of a picture

s32 toca() { // The picture whose time it is
    if (gCabeza.muestras) return s32(u64(gOido) * gCabeza.milesimas / 32000000);
    return s32((gLlevo + (gEstado == kAndando ? VIGetRetraceCount() - gDesde : 0)) / 2);
}

Ficha* libre() { // One that is neither on the screen nor still to come
    for (Ficha& f : gFichas) if (f.cuadro < gMostrado || f.cuadro == kNunca) return &f;
    return nullptr;
}

void* lee(void*) {
    u32 sitio = sizeof(Cabeza), tam = gCabeza.primero;
    const Bloque& b = *reinterpret_cast<const Bloque*>(gBloque);
    for (s32 i = 0; i < s32(gCabeza.cuadros) && !gSalir; ++i) {
        if (tam > gCabeza.mayor || DVDReadPrio(&gArchivo, gBloque, tam, sitio, 2) < 0 || b.imagen > tam || b.voz > tam || b.muestras > gCabeza.muestras) { // Better a film cut short than a game that waits for its end
            OSReport("cine: no se puede leer el cuadro %d\n", i);
            gEstado = kAcabado;
            break;
        }
        sitio += tam;
        if (b.muestras) {
            { Seccion s; while (!gSalir && gEscrito + b.muestras - gOido > kAnillo) OSSleepThread(&gCola); }
            if (gSalir) break;
            static s16 trozo[2 * 2048]; // The ring ends anywhere
            const u8* const p = gBloque + sizeof(Bloque) + ((b.imagen + 3) & ~3u);
            suena(*reinterpret_cast<const Voz*>(p), p + sizeof(Voz), b.voz, b.muestras, trozo);
            for (u32 k = 0; k < b.muestras; ++k) {
                s16* a = gAnillo + 2 * ((gEscrito + k) % kAnillo);
                a[0] = trozo[2 * k], a[1] = trozo[2 * k + 1];
            }
        }
        Ficha* f = nullptr;
        {
            Seccion s;
            gEscrito += b.muestras;
            // Too late for this one, and others follow: only its sound counts.
            while (!gSalir && (gEstado != kAndando || i + 1 >= s32(gCabeza.cuadros) || toca() <= i) && !(f = libre())) OSSleepThread(&gCola);
            if (f) f->cuadro = kHaciendo;
        }
        if (f && !gSalir) {
            while (f->paso && !render::waitDrawn(f->paso) && !render::stopped()) OSSleepTicks(OS_MSEC_TO_TICKS(1));
            const bool bien = gOjo.imagen(gBloque + sizeof(Bloque), b.imagen, f->pixeles);
            port::lapiz::escrita(f->pixeles + kFicha - filas(), filas());
            Seccion s;
            f->cuadro = bien ? i : kNunca;
        }
        tam = b.siguiente;
        Seccion s;
        gHechos = i + 1;
        OSWakeupThread(&gCola);
    }
    Seccion s;
    gHechos = gCabeza.cuadros;       // Nobody waits for more
    OSWakeupThread(&gCola);
    return nullptr;
}

// Red is the brightness plus 1.402 times the red part, blue plus 1.772 times the blue part, green less 0.344 and 0.714
// times the two, each counted from its middle. A stage cannot hold what lies under black or over white, so half of what
// is to be added is made first, around one half, and added twice: both halves point the same way, and where the first
// one meets black or white the second would have as well.
constexpr native::Look kAspecto = [] {
    using namespace render::hand;
    const Half uno = keep(Fixed);
    const native::Look l = look({
        {mix(inverse(Image1), Image1, Fixed), uno, colorAlpha(C0, Full)}, // 1/2 + (2 C - 1) (blue part - 1/2)
        {mix(inverse(Image2), Image2, Fixed), uno, colorAlpha(C1, Full)}, // The same with the red part
        {addSigned(Before, Kept), uno, Full},
        // The GPU rounds a mix and takes exactly 128 off a signed sum. Without colour (128) both green parts come out as
        // 127, so two are missing; red and blue are right.
        {add(Before, Fixed), uno, colorAlpha(C2, Full)},
        {addSigned(Image0, Before), uno, Full},
        {addSigned(Before, Kept), uno, Full}});
    return keeping(keeping(l, 0), 3);
}();
// Where the colours of a pixel lie: at half the size, beside the brightness. From middle to middle of the outer texels,
// so that the filter never reaches what lies beside them.
struct Colores {
    render::Matrix azul, rojo;
    constexpr Colores(int w, int h) : azul(), rojo() {
        const float x = (w / 2 - 1.0f) / (w - 1), y = (h / 2 - 1.0f) / (h - 1);
        azul = {{{x, 0, 0, (w + 0.5f - 0.5f * x) / kFichaAncho}, {0, y, 0, (0.5f - 0.5f * y) / kFichaAlto}, {0, 0, 1, 0}}};
        rojo = azul, rojo.m[0][3] += float(w / 2) / kFichaAncho;
    }
};
constexpr Colores kPantalla{kPantallaAncho, kPantallaAlto}, kPista{kPistaAncho, kPistaAlto};

void pinta(const native::Image& i) {
    using namespace port;
    static constexpr auto peso = [](double parte) { return s16((1 + parte) / 2 * 255 + 0.5); };
    static constexpr s16 azul[4]{peso(0), peso(-0.344136 / 2), peso(1.772 / 2), 255}, rojo[4]{peso(1.402 / 2), peso(-0.714136 / 2), peso(0), 255};
    static constexpr u8 blanco[4]{255, 255, 255, 255};
    const Colores& c = gCabeza.ancho == kPantallaAncho ? kPantalla : kPista;
    const float w = gCabeza.ancho, h = gCabeza.alto, s = w / kFichaAncho, t = h / kFichaAlto;
    lapiz::empieza();
    lapiz::lienzo({-200, 200, 120, -120}); // One unit is one pixel
    lapiz::sinMatriz();
    render::Surface a = render::hand::surface(kAspecto, render::hand::pixels(render::hand::Opaque, render::hand::NoDepth));
    a.image[0] = a.image[1] = a.image[2] = lapiz::imagen(i);
    a.texture[1] = &c.azul, a.texture[2] = &c.rojo;
    for (int k = 0; k < 4; ++k) a.colors.color[0][k] = azul[k], a.colors.color[1][k] = rojo[k];
    a.colors.color[2][1] = 2;
    auto* const v = lapiz::cuadros(a);
    lapiz::punto(v[0], -w / 2, h / 2, 0, 0, blanco), lapiz::punto(v[1], w / 2, h / 2, s, 0, blanco);
    lapiz::punto(v[2], w / 2, -h / 2, s, t, blanco), lapiz::punto(v[3], -w / 2, -h / 2, 0, t, blanco);
}

} // namespace

extern "C" {

BOOL THPPlayerInit(s32) { return TRUE; }
void THPPlayerQuit() {}

BOOL THPPlayerOpen(const char* nombre, BOOL) {
    if (gAbierto) return FALSE;
    gEstado = kAcabado;              // Until it is open: whoever waits for the end of a film that is not there goes on
    if (!DVDOpen(nombre, &gArchivo)) return FALSE;
    if (DVDReadPrio(&gArchivo, &gCabeza, sizeof gCabeza, 0, 2) < 0 || !gOjo.empieza(gCabeza) || gCabeza.muestras > 2048) {
        OSReport("cine: %s no es una pelicula del port\n", nombre);
        DVDClose(&gArchivo);
        return FALSE;
    }
    gEstado = kParado, gVolumen = gMeta = 127, gSube = 0, gMemoria = nullptr;
    return gAbierto = true;
}
BOOL THPPlayerClose() {
    if (!gAbierto || gEstado != kParado) return FALSE;
    gAbierto = false;
    DVDClose(&gArchivo);
    return TRUE;
}

u32 THPPlayerCalcNeedMemory() { return gAbierto ? 128 + kFichas * filas() + redondo(gCabeza.mayor + 32) + (gCabeza.muestras ? kAnillo * 4 : 0) : 0; }
BOOL THPPlayerSetBuffer(u8* p) {
    if (!gAbierto || gEstado != kParado) return FALSE;
    p = gMemoria = reinterpret_cast<u8*>(redondo(reinterpret_cast<u32>(p)));
    for (Ficha& f : gFichas) {
        f.pixeles = p + filas() - kFicha, p += filas();
        port::imagen::vacia(f.imagen);
        f.imagen.format = native::PixelFormat::L8;
        f.imagen.width = kFichaAncho, f.imagen.height = kFichaAlto, f.imagen.widthLog2 = 10, f.imagen.heightLog2 = 8;
        f.imagen.dataSize = kFicha, f.imagen.levels = 1;
        port::imagen::filtra(f.imagen, 1, 1);
        port::imagen::pixeles(f.imagen, f.pixeles);
    }
    gBloque = p, p += redondo(gCabeza.mayor + 32);
    gAnillo = reinterpret_cast<s16*>(p);
    return TRUE;
}

BOOL THPPlayerPrepare(s32, u8, s32) {
    if (!gAbierto || gEstado != kParado || !gMemoria) return FALSE;
    for (Ficha& f : gFichas) f.cuadro = kNunca, f.paso = 0;
    gMostrado = -1, gHechos = 0, gEscrito = gOido = gLlevo = 0, gSalir = false;
    gEstado = kListo, gHilo = true;
    OSInitThreadQueue(&gCola);
    OSCreateThread(&gLector, lee, nullptr, gPila + sizeof gPila, sizeof gPila, 12, OS_THREAD_NO_FLAGS);
    swNucleo(&gLector, 2);
    OSResumeThread(&gLector);
    Seccion s;
    while (gHechos < 3 && gHechos < s32(gCabeza.cuadros)) OSSleepThread(&gCola);
    return TRUE;
}
BOOL THPPlayerPlay() {
    Seccion s;
    if (!gAbierto || (gEstado != kListo && gEstado != kPausa)) return FALSE;
    gDesde = VIGetRetraceCount(), gEstado = kAndando;
    return TRUE;
}
BOOL THPPlayerPause() {
    Seccion s;
    if (!gAbierto || gEstado != kAndando) return FALSE;
    gLlevo += VIGetRetraceCount() - gDesde, gEstado = kPausa;
    return TRUE;
}
BOOL THPPlayerResume() { return gEstado == kPausa ? THPPlayerPlay() : FALSE; }
void THPPlayerStop() {
    if (!gAbierto) return;
    { Seccion s; gSalir = true; OSWakeupThread(&gCola); }
    if (gHilo) OSJoinThread(&gLector, nullptr), gHilo = false;
    Seccion s;                       // The mixer has the lock while it takes sound from the ring
    gEstado = kParado, gVolumen = gMeta, gSube = 0;
}

s32 THPPlayerGetState() {
    Seccion s;
    if (gEstado == kAndando && toca() >= s32(gCabeza.cuadros)) gEstado = kAcabado;
    return gEstado;
}
BOOL THPPlayerGetVideoInfo(THPVideoInfo* i) {
    if (!gAbierto) return FALSE;
    *i = {gCabeza.ancho, gCabeza.alto, 0};
    return TRUE;
}
BOOL THPPlayerGetAudioInfo(THPAudioInfo* i) {
    if (!gAbierto) return FALSE;
    *i = {2, 32000, gCabeza.muestras * gCabeza.cuadros, gCabeza.muestras ? 1u : 0u};
    return TRUE;
}
u32 THPPlayerGetTotalFrame() { return gAbierto ? gCabeza.cuadros : 0; }

BOOL THPPlayerSetVolume(s32 v, s32 ms) {
    if (!gAbierto || !gCabeza.muestras) return FALSE;
    Seccion s;
    gMeta = f32(v < 0 ? 0 : v > 127 ? 127 : v);
    gSube = ms > 0 ? (gMeta - gVolumen) / (32.0f * ms) : 0; // For each pair of sound
    if (ms <= 0) gVolumen = gMeta;
    return TRUE;
}

// The place and size that the game gives are the Wii's; the pictures were made for this screen.
s32 THPPlayerDrawCurrentFrame(u16, u16, u32, u32, u32, u32) {
    const Ficha* f = nullptr;
    {
        Seccion s;
        if (!gAbierto || gEstado < kAndando) return -1;
        const s32 ahora = toca();
        for (Ficha& g : gFichas) if (g.cuadro >= 0 && g.cuadro <= ahora && (!f || g.cuadro > f->cuadro)) f = &g;
        if (!f) return -1;
        gMostrado = f->cuadro;
        const_cast<Ficha*>(f)->paso = render::step();
        OSWakeupThread(&gCola);
    }
    pinta(f->imagen);
    return gMostrado;
}
void THPPlayerDrawDone() {}
void THPPlayerPostDrawDone() {}

// The mixer's thread, for each piece of sound before it goes out.
void swCine(s16* lr, int n) {
    if (gEstado != kAndando || !gCabeza.muestras) return;
    Seccion s;
    if (gEstado != kAndando) return;
    const u32 hay = gEscrito - gOido;
    const int m = hay < u32(n) ? int(hay) : n;
    if (gSube != 0) {
        const f32 v = gVolumen + gSube * n;
        if (gSube > 0 ? v >= gMeta : v <= gMeta) gVolumen = gMeta, gSube = 0; else gVolumen = v;
    }
    const s32 fuerza = s32(gVolumen * gVolumen * (32768.0f / (127 * 127))); // As loud as the SDK's table has it
    for (int k = 0; k < m; ++k) {
        const s16* de = gAnillo + 2 * ((gOido + k) % kAnillo);
        for (int l = 0; l < 2; ++l) {
            const s32 v = lr[2 * k + l] + (de[l] * fuerza >> 15);
            lr[2 * k + l] = s16(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
        }
    }
    // Where the card is late the film waits; behind the last block it goes on in silence, up to its end.
    gOido += gHechos >= s32(gCabeza.cuadros) ? n : m;
    if (gHechos >= s32(gCabeza.cuadros) && gOido > gEscrito) gEscrito = gOido;
    OSWakeupThread(&gCola);
}

} // extern "C"
