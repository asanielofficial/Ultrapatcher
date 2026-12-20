// Small fixes so CAPS builds with MinGW and Apple clang. Force-included with -include.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <math.h>

#ifdef _WIN32
typedef int8_t __int8_t;
typedef uint8_t __uint8_t;
typedef int16_t __int16_t;
typedef uint16_t __uint16_t;
typedef int32_t __int32_t;
typedef uint32_t __uint32_t;
typedef int64_t __int64_t;
typedef uint64_t __uint64_t;

// Windows has no random(); rand() only gives 15 bits.
static inline long random (void) { return (((long) rand() << 15) ^ (long) rand()) & 0x7fffffffL; }
static inline void srandom (unsigned s) { srand (s); }
#endif

// exp10 is a GNU extension.
#if defined(_WIN32) || defined(__APPLE__)
static inline float caps_exp10f (float x) { return expf (x * 2.30258509299404568402f); }
static inline double caps_exp10 (double x) { return exp (x * 2.30258509299404568402); }
#define exp10f caps_exp10f
#define exp10 caps_exp10
#endif
