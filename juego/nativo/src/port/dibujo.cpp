#include "port/dibujo.hpp"
#include "port/instancia.hpp"
#include "d/d_sys.h"
#include "port/imagen.hpp"
#include "port/modelo.hpp"
#include "port/ojo.hpp"
#include "render/hand.hpp"
#include "render/zone.hpp"
#include "render/cadence.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" {
void swNativo(void);
// Mientras algo dibuje todavía con GX: una textura suya como imagen de la PICA, y una forma nuestra con sus registros.
bool swImagenDe(const GXTexObj *o, void *imagen);
void swForma(const void *modelo, unsigned numero, const void *pose);
}

namespace port::dibujo {
namespace {

using namespace nw4r;
using namespace nw4r::g3d;
using port::modelo::Aspecto;
using port::modelo::Colores;
using port::modelo::Pixel;
using render::Matrix;
using render::Surface;

Ojo gEscena;
float gLados[4][4];                  // Los cuatro lados de lo que ve, delante del ojo: dentro, positivo; en unidades del juego
Camera gCamara(nullptr);
float gConAcerca;
bool gHay, gVe;
unsigned gOjos = ~0u;

struct Etiqueta { std::uint32_t marca, numero; std::int32_t modelo; };
const Etiqueta& etiqueta(const ResShp& shp) { return reinterpret_cast<const Etiqueta&>(shp.ref().tagPrimDL); }
const native::Model& modeloDe(const Etiqueta& e) { return *reinterpret_cast<const native::Model*>(reinterpret_cast<const u8*>(&e) + e.modelo); }

template <class T> const T& como(const void* p) { return *static_cast<const T*>(p); }
const Matrix& matriz(const math::MTX34& m) { return reinterpret_cast<const Matrix&>(m); }

// Qué matrices estiran unos lados más que otros (montones de arena, setas): no se sabe de ninguna, que lo mire quien las usa.
const u8* parejas(unsigned cuantas) {
    static constexpr u8 kNoSeSabe[512]{};
    return cuantas <= sizeof kNoSeSabe ? kNoSeSabe : nullptr;
}

// The renderer holds the previous step until both pictures have been built.
// Key by the instance as well as the model. A reused work
// array, camera cut or discontinuity must not interpolate unrelated poses.
const Matrix* anterior(const ResShp& shp, const void* array, const Matrix* m, unsigned count) {
    struct Entry {
        const void *array{}, *model{};
        const Matrix *now{}, *before{};
        unsigned step{}, count{};
        bool ambiguous{};
    };
    static Entry last[512];
    if (!count || !render::drawingPair()) return nullptr;
    const auto* model = &modeloDe(etiqueta(shp));
    const unsigned step = render::step();
    const unsigned start = ((u32(array) >> 4) * 2654435761u) >> 23;
    Entry* slot = nullptr;
    for (unsigned i = 0; i < 8; ++i) {
        Entry& e = last[(start + i) & 511];
        if (e.array == array && e.model == model && e.count == count) { slot = &e; break; }
        if (!slot && (!e.array || step - e.step > 1)) slot = &e;
    }
    if (!slot) return nullptr;
    Entry& e = *slot;
    if (e.array && e.step == step) {
        if (std::memcmp(m, e.now, sizeof(Matrix)) != 0) e.ambiguous = true;
        return e.ambiguous ? nullptr : e.before;
    }
    const Matrix* prev = nullptr;
    if (e.array == array && e.model == model && e.count == count && step - e.step == 1 && !e.ambiguous) {
        float d2 = 0;
        for (unsigned k = 0; k < 3; ++k) {
            const float d = m->m[k][3] - e.now->m[k][3];
            d2 += d * d;
        }
        if (d2 < 512.f * 512.f) prev = e.now;
    }
    e = {array, model, m, prev, step, count, false};
    return prev;
}

// Dónde están los vértices. Las matrices del modelo se guardan una vez por cada SetViewPosNrmMtxArray.
const render::Pose* pose(const ResShp& shp, const math::MTX34* pVista) {
    static const render::Pose* ultima;
    static const void* de;
    static unsigned vez, paso;
    const int n = shp.ref().curMtxIdx;
    if (pVista && n >= 0) {
        auto* p = render::keep<render::Pose>();
        auto* m = render::keep<Matrix>();
        if (!p || !m) return nullptr;
        *m = matriz(*pVista);
        *p = {m - n, nullptr, parejas(n + 1), std::uint16_t(n + 1), true, true, 0, 0};
        return p;
    }
    const math::MTX34* a = estado::matrices();
    if (!a) return nullptr;
    if (ultima && de == a && vez == estado::vez() && paso == render::step()) return ultima;
    const u32 cuantas = shp.GetParent().GetResMdlInfo().GetNumViewMtx();
    auto* p = render::keep<render::Pose>();
    auto* m = render::keep<Matrix>(cuantas);
    if (!p || !m) return nullptr;
    std::memcpy(static_cast<void*>(m), a, cuantas * sizeof *m);
    *p = {m, anterior(shp, Instancia::clave(a), m, cuantas), parejas(cuantas), std::uint16_t(cuantas), true, true, 0, 0};
    de = a, vez = estado::vez(), paso = render::step();
    return ultima = p;
}

// Una forma que una animación dobla (las caras): sus vértices, con el sitio y la normal que el juego acaba de calcular.
// Falso: está como en el archivo.
bool doblada(const Surface* s, const render::Pose* p, const ResShp& shp, const Draw1Mat1ShpSwap& w) {
    const Etiqueta& e = etiqueta(shp);
    const native::Model& m = modeloDe(e);
    const u8* base = reinterpret_cast<const u8*>(&m);
    const auto& f = reinterpret_cast<const native::Shape*>(base + m.shapes)[e.numero];
    const int sitio = shp.ref().idVtxPosition, normal = shp.ref().idVtxNormal;
    if (!w.vtxPosTable || sitio < 0 || !f.sources) return false;
    const ResVtxPos pos(w.vtxPosTable[sitio]);
    if (pos.ptr() == shp.GetResVtxPos().ptr() || pos.ref().tp != GX_F32) return false;
    const auto* sitios = static_cast<const float (*)[3]>(pos.GetData());
    const float (*normales)[3] = nullptr;
    if (f.flags & native::ShapeNormal && w.vtxNrmTable && normal >= 0)
        if (const ResVtxNrm nrm(w.vtxNrmTable[normal]); nrm.ref().tp == GX_F32) normales = static_cast<const float (*)[3]>(nrm.GetData());

    auto* v = render::vertices<u8>(f.vertexCount * f.stride);
    if (!v) return true;
    std::memcpy(v, base + f.vertices, f.vertexCount * f.stride);
    const auto* de = reinterpret_cast<const native::SourceIndex*>(base + f.sources);
    for (unsigned i = 0; i < f.vertexCount; ++i) {
        u8* q = v + i * f.stride;
        for (unsigned k = 0; k < 3; ++k) reinterpret_cast<float*>(q)[k] = sitios[de[i].position][k] - f.origin[k];
        if (!normales) continue;
        auto* n = reinterpret_cast<std::int16_t*>(q + 12);
        for (unsigned k = 0; k < 3; ++k) n[k] = std::int16_t(normales[de[i].normal][k] * float(native::kNormalOne));
    }
    render::mesh(s, p, m, e.numero, v);
    return true;
}

// La bola que encierra una forma, delante del ojo: para saber qué luces le llegan.
bool bola(const ResShp& shp, const math::MTX34* pVista, math::VEC3& sitio, f32& radio) {
    const Etiqueta& e = etiqueta(shp);
    const u8* base = reinterpret_cast<const u8*>(&modeloDe(e));
    const auto& f = reinterpret_cast<const native::Shape*>(base + modeloDe(e).shapes)[e.numero];
    const math::MTX34* m = pVista;
    if (!m || shp.ref().curMtxIdx < 0) {
        if (!(m = estado::matrices())) return false;
        m += reinterpret_cast<const u16*>(base + modeloDe(e).matrixTable)[reinterpret_cast<const native::Group*>(base + modeloDe(e).groups)[f.firstGroup].firstMatrix];
    }
    const math::VEC3 medio(f.origin[0], f.origin[1], f.origin[2]);
    math::VEC3Transform(&sitio, m, &medio);
    const f32 escala = std::sqrt(m->_00 * m->_00 + m->_10 * m->_10 + m->_20 * m->_20);
    radio = escala * (f.flags & native::ShapeSkin ? 0 : std::max({f.extent[0], f.extent[1], f.extent[2]}));
    return true;
}

// ¿Está entera a un lado de lo que se ve? Por la bola que la encierra. En una sala pasa con dos de cada cinco formas, y así ni
// se prepara su material; lo que queda a medias lo descarta después, con más detalle, quien monta la imagen (painter.cpp). Esto
// vale para una imagen por paso: con otra entre medias haría falta margen.
bool fuera(const ResShp& shp, const math::MTX34* pVista, const Draw1Mat1ShpSwap* pSwap) {
    const Etiqueta& e = etiqueta(shp);
    const u8* base = reinterpret_cast<const u8*>(&modeloDe(e));
    const auto& f = reinterpret_cast<const native::Shape*>(base + modeloDe(e).shapes)[e.numero];
    const float(&t)[3] = f.extent;
    const float largo = t[0] * t[0] + t[1] * t[1] + t[2] * t[2];
    if (f.groupCount != 1 || f.matrixKind || f.flags & native::ShapeSkin || !(largo > 0) || (pSwap && pSwap->vtxPosTable)) return false;
    const math::MTX34* m = pVista;
    if (!m || shp.ref().curMtxIdx < 0) {
        if (!(m = estado::matrices())) return false;
        m += reinterpret_cast<const u16*>(base + modeloDe(e).matrixTable)[reinterpret_cast<const native::Group*>(base + modeloDe(e).groups)[f.firstGroup].firstMatrix];
    }
    const float x = f.origin[0], y = f.origin[1], z = f.origin[2];
    const float c[3]{m->_00 * x + m->_01 * y + m->_02 * z + m->_03, m->_10 * x + m->_11 * y + m->_12 * z + m->_13, m->_20 * x + m->_21 * y + m->_22 * z + m->_23};
    const float escala = std::max({m->_00 * m->_00 + m->_10 * m->_10 + m->_20 * m->_20, m->_01 * m->_01 + m->_11 * m->_11 + m->_21 * m->_21, m->_02 * m->_02 + m->_12 * m->_12 + m->_22 * m->_22});
    const float radio = largo * escala; // Al cuadrado
    for (const auto& l : gLados)
        if (const float d = l[0] * c[0] + l[1] * c[1] + l[2] * c[2] + l[3]; d < 0 && d * d > radio) return true;
    return false;
}

// El aspecto con sus canales cambiados al final, antes de la niebla. Lleno: se queda como está.
const native::Look* trocado(const native::Look& de, unsigned modo) {
    using namespace render::hand;
    auto* l = de.stageCount < 6 ? render::keep<native::Look>() : nullptr;
    if (!l) return &de;
    *l = de;
    const native::LookStage ultima = l->stage[l->stageCount - 1];
    const bool niebla = l->stageCount > 1 && ultima.constant[0] == native::P_Fog;
    if (niebla) --l->stageCount;
    constexpr std::uint8_t si = native::P_One, no = native::P_Zero;
    if (modo == modelo::RojoVerdeVerde) addStage(*l, {mix(greenOf(Before), Before, Fixed), keep(Before), {si, no, no, no}});
    else addStage(*l, {mix(redOf(Before), greenOf(Before), Fixed), keep(Before), {si, si, no, no}});
    if (niebla) l->stage[l->stageCount++] = ultima;
    return l;
}

// Lo que solo enseña la imagen de detrás ondulada no se dibuja (brres_native.cpp), salvo si la enseña al revés: el suelo de B400.
bool espejo(const native::Look& l, const ResTexSrt& srt) {
    const native::LookCoordinate& c = l.coordinate[0];
    if (l.stageCount != 1 || c.generator != native::Generator::Position || c.matrix > 7 || !srt.IsExist(c.matrix)) return false;
    return srt.ref().effect[c.matrix].map_mode == 2 && srt.ref().texSrt[c.matrix].Sv < 0;
}

// Los haces de luz desplazan dos muestras de la misma UV y usan otra UV
// para la máscara. Con la máscara en la unidad 2 la PICA la muestra fuera
// de sitio. Intercambiar los dos extremos junto con TODAS sus referencias
// TEV conserva las operaciones y deja la máscara independiente en la unidad 0.
const native::Look* ordenDeMascara(const native::Look* src) {
    using native::Generator;
    if (src->unit[2] >= 8 || src->unit[0] >= 8 || src->unit[1] >= 8 ||
        src->coordinate[0].projective || src->coordinate[2].projective ||
        src->coordinate[0].generator != Generator::Texture0 ||
        src->coordinate[1].generator != Generator::Texture0 ||
        src->coordinate[2].generator != Generator::Texture1) return src;

    bool mask = false;
    for (unsigned j = 0; j < src->stageCount; ++j) {
        const auto& t = src->stage[j];
        for (unsigned h : {0u, 1u}) {
            const unsigned op = t.combiner >> (16*h) & 15;
            const unsigned count = !op ? 1 : (op == 4 || op >= 8 ? 3 : 2);
            for (unsigned k = 0; k < count; ++k) {
                if (((t.source >> (16*h + 4*k)) & 15) != 5) continue;
                if (!h && ((t.operand >> (4*k)) & 14) != 2) return src;
                mask = true;
            }
        }
    }
    if (!mask) return src;
    auto* l = render::keep<native::Look>();
    if (!l) return src;
    *l = *src;
    std::swap(l->unit[0], l->unit[2]);
    std::swap(l->coordinate[0], l->coordinate[2]);
    for (unsigned i = 0; i < l->stageCount; ++i) {
        auto& w = l->stage[i].source;
        for (unsigned shift : {0u,4u,8u,16u,20u,24u}) {
            const unsigned u = (w >> shift) & 15;
            if (u == 3 || u == 5) w ^= 6u << shift;
        }
    }
    return l;
}

// Las imágenes que lee un aspecto y las matrices de sus coordenadas, del material.
void ata(Surface& s, const native::Look& l, const ResTexObj& tex, const ResTexSrt& srt) {
    for (unsigned u = 0; u < 3; ++u) {
        const unsigned mapa = l.unit[u];
        if (mapa == native::U_None || mapa == native::U_FogRamp) continue;
        const GXTexMapID id = GXTexMapID(mapa & 7);
        if (tex.IsValidTexObj(id)) {
            const GXTexObj& o = *tex.GetTexObj(id);
            if (imagen::es(o)) s.image[u] = imagen::guarda(imagen::de(o));
            else if (auto* i = render::keep<native::Image>(); i && swImagenDe(&o, i)) s.image[u] = i;
        }
        const native::LookCoordinate& c = l.coordinate[u];
        if (c.generator == native::Generator::Light || c.matrix > 7) continue;
        math::MTX34 m;
        if (!estado::matrizDe(srt, c.matrix, m)) continue;
        // Painter combina las columnas 2 y 3 una sola vez al formar (s,t,1,1).
        // Las coordenadas de posición y normal usan la matriz completa.
        if (auto* k = render::keep<Matrix>()) *k = matriz(m), s.texture[u] = k;
    }
}

constexpr std::uint32_t kPorAlfa = native::blendWord(native::Factor::SourceAlpha, native::Factor::OneMinusSourceAlpha);

// Lo que no cupo en la PICA con lo demás (modelo::Aparte): la misma forma otra vez, encima de los píxeles que haya dejado.
const Surface* segunda(const Surface& s, const Aspecto& a, const ResTexObj& tex, const ResTexSrt& srt) {
    using native::Factor;
    static constexpr std::uint32_t kMezcla[4]{0, native::blendWord(Factor::One, Factor::One), native::blendWord(Factor::Zero, Factor::Source),
                                              native::blendWord(Factor::One, Factor::One) | 2u | 2u << 8}; // Suma, multiplica, resta
    const unsigned modo = a.aparte.modo;
    const bool opaco = s.pixel.blend == native::kNoBlend || s.pixel.blend == native::kCover;
    if (!modo || modo > 3 || !(opaco || (modo == 2 && s.pixel.blend == kPorAlfa)) || !(s.pixel.depth & native::kWriteDepth) || !(s.pixel.depth & native::kWriteColor)) return nullptr;
    auto* l = render::keep<native::Look>();
    if (!l) return nullptr;
    modelo::abre(a.aparte, *l);
    Surface n = s;
    n.look = a.vale >> 1 ? trocado(*l, a.vale >> 1) : l;
    std::fill(n.image, n.image + 3, nullptr), std::fill(n.texture, n.texture + 3, nullptr);
    ata(n, *l, tex, srt);
    n.pixel.alphaTest = native::alphaWord(native::Compare::Always, 0);
    n.pixel.blend = kMezcla[modo];
    n.pixel.depth = native::depthWord(native::Compare::Equal, native::kWriteColor);
    if (a.look.flags & native::LookFogless) n.fogStart = n.fogEnd = 0; // Se la pone nieblaAparte, encima de las dos
    std::memset(n.colors.fog, modo == 2 ? 255 : 0, 4);                 // Lo que está lejos ni suma ni quita
    return render::keepSurface(n);
}

// El suelo animado del sello usa seis imágenes. La conversión de una sola
// pasada reemplazó las dos máscaras por su color medio. Conservamos la
// animación y la prueba alfa de la primera y restamos el dibujo del sello
// en los mismos píxeles en una segunda pasada de profundidad igual.
const Surface* sello(Surface& base, ResMat mat, ResShp shp, const ResTexObj& tex, const ResTexSrt& srt) {
    using namespace render::hand;
    using namespace native;
    const Look& l = *base.look;
    if (!(l.flags & LookApproximate) || l.stageCount != 6 || l.unit[0] != 0 ||
        l.unit[1] != 4 || l.unit[2] != 5 || l.coordinate[2].generator != Generator::Texture2 ||
        l.stage[1].source != 0xf00e3 || l.stage[2].source != 0xf00ef ||
        !(base.pixel.depth & kWriteDepth) || !shp.IsValid() || mat.GetNumResTexPlttInfo() != 6 ||
        render::zoned()) return nullptr;
    const char* name = mat.GetResTexPlttInfo(3).GetTexName();
    if (!name || std::strcmp(name, "F400_mahojin")) return nullptr;
    const auto ground = shp.GetResVtxTexCoord(0), seal = shp.GetResVtxTexCoord(1);
    if (!ground.IsValid() || !seal.IsValid()) return nullptr;
    const auto& a = ground.ref();
    const auto& b = seal.ref();
    if (!a.numTexCoord || a.numTexCoord != b.numTexCoord || !(a.max.x > a.min.x) || !(a.max.y > a.min.y)) return nullptr;

    static constexpr Look ring = [] {
        auto x = look({{times(Image1, Fixed), keep(Fixed), K2},
                       {timesAdd(Image2, Fixed, Before), keep(Before), K1},
                       {times(Before, Raster), keep(Before)},
                       {doubled(times(Before, Image0)), keep(Before)},
                       {times(Before, inverse(alphaOf(Raster))), keep(Before)}});
        x.flags = LookLit | LookFogInPrimary;
        x.unit[0] = 1; x.coordinate[0] = {Generator::Normal, 1, 1, 1};
        x.unit[1] = 3; x.coordinate[1] = {Generator::Texture0, 3, 0, 3};
        x.unit[2] = 2; x.coordinate[2] = {Generator::Texture2, 2, 0, 2};
        return x;
    }();
    Surface n = base;
    n.look = &ring;
    std::fill_n(n.image, 3, nullptr);
    std::fill_n(n.texture, 3, nullptr);
    ata(n, ring, tex, srt);
    if (!n.image[0] || !n.image[1] || !n.image[2]) return nullptr;

    // Las dos proyecciones planas comparten índices y centro. Restaurar
    // el juego UV1 a partir de UV0 y los límites del modelo del disco.
    auto* uv = render::keep<Matrix>();
    auto* first = render::keep<Look>();
    if (!uv || !first) return nullptr;
    const float sx = (b.max.x-b.min.x)/(a.max.x-a.min.x);
    const float sy = (b.max.y-b.min.y)/(a.max.y-a.min.y);
    const float dx = b.min.x - sx*a.min.x, dy = b.min.y - sy*a.min.y;
    static constexpr Matrix unit{{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
    *uv = n.texture[1] ? *n.texture[1] : unit;
    for (auto& row : uv->m) {
        row[3] += row[0]*dx + row[1]*dy;
        row[0] *= sx; row[1] *= sy;
    }
    n.texture[1] = uv;
    n.pixel.alphaTest = native::alphaWord(Compare::Always, 0);
    n.pixel.blend = blendWord(Factor::One, Factor::One) | 2u | (2u << 8);
    n.pixel.depth = depthWord(Compare::Equal, kWriteColor);
    // La superficie es plana y su normal es la misma en todos los vértices.
    // Aplicar el mapa de luz del suelo antes de la niebla. El TEV original
    // multiplica el color iluminado por dos tanto en la base como en el sello.
    const Image& light = *n.image[0];
    if (light.format != PixelFormat::RGBA8 || light.width != 32 || light.height != 32 ||
        light.dataSize != 32*32*4 || !light.data || !n.texture[0]) return nullptr;
    const float (*tm)[4] = n.texture[0]->m;
    const auto sample = [&](unsigned row) {
        const auto& m = gEscena.vista.m;
        const float u = tm[row][0]*m[0][1] + tm[row][1]*m[1][1] + tm[row][2]*m[2][1] + tm[row][3];
        return std::clamp(int(32.f*u), 0, 31);
    };
    const auto* texel = static_cast<const u8*>(imagen::pixeles(light)) +
                        4*texelIndex(sample(0), 31-sample(1), 32);
    *first = l;
    for (int i : {1,2}) std::fill_n(first->stage[i].constant, 3, P_Zero);
    const Surface* overlay = render::keepSurface(n);
    if (!overlay) return nullptr;
    for (int i=0; i<3; ++i) {
        first->high[i] = P_Konst + 12 + i;
        base.colors.konst[3][i] = texel[3-i];
    }
    base.look = first;
    return overlay;
}

enum : u32 { kSinSitio = 1u << 17 }; // En ctrl: aún no se sabe dónde está lo que se dibuja

// El material con sus colores, imágenes y matrices de ahora.
bool superficie(Surface& s, const Surface** encima, ResMat mat, ResShp shp, const math::MTX34* pVista, u32 ctrl, const Draw1Mat1ShpSwap* pSwap) {
    static const Draw1Mat1ShpSwap ninguno;
    const Draw1Mat1ShpSwap& w = pSwap ? *pSwap : ninguno;
    const ResTev tev = w.tev.IsValid() ? w.tev : mat.GetResTev();
    const Aspecto& a = como<Aspecto>(&tev.ref().dl);
    if (a.marca != modelo::kMarca) return false;
    const ResMatPix pix = w.pix.IsValid() ? w.pix : mat.GetResMatPix();
    const ResMatTevColor col = w.tevColor.IsValid() ? w.tevColor : mat.GetResMatTevColor();
    const ResGenMode modo = w.genMode.IsValid() ? w.genMode : mat.GetResGenMode();
    const ResMatMisc misc = w.misc.IsValid() ? w.misc : mat.GetResMatMisc();
    const ResMatChan canales = w.chan.IsValid() ? w.chan : mat.GetResMatChan();
    const ResTexSrt srt = w.texSrt.IsValid() ? w.texSrt : mat.GetResTexSrt();
    const ResTexObj tex = w.texObj.IsValid() ? w.texObj : mat.GetResTexObj();
    if (!(a.vale & 1) && !espejo(a.look, srt)) return false;

    std::memset(&s, 0, sizeof s);
    s.look = a.vale >> 1 ? trocado(a.look, a.vale >> 1) : &a.look;
    s.pixel = como<Pixel>(&pix.ref()).estado;
    static constexpr std::uint8_t kCaras[4]{0, 2, 1, 3}; // De los números de GX: ninguna, delante, detrás, las dos
    s.pixel.cull = ctrl & DRAW1MAT1SHP_CTRL_CULL_FRONT ? 2 : kCaras[modo.ref().cullMode & 3];
    if (s.pixel.cull == 3) return false;
    GXBool color;
    GXGetColorUpdate(&color); // El juego lo quita para dejar solo la profundidad
    if (!color) s.pixel.depth &= ~native::kWriteColor;
    if (s.pixel.blend == native::kNoBlend && !gAlfa) { // La alfa de la imagen dice qué brilla
        if (dSys_c::getClearColor().a) s.pixel.depth &= ~native::kWriteAlpha; // B400: todo a medias, como la imagen vacía
        else s.pixel.blend = native::kCover;
    }
    s.look = ordenDeMascara(s.look);
    ata(s, *s.look, tex, srt);

    const Colores& k = como<Colores>(&col.ref());
    std::memcpy(s.colors.color, k.color, sizeof s.colors.color);
    std::memcpy(s.colors.konst, k.konst, sizeof s.colors.konst);

    if (const FogData* f = estado::niebla(misc.GetFogIdx()); f && f->type & 7) {
        s.fogStart = f->startz, s.fogEnd = f->endz;
        std::memcpy(s.colors.fog, &f->color, 4);
    }

    AmbLightObj amb;
    math::VEC3 sitio;
    f32 radio;
    const Chan& q = canales.ref().chan[a.canal];
    const bool hay = !(ctrl & kSinSitio) && bola(shp, pVista, sitio, radio), cae = modelo::delDisco(q.paramChanCtrlC) >> 9 & 1;
    const estado::Luces& l = estado::luces(misc.GetLightSetIdx(), a.canal, amb, hay ? &sitio : nullptr, radio, cae);
    std::memcpy(s.colors.material, &q.matColor, 4);
    const u8 *p = &q.ambColor.r, *r = &amb.r;
    for (unsigned n = 0; n < 4; ++n) s.colors.ambient[n] = a.canal ? p[n] : u8((r[n] * p[n] * 2 + 255) / 510);
    for (unsigned n = 0; n < 2; ++n) {
        std::uint16_t bits = std::uint16_t(modelo::canalDe(modelo::delDisco(n ? q.paramChanCtrlA : q.paramChanCtrlC)) & 7);
        if (ctrl & DRAW1MAT1SHP_CTRL_FORCE_LIGHTOFF) bits &= std::uint16_t(~1u);
        if (bits & 1) bits |= l.bits[n];
        s.channel[n] = bits;
    }
    if ((s.channel[0] | s.channel[1]) & 1) s.light[0] = l.luz[0], s.light[1] = l.luz[1];
    if (encima) {
        *encima = segunda(s, a, tex, srt);
        if (!*encima) *encima = sello(s, mat, shp, tex, srt);
    }
    return true;
}

// Dos mapas de iluminación sobre la normal. La rampa usa una tercera
// coordenada en la misma pasada. Si la alfa del vértice no interviene en
// ninguna etapa, transportar la distancia por ella conserva los dos mapas
// y permite interpolar la niebla sin leer una tercera textura.
void nieblaDeNormales(Surface& s) {
    using namespace native;
    const Look& src = *s.look;
    if (src.unit[2] != U_FogRamp || src.coordinate[0].generator != Generator::Normal ||
        src.coordinate[1].generator != Generator::Normal || !src.stageCount ||
        src.flags & LookFogInPrimary || s.fogEnd <= s.fogStart || render::zoned() ||
        !(s.pixel.depth & kWriteDepth) || (s.pixel.blend != kCover && s.pixel.blend != kNoBlend)) return;
    const auto& last = src.stage[src.stageCount - 1];
    if ((last.source & 0xfff) != 0x5fe || (last.operand & 0xfff) != 0x200 ||
        (last.combiner & 15) != 4 || last.constant[0] != P_Fog) return;
    for (unsigned j = 0; j < src.stageCount; ++j) {
        const auto& stage = src.stage[j];
        for (unsigned h : {0u, 1u}) {
            const unsigned op = stage.combiner >> (16*h) & 15;
            const unsigned count = !op ? 1 : (op == 4 || op >= 8 ? 3 : 2);
            for (unsigned k = 0; k < count; ++k) {
                const unsigned source = stage.source >> (16*h + 4*k) & 15;
                const unsigned operand = stage.operand >> (12*h + 4*k) & (h ? 6 : 14);
                if (!source && operand == (h ? 0u : 2u)) return;
                if (source == 5 && !(j + 1 == src.stageCount && h == 0 && k == 2)) return;
            }
        }
    }
    auto* l = render::keep<Look>();
    if (!l) return;
    *l = src;
    l->unit[2] = U_None;
    l->flags |= LookFogInPrimary;
    l->stage[l->stageCount - 1].source &= ~0xf00u; // alphaOf(Raster)
    s.look = l;
}

// La alfa de un material multiplicada por la niebla, y el color de la niebla: otro aspecto con las mismas imágenes. Falso:
// no queda una unidad para la rampa, o la alfa sale de colores calculados.
bool alfaPorNiebla(native::Look& l) {
    namespace hand = render::hand;
    if (l.stageCount > 1 && l.stage[l.stageCount - 1].constant[0] == native::P_Fog && (l.stage[l.stageCount - 1].combiner >> 16 & 15) == 0) --l.stageCount; // La niebla que tenía, si es lo único que hace
    unsigned usadas = 0;
    for (unsigned i = 0; i < l.stageCount; ++i) {
        native::LookStage& e = l.stage[i];
        const unsigned lee = (e.combiner >> 16 & 15) == 0 ? 1 : (e.combiner >> 16 & 15) == 4 || (e.combiner >> 16 & 15) >= 8 ? 3 : 2;
        for (unsigned k = 0; k < lee; ++k) {
            const unsigned de = e.source >> (16 + 4 * k) & 15, parte = e.operand >> (12 + 4 * k) & 15;
            if (de >= 3 && de <= 5) usadas |= 1u << (de - 3);
            if ((de == 13 || de == 15) && parte > 1) return false;
        }
        e.source = (e.source & 0xFFFF0000u) | 0xEEE, e.operand &= ~0xFFFu, e.combiner &= 0xFFFF0000u, e.scale &= 0xFFFF0000u; // El color: la constante
    }
    l.bufferUpdate &= 0xF0;
    unsigned u = 0;
    while (u < 3 && usadas >> u & 1) ++u;
    if (u == 3 || l.stageCount >= 6) return false;
    for (unsigned v = 0; v < 3; ++v)
        if (!(usadas >> v & 1)) l.unit[v] = native::U_None, l.coordinate[v] = {};
    l.unit[u] = native::U_FogRamp, l.coordinate[u] = {native::Generator::Fog, 0xFF, 0, 0};
    l.flags &= native::LookLit | native::LookLitAlpha;
    hand::addStage(l, {hand::keep(hand::Fixed), hand::times(hand::Before, {std::uint8_t(3 + u), 0, 0}), hand::FogColor});
    return true;
}

// Un material que llena la PICA no deja sitio a la niebla, y el corte de los dos tiempos se lo quita a otros: la misma forma
// otra vez, solo con ella, encima de los píxeles que haya dejado.
const Surface* nieblaAparte(const Surface& s) {
    namespace hand = render::hand;
    static constexpr native::Look kNiebla = [] {
        native::Look l = hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Image0), hand::FogColor}});
        l.unit[0] = native::U_FogRamp, l.coordinate[0] = {native::Generator::Fog, 0xFF, 0, 0};
        return l;
    }();
    if (!(s.look->flags & native::LookFogless || render::zoneTookFog()) || s.fogEnd <= s.fogStart) return nullptr;
    const bool opaco = s.pixel.blend == native::kNoBlend || s.pixel.blend == native::kCover;
    if (opaco) {
        if (!(s.pixel.depth & native::kWriteDepth)) return nullptr;
        Surface n = hand::surface(kNiebla, hand::pixels(hand::Over, {native::Compare::Equal, false}));
        n.pixel.cull = s.pixel.cull;
        n.fogStart = s.fogStart, n.fogEnd = s.fogEnd;
        std::memcpy(n.colors.fog, s.colors.fog, 4);
        return render::keepSurface(n);
    }
    if (s.pixel.blend != kPorAlfa) return nullptr;
    auto* l = render::keep<native::Look>();
    if (!l) return nullptr;
    *l = *s.look;
    if (!alfaPorNiebla(*l)) return nullptr;
    if (render::zoned() && (l->stageCount == 6 || std::find(l->unit, l->unit + 3, native::U_None) == l->unit + 3)) return nullptr;
    Surface n = s;
    n.look = l;
    n.pixel.depth &= ~native::kWriteDepth;
    return render::keepSurface(n);
}

