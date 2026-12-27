#include "nw4r/ut.h"
// PORT: letters go to render:: as quads of a sheet that the converter made for the size they have on the screen.

#include "port/lapiz.hpp"
#include "port/pantalla.hpp"
#include "render/hand.hpp"

#include <algorithm>
#include <cmath>

namespace nw4r {
namespace ut {
namespace {

using namespace render::hand;

// The sheets of the letters hold how much of a texel is inside (L) and how much is covered at all (A), so the colours of
// outline and inside add up already times what they cover: they are blended by One, and so is the text's colour here.
constexpr native::Look kOutline = look({{subtract(alphaOf(Image0), redOf(Image0)), keep(Image0)},
                                        {times(Before, Fixed), keep(Before), C0},
                                        {timesAdd(redOf(Image0), Fixed, Before), keep(Before), C1},
                                        {times(Before, Raster), times(Before, Raster)}});
// Without an outline a line thinner than a pixel would look pale: it is drawn a little stronger (kStronger), up to full.
constexpr native::Look kInside = look({{doubled(times(redOf(Image0), Fixed)), doubled(times(redOf(Image0), Fixed)), all(native::P_Color + 3)},
                                       {times(Before, Fixed), keep(Before), C1},
                                       {times(Before, Raster), times(Before, Raster)}});
constexpr float kStronger = 1.25f;
// The icons are images of their own.
constexpr native::Look kImage = look({{times(Image0, Raster), times(Image0, Raster)}});
constexpr native::Look kMapped = look({{keep(Fixed), keep(Image0), C0}, {mix(Before, Fixed, Image0), keep(Before), C1}, {times(Before, Raster), times(Before, Raster)}});
constexpr native::Look kShade = look({{keep(Fixed), times(Image0, Fixed), colorAlpha(Nothing, C1)}, {keep(Before), times(Before, Raster)}});

constexpr native::PixelState kCovered = pixels(Blend{native::Factor::One, native::Factor::OneMinusSourceAlpha}, NoDepth);

render::Surface sSurface;
bool sPremultiplied;

// n / by, for n of up to 16 bits. The processor has no division for whole numbers.
struct Divided {
    u32 by, part;
    void operator=(u32 d) {
        by = d, part = 0xFFFFFFFF / d + 1; // 0 for d = 1
    }
    u32 operator()(u32 n) const {
        return part != 0 ? u64(n) * part >> 32 : n;
    }
};

// The letters of a text differ in little more than their place. What they share is worked out when it changes, not for each one.
struct Row {
    struct Key {
        port::lapiz::Plano plane;
        f32 porAncho, porAlto;
        math::VEC2 size;
        const port::pantalla::Hojas *sheets;
        u32 sheetNum;
        CharWriter::VertexColor color;
        u32 premultiplied;
    } key;
    const port::pantalla::Hojas *h;  // The sheet for this size
    Divided perSheet, perRow;        // Letters
    f32 scale;                       // Texels of this sheet for one of the disc's
    f32 margins, stepX, stepY, w, v; // Both margins; from cell to cell; 1 / its width and height
    f32 left, up, across, down;      // The margin, and what a texel measures, on the canvas
    f32 larger;                      // Than in the sheet
    bool sharp;
    u8 color[4][4];                  // Around the quad
    f32 y, height, high, y0, y1;     // Of the last letter
    const native::Image *image;      // Of the last letter too
    const render::Surface *surface;
    unsigned step;

    void be(const Key &k) {
        const u32 *a = reinterpret_cast<const u32 *>(&k), *b = reinterpret_cast<const u32 *>(&key);
        u32 other = 0;
#pragma GCC unroll 20
        for (u32 i = 0; i < sizeof k / 4; i++) {
            other |= a[i] ^ b[i];
        }
        if (other != 0) {
            key = k;
            workOut();
        }
    }

