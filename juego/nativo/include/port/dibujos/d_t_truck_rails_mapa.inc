#include "port/mapa.hpp"

void dTruckRailProc_c::Draw(int roomId, mMtx_c *pMtx, bool, int) {
    dBgS::GetInstance()->SetupMapGX(pMtx);
    if (dBgS::GetInstance()->SetupMapMaterial(16, true, roomId)) {
        port::mapa::cinta(&mpMapPositions->x, mNumBoardPositions);
    }
}
