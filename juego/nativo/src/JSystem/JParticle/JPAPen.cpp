//
// Escrito para este port: véase JPAPen.h
//

#include "JSystem/JParticle/JPAPen.h"

#include "JSystem/JParticle/JPABaseShape.h"
#include "port/ojo.hpp"
#include "port/texels.hpp"
#include "render/hand.hpp"

#include <cmath>
#include <cstring>

namespace {

using namespace render::hand;

// ---- Los aspectos ----

enum {
    // Los dos bloques de tres bits: cómo se hacen el color y el alfa (JPABaseShape::st_ca, st_aa)
    Way_Image = 0,                 // imagen
    Way_ImagePrm = 1,              // imagen x prm
    Way_PrmToWhite = 2,            // de prm a blanco según la imagen
    Way_EnvToPrm = 3,              // de env a prm según la imagen
    Way_ImageOnEnv = 4,            // imagen x prm + env
    Way_Prm = 5,
    Alpha_ImagePrm = 0,
    Alpha_Prm = 1,
    Alpha_LessPrm = 2,             // imagen - prm
    Alpha_LessPrmTwice = 3,
    Alpha_ImagePrmTwice = 4,
    // y lo demás
    Look_Alpha = 8,
    Look_Second = 1 << 6,
    Look_Behind = 1 << 7,          // La imagen es una copia de la pantalla, vista a través de la partícula
    Look_Fog = 1 << 8,
    Look_Grey0 = 1 << 9,           // El alfa de una imagen gris es su propio gris
    Look_Grey1 = 1 << 10,
    Look_Keys = 1 << 11
};
constexpr u32 kMostLooks = 128;    // El juego usa menos de cien combinaciones
native::Look sLooks[kMostLooks];
u8 sLookOf[Look_Keys];             // Su número más uno
u32 sLookCount;

// prm es el color de los vértices; env, la constante C1.
void makeLook(native::Look& l, u32 key) {
    const Arg grey0 = key & Look_Grey0 ? redOf(Image0) : Image0, grey1 = key & Look_Grey1 ? redOf(Image1) : Image1;
    Half alpha = times(grey0, Raster);
    switch (key / Look_Alpha & 7) {
    case Alpha_Prm: alpha = keep(Raster); break;
    case Alpha_LessPrm: alpha = subtract(grey0, Raster); break;
    case Alpha_LessPrmTwice: alpha = doubled(subtract(grey0, Raster)); break;
    case Alpha_ImagePrmTwice: alpha = doubled(times(grey0, Raster)); break;
    }
    l = look({});
    switch (key & 7) {
    case Way_Image: addStage(l, {keep(Image0), alpha}); break;
    case Way_ImagePrm: addStage(l, {times(Image0, Raster), alpha}); break;
    case Way_PrmToWhite: addStage(l, {mix(Raster, Fixed, Image0), alpha, Full}); break;
    case Way_EnvToPrm: addStage(l, {mix(Fixed, Raster, Image0), alpha, C1}); break;
    case Way_ImageOnEnv: addStage(l, {timesAdd(Image0, Raster, Fixed), alpha, C1}); break;
    default: addStage(l, {keep(Raster), alpha}); break;
    }
    if (key & Look_Behind) l = from(l, 0, native::Generator::Screen, true);
    if (key & Look_Second) {
        addStage(l, {times(Before, Image1), times(Before, grey1)});
        l = from(l, 1, native::Generator::Texture1);
    }
    if (key & Look_Fog) l = fogged(l);
}
const native::Look* lookFor(u32 key) {
    u8& number = sLookOf[key];
    if (number == 0) {
        if (sLookCount == kMostLooks) {      // Uno para este paso nada más
            native::Look* l = render::keep<native::Look>();
            if (l != NULL) makeLook(*l, key);
            return l;
        }
        makeLook(sLooks[sLookCount], key);
        number = u8(++sLookCount);
    }
    return &sLooks[number - 1];
}

// ---- Lo que hay puesto ----

port::Ojo sEye;
bool sOpen, sSeen;                 // El ojo está puesto; se ve algo con él
bool sFog;
JPAPen::Fog sFogNow;

GXColor sPrm = {0xFF, 0xFF, 0xFF, 0xFF}, sEnv = {0xFF, 0xFF, 0xFF, 0xFF};
const native::Image* sImage[4];
u32 sMain;                         // Cuál de ellas es la primera: 0, o 1 en los hijos
native::PixelState sPixel;
u8 sWay, sAlphaWay;
bool sSecond;
bool sEmptyIsNothing;              // Con alfa 0 no hay nada que ver
bool sNothing;
f32 sHalfWidth;                    // De las líneas, en píxeles del juego

f32 sCorner[8][3], sCoord[4][2];
u32 sShapes;
const f32 (*sProjected)[4];
bool sScrolls;
f32 sScroll[2][3];

const render::Surface* sKept;      // Todo esto para el motor
unsigned sStep;                    // El paso al que pertenece
bool sBehind;                      // Con la pantalla en la imagen

inline void changed() { sKept = NULL; }

inline bool greyAlpha(const native::Image* i) {
    return i->alpha != 0 && (i->format == native::PixelFormat::L8 || i->format == native::PixelFormat::L4);
}

const render::Surface* surface() {
    if (sKept != NULL && sStep == render::step()) return sKept;
    u32 key = sWay | sAlphaWay * Look_Alpha;
    const native::Image* image = sImage[sMain];
    const native::Image* second = sSecond ? sImage[3] : NULL;
    if (greyAlpha(image)) key |= Look_Grey0;
    if (sBehind) key |= Look_Behind;
    if (second != NULL) key |= greyAlpha(second) ? Look_Second | Look_Grey1 : Look_Second;
    if (sFog) key |= Look_Fog;
    const native::Look* l = lookFor(key);
    if (l == NULL) return NULL;
    render::Surface s = render::hand::surface(*l, sPixel);
    if (l->unit[0] == native::U_Material) s.image[0] = image;
    if (second != NULL) s.image[1] = second;
    if (sWay == Way_EnvToPrm || sWay == Way_ImageOnEnv) {
        s.colors.color[1][0] = sEnv.r;
        s.colors.color[1][1] = sEnv.g;
        s.colors.color[1][2] = sEnv.b;
        s.colors.color[1][3] = sEnv.a;
    }
    if (sFog) {
        s.fogStart = sFogNow.start, s.fogEnd = sFogNow.end;
        for (u32 i = 0; i < 3; i++) s.colors.fog[i] = sFogNow.color[i];
        s.colors.fog[3] = 0xFF;
    }
    sKept = render::keepSurface(s);
    sStep = render::step();
    return sKept;
}

// ---- La imagen que dobla a otra ----

const u32 kMostCells = 8;
bool sBends;
f32 sBend[2][3];                   // Con su exponente
f32 sBendScroll[2][3];
const texels::Small* sBending;      // La imagen que dobla, ya leída

// En cuántos trozos: los que piden la imagen que dobla y el tamaño en la pantalla, uno por cada 12 píxeles.
u32 cells(const f32* a, const f32* b, f32 fineness, f32 pixels) {
    const f32 s = std::fabs(a[0] - b[0]), t = std::fabs(a[1] - b[1]);
    const f32 asked = (s > t ? s : t) * fineness, seen = pixels * (1.0f / 12.0f);
    const f32 count = asked < seen ? asked : seen;
    return count >= f32(kMostCells) ? kMostCells : u32(count) + 1;
}

inline void moved(const f32 (&m)[2][3], f32 s, f32 t, f32& outS, f32& outT) {
    outS = m[0][0] * s + m[0][1] * t + m[0][2];
    outT = m[1][0] * s + m[1][1] * t + m[1][2];
}

// Lo que mide en la pantalla un lado de un cuadro, más o menos.
f32 pixelsBetween(const JPAPen::Place& a, const JPAPen::Place& b) {
    const f32 (*m)[4] = sEye.proy;
    const f32 w = m[3][2] * (a.z + b.z) * 0.5f + m[3][3];
    if (w <= 0.0f) return 400.0f;
    const f32 x = std::fabs((b.x - a.x) * m[0][0]) * 200.0f, y = std::fabs((b.y - a.y) * m[1][1]) * 120.0f;
    return (x > y ? x : y) / w;
}

// ---- Los vértices ----

struct Vertex2 {                   // Con otras coordenadas para la segunda imagen
    f32 x, y, z, s, t, s1, t1;
    u8 color[4];
    static constexpr std::uint16_t kFlags = native::ShapeTexture0 | native::ShapeTexture0Float | native::ShapeTexture1 | native::ShapeTexture1Float | native::ShapeColor;
};
inline void second(render::Vertex&, f32, f32) {}
inline void second(Vertex2& v, f32 s, f32 t) { v.s1 = s, v.t1 = t; }
template <class V> inline void put(V& v, const JPAPen::Place& place, f32 s, f32 t, f32 s1, f32 t1) {
    v.x = place.x, v.y = place.y, v.z = place.z;
    v.s = s, v.t = t;
    second(v, s1, t1);
    v.color[0] = sPrm.r, v.color[1] = sPrm.g, v.color[2] = sPrm.b, v.color[3] = sPrm.a;
}

struct Quad {
    JPAPen::Place place[4];        // Una esquina tras otra
    f32 coord[4][2];               // Las suyas, y las que lleva la imagen principal
    f32 image[4][2];
};

template <class V> void putQuad(const Quad& q) {
    V* v = render::quads<V>(surface(), render::eye(), 1);
    for (u32 i = 0; i < 4; i++) put(v[i], q.place[i], q.image[i][0], q.image[i][1], q.coord[i][0], q.coord[i][1]);
}

struct Point {
    f32 x, y, z, s, t, s1, t1;
};
inline Point between(const Point& a, const Point& b, f32 by) {
    return {a.x + (b.x - a.x) * by, a.y + (b.y - a.y) * by, a.z + (b.z - a.z) * by, a.s + (b.s - a.s) * by,
            a.t + (b.t - a.t) * by, a.s1 + (b.s1 - a.s1) * by, a.t1 + (b.t1 - a.t1) * by};
}
inline Point cornerOf(const Quad& q, u32 i) {
    return {q.place[i].x, q.place[i].y, q.place[i].z, q.image[i][0], q.image[i][1], q.coord[i][0], q.coord[i][1]};
}
template <class V> inline void put(V& v, const Point& p) { put(v, JPAPen::Place(p.x, p.y, p.z), p.s, p.t, p.s1, p.t1); }

// La Wii doblaba la imagen píxel a píxel; aquí se dobla en las esquinas de cuadros pequeños.
template <class V> void putBent(const Quad& q) {
    f32 at[4][2];                  // Las coordenadas de la imagen que dobla
    for (u32 i = 0; i < 4; i++) moved(sBendScroll, q.coord[i][0], q.coord[i][1], at[i][0], at[i][1]);
    const f32 fineness = 8.0f;
    const u32 columns = cells(at[0], at[1], fineness, pixelsBetween(q.place[0], q.place[1]));
    const u32 rows = cells(at[0], at[3], fineness, pixelsBetween(q.place[0], q.place[3]));
    const f32 partS = 1.0f / sImage[sMain]->width, partT = 1.0f / sImage[sMain]->height;
    const f32 sA = sBend[0][0] * partS, sG = (sBend[0][1] + sBend[0][2]) * partS;
    const f32 tA = sBend[1][0] * partT, tG = (sBend[1][1] + sBend[1][2]) * partT;

    const Point corner[4] = {cornerOf(q, 0), cornerOf(q, 1), cornerOf(q, 2), cornerOf(q, 3)};
    const f32 byColumn = 1.0f / columns, byRow = 1.0f / rows;
    Point lines[2][kMostCells + 1];
    for (u32 r = 0; r <= rows; r++) {
        const f32 v = f32(r) * byRow;
        const Point left = between(corner[0], corner[3], v), right = between(corner[1], corner[2], v);
        // Las coordenadas de la que dobla siempre van en paralelo.
        f32 s = at[0][0] + (at[3][0] - at[0][0]) * v, t = at[0][1] + (at[3][1] - at[0][1]) * v;
        const f32 stepS = (at[1][0] - at[0][0]) * byColumn, stepT = (at[1][1] - at[0][1]) * byColumn;
        Point* line = lines[r & 1];
        for (u32 c = 0; c <= columns; c++, s += stepS, t += stepT) {
            line[c] = between(left, right, f32(c) * byColumn);
            f32 alpha, grey;
            texels::read(*sBending, s, t, alpha, grey);
            line[c].s += sA * alpha + sG * grey;
            line[c].t += tA * alpha + tG * grey;
        }
        if (r == 0) continue;
        const Point* above = lines[(r - 1) & 1];
        V* out = render::quads<V>(surface(), render::eye(), columns);
        for (u32 c = 0; c < columns; c++, out += 4) {
            put(out[0], above[c]);
            put(out[1], above[c + 1]);
            put(out[2], line[c + 1]);
            put(out[3], line[c]);
        }
    }
}

// ---- Dibujar ----

// Falso: no hay nada que dibujar. Si no, el ojo está puesto.
bool ready() {
    if (sNothing || (sPrm.a == 0 && sEmptyIsNothing && sAlphaWay != Alpha_LessPrm && sAlphaWay != Alpha_LessPrmTwice)) return false;
    const native::Image* image = sImage[sMain];
    if (image == NULL || (sSecond && sImage[3] == NULL)) return false;
    if (!sOpen) {
        sOpen = true;
        sSeen = port::mira(sEye);
    }
    if (!sSeen) return false;
    const bool behind = sProjected != NULL && (image->flags & native::ImageFrame) != 0;
    if (behind != sBehind) {
        sBehind = behind;
        changed();
    }
    return true;
}

// Por qué lados queda fuera un punto; un cuadro con sus cuatro puntos fuera por el mismo lado no se ve.
inline u32 outside(const JPAPen::Place& p) {
    const f32 (*m)[4] = sEye.proy;
    const f32 x = m[0][0] * p.x + m[0][2] * p.z + m[0][3], y = m[1][1] * p.y + m[1][2] * p.z + m[1][3];
    const f32 w = m[3][2] * p.z + m[3][3];
    return (x < -w) | (x > w) << 1 | (y < -w) << 2 | (y > w) << 3 | (w <= 0.0f) << 4;
}

void drawQuad(Quad& q) {
    if (outside(q.place[0]) & outside(q.place[1]) & outside(q.place[2]) & outside(q.place[3])) return;
    if (sProjected != NULL) {
        for (u32 i = 0; i < 4; i++) {
            const JPAPen::Place& p = q.place[i];
            f32 at[3];
            for (u32 r = 0; r < 3; r++) at[r] = sProjected[r][0] * p.x + sProjected[r][1] * p.y + sProjected[r][2] * p.z + sProjected[r][3];
            const f32 by = at[2] > 1.0f ? 1.0f / at[2] : 1.0f; // Más cerca no se ve
            const f32 s = at[0] * by, t = at[1] * by;
            f32 &outS = q.image[i][0], &outT = q.image[i][1];
            if (sScrolls) moved(sScroll, s, t, outS, outT);
            else outS = s, outT = t;
            if (sBehind) outS -= s, outT -= t; // El motor ya sabe dónde está cada píxel: solo cuánto se aparta
        }
    } else if (sScrolls) {
        for (u32 i = 0; i < 4; i++) moved(sScroll, q.coord[i][0], q.coord[i][1], q.image[i][0], q.image[i][1]);
        // Vueltas enteras fuera: la GPU cuenta con pocas cifras.
        const native::Image* image = sImage[sMain];
        if (image->wrapS != 0) {
            const f32 whole = 2.0f * std::floor(q.image[0][0] * 0.5f);
            if (whole != 0.0f) for (u32 i = 0; i < 4; i++) q.image[i][0] -= whole;
        }
        if (image->wrapT != 0) {
            const f32 whole = 2.0f * std::floor(q.image[0][1] * 0.5f);
            if (whole != 0.0f) for (u32 i = 0; i < 4; i++) q.image[i][1] -= whole;
        }
    } else std::memcpy(q.image, q.coord, sizeof(q.image));

    sBending = sBends && sImage[2] != NULL ? texels::small(*sImage[2]) : NULL;
    if (sBending != NULL) {
        if (sSecond) putBent<Vertex2>(q);
        else putBent<render::Vertex>(q);
    } else if (sSecond) putQuad<Vertex2>(q);
    else putQuad<render::Vertex>(q);
}

} // namespace

