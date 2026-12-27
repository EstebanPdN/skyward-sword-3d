#include "port/mapa.hpp"

#include "port/imagen.hpp"
#include "port/lapiz.hpp"
#include "render/hand.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

extern "C" {
void* linearMemAlign(std::size_t size, std::size_t alignment);
void linearFree(void* p);
}

namespace port::mapa {
namespace {

using namespace render::hand;
using native::Generator, native::Image, native::PixelFormat;

// ---- Memory ----

native::Image gDibujo;               // Its pixels are ours
unsigned gUsado;                     // The last step that drew or showed it
constexpr std::size_t kFilas = 256 * 400 * 4; // What the GPU writes; the rest stays clear

struct Punto { float x, y, z; };
struct Trozo { Trozo* otro; unsigned cabe, hay; Punto* puntos() { return reinterpret_cast<Punto*>(reinterpret_cast<std::uint8_t*>(this) + 128); } };
Trozo* gTrozos;
constexpr unsigned kPorTrozo = (192 * 1024 - 128) / sizeof(Punto);

// A run of points for each kind of each mesh; runs of the same one follow each other.
struct Tira { const void* de; std::uint32_t clase; Punto* puntos; unsigned cuantos; };
Tira gTiras[1536];
unsigned gTirasHay;
std::uint16_t gClave[2048];          // Number of the first run + 1
Punto* gSitio;                       // Where the next point goes
unsigned gQuedan;

unsigned hueco(const void* de, unsigned clase) {
    unsigned k = (unsigned(reinterpret_cast<std::uintptr_t>(de) >> 2) * 31 + clase) * 2654435761u >> 21;
    while (gClave[k] && (gTiras[gClave[k] - 1].de != de || gTiras[gClave[k] - 1].clase != clase)) k = (k + 1) % std::size(gClave);
    return k;
}

void sueltaTriangulos() {
    while (Trozo* t = gTrozos) gTrozos = t->otro, linearFree(t);
    gTirasHay = 0;
    std::memset(gClave, 0, sizeof gClave);
}

// ---- What the ground looks like ----

// The original picks two of an image's four tiles by the height and mixes them. The tiles are one pattern in four
// colours: here the pattern is an image, repeated, and the four colours are a row of another one, which mixes by itself.
constexpr unsigned kClases = 16, kLado = 32, kNiveles = 3;
struct Clase { const void* de; bool prueba; Image dibujo; };
Clase gClases[kClases];
unsigned gClasesHay;
Image gColores;                      // 8 x 16: the four colours of each kind
std::uint8_t* gTexeles;
constexpr std::size_t kPorClase = (32 * 32 + 16 * 16 + 8 * 8) * 4, kPorClaseEntero = (kPorClase + 127) & ~std::size_t(127);

float gBaja, gAlta;
const render::Surface* gAspecto;
const render::Pose* gVista;

constexpr native::PixelState kSuelo = pixels(Opaque, Opaque, DepthWritten, native::Cull::Back);
constexpr native::Look delSitio(native::Look l) { return from(from(l, 0, Generator::Position), 1, Generator::Position); }
constexpr native::Look kVisto = delSitio(look({{doubled(times(Image0, Image1)), keep(Fixed), C0}}));
constexpr native::Look kSinVer = look({{keep(Fixed), keep(Fixed), C0}});
// Two layers of one pattern, a colour for the dark and one for the light, and how bright it is now.
constexpr native::Look kAgua = delSitio(look({{mix(Image1, Image0, Fixed), keep(Fixed), all(native::P_Eighth + 3)},
                                              {mix(Start, Fixed, Before), keep(Fixed), C1},
                                              {times(Before, Fixed), times(Before, Fixed), C2}}, C0));

std::array<unsigned, 3> color(const Image& i, unsigned x, unsigned y) {
    const auto* const p = static_cast<const std::uint8_t*>(imagen::pixeles(i));
    const unsigned n = native::texelIndex(x, (1u << i.heightLog2) - 1 - y, 1u << i.widthLog2); // The upper row lies last
    const auto dos = [&] { return unsigned(p[2 * n] | p[2 * n + 1] << 8); };
    switch (i.format) {
    case PixelFormat::RGB565: { const unsigned v = dos(); return {(v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31}; }
    case PixelFormat::RGBA5551: { const unsigned v = dos(); return {(v >> 11) * 255 / 31, (v >> 6 & 31) * 255 / 31, (v >> 1 & 31) * 255 / 31}; }
    case PixelFormat::RGBA4: { const unsigned v = dos(); return {(v >> 12) * 17, (v >> 8 & 15) * 17, (v >> 4 & 15) * 17}; }
    case PixelFormat::RGBA8: return {p[4 * n + 3], p[4 * n + 2], p[4 * n + 1]};
    case PixelFormat::RGB8: return {p[3 * n + 2], p[3 * n + 1], p[3 * n]};
    default: return {128, 128, 128};
    }
}
void escribe(std::uint8_t* p, unsigned n, const float* c) {
    p[4 * n] = 255;
    for (unsigned k = 0; k < 3; ++k) p[4 * n + 3 - k] = std::uint8_t(std::clamp(c[k] + 0.5f, 0.f, 255.f));
}

const Clase* clase(const void* bti, bool prueba) {
    for (unsigned i = 0; i < gClasesHay; ++i)
        if (gClases[i].de == bti && gClases[i].prueba == prueba) return &gClases[i];
    const Image& de = *static_cast<const Image*>(bti);
    if (gClasesHay == kClases || !gTexeles || de.reserved1 != imagen::kMarca || de.width != kLado || de.height != 4 * kLado) return nullptr;
    const unsigned fila = gClasesHay++;
    Clase& c = gClases[fila];
    c.de = bti, c.prueba = prueba;

    static float punto[4][kLado * kLado][3], dibujo[kLado * kLado][3];
    float media[4][3]{};
    for (unsigned t = 0; t < 4; ++t)
        for (unsigned n = 0; n < kLado * kLado; ++n) {
            const auto v = color(de, n % kLado, t * kLado + n / kLado);
            // The silent realms show blue as red, and red as the two others.
            const unsigned r = prueba ? v[2] : v[0], g = prueba ? v[0] : v[1], b = prueba ? v[0] : v[2];
            punto[t][n][0] = float(r), punto[t][n][1] = float(g), punto[t][n][2] = float(b);
            for (unsigned k = 0; k < 3; ++k) media[t][k] += punto[t][n][k] / (kLado * kLado);
        }
    std::uint8_t* const colores = gTexeles;
    for (unsigned x = 0; x < 8; ++x) escribe(colores, native::texelIndex(x, 15 - fila, 8), media[std::min(x, 3u)]);

    for (unsigned n = 0; n < kLado * kLado; ++n)
        for (unsigned k = 0; k < 3; ++k) {
            float suma = 0;
            for (unsigned t = 0; t < 4; ++t) suma += punto[t][n][k] / std::max(media[t][k], 1.f);
            dibujo[n][k] = suma * (127.5f / 4);
        }
    std::uint8_t* const sitio = gTexeles + 8 * 16 * 4 + fila * kPorClaseEntero;
    std::uint8_t* p = sitio;
    for (unsigned lado = kLado; lado >= 8; lado /= 2) {
        for (unsigned y = 0; y < lado; ++y)
            for (unsigned x = 0; x < lado; ++x) escribe(p, native::texelIndex(x, lado - 1 - y, lado), dibujo[y * lado + x]);
        p += lado * lado * 4;
        const unsigned medio = lado / 2;
        for (unsigned y = 0; y < medio; ++y)
            for (unsigned x = 0; x < medio; ++x)
                for (unsigned k = 0; k < 3; ++k) {
                    const float(*a)[3] = &dibujo[2 * y * lado + 2 * x];
                    dibujo[y * medio + x][k] = (a[0][k] + a[1][k] + a[lado][k] + a[lado + 1][k]) / 4;
                }
    }
    imagen::vacia(c.dibujo);
    c.dibujo.format = PixelFormat::RGBA8;
    c.dibujo.width = c.dibujo.height = kLado;
    c.dibujo.widthLog2 = c.dibujo.heightLog2 = 5;
    c.dibujo.wrapS = c.dibujo.wrapT = 1;
    c.dibujo.dataSize = kPorClase;
    c.dibujo.minFilter = 5, c.dibujo.magFilter = 1;
    c.dibujo.levels = kNiveles, c.dibujo.maxLevel = 8 * (kNiveles - 1);
    imagen::pixeles(c.dibujo, sitio);
    lapiz::escrita(colores, 8 * 16 * 4);
    lapiz::escrita(sitio, kPorClase);
    return &c;
}

const render::Matrix* guarda(const render::Matrix& m) {
    auto* const k = render::keep<render::Matrix>();
    if (k) *k = m;
    return k;
}
// The pattern lies on the ground, with north up.
render::Matrix reparto(const Capa& c) {
    const float por = 1 / c.ancho;
    return {{{por, 0, 0, 0.5f - c.x * por}, {0, 0, -por, 0.5f + c.z * por}, {0, 0, 0, 1}}};
}

} // namespace

const Image* crea() {
    if (gDibujo.data) {              // Left over from a scene that went away while it was shown
        if (gUsado != render::step()) render::waitDrawn(gUsado), sueltaTriangulos();
        return &gDibujo;
    }
    auto* const p = static_cast<std::uint8_t*>(linearMemAlign(render::kPictureBytes, 128));
    gTexeles = static_cast<std::uint8_t*>(linearMemAlign(8 * 16 * 4 + kClases * kPorClaseEntero, 128));
    if (!p || !gTexeles) {
        if (p) linearFree(p);
        if (gTexeles) linearFree(gTexeles);
        gTexeles = nullptr;
        return nullptr;
    }
    std::memset(p, 0, render::kPictureBytes);
    lapiz::escrita(p, render::kPictureBytes);
    imagen::vacia(gDibujo);
    gDibujo.flags = native::ImageFrame;
    gDibujo.picture = render::kOwnPicture;
    gDibujo.width = 608, gDibujo.height = 456;                // As the game knows it
    gDibujo.widthLog2 = 8, gDibujo.heightLog2 = 9;
    gDibujo.format = PixelFormat::RGBA8;
    gDibujo.alpha = 2;
    gDibujo.dataSize = render::kPictureBytes;
    gDibujo.minFilter = gDibujo.magFilter = gDibujo.levels = 1;
    imagen::pixeles(gDibujo, p);

    imagen::vacia(gColores);
    gColores.format = PixelFormat::RGBA8;
    gColores.width = 8, gColores.height = 16;
    gColores.widthLog2 = 3, gColores.heightLog2 = 4;
    gColores.dataSize = 8 * 16 * 4;
    gColores.minFilter = gColores.magFilter = gColores.levels = 1;
    imagen::pixeles(gColores, gTexeles);
    gClasesHay = 0;
    return &gDibujo;
}

bool quita() {
    if (!gDibujo.data) return true;
    if (gUsado == render::step()) return false;
    render::waitDrawn(gUsado);       // The GPU writes to this memory as well
    sueltaTriangulos();
    linearFree(const_cast<void*>(imagen::pixeles(gDibujo)));
    linearFree(gTexeles);
    gTexeles = nullptr;
    imagen::vacia(gDibujo);
    return true;
}

const Image* dibujo() {
    gUsado = render::step();
    return &gDibujo;
}

void empieza(const render::Matrix& vista, const float proyeccion[4][4], const std::uint8_t (&fondo)[4]) {
    lapiz::empieza();
    gUsado = render::step();
    render::emptyPicture(fondo);
    render::flat(proyeccion);
    auto* const p = render::keep<render::Pose>();
    if (p) *p = {guarda(vista), nullptr, nullptr, 1, true, false, 0, 0};
    gVista = p;
    gAspecto = nullptr;
}

namespace {

// An image, the picture so far or another, all over the screen but for a margin.
void entera(render::Surface s, const std::uint8_t (&color)[4], const render::Matrix* const (&sitio)[3], const Image& imagen = gDibujo, float mx = 0, float my = 0) {
    for (unsigned u = 0; u < 3; ++u) s.image[u] = &imagen, s.texture[u] = sitio[u];
    static constexpr float kPlana[4][4]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    render::flat(kPlana);
    auto* const v = render::quads(render::keepSurface(s), render::eye());
    for (unsigned i = 0; i < 4; ++i) {
        const float x = i == 1 || i == 2 ? 1 - mx : mx, y = i >= 2 ? 1 - my : my;
        v[i] = {2 * x - 1, 1 - 2 * y, -0.5f, x, y, {color[0], color[1], color[2], color[3]}};
    }
}

constexpr native::Look kTalCual = look({{keep(Image0), times(Image0, Raster)}});
constexpr native::PixelState kEncima = pixels(Over, Blend{native::Factor::One, native::Factor::OneMinusSourceAlpha}, NoDepth);

} // namespace

void aparta() { render::keepPicture(const_cast<void*>(imagen::pixeles(gDibujo))); }
void funde(std::uint8_t alfa) {
    entera(surface(kTalCual, kEncima), {255, 255, 255, alfa}, {});
}

constexpr native::PixelState kSuma = pixels(Blend{native::Factor::Zero, native::Factor::One}, Added, NoDepth); // Only the alpha

// A step of the ground: a point lower than the middle of its two sides, by the original's measure (4 of the 256 depths;
// a slope is as high as that middle, so it has no line). The colour holds how much lower, the alpha how much higher.
constexpr native::Look kFilo = look({
    {mix(greenOf(Image0), greenOf(Image1), Fixed), mix(greenOf(Image0), greenOf(Image1), Fixed), all(native::P_Eighth + 4)},
    {fourfold(subtract(Before, greenOf(Image2))), fourfold(subtract(greenOf(Image2), Before))},
    {fourfold(subtract(Before, Fixed)), fourfold(subtract(Before, Fixed)), C0},
    {fourfold(add(Before, Before)), fourfold(add(Before, Before))},
    {fourfold(add(Before, Before)), times(Before, Fixed), C1},
    {keep(Raster), timesAdd(redOf(Before), Raster, Before)}});

// `lejos` pixels to each side, across and then down. `bajo` and `alto`: how strong the line is on either side of a step.
void filos(const native::PixelState& pixel, const std::uint8_t (&color)[4], float lejos, float bajo, float alto) {
    static const Image kHondo = [] { Image i; imagen::cuadro(i, render::Copy::Depth, 608, 456); i.minFilter = i.magFilter = 0; return i; }();
    render::Surface s = surface(kFilo, pixel);
    for (auto& c : s.colors.color[0]) c = 5;
    s.colors.color[1][3] = std::uint8_t(alto * color[3]);
    for (const bool abajo : {false, true}) {
        const float x = abajo ? 0 : lejos / 400, y = abajo ? lejos / 240 : 0;
        entera(s, {color[0], color[1], color[2], std::uint8_t(bajo * color[3])},
               {guarda({{{1, 0, 0, -x}, {0, 1, 0, -y}, {0, 0, 0, 1}}}), guarda({{{1, 0, 0, x}, {0, 1, 0, y}, {0, 0, 0, 1}}}), nullptr}, kHondo, x, y);
    }
}

void acaba(float radio, const std::uint8_t (&filo)[4]) {
    if (filo[3]) {
        render::copyPicture(render::Copy::Depth, 0, 0, 400, 240);
        filos(kEncima, filo, 1, 0.35f, 0.3f);
        filos(kEncima, filo, 2, 0.85f, 0);
        filos(kSuma, filo, 3, 1, 0); // Wider where the ground ends: what is empty has the line's colour already
    }
    aparta();

    // A shadow around the ground: its shape, spread over a ring of 18 places, three a time. It is whole when half of them
    // are on the ground, and dark by a half.
    static constexpr native::Look kBorde = look({{keep(Raster), times(Raster, Image0)},
                                                 {keep(Before), timesAdd(Raster, Image1, Before)},
                                                 {keep(Before), timesAdd(Raster, Image2, Before)}});
    static constexpr native::Look kLiso = look({{keep(Raster), keep(Raster)}});
    static constexpr native::PixelState kMitad = pixels(Blend{native::Factor::Zero, native::Factor::One}, Blend{native::Factor::Zero, native::Factor::SourceAlpha}, NoDepth);
    constexpr std::uint8_t kColor[4]{0x40, 0x40, 0, 0};
    constexpr unsigned kSitios = 18;
    render::emptyPicture(kColor);
    for (unsigned a = 0; a < kSitios / 3; ++a) {
        const render::Matrix* sitio[3];
        for (unsigned b = 0; b < 3; ++b) {
            const float g = float(kSitios / 3 * b + a) * (6.2831853f / kSitios);
            sitio[b] = guarda({{{1, 0, 0, std::cos(g) * radio / 608}, {0, 1, 0, std::sin(g) * radio / 456}, {0, 0, 0, 1}}});
        }
        entera(surface(kBorde, kSuma), {0, 0, 0, 2 * 255 / kSitios + 1}, sitio);
    }
    entera(surface(kLiso, kMitad), {0, 0, 0, 0x80}, {});
    entera(surface(kTalCual, kEncima), {255, 255, 255, 255}, {});

    aparta();
    render::emptyPicture();
}

void altura(float baja, float alta) { gBaja = baja, gAlta = alta; }

void suelo(const void* bti, std::uint8_t alfa, bool prueba) {
    const Clase* const c = clase(bti, prueba);
    if (!c) { sombra(alfa); return; }
    render::Surface s = surface(kVisto, kSuelo);
    const float por = 3 / (8 * std::max(gAlta - gBaja, 1.f)); // From the middle of the first colour to that of the last
    s.image[0] = &c->dibujo, s.image[1] = &gColores;
    s.texture[0] = guarda(reparto({1200, 0, 0}));
    s.texture[1] = guarda({{{0, por, 0, 0.5f / 8 - gBaja * por}, {0, 0, 0, (float(c - gClases) + 0.5f) / 16}, {0, 0, 0, 1}}});
    s.reserved = 3;                  // Both start from the points as they are
    s.colors.color[0][3] = alfa;
    gAspecto = render::keepSurface(s);
}

void sombra(std::uint8_t alfa) {
    render::Surface s = surface(kSinVer, kSuelo);
    s.colors.color[0][3] = alfa;
    gAspecto = render::keepSurface(s);
}

void agua(const void* bti, const Capa (&capa)[2], const std::uint8_t (&oscuro)[4], const std::uint8_t (&claro)[4], const std::uint8_t (&luz)[4]) {
    render::Surface s = surface(kAgua, kSuelo);
    const Image* const i = imagen::guarda(*static_cast<const Image*>(bti));
    for (unsigned u = 0; u < 2; ++u) s.image[u] = i, s.texture[u] = guarda(reparto(capa[u]));
    s.reserved = 3;
    for (unsigned k = 0; k < 4; ++k) s.colors.color[0][k] = oscuro[k], s.colors.color[1][k] = claro[k], s.colors.color[2][k] = luz[k];
    gAspecto = render::keepSurface(s);
}

Malla::Malla(const void* de, int clase, bool visto) {
    const unsigned c = unsigned(clase) << 1 | visto, k = hueco(de, c);
    sabida = gClave[k] != 0;
    primera_ = sabida ? gClave[k] - 1 : gTirasHay;
    if (sabida) return;
    if (gTirasHay == std::size(gTiras)) { sabida = true, primera_ = ~0u; return; }
    gTiras[gTirasHay++] = {de, c, nullptr, 0};
    gClave[k] = std::uint16_t(primera_ + 1);
}

void cinta(const float* puntos, int cuantos) {
    if (!gAspecto || !gVista || cuantos < 3) return;
    lapiz::escrita(puntos, std::size_t(cuantos) * sizeof(Punto));
    render::batch(gAspecto, gVista, render::Primitive::Strip, 0, sizeof(Punto), puntos, unsigned(cuantos));
}

void triangulos(int puntos) {
    gQuedan = 0;
    if (puntos <= 0 || !gTirasHay) return;
    Tira* t = &gTiras[gTirasHay - 1];
    if (t->cuantos) {                // The same mesh in two parts
        if (gTirasHay == std::size(gTiras)) return;
        gTiras[gTirasHay++] = {t->de, t->clase, nullptr, 0};
        ++t;
    }
    if (!gTrozos || gTrozos->hay + puntos > gTrozos->cabe) {
        const unsigned cabe = std::max(kPorTrozo, unsigned(puntos));
        auto* const m = static_cast<Trozo*>(linearMemAlign(128 + cabe * sizeof(Punto), 128));
        if (!m) return;
        *m = {gTrozos, cabe, 0};
        gTrozos = m;
    }
    t->puntos = gSitio = gTrozos->puntos() + gTrozos->hay;
    t->cuantos = gQuedan = unsigned(puntos);
    gTrozos->hay += unsigned(puntos);
}

void punto(float x, float y, float z) {
    if (!gQuedan) return;
    const auto cabe = [](float v) { return v > -1e6f && v < 1e6f; }; // A side of no length makes numbers that are none
    *gSitio++ = cabe(x) && cabe(y) && cabe(z) ? Punto{x, y, z} : Punto{};
    if (!--gQuedan) lapiz::escrita(gTiras[gTirasHay - 1].puntos, gTiras[gTirasHay - 1].cuantos * sizeof(Punto));
}

Malla::~Malla() {
    if (!gAspecto || !gVista) return;
    for (unsigned i = primera_; i < gTirasHay && gTiras[i].de == gTiras[primera_].de && gTiras[i].clase == gTiras[primera_].clase; ++i)
        if (gTiras[i].cuantos) render::batch(gAspecto, gVista, render::Primitive::Triangles, 0, sizeof(Punto), gTiras[i].puntos, gTiras[i].cuantos);
}

} // namespace port::mapa
