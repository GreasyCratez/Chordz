// GreasyCratez Chordz: five more sources for a voice. SPDX-License-Identifier: MIT. Copyright (c) 2026 GreasyCratez
//
//   Saws    eight saws, four a side. Shape spreads them apart, Color brings in the pair an octave up.
//   Organ   drawn waves of nine pipes. Shape goes Flute, Jazz, Gospel, Chapel, Full; Color is the knock and click of the key.
//   Pluck   two real strings (a delay line each, fed by one pluck). Shape goes from nylon to wire, Color from the middle to the bridge.
//   Mallet  a struck bar: four partials that die at their own speed. Shape goes Wood, Vibes, Glass, Bell; Color is how hard the mallet is.
//   Choir   drawn waves of a throat. Shape goes Oo, Oh, Ah, Eh, Ee; Color is the size of the crowd: wavering, apart, breathy.
//
// All of them answer to how hard the key is played (Touch): more knock, a harder pick or mallet, a more open mouth.
// Each fills a (left) and b (right) for up to TICK samples. No allocation, no libm in the loops.
#pragma once
#include "cz_waves.h"
#include "cz_math.h"

namespace cz {

struct Tick {                                     // what a voice knows in this tick
    float sr, dt, semi, hz, d1, d2;               // d1, d2: turns a sample, left and right
    float shape, color, strike, bright;           // bright: 0..1, how hard the key was played, as far as Touch allows
    int n;
};

struct More {
    static constexpr int STRING = 4096, SMASK = STRING - 1;       // samples a string can hold (two strings a voice)
    float* str = nullptr;                         // 2 * STRING floats, owned by the engine
    bool hit = false;                             // a new note: strike, pluck, knock
    float quick = 0, knock = 0;                   // 5 ms and 0.2 s after the hit
    float ph[8] = {}, pv[8] = {};                 // saws
    int reg = -1, zone = -1; float frac = 0;      // drawn waves: which ones the last tick used
    int w = 0, have = 0, burst[2] = {}; float last[2] = {}, soft[2] = {}, len[2] = {};           // strings
    float q[3] = {}, me[4] = {}, ml[4] = {};      // bar: phases, how much each partial still rings, its level in the last tick
    float l1 = 0, l2 = 0, r1 = 5, r2 = 5;         // choir: each side wavers by itself

    void fresh(Rng& rng)                          // a voice that was silent
    {
        for (int i = 0; i < 8; ++i) { ph[i] = rng.uni(); const float x = 2 * ph[i] - 1; pv[i] = x * x; }
        reg = zone = -1; w = have = 0; burst[0] = burst[1] = 0; last[0] = last[1] = soft[0] = soft[1] = 0;
        for (float& x : q) x = 0;
        for (int i = 0; i < 4; ++i) me[i] = ml[i] = 0;
        l1 = rng.uni(); l2 = rng.uni(); r1 = 4.5f + 1.1f * rng.uni(); r2 = 4.5f + 1.1f * rng.uni();
    }

    // ---- eight saws, anti-aliased by differencing a parabola: no branches, four at a time --------------------------------
    void saws(const Tick& t, float* a, float* b)
    {
        const float sp = 0.0578f * (0.03f + 0.62f * t.shape * t.shape), top = 0.75f * t.color;
        const float da[4] = { t.d1, t.d1 * (1 - sp), t.d1 * (1 + 0.62f * sp), 2 * t.d1 * (1 + 0.25f * sp) };
        const float db[4] = { t.d2 * (1 + 0.09f * sp), t.d2 * (1 + sp), t.d2 * (1 - 0.57f * sp), 2 * t.d2 * (1 - 0.31f * sp) };
        const float hush = sat((0.40f - da[3]) * 10);                                      // the octave fades before it folds
        for (int side = 0; side < 2; ++side)
        {
            const float* d0 = side ? db : da; float* o = side ? b : a; float* p0 = ph + 4 * side; float* s0 = pv + 4 * side;
            const float d3 = std::min(d0[3], 0.45f);
            const v4 d = { d0[0], std::min(d0[1], 0.45f), std::min(d0[2], 0.45f), d3 };
            const v4 g = (v4){ 0.62f, 0.5f, 0.5f, top * hush } * 0.25f * recip(d);
            v4 p = { p0[0], p0[1], p0[2], p0[3] }, s = { s0[0], s0[1], s0[2], s0[3] };
            for (int i = 0; i < t.n; ++i)
            {
                p += d; p = pick4(p >= 1.0f, p - 1.0f, p);
                const v4 x = p + p - 1.0f, y = x * x, m = (y - s) * g;
                s = y; o[i] = m[0] + m[1] + m[2] + m[3];
            }
            for (int k = 0; k < 4; ++k) { p0[k] = p[k]; s0[k] = s[k]; }
        }
    }

