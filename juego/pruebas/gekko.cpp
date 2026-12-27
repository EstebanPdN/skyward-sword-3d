// Desde port/juego: c++ -std=gnu++11 -w -fpermissive -O2 -DNON_MATCHING -Dregister= -include compat.h -I ../build/juego/gen/include -I ../../ss/include pruebas/gekko.cpp sistema/mtx.cpp ../build/juego/gen/src/nw4r/math/{math_types,math_triangular,math_arithmetic}.cpp -o /tmp/prueba && /tmp/prueba
// Runs on the Mac: what gekko.py made of the Wii's assembly, against the plain meaning.
#include "nw4r/math.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
using namespace nw4r::math;
static int bad, all;
static void near_(const char *w, double a, double b, double e = 1e-3) { ++all; if (!(fabs(a - b) <= e * (1 + fabs(b)))) { ++bad; if (bad < 30) printf("MAL %s: %g, debía ser %g\n", w, a, b); } }
static f32 r(f32 s = 10) { return s * (2.0f * rand() / (f32)RAND_MAX - 1); }
static void v3(const char *w, const VEC3 &a, double x, double y, double z) { near_(w, a.x, x); near_(w, a.y, y); near_(w, a.z, z); }
int main() {
    for (int n = 0; n < 5000; ++n) {
        VEC3 a(r(), r(), r()), b(r(), r(), r()), o; const f32 t = r(1), s = r(3);
        VEC3Add(&o, &a, &b); v3("VEC3Add", o, a.x + b.x, a.y + b.y, a.z + b.z);
        VEC3Sub(&o, &a, &b); v3("VEC3Sub", o, a.x - b.x, a.y - b.y, a.z - b.z);
        VEC3Scale(&o, &a, s); v3("VEC3Scale", o, a.x * s, a.y * s, a.z * s);
        VEC3Lerp(&o, &a, &b, t); v3("VEC3Lerp", o, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
        near_("VEC3Dot", VEC3Dot(&a, &b), a.x * b.x + a.y * b.y + a.z * b.z); near_("VEC3LenSq", VEC3LenSq(&a), a.x * a.x + a.y * a.y + a.z * a.z);
        VEC3Maximize(&o, &a, &b); v3("VEC3Maximize", o, fmax(a.x, b.x), fmax(a.y, b.y), fmax(a.z, b.z)); VEC3Minimize(&o, &a, &b); v3("VEC3Minimize", o, fmin(a.x, b.x), fmin(a.y, b.y), fmin(a.z, b.z));
        near_("FInv", FInv(s), 1.0 / s); near_("FAbs", FAbs(s), fabs(s)); near_("FSelect", FSelect(s, 1, 2), s >= 0 ? 1 : 2); near_("FSqrt", FSqrt(fabsf(s)), sqrt(fabs(s)));
        near_("U16ToF32", U16ToF32(n * 13), (u16)(n * 13)); near_("F32ToU16", F32ToU16(s * 1000), s <= 0 ? 0 : (int)(s * 1000), 1e-9); near_("F32ToS16", F32ToS16(s * 20000), fmin(32767, fmax(-32768, (int)(s * 20000))), 1e-9);
        const f32 g = r(500); f32 si, co; SinCosFIdx(&si, &co, g); near_("SinCosFIdx sin", si, sin(g * M_PI / 128), 2e-3); near_("SinCosFIdx cos", co, cos(g * M_PI / 128), 2e-3); near_("SinFIdx", SinFIdx(g), sin(g * M_PI / 128), 2e-3); near_("CosFIdx", CosFIdx(g), cos(g * M_PI / 128), 2e-3);
        MTX34 m, q, p; for (int i = 0; i < 12; ++i) (&m._00)[i] = r(2);
        VEC3 u, w; MTX34Scale(&q, &m, &a); VEC3 k(a.x * b.x, a.y * b.y, a.z * b.z); PSMTXMultVec(q, b, u); PSMTXMultVec(m, k, w); v3("MTX34Scale", u, w.x, w.y, w.z);
        MTX34Trans(&q, &m, &a); VEC3 c(a.x + b.x, a.y + b.y, a.z + b.z); PSMTXMultVec(q, b, u); PSMTXMultVec(m, c, w); v3("MTX34Trans", u, w.x, w.y, w.z);
        const f32 dx = r(200), dy = r(200), dz = r(200); Mtx x, y, z, e; MTX34RotXYZDeg(&q, dx, dy, dz); const f32 d = M_PI / 180; PSMTXRotRad(x, 'x', dx * d); PSMTXRotRad(y, 'y', dy * d); PSMTXRotRad(z, 'z', dz * d); PSMTXConcat(z, y, e); PSMTXConcat(e, x, e);
        for (int i = 0; i < 12; ++i) near_("MTX34RotXYZDeg", (&q._00)[i], e[0][i], 3e-3);
        MTX33 m3; MTX34ToMTX33(&m3, &m); near_("MTX34ToMTX33", m3._12, m._12); near_("MTX34ToMTX33", m3._20, m._20); MTX34Zero(&p); near_("MTX34Zero", p._23, 0); MTX33Identity(&m3); near_("MTX33Identity", m3._00 + m3._11 + m3._22 - m3._01 - m3._12 - m3._20, 3);
    }
    printf("%d comprobaciones, %d mal\n", all, bad); return bad != 0;
}
