// The Wii library's matrices and vectors (rvl/MTX), in plain C. Any result may lie over an operand, as on the Wii.
#include "rvl/MTX.h"

#include <math.h>
#include <string.h>

namespace {
const f32 kHalfDegree = 0.008726646f;
inline void row(f32 *r, f32 a, f32 b, f32 c, f32 d) { r[0] = a; r[1] = b; r[2] = c; r[3] = d; }
inline f32 dot(const Vec *a, const Vec *b) { return a->x * b->x + a->y * b->y + a->z * b->z; }
} // namespace

extern "C" {

// ---- Vectors ----

void PSVECNormalize(const Vec *a, Vec *r) { PSVECScale(a, r, 1.0f / sqrtf(dot(a, a))); }
void C_VECHalfAngle(const Vec *a, const Vec *b, Vec *half) {
    Vec p, q;
    PSVECScale(a, &p, -1.0f / PSVECMag(a));
    PSVECScale(b, &q, -1.0f / PSVECMag(b));
    PSVECAdd(&p, &q, half);
    if (dot(half, half) > 0.0f) PSVECNormalize(half, half);
}
void C_VECReflect(const Vec *in, const Vec *normal, Vec *r) {
    Vec i, n;
    PSVECScale(in, &i, -1.0f / PSVECMag(in));
    PSVECNormalize(normal, &n);
    const f32 c = 2.0f * dot(&i, &n);
    r->x = n.x * c - i.x; r->y = n.y * c - i.y; r->z = n.z * c - i.z;
    PSVECNormalize(r, r);
}

// ---- 3 x 4 matrices ----

void PSMTXIdentity(Mtx m) { row(m[0], 1, 0, 0, 0); row(m[1], 0, 1, 0, 0); row(m[2], 0, 0, 1, 0); }
// a b, each number x b0 + y b1 + z b2 in that order. By hand, because a result can only be used eight cycles after its
// instruction and here twelve others lie between. All is read before the first word is written: r may be a or b.
__attribute__((naked, no_profile_instrument_function)) void PSMTXConcat(const Mtx, const Mtx, Mtx) {
    __asm__("vpush {d8-d15}\n" // Not asm: common.h makes that word disappear
        "vldmia r1!, {s12-s19}\n"     // The first two rows of b
        "vldmia r0, {s20-s31}\n"
        "vmul.f32 s0, s20, s12\n vmul.f32 s1, s20, s13\n vmul.f32 s2, s20, s14\n vmul.f32 s3, s20, s15\n"
        "vmul.f32 s4, s24, s12\n vmul.f32 s5, s24, s13\n vmul.f32 s6, s24, s14\n vmul.f32 s7, s24, s15\n"
        "vmul.f32 s8, s28, s12\n vmul.f32 s9, s28, s13\n vmul.f32 s10, s28, s14\n vmul.f32 s11, s28, s15\n"
        "vldmia r1, {s12-s15}\n"      // The third
        "vmla.f32 s0, s21, s16\n vmla.f32 s1, s21, s17\n vmla.f32 s2, s21, s18\n vmla.f32 s3, s21, s19\n"
        "vmla.f32 s4, s25, s16\n vmla.f32 s5, s25, s17\n vmla.f32 s6, s25, s18\n vmla.f32 s7, s25, s19\n"
        "vmla.f32 s8, s29, s16\n vmla.f32 s9, s29, s17\n vmla.f32 s10, s29, s18\n vmla.f32 s11, s29, s19\n"
        "vmla.f32 s0, s22, s12\n vmla.f32 s1, s22, s13\n vmla.f32 s2, s22, s14\n vmla.f32 s3, s22, s15\n"
        "vmla.f32 s4, s26, s12\n vmla.f32 s5, s26, s13\n vmla.f32 s6, s26, s14\n vmla.f32 s7, s26, s15\n"
        "vmla.f32 s8, s30, s12\n vmla.f32 s9, s30, s13\n vmla.f32 s10, s30, s14\n vmla.f32 s11, s30, s15\n"
        "vadd.f32 s3, s3, s23\n vadd.f32 s7, s7, s27\n vadd.f32 s11, s11, s31\n"
        "vpop {d8-d15}\n"
        "vstmia r2, {s0-s11}\n"
        "bx lr");
}
void PSMTXConcatArray(const Mtx a, const Mtx from, Mtx to, u32 count) {
    const Mtx *b = reinterpret_cast<const Mtx *>(from);
    Mtx *r = reinterpret_cast<Mtx *>(to);
    for (u32 i = 0; i < count; ++i) PSMTXConcat(a, b[i], r[i]);
}
void PSMTXTranspose(const Mtx a, Mtx r) {
    Mtx t;
    for (int i = 0; i < 3; ++i) row(t[i], a[0][i], a[1][i], a[2][i], 0);
    memcpy(r, t, sizeof t);
}
// The adjugate over the determinant; 0 when there is none.
static bool cofactors(const Mtx a, f32 (&c)[3][3]) {
    c[0][0] = a[1][1] * a[2][2] - a[1][2] * a[2][1]; c[0][1] = a[1][2] * a[2][0] - a[1][0] * a[2][2]; c[0][2] = a[1][0] * a[2][1] - a[1][1] * a[2][0];
    c[1][0] = a[0][2] * a[2][1] - a[0][1] * a[2][2]; c[1][1] = a[0][0] * a[2][2] - a[0][2] * a[2][0]; c[1][2] = a[0][1] * a[2][0] - a[0][0] * a[2][1];
    c[2][0] = a[0][1] * a[1][2] - a[0][2] * a[1][1]; c[2][1] = a[0][2] * a[1][0] - a[0][0] * a[1][2]; c[2][2] = a[0][0] * a[1][1] - a[0][1] * a[1][0];
    const f32 d = a[0][0] * c[0][0] + a[0][1] * c[0][1] + a[0][2] * c[0][2];
    if (d == 0.0f) return false;
    const f32 k = 1.0f / d;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) c[i][j] *= k;
    return true;
}
u32 PSMTXInverse(const Mtx a, Mtx r) {
    f32 c[3][3];
    if (!cofactors(a, c)) return 0;
    const f32 x = a[0][3], y = a[1][3], z = a[2][3];
    for (int i = 0; i < 3; ++i) row(r[i], c[0][i], c[1][i], c[2][i], -(c[0][i] * x + c[1][i] * y + c[2][i] * z));
    return 1;
}
u32 PSMTXInvXpose(const Mtx a, Mtx r) {
    f32 c[3][3];
    if (!cofactors(a, c)) return 0;
    for (int i = 0; i < 3; ++i) row(r[i], c[i][0], c[i][1], c[i][2], 0);
    return 1;
}
void PSMTXRotTrig(Mtx m, char axis, f32 s, f32 c) {
    PSMTXIdentity(m);
    switch (axis | 0x20) {
    case 'x': m[1][1] = c; m[1][2] = -s; m[2][1] = s; m[2][2] = c; break;
    case 'y': m[0][0] = c; m[0][2] = s; m[2][0] = -s; m[2][2] = c; break;
    case 'z': m[0][0] = c; m[0][1] = -s; m[1][0] = s; m[1][1] = c; break;
    }
}
void PSMTXRotRad(Mtx m, char axis, f32 a) { PSMTXRotTrig(m, axis, sinf(a), cosf(a)); }
void C_MTXRotAxisRad(Mtx m, const Vec *axis, f32 a) {
    Vec v;
    const f32 s = sinf(a), c = cosf(a), t = 1.0f - c;
    PSVECNormalize(axis, &v);
    row(m[0], t * v.x * v.x + c, t * v.x * v.y - s * v.z, t * v.x * v.z + s * v.y, 0);
    row(m[1], t * v.x * v.y + s * v.z, t * v.y * v.y + c, t * v.y * v.z - s * v.x, 0);
    row(m[2], t * v.x * v.z - s * v.y, t * v.y * v.z + s * v.x, t * v.z * v.z + c, 0);
}
void PSMTXRotAxisRad(Mtx m, const Vec *axis, f32 a) { C_MTXRotAxisRad(m, axis, a); }
void PSMTXTrans(Mtx m, f32 x, f32 y, f32 z) { row(m[0], 1, 0, 0, x); row(m[1], 0, 1, 0, y); row(m[2], 0, 0, 1, z); }
void PSMTXTransApply(const Mtx a, Mtx r, f32 x, f32 y, f32 z) { PSMTXCopy(a, r); r[0][3] += x; r[1][3] += y; r[2][3] += z; }
void PSMTXScale(Mtx m, f32 x, f32 y, f32 z) { row(m[0], x, 0, 0, 0); row(m[1], 0, y, 0, 0); row(m[2], 0, 0, z, 0); }
void PSMTXScaleApply(const Mtx a, Mtx r, f32 x, f32 y, f32 z) {
    for (int j = 0; j < 4; ++j) r[0][j] = a[0][j] * x, r[1][j] = a[1][j] * y, r[2][j] = a[2][j] * z;
}
void PSMTXQuat(Mtx m, const Quaternion *q) {
    const f32 s = 2.0f / (q->x * q->x + q->y * q->y + q->z * q->z + q->w * q->w);
    const f32 xs = q->x * s, ys = q->y * s, zs = q->z * s, wx = q->w * xs, wy = q->w * ys, wz = q->w * zs;
    const f32 xx = q->x * xs, xy = q->x * ys, xz = q->x * zs, yy = q->y * ys, yz = q->y * zs, zz = q->z * zs;
    row(m[0], 1.0f - (yy + zz), xy - wz, xz + wy, 0);
    row(m[1], xy + wz, 1.0f - (xx + zz), yz - wx, 0);
    row(m[2], xz - wy, yz + wx, 1.0f - (xx + yy), 0);
}
void C_MTXLookAt(Mtx m, const Vec *eye, const Vec *up, const Vec *target) {
    Vec z, x, y;
    PSVECSubtract(eye, target, &z); PSVECNormalize(&z, &z);
    PSVECCrossProduct(up, &z, &x); PSVECNormalize(&x, &x);
    PSVECCrossProduct(&z, &x, &y);
    row(m[0], x.x, x.y, x.z, -dot(eye, &x)); row(m[1], y.x, y.y, y.z, -dot(eye, &y)); row(m[2], z.x, z.y, z.z, -dot(eye, &z));
}
void C_MTXLightFrustum(Mtx m, f32 t, f32 b, f32 l, f32 r, f32 n, f32 sizeS, f32 sizeT, f32 placeS, f32 placeT) {
    const f32 w = 1.0f / (r - l), h = 1.0f / (t - b);
    row(m[0], 2.0f * n * w * sizeS, 0, (r + l) * w * sizeS - placeS, 0);
    row(m[1], 0, 2.0f * n * h * sizeT, (t + b) * h * sizeT - placeT, 0);
    row(m[2], 0, 0, -1, 0);
}
void C_MTXLightPerspective(Mtx m, f32 fov, f32 aspect, f32 sizeS, f32 sizeT, f32 placeS, f32 placeT) {
    const f32 c = 1.0f / tanf(fov * kHalfDegree);
    row(m[0], c / aspect * sizeS, 0, -placeS, 0); row(m[1], 0, c * sizeT, -placeT, 0); row(m[2], 0, 0, -1, 0);
}
void C_MTXLightOrtho(Mtx m, f32 t, f32 b, f32 l, f32 r, f32 sizeS, f32 sizeT, f32 placeS, f32 placeT) {
    const f32 w = 1.0f / (r - l), h = 1.0f / (t - b);
    row(m[0], 2.0f * w * sizeS, 0, 0, -(r + l) * w * sizeS + placeS);
    row(m[1], 0, 2.0f * h * sizeT, 0, -(t + b) * h * sizeT + placeT);
    row(m[2], 0, 0, 0, 1);
}

