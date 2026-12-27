#include "nw4r/lyt/lyt_window.h"
// PORT: the frame and the filling are quads for Material::Draw. The rest is the game's file.

#include "nw4r/lyt/lyt_common.h"
#include "nw4r/lyt/lyt_layout.h"
#include "nw4r/lyt/lyt_types.h"

namespace nw4r {
namespace lyt {
namespace {

struct TextureFlipInfo {
    u8 coords[4][2]; // Upper left, upper right, lower left, lower right
    u8 idx[2];       // Which of the image's sides runs along the quad's width, which along its height
};
constexpr TextureFlipInfo kFlipInfos[6] = {
    {{{0, 0}, {1, 0}, {0, 1}, {1, 1}}, {0, 1}}, // As it is
    {{{1, 0}, {0, 0}, {1, 1}, {0, 1}}, {0, 1}}, // Left and right swapped
    {{{0, 1}, {1, 1}, {0, 0}, {1, 0}}, {0, 1}}, // Upside down
    {{{0, 1}, {0, 0}, {1, 1}, {1, 0}}, {1, 0}}, // Turned by 90 degrees
    {{{1, 1}, {0, 1}, {1, 0}, {0, 0}}, {0, 1}}, // 180
    {{{1, 0}, {1, 1}, {0, 0}, {0, 1}}, {1, 0}}, // 270
};

// The image starts at the frame's outer corner `c` and goes on from there, a texel for each unit.
void CalcTexCoord(math::VEC2 *texCds, int c, const Size &polSize, const Size &texSize, u8 textureFlip) {
    const TextureFlipInfo &info = kFlipInfos[textureFlip];
    const int ix = info.idx[0], iy = info.idx[1];
    const math::VEC2 tSz(texSize.width, texSize.height);
    const int h = c ^ 1, v = c ^ 2, d = c ^ 3; // The corners beside it, above or below it, and across
    texCds[c][ix] = texCds[v][ix] = info.coords[c][ix];
    texCds[c][iy] = texCds[h][iy] = info.coords[c][iy];
    texCds[h][ix] = texCds[d][ix] = info.coords[c][ix] + polSize.width / ((info.coords[h][ix] - info.coords[c][ix]) * tSz[ix]);
    texCds[v][iy] = texCds[d][iy] = info.coords[c][iy] + polSize.height / ((info.coords[v][iy] - info.coords[c][iy]) * tSz[iy]);
}

// With one image or four, each quad reaches from its corner to where the next one starts, going round.
Material::Cuadro CalcCorner(int c, const math::VEC2 &basePt, const Size &size, const WindowFrameSize &f) {
    switch (c) {
        case TopL: return {basePt, Size(size.width - f.r, f.t), nullptr};
        case TopR: return {math::VEC2(basePt.x + size.width - f.r, basePt.y), Size(f.r, size.height - f.b), nullptr};
        case BotL: return {math::VEC2(basePt.x, basePt.y - f.t), Size(f.l, size.height - f.t), nullptr};
        default:
            return {math::VEC2(basePt.x + f.l, basePt.y - size.height + f.b), Size(size.width - f.l, f.b), nullptr};
    }
}

void DrawPart(const Window::Frame &frame, int corner, Material::Cuadro part, u8 alpha) {
    if (frame.pMaterial->GetTextureNum() == 0) {
        return;
    }
    math::VEC2 texCds[TEXCOORD_VTX_COUNT];
    CalcTexCoord(texCds, corner, part.size, detail::GetTextureSize(frame.pMaterial, 0), frame.textureFlip);
    part.texCoords = texCds;
    frame.pMaterial->Draw(&part, 1, nullptr, alpha);
}

} // namespace

NW4R_UT_RTTI_DEF_DERIVED(Window, Pane);

Window::Window(const res::Window *pBlock, const ResBlockSet &resBlockSet) : Pane(pBlock), mContent() {
    const res::WindowContent *pResContent =
        detail::ConvertOffsToPtr<const res::WindowContent>(pBlock, pBlock->contentOffset);

    u8 texCoordNum = ut::Min<u8>(pResContent->texCoordNum, 8);

    InitContent(texCoordNum);

    const u32 *matOffsTbl = detail::ConvertOffsToPtr<u32>(resBlockSet.pMaterialList, sizeof(res::MaterialList));

    mContentInflation = pBlock->inflation;
    for (int i = 0; i < TEXCOORD_VTX_COUNT; i++) {
        mContent.vtxColors[i] = pResContent->vtxCols[i];
    }

    if (texCoordNum && !mContent.texCoordAry.IsEmpty()) {
        mContent.texCoordAry.Copy(&pResContent[1], texCoordNum);
    }

    const res::Material *pResMaterial =
        detail::ConvertOffsToPtr<res::Material>(resBlockSet.pMaterialList, matOffsTbl[pResContent->materialIdx]);
    mpMaterial = Layout::NewObj<Material>(pResMaterial, resBlockSet);

    mFrameNum = 0;
    mFrames = nullptr;
    if (pBlock->frameNum) {
        InitFrame(pBlock->frameNum);
        const u32 *frameOffsetTable = detail::ConvertOffsToPtr<u32>(pBlock, pBlock->frameOffsetTableOffset);
        for (int i = 0; i < mFrameNum; i++) {
            const res::WindowFrame *pResWindowFrame =
                detail::ConvertOffsToPtr<res::WindowFrame>(pBlock, frameOffsetTable[i]);
            mFrames[i].textureFlip = pResWindowFrame->textureFlip;
            const res::Material *pResMaterial = detail::ConvertOffsToPtr<res::Material>(
                resBlockSet.pMaterialList, matOffsTbl[pResWindowFrame->materialIdx]
            );
            mFrames[i].pMaterial = Layout::NewObj<Material>(pResMaterial, resBlockSet);
        }
    }
}

void Window::InitContent(u8 texNum) {
    if (texNum) {
        ReserveTexCoord(texNum);
    }
}

void Window::InitFrame(u8 frameNum) {
    mFrameNum = 0;
    mFrames = Layout::NewArray<Frame>(frameNum);
    if (mFrames) {
        mFrameNum = frameNum;
    }
}

Window::~Window() {
    Layout::DeleteArray(mFrames, mFrameNum);
    if (mpMaterial && !mpMaterial->IsUserAllocated()) {
        Layout::DeleteObj(mpMaterial);
        mpMaterial = nullptr;
    }
    mContent.texCoordAry.Free();
}

void Window::ReserveTexCoord(u8 num) {
    mContent.texCoordAry.Reserve(num);
}

Material *Window::FindMaterialByName(const char *findName, bool bRecursive) {
    if (mpMaterial && detail::EqualsMaterialName(mpMaterial->GetName(), findName)) {
        return mpMaterial;
    }

    for (int i = 0; i < mFrameNum; i++) {
        if (detail::EqualsMaterialName(mFrames[i].pMaterial->GetName(), findName)) {
            return mFrames[i].pMaterial;
        }
    }

    if (bRecursive) {
        for (ut::LinkList<Pane, 4>::Iterator it = mChildList.GetBeginIter(); it != mChildList.GetEndIter(); it++) {
            Material *pMat = it->FindMaterialByName(findName, bRecursive);
            if (pMat) {
                return pMat;
            }
        }
    }
    return nullptr;
}

ut::Color Window::GetVtxColor(u32 idx) const {
    return mContent.vtxColors[idx];
}

void Window::SetVtxColor(u32 idx, ut::Color value) {
    mContent.vtxColors[idx] = value;
}

u8 Window::GetVtxColorElement(u32 idx) const {
    return detail::GetVtxColorElement(mContent.vtxColors, idx);
}

void Window::SetVtxColorElement(u32 idx, u8 value) {
    detail::SetVtxColElement(mContent.vtxColors, idx, value);
}

void Window::DrawSelf(const DrawInfo &drawInfo) {
    LoadMtx(drawInfo);
    WindowFrameSize frameSize = GetFrameSize(mFrameNum, mFrames);
    math::VEC2 basePt = GetVtxPos();
    DrawContent(basePt, frameSize, mGlbAlpha);
    switch (mFrameNum) {
        case 1: DrawFrame(basePt, mFrames[0], frameSize, mGlbAlpha); break;
        case 4: DrawFrame4(basePt, mFrames, frameSize, mGlbAlpha); break;
        case 8: DrawFrame8(basePt, mFrames, frameSize, mGlbAlpha); break;
    }
}

void Window::AnimateSelf(u32 option) {
    Pane::AnimateSelf(option);
    if (IsVisible() || !(option & 1)) {
        for (int i = 0; i < mFrameNum; i++) {
            mFrames[i].pMaterial->Animate();
        }
    }
}

void Window::UnbindAnimationSelf(AnimTransform *pAnimTrans) {
    for (int i = 0; i < mFrameNum; i++) {
        mFrames[i].pMaterial->UnbindAnimation(pAnimTrans);
    }
    Pane::UnbindAnimationSelf(pAnimTrans);
}

void Window::DrawContent(const math::VEC2 &basePt, const WindowFrameSize &frameSize, u8 alpha) {
    const Material::Cuadro content = {
        math::VEC2(basePt.x + frameSize.l - mContentInflation.l, basePt.y - frameSize.t + mContentInflation.t),
        Size(
            mSize.width - frameSize.l + mContentInflation.l - frameSize.r + mContentInflation.r,
            mSize.height - frameSize.t + mContentInflation.t - frameSize.b + mContentInflation.b
        ),
        mContent.texCoordAry.GetSize() ? mContent.texCoordAry.GetArray()[0] : nullptr
    };
    mpMaterial->Draw(&content, 1, mContent.vtxColors, alpha);
}

// One image, mirrored into each corner.
void Window::DrawFrame(const math::VEC2 &basePt, const Frame &frame, const WindowFrameSize &frameSize, u8 alpha) {
    if (frame.pMaterial->GetTextureNum() == 0) {
        return;
    }
    static const u8 kCorner[4] = {TopL, TopR, BotR, BotL};
    static const u8 kFlip[4] = {TEXFLIP_NONE, TEXFLIP_HORIZONTAL, TEXFLIP_ROTATE_180, TEXFLIP_VERTICAL};
    const Size texSize = detail::GetTextureSize(frame.pMaterial, 0);
    math::VEC2 texCds[4][TEXCOORD_VTX_COUNT];
    Material::Cuadro parts[4];
    for (int i = 0; i < 4; i++) {
        parts[i] = CalcCorner(kCorner[i], basePt, mSize, frameSize);
        CalcTexCoord(texCds[i], kCorner[i], parts[i].size, texSize, kFlip[i]);
        parts[i].texCoords = texCds[i];
    }
    frame.pMaterial->Draw(parts, 4, nullptr, alpha);
}

void Window::DrawFrame4(const math::VEC2 &basePt, const Frame *frame, const WindowFrameSize &frameSize, u8 alpha) {
    static const u8 kCorner[4] = {TopL, TopR, BotR, BotL};
    for (int c : kCorner) {
        DrawPart(frame[c], c, CalcCorner(c, basePt, mSize, frameSize), alpha);
    }
}

// Four corners and four sides.
void Window::DrawFrame8(const math::VEC2 &basePt, const Frame *frame, const WindowFrameSize &f, u8 alpha) {
    const f32 x[3] = {basePt.x, basePt.x + f.l, basePt.x + mSize.width - f.r};
    const f32 y[3] = {basePt.y, basePt.y - f.t, basePt.y - mSize.height + f.b};
    const f32 w[3] = {f.l, mSize.width - f.l - f.r, f.r}, h[3] = {f.t, mSize.height - f.t - f.b, f.b};
    static const struct {
        u8 frame, corner, column, row;
    } kParts[8] = {{0, TopL, 0, 0}, {6, TopL, 1, 0}, {1, TopR, 2, 0}, {5, TopR, 2, 1},
                   {3, BotR, 2, 2}, {7, BotR, 1, 2}, {2, BotL, 0, 2}, {4, BotL, 0, 1}};
    for (const auto &p : kParts) {
        DrawPart(frame[p.frame], p.corner, {math::VEC2(x[p.column], y[p.row]), Size(w[p.column], h[p.row]), nullptr}, alpha);
    }
}

WindowFrameSize Window::GetFrameSize(u8 frameNum, const Frame *frames) {
    WindowFrameSize ret = {0.0f, 0.0f, 0.0f, 0.0f};
    switch (frameNum) {
        case 1: {
            Size texSize = detail::GetTextureSize(frames[0].pMaterial, 0);
            ret.l = texSize.width;
            ret.t = texSize.height;
            ret.r = texSize.width;
            ret.b = texSize.height;
        } break;
        case 4:
        case 8: {
            Size texSize = detail::GetTextureSize(frames[0].pMaterial, 0);
            ret.l = texSize.width;
            ret.t = texSize.height;
            texSize = detail::GetTextureSize(frames[3].pMaterial, 0);
            ret.r = texSize.width;
            ret.b = texSize.height;
        } break;
    }
    return ret;
}

u8 Window::GetMaterialNum() const {
    return mFrameNum + 1;
}

Material *Window::GetMaterial(u32 idx) const {
    if (idx == 0) {
        return GetContentMaterial();
    } else {
        return GetFrameMaterial(idx - 1);
    }
}

Material *Window::GetFrameMaterial(u32 frameIdx) const {
    if (frameIdx >= mFrameNum) {
        return nullptr;
    }
    return mFrames[frameIdx].pMaterial;
}

Material *Window::GetContentMaterial() const {
    return reinterpret_cast<const Pane *>(this)->GetMaterial();
}

} // namespace lyt

} // namespace nw4r
