#ifndef RVL_SDK_MTX_VEC_H
#define RVL_SDK_MTX_VEC_H
#include "common.h"
#include "rvl/MTX/mtx.h"

#ifdef __cplusplus
extern "C" {
#endif

// Tan cortas que la llamada costaba más que la cuenta: van dentro de quien las usa. Las sumas, en el orden de siempre: el
// procesador redondea cada producto aparte, así que el resultado es el mismo bit a bit.
static inline void PSVECAdd(const Vec *a, const Vec *b, Vec *r) { r->x = a->x + b->x; r->y = a->y + b->y; r->z = a->z + b->z; }
static inline void PSVECSubtract(const Vec *a, const Vec *b, Vec *r) { r->x = a->x - b->x; r->y = a->y - b->y; r->z = a->z - b->z; }
static inline void PSVECScale(const Vec *a, Vec *r, f32 s) { r->x = a->x * s; r->y = a->y * s; r->z = a->z * s; }
static inline f32 PSVECDotProduct(const Vec *a, const Vec *b) { return a->x * b->x + a->y * b->y + a->z * b->z; }
static inline f32 PSVECSquareMag(const Vec *a) { return PSVECDotProduct(a, a); }
static inline f32 PSVECMag(const Vec *a) { return __builtin_sqrtf(PSVECDotProduct(a, a)); }
static inline void PSVECCrossProduct(const Vec *a, const Vec *b, Vec *r) {
    const f32 x = a->y * b->z - a->z * b->y, y = a->z * b->x - a->x * b->z, z = a->x * b->y - a->y * b->x;
    r->x = x; r->y = y; r->z = z;
}
static inline f32 PSVECSquareDistance(const Vec *a, const Vec *b) {
    const f32 x = a->x - b->x, y = a->y - b->y, z = a->z - b->z;
    return x * x + y * y + z * z;
}
static inline f32 PSVECDistance(const Vec *a, const Vec *b) { return __builtin_sqrtf(PSVECSquareDistance(a, b)); }
void PSVECNormalize(const Vec *, Vec *);

#define VECAdd            PSVECAdd
#define VECSubtract       PSVECSubtract
#define VECScale          PSVECScale
#define VECNormalize      PSVECNormalize
#define VECSquareMag      PSVECSquareMag
#define VECMag            PSVECMag
#define VECDotProduct     PSVECDotProduct
#define VECCrossProduct   PSVECCrossProduct
#define VECSquareDistance PSVECSquareDistance
#define VECDistance       PSVECDistance

void C_VECHalfAngle(const Vec *, const Vec *, Vec *);
void C_VECReflect(const Vec *, const Vec *, Vec *);

#define VECHalfAngle      C_VECHalfAngle
#define VECReflect        C_VECReflect

#ifdef __cplusplus
}
#endif
#endif