// ---- Vectors through matrices ----

void PSMTXMultVec(const Mtx m, const Vec *v, Vec *r) {
    const f32 x = v->x, y = v->y, z = v->z;
    r->x = m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3];
    r->y = m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3];
    r->z = m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3];
}
void PSMTXMultVecSR(const Mtx m, const Vec *v, Vec *r) {
    const f32 x = v->x, y = v->y, z = v->z;
    r->x = m[0][0] * x + m[0][1] * y + m[0][2] * z;
    r->y = m[1][0] * x + m[1][1] * y + m[1][2] * z;
    r->z = m[2][0] * x + m[2][1] * y + m[2][2] * z;
}
void PSMTXMultVecArray(const Mtx m, const Vec *v, Vec *r, u32 n) { for (u32 i = 0; i < n; ++i) PSMTXMultVec(m, v + i, r + i); }
void PSMTXMultVecArraySR(const Mtx m, const Vec *v, Vec *r, u32 n) { for (u32 i = 0; i < n; ++i) PSMTXMultVecSR(m, v + i, r + i); }

// ---- 4 x 4: depth from -w at the near plane to 0 at the far one ----

void C_MTXFrustum(Mtx44 m, f32 t, f32 b, f32 l, f32 r, f32 n, f32 f) {
    const f32 w = 1.0f / (r - l), h = 1.0f / (t - b), d = 1.0f / (f - n);
    row(m[0], 2.0f * n * w, 0, (r + l) * w, 0); row(m[1], 0, 2.0f * n * h, (t + b) * h, 0);
    row(m[2], 0, 0, -n * d, -(f * n) * d); row(m[3], 0, 0, -1, 0);
}
void C_MTXPerspective(Mtx44 m, f32 fov, f32 aspect, f32 n, f32 f) {
    const f32 c = 1.0f / tanf(fov * kHalfDegree), d = 1.0f / (f - n);
    row(m[0], c / aspect, 0, 0, 0); row(m[1], 0, c, 0, 0); row(m[2], 0, 0, -n * d, -(f * n) * d); row(m[3], 0, 0, -1, 0);
}
void C_MTXOrtho(Mtx44 m, f32 t, f32 b, f32 l, f32 r, f32 n, f32 f) {
    const f32 w = 1.0f / (r - l), h = 1.0f / (t - b), d = 1.0f / (f - n);
    row(m[0], 2.0f * w, 0, 0, -(r + l) * w); row(m[1], 0, 2.0f * h, 0, -(t + b) * h);
    row(m[2], 0, 0, -d, -f * d); row(m[3], 0, 0, 0, 1);
}