// Si la última etapa está libre, la niebla se puede mezclar con el color
// antes de escribir el píxel. Así no hace falta enviar otra vez la malla.
// El programa de vértices ya sabe entregar la niebla por la alfa de Raster.
// Hay materiales que usan esa alfa pero dejan libre un canal de color.
void nieblaEnUna(Surface& s) {
    using namespace render::hand;
    const native::Look& original = *s.look;
    if (!(original.flags & native::LookFogless) || (original.flags & native::LookFogInPrimary) ||
        !original.stageCount || original.stageCount >= 6 || s.fogEnd <= s.fogStart ||
        !(s.pixel.depth & native::kWriteColor) || render::zoned()) return;
    const bool opaco = s.pixel.blend == native::kNoBlend || s.pixel.blend == native::kCover;
    if (opaco ? !(s.pixel.depth & native::kWriteDepth) : s.pixel.blend != kPorAlfa) return;

    unsigned usados = 0;
    const auto entradas = [](unsigned op) { return !op ? 1u : op == 4 || op >= 8 ? 3u : 2u; };
    for (unsigned i = 0; i < original.stageCount; ++i) {
        const auto& e = original.stage[i];
        for (unsigned k = 0; k < entradas(e.combiner & 15); ++k) {
            if (((e.source >> (4 * k)) & 15) != Raster.source) continue;
            const unsigned parte = (e.operand >> (4 * k)) & 14;
            usados |= parte == 0 ? 7 : parte == 2 ? 8 : 1u << (parte / 4 - 1);
        }
        for (unsigned k = 0; k < entradas((e.combiner >> 16) & 15); ++k) {
            if (((e.source >> (16 + 4 * k)) & 15) != Raster.source) continue;
            const unsigned parte = (e.operand >> (12 + 4 * k)) & 6;
            usados |= parte == 0 ? 8 : 1u << (parte / 2 - 1);
        }
    }
    if (usados == 15) return;
    auto* l = render::keep<native::Look>();
    if (!l) return;
    *l = original;
    if (usados & 8) {
        const unsigned libre = __builtin_ctz((~usados) & 7);
        l->low[libre] = l->low[3];
        l->high[libre] = l->high[3];
        l->select[libre] = l->select[3];
        for (unsigned i = 0; i < l->stageCount; ++i) {
            auto& e = l->stage[i];
            for (unsigned k = 0; k < entradas(e.combiner & 15); ++k) {
                const unsigned bit = 4 * k;
                if (!((e.source >> bit) & 15) && ((e.operand >> bit) & 14) == 2)
                    e.operand = (e.operand & ~(14u << bit)) | (4u * (libre + 1) << bit);
            }
            for (unsigned k = 0; k < entradas((e.combiner >> 16) & 15); ++k) {
                const unsigned bit = 12 + 4 * k;
                if (!((e.source >> (bit + 4)) & 15) && !((e.operand >> bit) & 6))
                    e.operand |= 2u * (libre + 1) << bit;
            }
        }
    }
    l->select[3] = 4;
    l->flags = (l->flags & ~native::LookFogless) | native::LookFogInPrimary;
    addStage(*l, {mix(Before, Fixed, alphaOf(Raster)), keep(Before), FogColor});
    s.look = l;
}