    // ---- drawn waves: two neighbours mixed; when the set changes, the old one fades out over the tick ----------------------
    static void read(float& phase, float d, const float* A, const float* B, float f, const float* A0, const float* B0, float f0, float* o, int n)
    {
        float p = phase; const float step = 1.0f / (float)n; const bool same = A == A0 && B == B0;
        float mix = same ? f0 : f; const float dm = same ? (f - f0) * step : 0; float in = 0;
        for (int i = 0; i < n; ++i)
        {
            p = wrap1(p + d);
            const float x = p * (float)Waves::SIZE; const int k = (int)x & Waves::MASK; const float r = x - (float)(int)x;
            mix += dm;
            const float u = A[k] + r * (A[k + 1] - A[k]), v = B[k] + r * (B[k + 1] - B[k]);
            float y = u + mix * (v - u);
            if (!same)
            {
                in += step;
                const float u0 = A0[k] + r * (A0[k + 1] - A0[k]), v0 = B0[k] + r * (B0[k + 1] - B0[k]), y0 = u0 + f0 * (v0 - u0);
                y = y0 + in * (y - y0);
            }
            o[i] = y;
        }
        phase = p;
    }

    void organ(const Tick& t, const Waves& wv, float& p1, float& p2, Rng& rng, float* a, float* b)
    {
        // hard playing pulls the next bars out
        const float at = sat(t.shape + 0.24f * (t.bright - 1)) * (float)(Waves::REGS - 1); const int r = std::min(Waves::REGS - 2, (int)at), z = Waves::organZone(t.semi);
        const float f = at - (float)r;
        if (reg < 0) { reg = r; zone = z; frac = f; }
        read(p1, 0.5f * t.d1, wv.organ[r][z], wv.organ[r + 1][z], f, wv.organ[reg][zone], wv.organ[reg + 1][zone], frac, a, t.n);
        read(p2, 0.5f * t.d2, wv.organ[r][z], wv.organ[r + 1][z], f, wv.organ[reg][zone], wv.organ[reg + 1][zone], frac, b, t.n);
        reg = r; zone = z; frac = f;
        const float hard = 0.25f + 0.75f * t.bright, tap = 1.1f * t.color * hard * knock, click = (0.05f + 0.6f * t.color) * hard * quick;
        const float d3 = 3 * t.d1;
        if (tap > 1e-4f && d3 < 0.42f)
        {
            v4 c = ramp(q[0], d3);
            for (int i = 0; i < t.n; i += 4) { const v4 y = tap * sin4(c); ((v4*)(a + i))[0] += y; ((v4*)(b + i))[0] += y; c += 4 * d3; }
            q[0] = turn(q[0] + (float)t.n * d3);
        }
        if (click > 1e-4f) for (int i = 0; i < t.n; ++i) { const float y = click * rng.bi(); a[i] += y; b[i] += y; }
    }

    void choir(const Tick& t, const Waves& wv, float& p1, float& p2, Rng& rng, float* a, float* b)
    {
        // soft playing closes the mouth a little
        const float at = sat(t.shape + 0.22f * (t.bright - 1)) * (float)(Waves::VOWELS - 1); const int r = std::min(Waves::VOWELS - 2, (int)at);
        const float f = at - (float)r, zf = Waves::choirAt(t.semi);
        int z = (int)zf;
        if (zone >= 0 && std::fabs(zf - ((float)zone + 0.5f)) < 0.62f) z = zone;              // vibrato on a border does not flip the wave
        if (reg < 0) { reg = r; zone = z; frac = f; }
        l1 += r1 * t.dt; l1 -= std::floor(l1); l2 += r2 * t.dt; l2 -= std::floor(l2);
        const float deep = 0.0578f * 0.26f * t.color * (1 - 0.8f * t.strike), apart = 0.0578f * 0.07f * t.color;
        read(p1, std::min(0.45f, t.d1 * (1 + deep * sinT(l1) - apart)), wv.choir[r][z], wv.choir[r + 1][z], f, wv.choir[reg][zone], wv.choir[reg + 1][zone], frac, a, t.n);
        read(p2, std::min(0.45f, t.d2 * (1 + deep * sinT(l2) + apart)), wv.choir[r][z], wv.choir[r + 1][z], f, wv.choir[reg][zone], wv.choir[reg + 1][zone], frac, b, t.n);
        reg = r; zone = z; frac = f;
        const float air = 0.35f * t.color * t.color + 0.12f * quick;
        if (air > 0.001f) for (int i = 0; i < t.n; ++i) { a[i] += air * rng.bi() * (0.25f + std::fabs(a[i])); b[i] += air * rng.bi() * (0.25f + std::fabs(b[i])); }
    }

