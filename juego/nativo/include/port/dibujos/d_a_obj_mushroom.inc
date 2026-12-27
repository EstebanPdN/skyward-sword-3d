#include "port/marca.hpp"

void dAcOMushRoom_c::proc_c::drawOpa() {
    nw4r::g3d::TexSrt srt;
    srt.Su = 2.0f;
    srt.Sv = 20.0f;
    srt.R = srt.Tu = srt.Tv = 0.0f;
    mMtx_c imagen;
    port::marca::matriz(imagen, srt, fn_328_830(mCameraIdx, mCameraSubIdx));
    port::marca::pinta(
        mpImg, {mpVtxArr, mpNrmArr, mpVtxIdxArr, mpNrmIdxArr, mpIdxArr, mIdxNum}, *reinterpret_cast<const mMtx_c *>(getLocalMtx()), imagen,
        mTev0Alpha, "LmBGMulti"
    );
}
