// Desde port/juego: c++ -std=gnu++11 -w -fpermissive -O2 -DNON_MATCHING -Dregister= -include compat.h -I ../build/juego/gen/include -I ../../ss/include pruebas/mtx.cpp sistema/mtx.cpp -o /tmp/prueba && /tmp/prueba
// Runs on the Mac: c++ with the game's headers. Checks the matrices against their meaning, and results over operands.
#include "rvl/MTX.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad, all;
static void near_(const char *what, double a, double b, double e = 1e-3) { ++all; if (!(fabs(a - b) <= e * (1 + fabs(b)))) { ++bad; if (bad < 20) printf("MAL %s: %g, debía ser %g\n", what, a, b); } }
static f32 r(f32 s = 10) { return s * (2.0f * rand() / (f32)RAND_MAX - 1); }
static void same(const char *w, const Mtx a, const Mtx b, double e = 1e-3) { for (int i = 0; i < 12; ++i) near_(w, a[0][i], b[0][i], e); }
int main() {
    for (int n = 0; n < 2000; ++n) {
        Mtx a, b, c, d, id; Vec v = {r(), r(), r()}, w = {r(), r(), r()}, p, q; Quaternion k = {r(1), r(1), r(1), r(1)}, l = {r(1), r(1), r(1), r(1)}, o;
        for (int i = 0; i < 12; ++i) a[0][i] = r(2), b[0][i] = r(2);
        PSMTXIdentity(id);
        PSMTXConcat(a, b, c); PSMTXMultVec(b, &v, &p); PSMTXMultVec(a, &p, &p); PSMTXMultVec(c, &v, &q);
        near_("concat", p.x, q.x); near_("concat", p.y, q.y); near_("concat", p.z, q.z);
        PSMTXCopy(a, d); PSMTXConcat(d, b, d); same("concat sobre a", d, c); PSMTXCopy(b, d); PSMTXConcat(a, d, d); same("concat sobre b", d, c);
        const double det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
        if (fabs(det) > 0.5) {
            if (!PSMTXInverse(a, c)) ++bad;
            PSMTXConcat(a, c, d); same("inversa", d, id, 2e-3); PSMTXCopy(a, d); PSMTXInverse(d, d); same("inversa sobre sí", d, c);
            Mtx t; PSMTXInvXpose(a, d); PSMTXTranspose(c, t); same("inversa traspuesta", d, t);
        }
        PSQUATNormalize(&k, &k); PSQUATNormalize(&l, &l); PSMTXQuat(a, &k); PSMTXQuat(b, &l); PSMTXConcat(a, b, c); PSQUATMultiply(&k, &l, &o); PSMTXQuat(d, &o); same("cuaterniones", d, c);
        C_QUATMtx(&o, a); PSMTXQuat(d, &o); same("matriz a cuaternión", d, a);
        C_QUATSlerp(&k, &l, &o, 0); near_("slerp 0", o.x, k.x); C_QUATSlerp(&k, &l, &o, 1); near_("slerp 1", fabs(o.x), fabs(l.x)); C_QUATSlerp(&k, &l, &o, 0.3f); near_("slerp largo", o.x * o.x + o.y * o.y + o.z * o.z + o.w * o.w, 1);
        const f32 g = r(3); Vec x = {1, 0, 0}, y = {0, 1, 0}, z = {0, 0, 1};
        PSMTXRotRad(a, 'x', g); PSMTXRotAxisRad(b, &x, g); same("giro x", a, b); PSMTXRotRad(a, 'Y', g); PSMTXRotAxisRad(b, &y, g); same("giro y", a, b); PSMTXRotRad(a, 'z', g); PSMTXRotAxisRad(b, &z, g); same("giro z", a, b);
        C_MTXLookAt(a, &v, &y, &w); PSMTXMultVec(a, &v, &p); near_("ojo", p.x, 0, 1e-2); near_("ojo", p.z, 0, 1e-2); PSMTXMultVec(a, &w, &p); near_("mira", p.x, 0, 1e-2); near_("mira", p.y, 0, 1e-2); near_("mira", p.z, -PSVECDistance(&v, &w), 1e-2);
        PSVECCrossProduct(&v, &w, &p); near_("cruz", PSVECDotProduct(&p, &v) / 100, 0, 1e-2); q = v; PSVECCrossProduct(&q, &w, &q); near_("cruz sobre a", q.y, p.y);
    }
    Mtx44 f; C_MTXPerspective(f, 60, 1.6f, 1, 100); near_("cerca", (f[2][2] * -1 + f[2][3]) / 1, -1); near_("lejos", (f[2][2] * -100 + f[2][3]) / 100, 0);
    C_MTXOrtho(f, 10, -10, -20, 20, 0, 50); near_("ortho", f[0][0] * 20 + f[0][3], 1); near_("ortho", f[1][1] * 10 + f[1][3], 1);
    printf("%d comprobaciones, %d mal\n", all, bad); return bad != 0;
}