    void workOut() {
        const port::lapiz::Plano &p = key.plane;
        // Pixels for a texel of the disc's font, the longer way
        const f32 pixelsX = std::hypot(p.xx * key.porAncho, p.yx * key.porAlto) * key.size.x;
        const f32 pixelsY = std::hypot(p.xy * key.porAncho, p.yy * key.porAlto) * key.size.y;
        const port::pantalla::Hojas *const last = key.sheets + key.sheetNum - 1;
        for (h = key.sheets; h != last && h->escala < 0.95f * 256 * std::max(pixelsX, pixelsY);) {
            h++;
        }
        perSheet = h->columnas * h->filas, perRow = h->columnas;
        scale = h->escala / 256.0f;
        margins = 2 * h->margen, stepX = h->pasoX, stepY = h->pasoY, w = 1.0f / h->ancho, v = 1.0f / h->alto;
        left = h->margen / scale * key.size.x, up = h->margen / scale * key.size.y;
        across = key.size.x / scale, down = key.size.y / scale;
        // About as large as in the sheet: whole texels on whole pixels keep the lines sharp. Sideways the letters stay where
        // they belong, or they would stand too close here and too far apart there.
        larger = pixelsY / scale;
        sharp = p.yx == 0 && p.xy == 0 && std::fabs(pixelsY - scale) < 0.12f * scale;
        int i = 0;
        for (const Color *c : {&key.color.tl, &key.color.tr, &key.color.br, &key.color.bl}) {
            const u32 by = key.premultiplied ? c->a : 255;
            color[i][0] = c->r * by / 255, color[i][1] = c->g * by / 255, color[i][2] = c->b * by / 255, color[i][3] = c->a;
            i++;
        }
        height = -1;
    }