// ---- Quaternions ----

void PSQUATMultiply(const Quaternion *a, const Quaternion *b, Quaternion *r) {
    Quaternion t;
    t.w = a->w * b->w - a->x * b->x - a->y * b->y - a->z * b->z;
    t.x = a->w * b->x + a->x * b->w + a->y * b->z - a->z * b->y;
    t.y = a->w * b->y + a->y * b->w + a->z * b->x - a->x * b->z;
    t.z = a->w * b->z + a->z * b->w + a->x * b->y - a->y * b->x;
    *r = t;
}
void PSQUATNormalize(const Quaternion *a, Quaternion *r) {
    const f32 m = a->x * a->x + a->y * a->y + a->z * a->z + a->w * a->w;
    const f32 k = m >= 0.00001f ? 1.0f / sqrtf(m) : 0.0f;
    r->x = a->x * k; r->y = a->y * k; r->z = a->z * k; r->w = a->w * k;
}
void C_QUATMtx(Quaternion *r, const Mtx m) {
    const f32 trace = m[0][0] + m[1][1] + m[2][2];
    if (trace > 0.0f) {
        const f32 s = sqrtf(trace + 1.0f), k = 0.5f / s;
        r->w = s * 0.5f; r->x = (m[2][1] - m[1][2]) * k; r->y = (m[0][2] - m[2][0]) * k; r->z = (m[1][0] - m[0][1]) * k;
        return;
    }
    static const int next[3] = {1, 2, 0};
    int i = m[1][1] > m[0][0] ? 1 : 0;
    if (m[2][2] > m[i][i]) i = 2;
    const int j = next[i], k = next[j];
    f32 q[3], s = sqrtf(m[i][i] - (m[j][j] + m[k][k]) + 1.0f);
    q[i] = s * 0.5f;
    if (s != 0.0f) s = 0.5f / s;
    r->w = (m[k][j] - m[j][k]) * s;
    q[j] = (m[i][j] + m[j][i]) * s; q[k] = (m[i][k] + m[k][i]) * s;
    r->x = q[0]; r->y = q[1]; r->z = q[2];
}
void C_QUATSlerp(const Quaternion *a, const Quaternion *b, Quaternion *r, f32 t) {
    f32 c = a->x * b->x + a->y * b->y + a->z * b->z + a->w * b->w, sign = 1.0f, u, v;
    if (c < 0.0f) c = -c, sign = -1.0f;
    if (c <= 0.99999f) {
        const f32 angle = acosf(c), s = 1.0f / sinf(angle);
        u = sinf((1.0f - t) * angle) * s; v = sinf(t * angle) * s;
    } else u = 1.0f - t, v = t;
    v *= sign;
    r->x = u * a->x + v * b->x; r->y = u * a->y + v * b->y; r->z = u * a->z + v * b->z; r->w = u * a->w + v * b->w;
}

} // extern "C"