// ---- Quien manda dibujar un grupo ----

void JPAPen::setEye(const port::Ojo& eye) {
    sEye = eye;
    sOpen = false;
    changed();
}

void JPAPen::setFog(const Fog* fog) {
    sFog = fog != NULL;
    if (sFog) sFogNow = *fog;
    changed();
}

void JPAPen::lost() { sOpen = false; }

// ---- Un emisor y sus listas ----

void JPAPen::begin(const JPABaseShape* shape) {
    sPixel = shape->getPixelState();
    sNothing = !(sPixel.depth & (native::kWriteColor | native::kWriteDepth));
    if (sEye.plano) sPixel.depth &= native::kWriteColor | native::kWriteAlpha; // En los menús no hay profundidad
    sWay = shape->getColorWay();
    if (sWay > Way_Prm) sWay = Way_Image;
    sAlphaWay = shape->getAlphaWay();
    if (sAlphaWay > Alpha_ImagePrmTwice) sAlphaWay = Alpha_ImagePrm;
    sEmptyIsNothing = !(sPixel.depth & native::kWriteDepth) &&
        (sPixel.blend == native::blendWord(native::Factor::SourceAlpha, native::Factor::One) ||
         sPixel.blend == native::blendWord(native::Factor::SourceAlpha, native::Factor::OneMinusSourceAlpha));
    changed();
}

