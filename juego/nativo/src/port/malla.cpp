#include "port/malla.hpp"

#include "d/col/bg/d_bg_w.h"
#include "d/col/c/c_bg_s_chk.h"
#include "nw4r/math/math_types.h"
#include <cstdlib>
#include <cstring>

using nw4r::math::VEC3;

namespace port::malla {
const u8 *sBloques;
namespace {
// Los vértices con los que se hizo lo que la malla tiene ahora. Detrás, una marca por vértice y otra por bloque.
struct Copia {
    const cBgW *de;
    const cBgD_Vtx_t *tabla;
    VEC3 *vertices;
};
Copia sCopias[8]; // más de una solo mientras una sala deja paso a otra

void guarda(const cBgW &w) {
    for (Copia &c : sCopias) {
        if (c.de == nullptr) {
            const int n = w.mpBgd->mVtxNum;
            c.vertices = static_cast<VEC3 *>(std::malloc(n * sizeof(VEC3) + n + w.mpBgd->mBlkNum));
            if (c.vertices != nullptr) {
                c.de = &w, c.tabla = w.mpVtxTbl;
                std::memcpy(c.vertices, w.mpVtxTbl, n * sizeof(VEC3));
            }
            return;
        }
    }
}
} // namespace

bool iguales(const VEC3 *a, const VEC3 *b, int n) {
    const u32 *p = reinterpret_cast<const u32 *>(a), *q = reinterpret_cast<const u32 *>(b);
    for (n *= 3; n >= 4; n -= 4, p += 4, q += 4) {
        if (((p[0] ^ q[0]) | (p[1] ^ q[1]) | (p[2] ^ q[2]) | (p[3] ^ q[3])) != 0) {
            return false;
        }
    }
    return std::memcmp(p, q, n * sizeof(u32)) == 0;
}

void olvida(const cBgW *w) {
    for (Copia &c : sCopias) {
        if (c.de == w) {
            std::free(c.vertices);
            c = Copia();
        }
    }
}

void mueve(cBgW &w) {
    const cBgD_t &d = *w.mpBgd;
    const cBgD_Vtx_t *const v = w.mpVtxTbl;
    Copia *c = nullptr;
    for (Copia &q : sCopias) {
        if (q.de == &w) {
            c = &q;
        }
    }
    if (c == nullptr || c->tabla != v) {
        olvida(&w);
        w.CalcPlane();
        w.ClassifyPlane();
        w.MakeNodeTree();
        guarda(w);
        return;
    }
    if (iguales(c->vertices, v, d.mVtxNum)) {
        w.vt_0x3C();
        return;
    }
    u8 *const movido = reinterpret_cast<u8 *>(c->vertices + d.mVtxNum), *const bloque = movido + d.mVtxNum;
    for (int i = 0; i < d.mVtxNum; i++) {
        movido[i] = !iguales(&c->vertices[i], &v[i], 1);
        if (movido[i]) {
            c->vertices[i] = v[i];
        }
    }
    for (int b = 0; b < d.mBlkNum; b++) {
        const int fin = b + 1 < d.mBlkNum ? d.mBlkTbl[b + 1].field_0x0 : d.mTriNum;
        bloque[b] = false;
        for (int i = d.mBlkTbl[b].field_0x0; i < fin; i++) {
            const cBgD_Tri_t &t = d.mTriTbl[i];
            if (movido[t.mVtxIdx0] | movido[t.mVtxIdx1] | movido[t.mVtxIdx2]) {
                w.mpTri[i].SetupFrom3Vtx(&v[t.mVtxIdx0], &v[t.mVtxIdx1], &v[t.mVtxIdx2]);
                bloque[b] = true;
            }
        }
    }
    sBloques = bloque;
    w.ClassifyPlane();
    w.MakeNodeTree();
    sBloques = nullptr;
}
} // namespace port::malla
