// GreasyCratez Chordz: small maths for the voices. SPDX-License-Identifier: MIT. Copyright (c) 2026 GreasyCratez
#pragma once
#include "cz_dsp.h"

namespace cz {

inline float exp2q(float x)                       // 2^x, good to 0.01 % (about a fifth of a cent)
{
    x = clampf(x, -60.0f, 60.0f);
    const float f = std::floor(x), r = x - f;
    union { int32_t i; float f; } u;
    u.i = ((int32_t)f + 127) << 23;
    return u.f * (1.0f + r * (0.6931472f + r * (0.2402265f + r * (0.0555041f + r * (0.0096181f + r * 0.0013333f)))));
}
inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
inline float blep(float p, float d, float id)     // the rounded corner of a saw's jump
{
    if (p < d) { const float t = p * id; return t + t - t * t - 1.0f; }
    if (p > 1.0f - d) { const float t = (p - 1.0f) * id; return t * t + t + t + 1.0f; }
    return 0.0f;
}

typedef int32_t i4 __attribute__((vector_size(16), aligned(16)));
inline v4 pick4(i4 c, v4 a, v4 b) { return (v4)((c & (i4)a) | (~c & (i4)b)); }
inline v4 sin4(v4 p)                              // sine of four phases in turns; error below -70 dB
{
    const i4 sign = (i4){ INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN };
    p -= __builtin_convertvector(__builtin_convertvector(p, i4), v4);                      // -1..1
    p = pick4(p > 0.5f, p - 1.0f, pick4(p < -0.5f, p + 1.0f, p));                          // -1/2..1/2
    const i4 s = (i4)p & sign; v4 a = (v4)((i4)p & ~sign);
    a = pick4(a > 0.25f, 0.5f - a, a) * 6.2831853f;
    const v4 y2 = a * a;
    return (v4)((i4)(a * (1.0f - y2 * (0.1666666f - y2 * (0.0083330f - y2 * 0.0001950f)))) ^ s);
}
inline v4 ramp(float p, float d) { return (v4){ p + d, p + 2 * d, p + 3 * d, p + 4 * d }; }        // the next four phases
inline float turn(float p) { return p - std::floor(p); }

}  // namespace cz
