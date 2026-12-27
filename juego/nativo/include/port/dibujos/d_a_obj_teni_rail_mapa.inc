#include "port/mapa.hpp"

void dTeniRailProc_c::Draw(int roomId, mMtx_c *pMtx, bool, int) {
    dBgS::GetInstance()->SetupMapGX(pMtx);
    if (dBgS::GetInstance()->SetupMapMaterial(10, true, roomId)) {
        port::mapa::cinta(&mpMapPositions->x, mNumMapPositions);
    }
}
