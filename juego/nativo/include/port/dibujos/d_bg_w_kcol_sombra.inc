// El suelo bajo una sombra. El original recorría la caja a saltos de una hoja del árbol y volvía muchas veces a las mismas;
// aquí se baja por el árbol y cada hoja se mira una vez. Salen los mismos triángulos, en otro orden, que en una sombra da igual.
void dBgWKCol::ShdwDraw(cBgS_ShdwDraw *pShdw) {
    mVec3_c min, max;
    VEC3Sub(min, pShdw->GetBndP()->GetMin(), mpKCHead->mAreaMinPos);
    VEC3Sub(max, pShdw->GetBndP()->GetMax(), mpKCHead->mAreaMinPos);
    const f32 desde[3] = {min.x - 1.0f, min.y - 1.0f, min.z - 1.0f}, hasta[3] = {max.x + 1.0f, max.y + 1.0f, max.z + 1.0f};
    const u32 ancho[3] = {mAreaWidthMaskX, mAreaWidthMaskY, mAreaWidthMaskZ};
    int a[3], b[3];
    for (int i = 0; i < 3; i++) {
        a[i] = desde[i] > 0.0f ? int(desde[i]) : 0;
        b[i] = hasta[i] > 0.0f ? int(hasta[i]) : 0;
        if (b[i] > int(ancho[i])) {
            b[i] = ancho[i];
        }
        if (a[i] >= b[i]) {
            return;
        }
    }

    __attribute__((uninitialized)) u32 vistos[896];
    std::memset(vistos, 0, ((mNumPrism + 31) >> 5) * sizeof(u32));
    const auto hoja = [&](const u16 *lista) {
        while (*++lista != 0) {
            const int n = *lista;
            const u32 bit = 1u << (n & 0x1F);
            if (vistos[n >> 5] & bit) {
                continue;
            }
            vistos[n >> 5] |= bit;
            mVec3_c p, q, r;
            if (!GetTriPntCache(n, &p, &q, &r) || !pShdw->GetBndP()->CrossTriBnd(p, q, r)) {
                continue;
            }
            dBgPc code;
            GetPolyCode(n, &code);
            if (ChkShdwDrawThrough(&code)) {
                continue;
            }
            cM3dGPla pla;
            GetTriPla(n, &pla);
            cM3dGTri tri;
            tri.Set(p, q, r, &pla);
            if (ChkTimeArea(&tri)) {
                pShdw->Calc(&tri, &p, &q, &r);
            }
        }
    };
    // Una casilla de `lado` de ancho que empieza en x, y, z: una lista (negativo) u otras ocho casillas
    const auto baja = [&](const auto &otra, const u8 *bloque, int que, int lado, int x, int y, int z) -> void {
        if (que < 0) {
            hoja(reinterpret_cast<const u16 *>(bloque + (que & 0x7FFFFFFF)));
            return;
        }
        bloque += que;
        lado >>= 1;
        const int *hija = reinterpret_cast<const int *>(bloque);
        for (int i = 0; i < 8; i++) {
            const int cx = i & 1 ? x + lado : x, cy = i & 2 ? y + lado : y, cz = i & 4 ? z + lado : z;
            if (cx <= b[0] && cx + lado > a[0] && cy <= b[1] && cy + lado > a[1] && cz <= b[2] && cz + lado > a[2]) {
                otra(otra, bloque, hija[i], lado, cx, cy, cz);
            }
        }
    };
    const u8 *const raiz = reinterpret_cast<const u8 *>(mpKCHead->mpBlockData);
    const u32 s = mpKCHead->mShiftBlockWidth;
    for (int z = a[2] >> s; z <= b[2] >> s; z++) {
        for (int y = a[1] >> s; y <= b[1] >> s; y++) {
            for (int x = a[0] >> s; x <= b[0] >> s; x++) {
                const int *const casilla = reinterpret_cast<const int *>(raiz) + (z << mpKCHead->mShiftZ | y << mpKCHead->mShiftY | x);
                baja(baja, raiz, *casilla, 1 << s, x << s, y << s, z << s);
            }
        }
    }
}