// A constant, unlit vertex alpha can be folded into the first combiner
// when its old alpha output is dead. Test the mesh, not a material name:
// several shapes can share a material and have different vertex colours.
bool alfaBlanca(const ResShp& shp) {
    const Etiqueta& e = etiqueta(shp);
    const auto& model = modeloDe(e);
    const auto* base = reinterpret_cast<const u8*>(&model);
    const auto& f = reinterpret_cast<const native::Shape*>(base + model.shapes)[e.numero];
    if (!(f.flags & native::ShapeColor) || !f.vertexCount || f.sources) return false;
    const auto* v = base + f.vertices;
    struct Check { const u8* data; unsigned step; bool white; };
    static Check cache[64]{};
    Check& check = cache[(u32(v) >> 5) & 63];
    if (check.data != v || check.step != render::step()) {
        check = {v, render::step(), true};
        for (unsigned i = 0; i < f.vertexCount; ++i) {
            if (v[(i + 1) * f.stride - 1] != 255) { check.white = false; break; }
        }
    }
    return check.white;
}

const Surface* nieblaConAlfaFija(const Surface* s, const ResShp& shp) {
    using namespace render::hand;
    const auto& l = *s->look;
    if (!(l.flags & native::LookFogless) || (l.flags & native::LookFogInPrimary) ||
        l.stageCount != 5 || l.select[3] != 3 || (l.bufferUpdate & 0xF0) ||
        s->fogEnd <= s->fogStart || !(s->pixel.depth & native::kWriteDepth) ||
        !(s->pixel.depth & native::kWriteColor) || render::zoned()) return s;
    if (s->pixel.blend != native::kNoBlend && s->pixel.blend != native::kCover) return s;
    if (!(s->channel[1] & native::ChannelVertexMaterial) ||
        ((s->channel[1] & native::ChannelLit) && s->colors.ambient[3] != 255)) return s;
    // Mix a texture and a constant by raster alpha. Stages 1..3 pass
    // the alpha through and stage 4 replaces it with the texture's.
    if (l.stage[0].source != 0xe04e0 || l.stage[0].operand != 2 || l.stage[0].combiner != 4 ||
        l.stage[1].source != 0xf03de || l.stage[1].operand ||
        l.stage[2].source != 0xf005f || l.stage[2].operand ||
        l.stage[3].source != 0xf0fde || l.stage[3].operand != 2 ||
        l.stage[4].source != 0x500ef || l.stage[4].operand != 0x20 ||
        (l.stage[4].combiner >> 16) || !alfaBlanca(shp)) return s;
    auto* view = render::keep<native::Look>();
    if (!view) return s;
    *view = l;
    view->stage[0].source |= Fixed.source;
    view->stage[0].constant[3] = l.high[3];
    view->select[3] = 4;
    view->flags = (l.flags & ~native::LookFogless) | native::LookFogInPrimary;
    addStage(*view, {mix(Before, Fixed, alphaOf(Raster)), keep(Before), FogColor});
    Surface n = *s;
    n.look = view;
    if (auto* kept = render::keepSurface(n)) return kept;
    return s;
}

