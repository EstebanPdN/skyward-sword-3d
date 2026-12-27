#include "port/marca.hpp"

void dAcGumarm_c::cutProcBase_c::drawOpa() {
    mMtx_c proyeccion;
    getProjectionMtx(mCameraIdx, proyeccion);
    mTexScaleS = mTexScaleT = 1.f;
    nw4r::g3d::TexSrt srt;
    srt.Su = mTexScaleS;
    srt.Sv = mTexScaleT;
    srt.R = mTexRot;
    srt.Tu = mTexTransS;
    srt.Tv = mTexTransT;
    mMtx_c imagen;
    port::marca::matriz(imagen, srt, proyeccion);
    port::marca::pinta(
        mpImg, {mpPosArr, mpNrmArr, mpPosIdxArr, mpNrmIdxArr, mpIdxArr, mIdxNum}, *reinterpret_cast<const mMtx_c *>(getLocalMtx()), imagen,
        (u8)mAlpha, nullptr
    );
}