    // The upper and the lower edge of letters that stand here.
    void line(const port::lapiz::Plano &p, f32 at, f32 tall) {
        y = at, height = tall;
        high = tall * scale + margins;
        y0 = y - up, y1 = y0 + high * down;
        if (sharp) {
            const f32 pixels = p.yy * key.porAlto, from = (p.yy * y0 + p.y0) * key.porAlto; // From the middle of the screen
            y0 += (std::round(from) - from) / pixels;
            y1 = y0 + high / std::fabs(pixels) * (down > 0 ? 1 : -1) * larger;
        }
    }
} sRow;

} // namespace

CharWriter::CharWriter() : mAlpha(255), mIsWidthFixed(false), mFixedWidth(0.0f), mFont(NULL) {
    ResetColorMapping();
    SetGradationMode(GRADMODE_NONE);
    SetTextColor(Color(0xFFFFFFFF));
    SetScale(1.0f, 1.0f);
    SetCursor(0.0f, 0.0f, 0.0f);
}

CharWriter::~CharWriter() {}

void CharWriter::SetupNative(Ink ink, Color min, Color max) {
    static constexpr const native::Look *kLooks[] = {&kImage, &kMapped, &kOutline, &kInside, &kShade};
    sPremultiplied = ink == INK_OUTLINE || ink == INK_INSIDE;
    sSurface = surface(*kLooks[ink], sPremultiplied ? kCovered : pixels(Over, NoDepth));
    sRow.surface = NULL;
    if (sPremultiplied) {
        // On the disc one ramp runs from outline to inside, so neither shows quite pure.
        const auto towards = [&](int c, float by) {
            return s16(std::clamp((&min.r)[c] + by * ((&max.r)[c] - (&min.r)[c]), 0.0f, 255.0f));
        };
        for (int c = 0; c < 3; c++) {
            sSurface.colors.color[0][c] = towards(c, -0.06f);
            sSurface.colors.color[1][c] = towards(c, ink == INK_INSIDE ? 0.93f : 1.0f);
        }
        sSurface.colors.color[0][3] = s16(kStronger * 127.5f);
    } else if (ink != INK_IMAGE) {
        for (int c = 0; c < 4; c++) {
            sSurface.colors.color[0][c] = (&min.r)[c];
            sSurface.colors.color[1][c] = (&max.r)[c];
        }
    }
}

void CharWriter::SetupGX() {
    const bool grey = mFont != NULL && (mFont->GetTextureFormat() == GX_TF_I4 || mFont->GetTextureFormat() == GX_TF_I8);
    const bool mapped = mColorMapping.min != 0x00000000 || mColorMapping.max != 0xFFFFFFFF;
    SetupNative(grey ? INK_OUTLINE : mapped ? INK_MAPPED : INK_IMAGE, mColorMapping.min, mColorMapping.max);
}

void CharWriter::SetFontSize(f32 width, f32 height) {
    SetScale(width / mFont->GetWidth(), height / mFont->GetHeight());
}

void CharWriter::SetFontSize(f32 height) {
    f32 scale = height / mFont->GetHeight();
    SetScale(scale, scale);
}

f32 CharWriter::GetFontWidth() const {
    return mScale.x * mFont->GetWidth();
}

f32 CharWriter::GetFontHeight() const {
    return mScale.y * mFont->GetHeight();
}

f32 CharWriter::GetFontAscent() const {
    return mScale.y * mFont->GetAscent();
}

f32 CharWriter::GetFontDescent() const {
    return mScale.y * mFont->GetDescent();
}

f32 CharWriter::Print(u16 ch) {
    f32 width;
    f32 left;

    Glyph glyph;
    mFont->GetGlyph(&glyph, ch);

    if (mIsWidthFixed) {
        width = mFixedWidth;
        left = (width - glyph.widths.charWidth * mScale.x) / 2 + (glyph.widths.leftSpacing * mScale.x);
    } else {
        width = glyph.widths.charWidth * mScale.x;
        left = glyph.widths.leftSpacing * mScale.x;
    }

    PrintGlyph(mCursorPos.x + left, mCursorPos.y, mCursorPos.z, glyph);
    mCursorPos.x += width;

    return width;
}

void CharWriter::PrintGlyph(f32 x, f32 y, f32, const Glyph &glyph) {
    namespace lapiz = port::lapiz;
    if (glyph.sheets == NULL) {
        return; // The console's own font: the game writes nothing with it here
    }
    const lapiz::Plano &p = lapiz::plano;
    Row &r = sRow;
    r.be({p, lapiz::porAncho(), lapiz::porAlto(), mScale, glyph.sheets, glyph.sheetNum, mVertexColor, sPremultiplied});
    if (y != r.y || glyph.height != r.height) {
        r.line(p, y, glyph.height);
    }

    const u32 sheet = r.perSheet(glyph.index), cell = glyph.index - sheet * r.perSheet.by;
    const u32 row = r.perRow(cell), column = cell - row * r.perRow.by;
    const f32 wide = glyph.widths.glyphWidth * r.scale + r.margins;
    const f32 s = column * r.stepX, t = row * r.stepY; // In texels, the margin included
    const f32 s0 = s * r.w, s1 = (s + wide) * r.w, t0 = t * r.v, t1 = (t + r.high) * r.v;
    const f32 x0 = x - r.left, x1 = x0 + wide * r.across;

    lapiz::empieza();
    const native::Image *image = port::pantalla::imagenes(*r.h) + sheet;
    if (r.surface == NULL || r.image != image || r.step != render::step()) {
        sSurface.image[0] = lapiz::imagen(*image);
        r.surface = render::keepSurface(sSurface), r.image = image, r.step = render::step();
    }
    const f32 ax0 = p.xx * x0 + p.x0, ax1 = p.xx * x1 + p.x0, bx0 = p.xy * r.y0, bx1 = p.xy * r.y1;
    const f32 ay0 = p.yx * x0 + p.y0, ay1 = p.yx * x1 + p.y0, by0 = p.yy * r.y0, by1 = p.yy * r.y1;
    render::Vertex *q = lapiz::cuadros(r.surface);
    const auto corner = [&](int i, f32 cx, f32 cy, f32 cs, f32 ct) {
        q[i].x = cx, q[i].y = cy, q[i].z = 0, q[i].s = cs, q[i].t = ct;
        __builtin_memcpy(q[i].color, r.color[i], 4);
    };
    corner(0, ax0 + bx0, ay0 + by0, s0, t0), corner(1, ax1 + bx0, ay1 + by0, s1, t0);
    corner(2, ax1 + bx1, ay1 + by1, s1, t1), corner(3, ax0 + bx1, ay0 + by1, s0, t1);
}

void CharWriter::UpdateVertexColor() {
    // clang-format off
    mVertexColor.tl = mTextColor.start;
    mVertexColor.tr = mTextColor.gradMode != GRADMODE_H    ? mTextColor.start : mTextColor.end;
    mVertexColor.bl = mTextColor.gradMode != GRADMODE_V    ? mTextColor.start : mTextColor.end;
    mVertexColor.br = mTextColor.gradMode == GRADMODE_NONE ? mTextColor.start : mTextColor.end;
    // clang-format on

    mVertexColor.tl.a = (mVertexColor.tl.a * mAlpha) / 255, mVertexColor.tr.a = (mVertexColor.tr.a * mAlpha) / 255;
    mVertexColor.bl.a = (mVertexColor.bl.a * mAlpha) / 255;
    mVertexColor.br.a = (mVertexColor.br.a * mAlpha) / 255;
}

} // namespace ut
} // namespace nw4r