    // ---- two strings ----------------------------------------------------------------------------------------------------------
    void pluck(const Tick& t, Rng& rng, float* a, float* b)
    {
        const float m = t.shape, hard = sat(0.06f + 0.54f * m + 0.40f * t.bright * t.bright);
        const float ring = std::max(0.25f, lerp(2.6f, 7.5f, m) * exp2q(-(t.semi - 48) / 22.0f));       // seconds to -60 dB
        const int w0 = w;
        for (int k = 0; k < 2; ++k)
        {
            float P = 1 / (k ? t.d2 : t.d1);
            while (P > (float)(STRING - 96)) P *= 0.5f;                                      // only the very lowest notes at 96 kHz and up
            while (P < 7) P *= 2;
            float* s = str + k * STRING; float* o = k ? b : a;
            const float dull = lerp(0.44f, 0.035f, m) * std::min(1.0f, P / 110.0f);          // the string's own loss of treble, evened out over the keys
            const float g = exp2q(-9.966f * P / (t.sr * ring)), D = P - dull, tap = std::max(1.5f, P * lerp(0.43f, 0.07f, t.color) * (k ? 1.13f : 1.0f));
            const float lift = lerp(0.85f, 1.5f, t.color) * exp2q(clampf(t.semi - 60, 0, 36) / 28.0f);      // short strings die fast: start them louder
            if (hit) { burst[k] = (int)P; len[k] = P; soft[k] = 0; }
            // the pluck: one period of a rounded push and some scratch. A harder pick is a shorter push with more treble.
            const float W = std::max(2.4f, len[k] * lerp(0.34f, 0.05f, hard)), kn = 1 - exp2q(-9.06f * lerp(4.0f, 34.0f, hard) / std::max(7.0f, len[k]));
            const float push = 0.42f * std::sqrt(2.67f * std::max(7.0f, len[k]) / W) * 0.48f, scratch = 0.42f * std::sqrt(3 * (2 - kn) / kn) * 0.78f, iw = 1 / W;
            float y1 = last[k], sf = soft[k]; int at = w0, full = have, left = burst[k];
            for (int i = 0; i < t.n; ++i)
            {
                at = (at + 1) & SMASK;
                const float y = (float)full > D + 3 ? hermite(s, SMASK, at, D) : 0.0f;
                float x = g * (y + dull * (y1 - y));
                y1 = y;
                if (left > 0)
                {
                    const float u = (len[k] - (float)left) * iw;
                    sf += kn * (rng.bi() - sf);
                    x = 0.35f * x + scratch * sf + (u < 1 ? push * 16 * u * u * (1 - u) * (1 - u) : 0.0f);     // a finger on the string damps what still rang
                    --left;
                }
                s[at] = x;
                if (full < STRING) ++full;
                o[i] = lift * (x - ((float)full > tap + 3 ? linear(s, SMASK, at, tap) : 0.0f));
            }
            last[k] = y1; soft[k] = sf; burst[k] = left;
            if (k) { w = at; have = full; }
        }
    }