void JPAPen::beginList(bool child) {
    sMain = child ? 1 : 0;
    sProjected = NULL;
    sScrolls = false;
    sBends = false;
    sSecond = false;
    changed();
}

void JPAPen::setCorners(const u8* corners, const u8* across, const u8* coords) {
    sShapes = across != NULL ? 2 : 1;
    for (u32 i = 0; i < 4 * sShapes; i++) {
        const s8* from = reinterpret_cast<const s8*>((i < 4 ? corners : across) + 3 * (i & 3));
        for (u32 k = 0; k < 3; k++) sCorner[i][k] = from[k];
    }
    for (u32 i = 0; i < 4; i++) sCoord[i][0] = s8(coords[2 * i]), sCoord[i][1] = s8(coords[2 * i + 1]);
}

void JPAPen::setProjected(const f32 (*prj)[4]) { sProjected = prj; }

void JPAPen::setScroll(const Mtx23_ matrix) {
    sScrolls = matrix != NULL;
    if (sScrolls) std::memcpy(sScroll, matrix, sizeof(sScroll));
}

void JPAPen::setBend(const f32* matrix, s8 exponent) {
    sBends = matrix != NULL;
    if (!sBends) return;
    const f32 scale = std::ldexp(1.0f, exponent);
    for (u32 r = 0; r < 2; r++)
        for (u32 c = 0; c < 3; c++) sBend[r][c] = matrix[3 * r + c] * scale;
    setBendScroll(NULL);
}

