#include "m/m3d/m_bline.h"

#include "egg/core/eggColorFader.h"
#include "egg/core/eggHeap.h"
#include "m/m3d/m3d.h"
#include "port/efecto.hpp"

namespace m3d {

blineMat_c::~blineMat_c() {
    remove();
}

bool blineMat_c::create(
    mAllocator_c *pAllocator, int numLines, u16 numLinePts, f32 width, f32 repeat, nw4r::ut::Color &color,
    EGG::ResTIMG *pTex, bool p9
) {
    if (!proc_c::create(pAllocator, nullptr)) {
        return false;
    }
    nw4r::ut::List_Init(&mLines, 4);
    if (numLines) {
        mpLineArr = new (pAllocator) bline_c[numLines];

        if (!mpLineArr) {
            return false;
        }
        bline_c *pLineArr = mpLineArr;
        EGG::Heap *pHeap = pAllocator->mHeap;
        for (int i = 0; i < numLines; ++i) {
            if (!pLineArr->create(pHeap, numLinePts, width, repeat, color)) {
                remove();
                return false;
            }
            nw4r::ut::List_Append(&mLines, pLineArr);
            pLineArr++;
        }
    }

    mLineArrNum = numLines;
    mpTex = pTex;
    field_0x4A = p9;

    return true;
}

void blineMat_c::remove() {
    if (mpLineArr) {
        delete[] mpLineArr;
        mpLineArr = nullptr;
    }
    scnLeaf_c::remove();
}

void blineMat_c::update() {
    nw4r::math::MTX34 camMtx;
    mVec3_c vec;

    getCurrentCamera().GetCameraMtx(&camMtx);
    MTXInverse(camMtx, camMtx);
    MTXMultVec(camMtx, mVec3_c::Zero, vec);

    for (bline_c *line = (bline_c *)nw4r::ut::List_GetNext(&mLines, 0); line != nullptr;
         line = (bline_c *)nw4r::ut::List_GetNext(&mLines, line)) {
        if ((line->mFlags & 1) == 0) {
            line->update(&vec);
        }
    }
}

bline_c *blineMat_c::getLine(u16 idx) {
    return (bline_c *)nw4r::ut::List_GetNth(&mLines, idx);
}

namespace {

using namespace port::efecto;

constexpr native::PixelState kSolid = mano::pixels(mano::Opaque, mano::DepthWritten, native::Cull::None, kAlgo);
constexpr native::PixelState kThin = mezcla(mano::DepthWritten);

// Por cuánto hay que ensanchar una línea en un punto, dados sus dos bordes, para que llegue a un píxel. 1: ya llega.
f32 scaleFor(const mVec3_c &a, const mVec3_c &b) {
    const mVec3_c across = b - a;
    const f32 width = across.mag(), one = pixel() * hondo((a + b) * 0.5f);
    return width > 0.0f && width < one ? one / width : 1.0f; // Sin anchura acaba en punta
}

} // namespace

const render::Surface *blineMat_c::sSurface;

// Cuerdas, látigo y estelas.
void blineMat_c::setupGX(bool bTransparent) {
    const native::Image *image = imagen(mpTex);
    sSurface = image && escena() ? superficie(kImagen, bTransparent ? mezcla(mano::DepthTested) : kSolid, image) : nullptr;
}

GXColor blineMat_c::shade(const Luz &light, const mVec3_c &pos, const mVec3_c &normal, GXColor color) const {
    return field_0x4A ? light.en(pos, normal, color) : color;
}

void blineMat_c::drawOpa() {
    drawLines(false);
}

void blineMat_c::drawXlu() {
    drawLines(true);
}

void blineMat_c::drawLines(bool bTransparent) {
    bool any = false;
    for (bline_c *line = (bline_c *)nw4r::ut::List_GetNext(&mLines, 0); line != nullptr;
         line = (bline_c *)nw4r::ut::List_GetNext(&mLines, line)) {
        any = any || ((line->mFlags & 1) == 0 && (line->mColor.a != 0xFF) == bTransparent);
    }
    if (!any) {
        return;
    }
    update();
    if (!escena()) {
        return;
    }
    // Más fina que un píxel, la PICA dibujaría la línea a trozos: se ensancha hasta uno y se ve menos
    bool thin = false;
    for (bline_c *line = (bline_c *)nw4r::ut::List_GetNext(&mLines, 0); line != nullptr && !thin;
         line = (bline_c *)nw4r::ut::List_GetNext(&mLines, line)) {
        for (int i = 0; i < line->mVtxNum && !thin; i++) {
            thin = (line->mFlags & 1) == 0 && scaleFor(line->mpVtxPosArr[i].pos1, line->mpVtxPosArr[i].pos2) > 1.0f;
        }
    }
    setupGX(bTransparent || thin);
    if (sSurface == nullptr) {
        return;
    }
    if (thin && !bTransparent && sSurface->pixel.blend == kThin.blend) { // Lo opaco sigue tapando lo que venga detrás
        render::Surface surface = *sSurface;
        surface.pixel = kThin;
        sSurface = render::keepSurface(surface);
    }
    const Luz light;
    for (bline_c *line = (bline_c *)nw4r::ut::List_GetNext(&mLines, 0); line != nullptr;
         line = (bline_c *)nw4r::ut::List_GetNext(&mLines, line)) {
        if ((line->mFlags & 1) == 0 && (line->mColor.a != 0xFF) == bTransparent) {
            line->draw(*this, light);
        }
    }
}

bline_c::~bline_c() {
    remove();
}

bool bline_c::create(EGG::Heap *pHeap, u16 numPts, f32 width, f32 repeat, const nw4r::ut::Color &color) {
    mpPathArr = new (pHeap) mVec3_c[numPts];
    if (!mpPathArr) {
        return false;
    }

    mpVtxPosArr = new (pHeap) VtxPos[numPts];
    if (!mpVtxPosArr) {
        remove();
        return false;
    }

    mpVtxNrmArr = new (pHeap) VtxNrm[numPts];
    if (!mpVtxNrmArr) {
        remove();
        return false;
    }

    mpVtxTexArr = new (pHeap) VtxTex[numPts];
    if (!mpVtxTexArr) {
        remove();
        return false;
    }

    mPathNum = numPts;
    mVtxNum = numPts;
    mWidth = width;
    mColor = color;
    mTexRepeat = repeat;
    field_0x2C = 0;

    return true;
}

void bline_c::remove() {
    if (mpPathArr) {
        delete[] mpPathArr;
        mpPathArr = nullptr;
    }
    if (mpVtxPosArr) {
        delete[] mpVtxPosArr;
        mpVtxPosArr = nullptr;
    }
    if (mpVtxNrmArr) {
        delete[] mpVtxNrmArr;
        mpVtxNrmArr = nullptr;
    }
    if (mpVtxTexArr) {
        delete[] mpVtxTexArr;
        mpVtxTexArr = nullptr;
    }
}

// NONMATCHING - orden de planificacion al calcular next y la media (mismas operaciones)
void bline_c::update(mVec3_c *startPos) {
    mVec3_c *path = mpPathArr;
    VtxPos *vtxPos = mpVtxPosArr;
    VtxNrm *vtxNrm = mpVtxNrmArr;
    VtxTex *vtxTex = mpVtxTexArr;
    f32 tex = 0.0f;
    f32 width = mWidth;
    f32 texScale = mTexRepeat * 0.0001f;
    f32 widthStep = field_0x2C != 0 ? width / field_0x2C : 0.0f;

    VtxPos next;
    mVec3_c dir = path[1] - path[0];
    vtxTex->tex = tex;
    tex += texScale * dir.mag();
    mVec3_c eyeDir(path[0] - *startPos);
    dir = dir.outprod(eyeDir);
    dir.normalize();
    vtxNrm->nrm1.v[0] = (s8)(dir.x * -64.0f);
    vtxNrm->nrm1.v[1] = (s8)(dir.y * -64.0f);
    vtxNrm->nrm1.v[2] = (s8)(dir.z * -64.0f);
    vtxNrm->nrm2.v[0] = -vtxNrm->nrm1.v[0];
    vtxNrm->nrm2.v[1] = -vtxNrm->nrm1.v[1];
    vtxNrm->nrm2.v[2] = -vtxNrm->nrm1.v[2];
    dir *= width;
    vtxPos->pos1 = path[0] - dir;
    vtxPos->pos2 = path[0] + dir;
    next.pos1 = path[1] - dir;
    next.pos2 = path[1] + dir;
    int i = mVtxNum - 2;
    // PORT: bucle por vertice (cinta de triangulos orientada hacia la camara)
    if (i > 0) {
        path++;
        for (; i > 0; i--) {
            if (i < field_0x2C) {
                width -= widthStep;
            }
            dir = path[1] - path[0];
            vtxTex++;
            vtxTex->tex = tex;
            tex += texScale * dir.mag();
            eyeDir = path[0] - *startPos;
            dir = dir.outprod(eyeDir);
            dir.normalize();
            vtxNrm++;
            vtxNrm->nrm1.v[0] = (s8)(dir.x * -64.0f);
            vtxNrm->nrm1.v[1] = (s8)(dir.y * -64.0f);
            vtxNrm->nrm1.v[2] = (s8)(dir.z * -64.0f);
            vtxNrm->nrm2.v[0] = -vtxNrm->nrm1.v[0];
            vtxNrm->nrm2.v[1] = -vtxNrm->nrm1.v[1];
            vtxNrm->nrm2.v[2] = -vtxNrm->nrm1.v[2];
            dir *= width;
            vtxPos++;
            next.pos1 += path[0] - dir;
            next.pos2 += path[0] + dir;
            vtxPos->pos1 = next.pos1 * 0.5f;
            vtxPos->pos2 = next.pos2 * 0.5f;
            path++;
            next.pos1 = path[0] - dir;
            next.pos2 = path[0] + dir;
        }
    }

    vtxTex[1].tex = tex;
    vtxNrm[1].nrm1 = vtxNrm[0].nrm1;
    vtxNrm[1].nrm2 = vtxNrm[0].nrm2;
    if (field_0x2C != 0) {
        vtxPos[1].pos1 = path[0];
        vtxPos[1].pos2 = path[0];
    } else {
        vtxPos[1].pos1 = next.pos1;
        vtxPos[1].pos2 = next.pos2;
    }
}

void bline_c::draw(const blineMat_c &mat, const port::efecto::Luz &light) {
    render::Vertex *v = tira(blineMat_c::sSurface, mVtxNum * 2);
    if (v == nullptr) {
        return;
    }
    const VtxPos *vtxPos = mpVtxPosArr;
    const VtxNrm *vtxNrm = mpVtxNrmArr;
    const VtxTex *vtxTex = mpVtxTexArr;
    const auto lit = [&](const mVec3_c &pos, const Vec3u8 &n, GXColor color) {
        return mat.shade(light, pos, mVec3_c((s8)n.v[0], (s8)n.v[1], (s8)n.v[2]), color);
    };
    for (int i = 0; i < mVtxNum; i++, v += 2) {
        mVec3_c a = vtxPos[i].pos1, b = vtxPos[i].pos2;
        GXColor color = mColor;
        if (const f32 scale = scaleFor(a, b); scale > 1.0f) {
            const mVec3_c middle = (a + b) * 0.5f, half = (b - a) * (0.5f * scale);
            a = middle - half, b = middle + half;
            color.a = u8(color.a / scale + 0.5f);
        }
        vertice(v[0], a, 0.0f, vtxTex[i].tex, lit(a, vtxNrm[i].nrm1, color));
        vertice(v[1], b, 1.0f, vtxTex[i].tex, lit(b, vtxNrm[i].nrm2, color));
    }
}

} // namespace m3d
