void dTeniRailProc_c::draw() {
    const native::Image *const image = port::efecto::imagen(mIsPast ? mpTexPast : mpTexPresent);
    if (image == nullptr || !port::efecto::escena()) {
        return;
    }
    const port::Riel riel;
    static const u8 sEdge[4][2] = {{1, 0}, {1, 2}, {0, 1}, {2, 1}};
    static const u8 sEnd[2][4] = {{0, 1, 2, 3}, {1, 0, 3, 2}};
    for (s32 from = 0; from < mNumSegments; from += port::Riel::kTramos) {
        const s32 num = std::min<s32>(port::Riel::kTramos, mNumSegments - from), to = from + num;
        const mVec3_c *const p = mpPositions + from * 4;
        const mVec3_c &middle = p[num / 2 * 4];
        f32 radius = 60.0f;
        for (s32 i = 0; i <= num; i++) {
            radius = std::max(radius, 60.0f + middle.distance(p[i * 4]));
        }
        if (!riel.seVe(middle, radius)) {
            continue;
        }
        const render::Surface *const surface = riel.superficie(image, false, middle, radius);
        riel.barras(surface, {p}, mpNormals + from * 4, mpTexCoords + from * 3, 3, sEdge, num);
        for (s32 e = 0; e < 2; e++) {
            const s32 last = e == 0 ? 0 : mNumSegments;
            if (last != (e == 0 ? from : to)) {
                continue;
            }
            const mVec3_c *q = mpPositions + last * 4;
            const mVec2_c *t = mpTexCoords + last * 3;
            const u8 *k = sEnd[e];
            riel.cara(surface, riel.normal(mpNormals[mNumSegments * 4 + 4 + e]), {q[k[0]], t[1]}, {q[k[1]], t[1]}, {q[k[2]], t[2]}, {q[k[3]], t[2]});
        }
    }
}
