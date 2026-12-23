// GreasyCratez Chordz: small DSP parts. SPDX-License-Identifier: MIT. Copyright (c) 2026 GreasyCratez
// (Biquad, Valve, Reverb and Rotor come from our own Drawbarz.)
#pragma once
#include "mpc_plugin.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace cz {

constexpr int TICK = 16;                          // samples between looks at the slow things
constexpr float kPi = 3.14159265358979f;

inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float sat(float x) { return clampf(x, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float dB(float x) { return std::pow(10.0f, x * 0.05f); }
inline float onePole(float hz, float sr) { return 1.0f - std::exp(-2.0f * kPi * std::min(hz, 0.45f * sr) / sr); }
inline float timeCoef(float s, float sr) { return 1.0f - std::exp(-1.0f / (std::max(s, 1e-5f) * sr)); }

struct Rng {
    uint32_t s = 0x2545F491u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    float bi() { return 2.0f * uni() - 1.0f; }
};

typedef float v4 __attribute__((vector_size(16), aligned(16)));
inline v4 splat(float x) { return (v4){ x, x, x, x }; }
inline v4 recip(v4 x)
{
#if defined(__ARM_NEON)                           // 32-bit NEON has no divide: estimate + two Newton steps
    const float32x4_t a = (float32x4_t)x;
    float32x4_t r = vrecpeq_f32(a);
    r = vmulq_f32(r, vrecpsq_f32(a, r));
    r = vmulq_f32(r, vrecpsq_f32(a, r));
    return (v4)r;
#else
    return splat(1.0f) / x;
#endif
}

// sine of a phase in turns (any size that fits an int), good to about 0.001: for slow oscillators
inline float sinT(float t)
{
    t -= std::floor(t);
    const float x = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t;          // -1..1 triangle, a quarter turn late
    const float y = x * (1.5707963f - x * x * (0.6459641f - x * x * (0.0796926f - x * x * 0.0046818f)));
    return y;                                                              // = -cos(2 pi t)
}

inline float shape(float x)                       // close to tanh, no libm
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline float hermite(const float* b, int mask, int w, float d)       // d samples ago, d >= 1; w is the newest sample
{
    const int di = (int)d;
    const float f = d - (float)di;
    const int i0 = w - di;
    const float xm1 = b[(i0 + 1) & mask], x0 = b[i0 & mask], x1 = b[(i0 - 1) & mask], x2 = b[(i0 - 2) & mask];
    const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}
inline float linear(const float* b, int mask, int w, float d)
{
    const int di = (int)d;
    const float f = d - (float)di;
    const float x0 = b[(w - di) & mask], x1 = b[(w - di - 1) & mask];
    return x0 + f * (x1 - x0);
}

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void clear() { z1 = z2 = 0; }
    float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void same(const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    void lowpass(float hz, float q, float sr)
    {
        const float w = 2.0f * kPi * std::min(hz, 0.45f * sr) / sr, cs = std::cos(w), al = std::sin(w) / (2.0f * q), n = 1.0f / (1.0f + al);
        b0 = (1.0f - cs) * 0.5f * n; b1 = (1.0f - cs) * n; b2 = b0; a1 = -2.0f * cs * n; a2 = (1.0f - al) * n;
    }
    void highpass(float hz, float q, float sr)
    {
        const float w = 2.0f * kPi * std::min(hz, 0.45f * sr) / sr, cs = std::cos(w), al = std::sin(w) / (2.0f * q), n = 1.0f / (1.0f + al);
        b0 = (1.0f + cs) * 0.5f * n; b1 = -(1.0f + cs) * n; b2 = b0; a1 = -2.0f * cs * n; a2 = (1.0f - al) * n;
    }
    void peak(float hz, float q, float db, float sr)
    {
        const float A = std::pow(10.0f, db / 40.0f), w = 2.0f * kPi * std::min(hz, 0.45f * sr) / sr, cs = std::cos(w), al = std::sin(w) / (2.0f * q);
        const float n = 1.0f / (1.0f + al / A);
        b0 = (1.0f + al * A) * n; b1 = -2.0f * cs * n; b2 = (1.0f - al * A) * n; a1 = b1; a2 = (1.0f - al / A) * n;
    }
};

// A valve stage, run at twice the sample rate between two half-band filters so its overtones do not fold back.
struct Valve {
    static constexpr int T = 16;                  // taps of the half-band's odd phase
    float c[T] = {}, in[32] = {}, e[32] = {}, o[32] = {};
    int w = 0;
    float dcIn = 0, dcOut = 0;

    Valve()
    {
        const double pi = 3.14159265358979323846;
        double sum = 0, h[T];
        for (int j = 0; j < T; ++j)
        {
            const double n = 2.0 * j - 15.0, t = n / 16.0;
            double i0 = 1.0, term = 1.0;          // Kaiser window, beta 7
            const double z = 7.0 * std::sqrt(std::max(0.0, 1.0 - t * t)) * 0.5;
            for (int k = 1; k < 24; ++k) { term *= (z / k) * (z / k); i0 += term; }
            h[j] = std::sin(pi * n * 0.5) / (pi * n) * i0;
            sum += h[j];
        }
        for (int j = 0; j < T; ++j) c[j] = (float)(h[j] / sum);
    }
    void clear() { std::memset(in, 0, sizeof in); std::memset(e, 0, sizeof e); std::memset(o, 0, sizeof o); dcIn = dcOut = 0; }
    static float tube(float x, float bias) { return shape(x + bias) - shape(bias); }
    float run(float x, float pre, float post, float bias)
    {
        w = (w + 1) & 31;
        in[w] = x * pre;
        float a = 0.0f;
        for (int j = 0; j < T; ++j) a += c[j] * in[(w - j) & 31];
        e[w] = tube(a, bias);
        o[w] = tube(in[(w - 7) & 31], bias);
        float y = 0.5f * e[(w - 7) & 31];
        for (int j = 0; j < T; ++j) y += 0.5f * c[j] * o[(w - j) & 31];
        dcOut = y - dcIn + 0.9985f * dcOut;
        dcIn = y;
        return dcOut * post;
    }
};

struct Reverb {                                   // eight delay lines in a ring, two short smears in front
    static constexpr int N = 8, LEN = 32768, MASK = LEN - 1, PRE = 32768;
    std::vector<float> buf, ap, pre;
    int len[N] = {}, apLen[2] = {}, w = 0;
    float lp[N] = {}, g[N] = {}, rt = -1.0f, sr = 44100.0f;
    Reverb() : buf((size_t)N * LEN, 0.0f), ap(2 * 4096, 0.0f), pre(PRE, 0.0f) {}
    void setup(float rate)
    {
        static const int prime[N] = { 1117, 1361, 1559, 1787, 1999, 2221, 2473, 2687 };
        sr = rate;
        for (int i = 0; i < N; ++i) len[i] = std::min(LEN - 2, (int)((float)prime[i] * rate / 44100.0f));
        apLen[0] = std::min(4000, (int)(142.0f * rate / 44100.0f)); apLen[1] = std::min(4000, (int)(379.0f * rate / 44100.0f));
        std::fill(buf.begin(), buf.end(), 0.0f); std::fill(ap.begin(), ap.end(), 0.0f); std::fill(pre.begin(), pre.end(), 0.0f);
        std::memset(lp, 0, sizeof lp);
        rt = -1.0f;
    }
    void decay(float seconds)
    {
        if (seconds == rt) return;
        rt = seconds;
        for (int i = 0; i < N; ++i) g[i] = std::pow(10.0f, -3.0f * (float)len[i] / (sr * seconds));
    }
    void run(float in, int late, float damp, float& l, float& r)
    {
        pre[(size_t)(w & (PRE - 1))] = in;
        in = pre[(size_t)((w - late) & (PRE - 1))];
        for (int q = 0; q < 2; ++q)
        {
            float* a = ap.data() + q * 4096;
            const float d = a[(w - apLen[q]) & 4095], v = in - 0.6f * d;
            a[w & 4095] = v;
            in = d + 0.6f * v;
        }
        float o[N], sum = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            const float x = buf[(size_t)i * LEN + (size_t)((w - len[i]) & MASK)];
            lp[i] += damp * (x - lp[i]);
            o[i] = lp[i];
            sum += o[i];
        }
        sum *= 2.0f / N;
        for (int i = 0; i < N; ++i)
            buf[(size_t)i * LEN + (size_t)(w & MASK)] = ((i & 1) ? -in : in) + g[i] * (o[(i + 1) & 7] - sum);
        w++;
        l = 0.32f * (o[0] - o[2] + o[4] - o[6]);
        r = 0.32f * (o[1] - o[3] + o[5] - o[7]);
    }
};

struct Rotor {                                    // an angle that speeds up and slows down with its own weight
    float cs = 1.0f, sn = 0.0f, hz = 0.0f;
    void spin(float target, float tau, float sr, int n)
    {
        hz += (target - hz) * std::min(1.0f, (float)n / (std::max(tau, 0.01f) * sr));
        if (std::fabs(hz) < 0.004f && target == 0.0f) hz = 0.0f;
    }
    void step(float sr)
    {
        const float a = 2.0f * kPi * hz / sr, c = 1.0f - 0.5f * a * a, s = a - a * a * a * (1.0f / 6.0f);
        const float nc = cs * c - sn * s;
        sn = cs * s + sn * c; cs = nc;
        const float r = 1.5f - 0.5f * (cs * cs + sn * sn);
        cs *= r; sn *= r;
    }
};

}  // namespace cz