void JPAPen::setBendScroll(const Mtx23_ matrix) {
    static const Mtx23_ kUnit = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
    std::memcpy(sBendScroll, matrix != NULL ? matrix : kUnit, sizeof(sBendScroll));
}

void JPAPen::setSecond(bool on) {
    if (sSecond != on) changed();
    sSecond = on;
}

void JPAPen::setWidth(f32 sixths) {
    sHalfWidth = sixths / 12.0f;
    if (sHalfWidth < 0.5f) sHalfWidth = 0.5f;
}

// ---- Para todos ----

void JPAPen::setPrm(const GXColor& color) { sPrm = color; }

void JPAPen::setEnv(const GXColor& color) {
    if (sEnv.r == color.r && sEnv.g == color.g && sEnv.b == color.b && sEnv.a == color.a) return;
    sEnv = color;
    if (sWay == Way_EnvToPrm || sWay == Way_ImageOnEnv) changed();
}

void JPAPen::setImage(GXTexMapID unit, const native::Image* image) {
    if (u32(unit) > 3 || sImage[unit] == image) return;
    sImage[unit] = image;
    changed();
}

// ---- Dibujar ----

void JPAPen::drawShape(const Mtx m) {
    if (!ready()) return;
    Quad q;
    for (u32 n = 0; n < sShapes; n++) {
        for (u32 i = 0; i < 4; i++) {
            const f32* c = sCorner[4 * n + i];
            q.place[i].x = m[0][0] * c[0] + m[0][1] * c[1] + m[0][2] * c[2] + m[0][3];
            q.place[i].y = m[1][0] * c[0] + m[1][1] * c[1] + m[1][2] * c[2] + m[1][3];
            q.place[i].z = m[2][0] * c[0] + m[2][1] * c[1] + m[2][2] * c[2] + m[2][3];
        }
        std::memcpy(q.coord, sCoord, sizeof(q.coord));
        drawQuad(q);
    }
}