// El último material puesto: vale para las formas que vengan después sin ninguno, como los registros de la Wii.
unsigned gUltimaEn = ~0u;
// El de una forma que no se ve no se prepara, y se prepara si resulta que lo usa otra que sí.
const Surface *gUltima, *gEncima; // La segunda, lo que va encima de ella (segunda())
struct { bool falta, conCambio; ResMat mat; u32 ctrl; Draw1Mat1ShpSwap cambio; } gPuesto;

const Surface* prepara(ResMat mat, ResShp shp, const math::MTX34* pVista, u32 ctrl, const Draw1Mat1ShpSwap* pSwap) {
    Surface s;
    gPuesto.falta = false, gEncima = nullptr;
    if (!superficie(s, &gEncima, mat, shp, pVista, ctrl, pSwap)) return gUltima = nullptr;
    if (!gEncima) { nieblaEnUna(s); nieblaDeNormales(s); }
    return gUltima = render::keepSurface(s);
}

} // namespace

void camara(const Camera& c) {
    ojoDe(gEscena, gCamara = c);
    for (unsigned i = 0; i < 4; ++i) {
        const float(&p)[4][4] = gEscena.proy;
        for (unsigned k = 0; k < 4; ++k) gLados[i][k] = i & 1 ? p[3][k] - p[i >> 1][k] : p[3][k] + p[i >> 1][k];
        const float n = std::sqrt(gLados[i][0] * gLados[i][0] + gLados[i][1] * gLados[i][1] + gLados[i][2] * gLados[i][2]);
        for (float& x : gLados[i]) x = n > 0 ? x / n : 0;
    }
    gHay = true, gOjos = ~0u, gConAcerca = gAcerca;
}

