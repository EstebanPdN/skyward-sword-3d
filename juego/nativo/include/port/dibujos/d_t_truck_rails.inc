// Los dos carriles, la tabla de debajo y las traviesas, a trozos.
void dTruckRailProc_c::drawOpa() {
    const native::Image *const rail = port::efecto::imagen(mpTexRail), *const board = port::efecto::imagen(mpTexBoard);
    if (rail == nullptr || board == nullptr || !port::efecto::escena()) {
        return;
    }
    const port::Riel riel;
    static const u8 sEdge[4][2] = {{1, 0}, {1, 0}, {1, 0}, {1, 0}};
    static const u8 sEnd[2][4] = {{0, 1, 2, 3}, {1, 0, 3, 2}};
    // Una traviesa es una caja de 100 x 5 x 20. La cara de abajo no se ve nunca.
    static const f32 sCorner[8][3] = {
        {-50.0f, -10.0f, -10.0f}, {-50.0f, -10.0f, 10.0f}, {50.0f, -10.0f, 10.0f}, {50.0f, -10.0f, -10.0f},
        {-50.0f, -15.0f, -10.0f}, {-50.0f, -15.0f, 10.0f}, {50.0f, -15.0f, 10.0f}, {50.0f, -15.0f, -10.0f},
    };
    static const u8 sFace[5][4] = {{1, 5, 4, 0}, {3, 7, 6, 2}, {3, 2, 1, 0}, {0, 4, 7, 3}, {2, 6, 5, 1}};
    static const s8 sNormal[5][2] = {{0, -1}, {0, 1}, {1, 1}, {2, -1}, {2, 1}}; // Eje y sentido
    static const mVec2_c sTexCoord[4] = {mVec2_c(0.0f, 0.0f), mVec2_c(0.0f, 1.0f), mVec2_c(1.0f, 1.0f), mVec2_c(1.0f, 0.0f)};
    for (s32 from = 0; from < mNumSegments; from += port::Riel::kTramos) {
        const s32 num = std::min<s32>(port::Riel::kTramos, mNumSegments - from), to = from + num;
        const mVec3_c &middle = mpBoardPositions[(from + num / 2) * 2];
        const f32 radius = 195.0f * (num / 2 + 1) + 60.0f; // Las juntas están a 195 unas de otras, medidas por el camino
        if (!riel.seVe(middle, radius)) {
            continue;
        }
        const render::Surface *const pRail = riel.superficie(rail, true, middle, radius), *const pBoard = riel.superficie(board, true, middle, radius);
        const mVec3_c *const left = mpPositionsL + from * 4, *const right = mpPositionsR + from * 4;
        riel.barras(pRail, {left, right}, mpNormals + from * 4, mpTexCoords + from * 2, 2, sEdge, num);
        for (s32 e = 0; e < 2; e++) {
            const s32 joint = e == 0 ? 0 : mNumSegments;
            if (joint != (e == 0 ? from : to)) {
                continue;
            }
            const u8 *k = sEnd[e];
            const port::Riel::Normal n = riel.normal(mpNormals[mNumSegments * 4 + 4 + e]);
            for (const mVec3_c *side : {mpPositionsL, mpPositionsR}) {
                const mVec3_c *p = side + joint * 4;
                riel.cara(pRail, n, {p[k[0]], mpTexCoords[0]}, {p[k[1]], mpTexCoords[2]}, {p[k[2]], mpTexCoords[1]}, {p[k[3]], mpTexCoords[3]});
            }
        }
        riel.cinta(pBoard, mpBoardPositions + from * 2, mpNormals + from * 4, mpBoardTexCoords + from * 2, num);
        if (!mDrawSleepers || port::efecto::hondo(middle) > 4000.0f + radius) {
            continue;
        }
        for (s32 i = from; i < to + (to == mNumSegments); i++) {
            const auto &m = mpMtx[i].m;
            if (!riel.seVe(mVec3_c(m[0][3], m[1][3], m[2][3]), 60.0f, 4000.0f)) {
                continue;
            }
            mVec3_c p[8];
            for (s32 k = 0; k < 8; k++) {
                p[k] = mVec3_c(sCorner[k][0], sCorner[k][1], sCorner[k][2]);
                mpMtx[i].multVec(p[k], p[k]);
            }
            for (s32 f = 0; f < 5; f++) {
                const s32 axis = sNormal[f][0];
                const u8 *k = sFace[f];
                riel.cara(pBoard, riel.normal(mVec3_c(m[0][axis], m[1][axis], m[2][axis]), sNormal[f][1]), {p[k[0]], sTexCoord[0]}, {p[k[1]], sTexCoord[1]}, {p[k[2]], sTexCoord[2]}, {p[k[3]], sTexCoord[3]});
            }
        }
    }
}
