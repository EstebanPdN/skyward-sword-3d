// Goes before every game source when it is compiled for the 3DS (devkitARM).
#ifndef SW_COMPAT_H
#define SW_COMPAT_H
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <wchar.h>
#include <float.h>
#include <limits.h>
#include <ctype.h>

#if __cplusplus < 201103L
#define decltype __typeof__
#endif
#define __va_list_struct va_list

typedef float __vec2x32float__; // Both halves only live inside one block of assembly

// Metrowerks' names for the Wii's instructions.
static inline int __abs(int x) { return x < 0 ? -x : x; }
static inline int __cntlzw(unsigned long x) { return x ? __builtin_clzl(x) : 32; }
static inline float __fres(float x) { return 1.0f / x; }
static inline double __fabs(double x) { return __builtin_fabs(x); }
static inline float __fabsf(float x) { return __builtin_fabsf(x); }
static inline float __frsqrte(float x) { return 1.0f / __builtin_sqrtf(x); }
static inline float __fsel(float x, float a, float b) { return x >= 0.0f ? a : b; }

#ifndef DEG_TO_RAD
#define DEG_TO_RAD(x) ((x) * 0.017453292f)
#endif

// A quantised store: towards zero, and never past the ends.
template <class T> inline T sw_cuantiza(float x) {
    const float low = T(-1) < T(0) ? (sizeof(T) == 1 ? -128.0f : -32768.0f) : 0.0f;
    const float high = T(-1) < T(0) ? (sizeof(T) == 1 ? 127.0f : 32767.0f) : (sizeof(T) == 1 ? 255.0f : 65535.0f);
    return T(x <= low ? low : x >= high ? high : x);
}

// The game's va_start does not look at the parameter's name, and some do not exist.
#undef va_start
#define va_start(list, last) __builtin_va_start(list, 0)
#undef va_end
#define va_end(list) ((void)0)

#define stricmp strcasecmp
#include <strings.h>

namespace std {
using ::ldexpf; using ::fabsf; using ::sinf; using ::cosf; using ::tanf; using ::sqrtf; using ::atan2f; using ::acosf; using ::asinf; using ::floorf; using ::ceilf; using ::fmodf; using ::modff; using ::powf;
}
#endif
