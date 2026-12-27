#include "JSystem/JParticle/JPAResourceManager.h"
#include "JSystem/JParticle/JPAPen.h"
#include "JSystem/JParticle/JPADynamicsBlock.h"
#include "JSystem/JParticle/JPAResource.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "egg/core/eggHeap.h"
#include <cstring>

struct JPAResourceLoader {
    JPAResourceLoader(u8 const*, JPAResourceManager*);
};

JPAResourceManager::JPAResourceManager(void const* p_jpc, EGG::Heap* pHeap) {
    pResAry = NULL;
    pTexAry = NULL;
    resMaxNum = 0;
    resRegNum = 0;
    texMaxNum = 0;
    texRegNum = 0;
    mpHeap = pHeap;
    JUT_ASSERT(49, (p_jpc != 0) && (pHeap != 0));
    JPAResourceLoader loader((u8 const*)p_jpc, this);
}

JPAResource* JPAResourceManager::getResource(u16 usrIdx) const {
    for (u16 i = 0; i < resRegNum; i++)
        if (pResAry[i]->getUsrIdx() == usrIdx)
            return pResAry[i];
    return NULL;
}

bool JPAResourceManager::checkUserIndexDuplication(u16 usrIdx) const {
    for (s32 i = 0; i < resRegNum; i++)
        if (pResAry[i]->getUsrIdx() == usrIdx)
            return true;
    return false;
}

const native::Image* JPAResourceManager::swapTexture(const native::Image* image, char const* swapName) {
    for (s32 i = 0; i < texRegNum; i++) {
        if (strcmp(swapName, pTexAry[i]->getName()) == 0) {
            const native::Image* before = pTexAry[i]->getImage();
            pTexAry[i]->setImage(image);
            return before;
        }
    }
    return NULL;
}

void JPAResourceManager::load(u16 idx, GXTexMapID texMapID) {
    JPAPen::setImage(texMapID, idx < texRegNum ? pTexAry[idx]->getImage() : NULL);
}

void JPAResourceManager::registRes(JPAResource* res) {
    JUT_ASSERT(151, resRegNum < resMaxNum);
    pResAry[resRegNum] = res;
    resRegNum++;
}

void JPAResourceManager::registTex(JPATexture* tex) {
    JUT_ASSERT(166, texRegNum < texMaxNum);
    pTexAry[texRegNum] = tex;
    texRegNum++;
}

u32 JPAResourceManager::getResUserWork(u16 usrIdx) const {
    u32 ret = 0;

    JPAResource* res = getResource(usrIdx);
    if (res != NULL)
        ret = res->getDyn()->getResUserWork();

    return ret;
}