bool mira() {
    swNativo();
    if (!gHay) return false;
    if (gConAcerca != gAcerca) camara(gCamara);
    if (gOjos == render::eyes()) return gVe;
    gVe = port::mira(gEscena);
    gOjos = render::eyes();
    return gVe;
}

bool es(const ResShp& shp) { return shp.IsValid() && etiqueta(shp).marca == modelo::kMarca; }

void forma(const Surface* s, ResShp shp, const math::MTX34* pVista) {
    if (!s || !es(shp)) return;
    const render::Pose* p = pose(shp, pVista);
    if (!p) return;
    const Etiqueta& e = etiqueta(shp);
    render::mesh(s, p, modeloDe(e), e.numero);
}

void carga(ResMat mat, ResShp shp, const Tinte& t) {
    Surface s;
    gUltimaEn = render::step();
    gUltima = gEncima = nullptr, gPuesto.falta = false;
    if (!superficie(s, nullptr, mat, shp, nullptr, kSinSitio, nullptr)) return;
    const auto pon = [](std::int16_t (&a)[4], const GXColor& c) { a[0] = c.r, a[1] = c.g, a[2] = c.b, a[3] = c.a; };
    if (t.color) pon(s.colors.color[0], *t.color);
    if (t.konst) std::memcpy(s.colors.konst[0], t.konst, 4);
    if (t.luces >= 0) { // El color, el del registro del material, con esas luces; la alfa, sin ellas
        AmbLightObj amb;
        const estado::Luces* l = &estado::luces(t.luces, 0, amb, t.sitio, 0);
        // Sin ninguna luz cerca saldrían negras, y en la Wii no: la del escenario, como lo que tienen al lado
        if (!l->bits[0] && !(amb.r | amb.g | amb.b)) l = &estado::luces(1, 0, amb, t.sitio, 0);
        std::memcpy(s.colors.ambient, &amb, 4);
        s.channel[0] = std::uint16_t(native::ChannelLit | l->bits[0]), s.channel[1] = 0;
        s.light[0] = l->luz[0], s.light[1] = l->luz[1];
    }
    gUltima = render::keepSurface(s);
}