    // ---- a struck bar -----------------------------------------------------------------------------------------------------------
    void mallet(const Tick& t, float& p1, float& p2, Rng& rng, float* a, float* b)
    {
        struct Bar { float r[3], g[3], s[4]; };                                            // ratios, levels, seconds to -60 dB
        static const Bar bars[4] = {
            { { 3.98f, 9.20f, 2.00f }, { 0.42f, 0.20f, 0.03f }, { 1.5f, 0.40f, 0.12f, 0.5f } },      // Wood
            { { 4.00f, 10.0f, 2.00f }, { 0.34f, 0.13f, 0.02f }, { 7.0f, 2.0f, 0.5f, 3.0f } },        // Vibes
            { { 2.32f, 4.25f, 6.63f }, { 0.45f, 0.30f, 0.16f }, { 5.0f, 3.2f, 1.9f, 1.0f } },        // Glass
            { { 2.00f, 2.99f, 5.43f }, { 0.75f, 0.52f, 0.40f }, { 8.0f, 6.0f, 4.0f, 2.2f } },        // Bell
        };
        const float at = t.shape * 3; const int k = std::min(2, (int)at); const float f = at - (float)k;
        const Bar &A = bars[k], &B = bars[k + 1];
        const float hard = sat(0.65f * t.color + 0.55f * t.bright * t.bright), slow = exp2q((t.semi - 60) / 26.0f), up = 0.25f + 1.45f * hard;
        if (hit) for (float& x : me) x = 1;
        float to[4], d[3];
        for (int i = 0; i < 4; ++i) me[i] *= exp2q(-9.966f * t.dt * slow / lerp(A.s[i], B.s[i], f));
        to[0] = 0.70f * me[0];
        for (int i = 0; i < 3; ++i)
        {
            d[i] = lerp(A.r[i], B.r[i], f) * (0.5f * (t.d1 + t.d2));
            to[i + 1] = 0.70f * me[i + 1] * lerp(A.g[i], B.g[i], f) * up * sat((0.44f - d[i]) * 10);
        }
        const float in = 1.0f / (float)t.n;
        v4 e[4], de[4];
        for (int i = 0; i < 4; ++i) { const float x = (to[i] - ml[i]) * in; e[i] = ramp(ml[i], x); de[i] = splat(4 * x); ml[i] = to[i]; }
        for (float& x : d) x = std::min(x, 0.49f);
        v4 c1 = ramp(p1, t.d1), c2 = ramp(p2, t.d2), q0 = ramp(q[0], d[0]), q1 = ramp(q[1], d[1]), q2 = ramp(q[2], d[2]);
        for (int i = 0; i < t.n; i += 4)
        {
            const v4 x = e[1] * sin4(q0), y = e[2] * sin4(q1), z = e[3] * sin4(q2);
            ((v4*)(a + i))[0] = e[0] * sin4(c1) + x + 0.35f * y + z; ((v4*)(b + i))[0] = e[0] * sin4(c2) + 0.35f * x + y + z;
            c1 += 4 * t.d1; c2 += 4 * t.d2; q0 += 4 * d[0]; q1 += 4 * d[1]; q2 += 4 * d[2];
            for (int j = 0; j < 4; ++j) e[j] += de[j];
        }
        const float n = (float)t.n;
        p1 = turn(p1 + n * t.d1); p2 = turn(p2 + n * t.d2); q[0] = turn(q[0] + n * d[0]); q[1] = turn(q[1] + n * d[1]); q[2] = turn(q[2] + n * d[2]);
        const float thud = 0.55f * hard * hard * quick;
        if (thud > 1e-4f) for (int i = 0; i < t.n; ++i) { const float y = thud * rng.bi(); a[i] += y; b[i] += y; }
    }

    // engine: 3 Saws, 4 Organ, 5 Pluck, 6 Mallet, 7 Choir. Returns the level that makes it as loud as the others.
    float run(int engine, const Tick& t, const Waves& wv, float& p1, float& p2, Rng& rng, float* a, float* b)
    {
        if (hit) quick = knock = 1;
        float level = 1;
        switch (engine)
        {
        case 3: saws(t, a, b); level = 0.62f; break;
        case 4: organ(t, wv, p1, p2, rng, a, b); level = 0.80f; break;
        case 5: if (str) pluck(t, rng, a, b); else for (int i = 0; i < t.n; ++i) a[i] = b[i] = 0; level = 1.0f; break;
        case 6: mallet(t, p1, p2, rng, a, b); level = 1.0f; break;
        default: choir(t, wv, p1, p2, rng, a, b); level = 0.85f; break;
        }
        quick -= quick * std::min(1.0f, t.dt / 0.005f); knock -= knock * std::min(1.0f, t.dt / 0.10f);
        hit = false;
        return level;
    }
};

}  // namespace cz