// Lo que mide un píxel del juego a esta distancia, a lo ancho y a lo alto.
static void pixelAt(const JPAPen::Place& p, f32& x, f32& y) {
    const f32 w = sEye.proy[3][2] * p.z + sEye.proy[3][3];
    x = w * 2.0f / (608.0f * sEye.proy[0][0]);
    y = w * 2.0f / (456.0f * sEye.proy[1][1]);
}

void JPAPen::drawLine(const Place& from, const Place& to) {
    if (!ready()) return;
    // Un cuadro fino de cara al ojo, ancho igual en la pantalla a los dos lados.
    f32 x[2], y[2];
    pixelAt(from, x[0], y[0]);
    pixelAt(to, x[1], y[1]);
    if (x[0] <= 0.0f && x[1] <= 0.0f) return;
    for (u32 i = 0; i < 2; i++) if (x[i] <= 0.0f) x[i] = y[i] = 0.0f;
    f32 dx = to.x / (x[1] > 0.0f ? x[1] : x[0]) - from.x / (x[0] > 0.0f ? x[0] : x[1]);
    f32 dy = to.y / (y[1] > 0.0f ? y[1] : y[0]) - from.y / (y[0] > 0.0f ? y[0] : y[1]);
    const f32 length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.0f) dx = 0.0f, dy = 1.0f;
    else dx /= length, dy /= length;
    Quad q;
    const Place* end[2] = {&from, &to};
    for (u32 i = 0; i < 4; i++) {
        const u32 e = i == 1 || i == 2;
        const f32 side = i < 2 ? -sHalfWidth : sHalfWidth;
        q.place[i].x = end[e]->x - dy * side * x[e];
        q.place[i].y = end[e]->y + dx * side * y[e];
        q.place[i].z = end[e]->z;
        q.coord[i][0] = i < 2 ? 0.0f : 1.0f;
        q.coord[i][1] = f32(e);
    }
    drawQuad(q);
}

void JPAPen::drawPoint(const Place& at) {
    if (!ready()) return;
    f32 x, y;
    pixelAt(at, x, y);
    if (x <= 0.0f) return;
    x *= sHalfWidth, y *= sHalfWidth;
    Quad q;
    for (u32 i = 0; i < 4; i++) {
        const bool right = i == 1 || i == 2, low = i >= 2;
        q.place[i].x = at.x + (right ? x : -x), q.place[i].y = at.y + (low ? -y : y), q.place[i].z = at.z;
        q.coord[i][0] = right ? 1.0f : 0.0f, q.coord[i][1] = low ? 1.0f : 0.0f;
    }
    drawQuad(q);
}

void JPAPen::Band::add(const Place& left, const Place& right, f32 t) {
    if (mCount++ != 0 && ready()) {
        Quad q;
        q.place[0] = mLeft, q.place[1] = mRight, q.place[2] = right, q.place[3] = left;
        q.coord[0][0] = q.coord[3][0] = 0.0f;
        q.coord[1][0] = q.coord[2][0] = 1.0f;
        q.coord[0][1] = q.coord[1][1] = mT;
        q.coord[2][1] = q.coord[3][1] = t;
        drawQuad(q);
    }
    mLeft = left, mRight = right, mT = t;
}