void otra(ResShp shp, const math::MTX34* pVista, const GXColorS10& c1) {
    static_assert(sizeof c1 == sizeof gUltima->colors.color[1]);
    if (gUltimaEn != render::step() || !mira()) return;
    if (gPuesto.falta) prepara(gPuesto.mat, shp, pVista, gPuesto.ctrl, gPuesto.conCambio ? &gPuesto.cambio : nullptr);
    if (!gUltima) return;
    if (std::memcmp(gUltima->colors.color[1], &c1, sizeof c1)) {
        Surface s = *gUltima;
        std::memcpy(s.colors.color[1], &c1, sizeof c1);
        if (!(gUltima = render::keepSurface(s))) return;
    }
    forma(gUltima, shp, pVista);
}

bool material(ResMat mat, ResShp shp, const math::MTX34* pVista, u32 ctrl, Draw1Mat1ShpSwap* pSwap) {
    if (!es(shp)) return false;
    if (!shp.IsVisible()) return true;
    if (!mat.IsValid() && gUltimaEn == render::step()) {
        if (gPuesto.falta) prepara(gPuesto.mat, shp, pVista, gPuesto.ctrl, gPuesto.conCambio ? &gPuesto.cambio : nullptr);
        if (gUltima && mira()) forma(gUltima, shp, pVista), forma(gEncima, shp, pVista);
        return true;
    }
    if (!mat.IsValid() || ctrl & DRAW1MAT1SHP_CTRL_IGNORE_MAT) { // Con lo que haya en los registros de GX
        if (const render::Pose* p = (swNativo(), pose(shp, pVista))) swForma(&modeloDe(etiqueta(shp)), etiqueta(shp).numero, p);
        return true;
    }
    if (!mira()) return true;
    const bool otroMaterial = !(ctrl & kOtraVez);
    if (otroMaterial) gUltimaEn = render::step();
    if (fuera(shp, pVista, pSwap)) {
        if (!otroMaterial) return true;
        gUltima = gEncima = nullptr, gPuesto.falta = true, gPuesto.mat = mat, gPuesto.ctrl = ctrl, gPuesto.conCambio = pSwap != nullptr;
        if (pSwap) gPuesto.cambio = *pSwap;
        return true;
    }
    if (otroMaterial || gPuesto.falta) prepara(mat, shp, pVista, ctrl, pSwap);
    if (!gUltima) return true;
    const auto dibuja = [&](const Surface* s) {
        if (!s) return;
        if (pSwap)
            if (const render::Pose* p = pose(shp, pVista); !p || doblada(s, p, shp, *pSwap)) return;
        forma(s, shp, pVista);
    };
    const Surface* principal = gEncima ? gUltima : nieblaConAlfaFija(gUltima, shp);
    dibuja(principal);
    const Surface* niebla = nieblaAparte(*principal); // Ahora: pregunta por lo último que se ha dibujado
    dibuja(gEncima);
    dibuja(niebla);
    return true;
}

} // namespace port::dibujo

