#include "toBeSorted/d_sword_swing_effect.h"

#include "d/d_stage_mgr.h"
#include "m/m3d/m3d.h"
#include "m/m3d/m_proc.h"
#include "m/m3d/m_scnleaf.h"
#include "nw4r/g3d/g3d_scnobj.h"
#include "nw4r/math/math_types.h"
#include "port/efecto.hpp"

using namespace port::efecto;

namespace {
template <class Entry>
GXColor faded(const Entry &entry, GXColor color, f32 alpha) {
    color.a = color.a * entry.mLifetime * alpha;
    return color;
}
} // namespace

void dSwordSwingEffectProcBase_c::remove() {
    if (mpEntries != nullptr) {
        delete[] mpEntries;
        mpEntries = nullptr;
    }
    m3d::scnLeaf_c::remove();
}

void dSwordSwingEffectProcBase_c::drawXlu() {
    render::Vertex *v = escena() ? tira(superficie(kColor, mezcla(mano::DepthTested)), mCount * 2) : nullptr;
    if (v == nullptr) {
        return;
    }

    swing_entry *entry = &mpEntries[mHead];
    for (u16 i = 0; i < mCount; i++, v += 2) {
        if (entry == &mpEntries[0]) {
            entry = &mpEntries[mNum];
        }
        entry--;

        vertice(v[0], entry->mv1, 0.0f, 0.0f, faded(*entry, entry->mc1, 1.0f));
        vertice(v[1], entry->mv2, 0.0f, 0.0f, faded(*entry, entry->mc2, 1.0f));
    }
}

bool dSwordSwingEffectProcBase_c::hasSwings() const {
    return mCount != 0;
}

int dSwordSwingEffectProcBase_c::entry() {
    if (hasSwings()) {
        return m3d::pushBack(mpScnLeaf);
    }
    return 0;
}

bool dSwordSwingEffectProcBase_c::create(s32 num, mAllocator_c *alloc) {
    if (!m3d::proc_c::create(alloc, nullptr)) {
        return false;
    }

    mpEntries = new (alloc->getHeap()) swing_entry[num]();
    if (mpEntries == nullptr) {
        remove();
        return false;
    }

    mNum = num;
    setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);
    return true;
}

void dSwordSwingEffectProcBase_c::addSwing(
    const mVec3_c &pos1, mColor c1, const mVec3_c &pos2, mColor c2
) {
    mpEntries[mHead].set(pos1, c1, pos2, c2);
    mHead++;
    if (mHead >= mNum) {
        mHead = 0;
    }
    if (mCount < mNum) {
        mCount++;
    }
}

void dSwordSwingEffectProcBase_c::calc(f32 f) {
    s32 count = mCount;
    if (count == 0) {
        return;
    }

    swing_entry *entry = &mpEntries[mHead];
    for (u16 i = 0; i < mCount; i++) {
        if (entry == &mpEntries[0]) {
            entry = &mpEntries[mNum];
        }
        entry--;
        entry->mLifetime -= f;
        if (entry->mLifetime <= 0.0f) {
            entry->mLifetime = 0.0f;
            count--;
        }
    }
    if (mCount != 0 && count == 0) {
        mHead = 0;
    }
    mCount = count;
}

void dSwordSwingEffectProc_c::drawXlu() {
    if (mpImg == nullptr) {
        dSwordSwingEffectProcBase_c::drawXlu();
    } else {
        const native::Image *image = imagen(mpImg);
        render::Vertex *v = image && escena() ? tira(superficie(kImagen, mezcla(mano::DepthTested), image), mCount * 2) : nullptr;
        if (v == nullptr) {
            return;
        }

        u8 alpha = dStageMgr_c::GetInstance()->getGlobalAlpha();
        f32 fAlpha = alpha * (1.0f / 255.0f);

        s32 idx = mHead - mCount;
        if (idx < 0) {
            idx += mNum;
        }

        f32 texCoordOffset = mTexScale * idx;

        swing_entry *entry = &mpEntries[idx];
        swing_entry *last = &mpEntries[mNum];

        for (u16 i = 0; i < mCount; i++, v += 2) {
            vertice(v[0], entry->mv1, texCoordOffset, 0.0f, faded(*entry, entry->mc1, fAlpha));
            vertice(v[1], entry->mv2, texCoordOffset, 1.0f, faded(*entry, entry->mc2, fAlpha));

            texCoordOffset += mTexScale;
            entry++;
            if (entry == last) {
                entry = &mpEntries[0];
            }
        }
    }
}

bool dSwordSwingEffectProc_c::create(s32 num, mAllocator_c *alloc, EGG::ResTIMG *pImg, f32 scale) {
    if (!dSwordSwingEffectProcBase_c::create(num, alloc)) {
        return false;
    }

    mpImg = pImg;
    mTexScale = scale;
    return true;
}

void dSwordSwingEffectProcBase_c::swing_entry::set(
    const mVec3_c &pos1, const mColor &c1, const mVec3_c &pos2, const mColor &c2
) {
    mLifetime = 1.0f;
    mv1 = pos1;
    mv2 = pos2;
    mc1 = c1;
    mc2 = c2;
}