namespace port::modelo {

void silueta(nw4r::g3d::ScnMdlSimple& m, const render::Surface* con) {
    using namespace nw4r::g3d;
    const ResMdl mdl = m.GetResMdl();
    const u8* lista = m.GetByteCodeDrawOpa();
    if (!con || !lista || !mdl.IsValid()) return;
    ScnMdl* completo = G3dObj::DynamicCast<ScnMdl>(&m);
    const u8* seVe = completo ? completo->GetDrawResMdlReplacement().visArray : nullptr;
    const render::Pose* donde = nullptr;
    for (; *lista != ResByteCodeData::END; lista += sizeof(ResByteCodeData::DrawParams)) {
        const auto& d = *reinterpret_cast<const ResByteCodeData::DrawParams*>(lista);
        const ResNode nodo = mdl.GetResNode(d.nodeIdHi << 8 | d.nodeIdLo);
        const ResShp shp = mdl.GetResShp(d.shpIdHi << 8 | d.shpIdLo);
        if (!shp.IsVisible() || !dibujo::es(shp) || !(seVe ? seVe[nodo.GetID()] != 0 : nodo.IsVisible())) continue;
        if (!donde) {
            const u32 cuantas = mdl.GetResMdlInfo().GetNumViewMtx();
            auto* p = render::keep<render::Pose>();
            auto* w = render::keep<render::Matrix>(cuantas);
            if (!p || !w) return;
            std::memcpy(static_cast<void*>(w), m.GetWldMtxArray(), cuantas * sizeof *w);
            *p = {w, nullptr, nullptr, std::uint16_t(cuantas), false, true, 0, 0};
            donde = p;
        }
        const auto& e = dibujo::etiqueta(shp);
        render::mesh(con, donde, dibujo::modeloDe(e), e.numero);
    }
}

void caja(const nw4r::g3d::ResShp& shp, const nw4r::math::MTX34* matrices, nw4r::math::VEC3& min, nw4r::math::VEC3& max) {
    const auto& e = dibujo::etiqueta(shp);
    const native::Model& m = dibujo::modeloDe(e);
    const u8* base = reinterpret_cast<const u8*>(&m);
    const auto& s = reinterpret_cast<const native::Shape*>(base + m.shapes)[e.numero];
    const auto* tabla = reinterpret_cast<const u16*>(base + m.matrixTable);
    const auto* indices = reinterpret_cast<const u16*>(base + s.indices);
    const auto* grupo = reinterpret_cast<const native::Group*>(base + m.groups) + s.firstGroup;
    const bool piel = s.flags & native::ShapeSkin;
    bool hay = false;
    auto uno = [&](const u8* v, const u16* de) {
        const auto* p = reinterpret_cast<const float*>(v);
        nw4r::math::VEC3 q(p[0] + s.origin[0], p[1] + s.origin[1], p[2] + s.origin[2]);
        nw4r::math::VEC3Transform(&q, &matrices[de[piel ? reinterpret_cast<const s16*>(v)[9] / 3 : 0]], &q);
        if (!hay) min = max = q, hay = true;
        nw4r::math::VEC3Minimize(&min, &min, &q);
        nw4r::math::VEC3Maximize(&max, &max, &q);
    };
    for (unsigned g = 0; g < s.groupCount; ++g) {
        const u16* de = tabla + grupo[g].firstMatrix;
        if (!piel && s.groupCount == 1) for (unsigned i = 0; i < s.vertexCount; ++i) uno(base + s.vertices + i * s.stride, de);
        else for (unsigned i = 0; i < grupo[g].indexCount; ++i) uno(base + s.vertices + indices[grupo[g].firstIndex + i] * s.stride, de);
    }
}

} // namespace port::modelo
