// GreasyCratez Chordz: one voice. SPDX-License-Identifier: MIT. Copyright (c) 2026 GreasyCratez
//
//   two layers (left and right, detuned) of one engine + a sub -> low-pass (one a side) -> loudness -> out
// Analog, FM and Reed are here; Saws, Organ, Pluck, Mallet and Choir are in cz_more.h.
// The chord notes and the bass use the same voice with their own Patch. Works on up to TICK samples; no libm in the sample loop.
#pragma once
#include "cz_math.h"
#include "cz_more.h"

namespace cz {

enum { ANALOG, FM, REED, SAWS, ORGAN, PLUCK, MALLET, CHOIR, ENGINES };

struct Patch {
    int engine = 0;
    float shape = 0.34f, color = 0.15f, sub = 0.15f, detune = 0.18f, wide = 0.6f;
    float cutoff = 0.58f, reso = 0.12f, env = 0.25f, touch = 0.45f, drive = 0;
    float attack = 0.02f, decay = 0.45f, sustain = 0.7f, release = 0.35f;
};

struct Common {                                   // what every voice shares in this tick
    float sr = 44100, vib = 0, bend = 0, tone = 0;                // vib, bend in semitones; tone in octaves
    const Waves* waves = nullptr;
};

struct Voice {
    bool on = false, gate = false, legato = false;
    int note = 60, tag = 0, key = 0; int64_t age = 0; uint32_t serial = 0; long left = -1;     // left: samples until the note ends by itself, -1 = held
    float vel = 0, pan = 0, off = 0;                              // off: detune in semitones (slop)
    float pitch = 60, p1 = 0, p2 = 0, m1 = 0, m2 = 0, ps = 0, env = 0, strike = 0, amp = 0, pw = 0.5f, pwP = 0;
    int stage = 0;
    float ic[2][2] = {}, g = 0.1f, bar = 1;
    Rng rng;
    More more;

    void start(int n, float v, float panTo, float offTo, long gateFor, bool glide)
    {
        if (!on) { env = 0; amp = 0; std::memset(ic, 0, sizeof ic); p1 = rng.uni(); p2 = rng.uni(); m1 = m2 = 0; ps = 0; bar = 1; pwP = rng.uni(); g = 0; more.fresh(rng); }
        if (!glide || !on) pitch = (float)n;
        ++serial; on = gate = true; note = n; vel = v; pan = panTo; off = offTo; left = gateFor; stage = 0; strike = 1; more.hit = true;
    }
    void stop() { gate = false; left = -1; }
    void kill() { on = gate = false; env = amp = 0; }

    // glideK: how much of the way to the new pitch in one tick
    void render(const Patch& p, const Common& c, float level, float glideK, float* L, float* R, int n)
    {
        if (!on) return;
        if (left >= 0) { left -= n; if (left <= 0) stop(); }
        const float sr = c.sr, dt = (float)n / sr;
        pitch += (float(note) - pitch) * glideK;
        // loudness
        const float at = 0.0015f + p.attack * p.attack * p.attack * 4.0f, dc = 0.02f + p.decay * p.decay * p.decay * 9.0f, rl = 0.008f + p.release * p.release * p.release * 7.0f;
        if (!gate) env -= env * std::min(1.0f, dt * 4.0f / rl);
        else if (stage == 0) { env += (1.25f - env) * std::min(1.0f, dt * 1.7f / at); if (env >= 1) { env = 1; stage = 1; } }
        else env += (p.sustain - env) * std::min(1.0f, dt * 3.0f / dc);
        strike -= strike * std::min(1.0f, dt / (dc * 0.7f + 0.05f));
        if (!gate && env < 7e-4f) { kill(); return; }
        const float v = lerp(1.0f, 0.12f + 0.88f * vel * vel, p.touch);
        const float to = env * v * level, st = (to - amp) / (float)n;

        const float semi = pitch + c.bend + off + c.vib;
        const float hz = 440.0f * exp2q((semi - 69.0f) / 12.0f), dn = p.detune * p.detune * 0.45f + p.detune * 0.05f;
        const float d1 = std::min(0.45f, hz * exp2q(-dn / 12.0f) / sr), d2 = std::min(0.45f, hz * exp2q(dn / 12.0f) / sr), ds = 0.5f * hz / sr;
        alignas(16) float a[TICK], b[TICK];
        const int quads = (n + 3) / 4;                           // the arrays hold whole fours
        const float bright = 1 - p.touch + p.touch * vel;
        float comp = 1;
        if (p.engine == ANALOG)
        {
            // triangle -> saw -> square -> thin pulse; Color moves the pulse and lets air in
            const float s = p.shape * 3.0f, tri = sat(1 - s), pul = sat(s - 1), thin = sat(s - 2);
            pwP += dt * 0.37f; pwP -= std::floor(pwP);
            const float wTo = clampf(0.5f - 0.38f * thin + 0.30f * p.color * pul * sinT(pwP), 0.06f, 0.94f), ws = (wTo - pw) / (float)n;
            const float i1 = 1 / d1, i2 = 1 / d2, air = p.color * p.color * 0.35f, saw = 1 - tri;
            const float w0 = pw; pw = wTo;
            auto layer = [&](float& ph, float d, float id, float* o) {
                float q = ph;
                for (int i = 0; i < n; ++i) { q = wrap1(q + d); o[i] = 2 * q - 1 - blep(q, d, id); }
                if (tri > 0) { float x = ph; for (int i = 0; i < n; ++i) { x = wrap1(x + d); o[i] = saw * o[i] + tri * 1.2f * (x < 0.5f ? 4 * x - 1 : 3 - 4 * x); } }
                if (pul > 0) { float x = ph, w = w0; for (int i = 0; i < n; ++i) { x = wrap1(x + d); w += ws; const float y = wrap1(x + w); o[i] -= pul * (2 * y - 1 - blep(y, d, id) - (2 * w - 1)); } }
                ph = q;
                if (air > 0.001f) for (int i = 0; i < n; ++i) o[i] += air * rng.bi();
            };
            layer(p1, d1, i1, a); layer(p2, d2, i2, b);
            comp = 0.60f;
        }
        else if (p.engine == FM)
        {
            static const float ratio[9] = { 0.5f, 1, 2, 3, 4, 5, 7, 11, 14 };
            const float rt = ratio[std::min(8, (int)(p.shape * 8.999f))];
            const float keyDull = exp2q(-std::max(0.0f, semi - 60) / 20.0f);
            const float hi = rt * hz < 0.4f * sr ? 1.0f : 0.0f;
            const float ix = p.color * p.color * 1.5f * (0.25f + 0.75f * strike) * (0.35f + 0.65f * bright) * keyDull * hi;
            v4 c1 = ramp(p1, d1), c2 = ramp(p2, d2), q1 = ramp(m1, d1 * rt), q2 = ramp(m2, d2 * rt);
            for (int i = 0; i < quads; ++i)
            {
                ((v4*)a)[i] = sin4(c1 + ix * sin4(q1)); ((v4*)b)[i] = sin4(c2 + ix * sin4(q2));
                c1 += 4 * d1; c2 += 4 * d2; q1 += 4 * d1 * rt; q2 += 4 * d2 * rt;
            }
            p1 = turn(p1 + (float)n * d1); p2 = turn(p2 + (float)n * d2); m1 = turn(m1 + (float)n * d1 * rt); m2 = turn(m2 + (float)n * d2 * rt);
            comp = 0.95f;
        }
        else if (p.engine == REED)                               // a struck bar heard by a tine pickup and a reed pickup
        {
            const float ring = exp2q(-(semi - 48) / 26.0f), slow = std::min(1.0f, dt * 0.45f / std::max(0.12f, ring));
            bar += strike > 0.97f ? (1 - bar) * 0.25f : -bar * slow;                               // struck again, then its own decay
            const float A = (0.30f + 1.5f * p.color) * (0.3f + 0.7f * bright) * (0.25f + 0.75f * bar), m = p.shape;
            const float o1 = 0.38f, o2 = -0.62f, bell = 0.10f * strike * strike * bright, dm = d1 * 6.27f;
            const float norm = (0.35f + 0.65f * bar) / (0.25f + 0.6f * A), gT = (1 - m) * 1.15f * norm * 2 * A, gR = m * 1.05f * norm * A;
            v4 c1 = ramp(p1, d1), c2 = ramp(p2, d2), q = ramp(m1, dm);
            auto heard = [&](v4 ph) {
                const v4 x = A * sin4(ph), y = sin4(ph + 0.25f), u = x + o1, t = x + o2, w = recip(1.0f + u * u), r = recip(1.0f + t * t);
                return y * (gT * u * w * w + gR * r * r);
            };
            for (int i = 0; i < quads; ++i)
            {
                const v4 h = bell > 1e-4f ? bell * sin4(q) : splat(0);
                ((v4*)a)[i] = heard(c1) + h; ((v4*)b)[i] = heard(c2) + h;
                c1 += 4 * d1; c2 += 4 * d2; q += 4 * dm;
            }
            p1 = turn(p1 + (float)n * d1); p2 = turn(p2 + (float)n * d2); m1 = turn(m1 + (float)n * dm);
            comp = 1.5f;
        }
        else
        {
            const Tick t = { sr, dt, semi, hz, d1, d2, p.shape, p.color, strike, bright, n };
            comp = more.run(p.engine, t, *c.waves, p1, p2, rng, a, b);
        }
        if (p.sub > 0.004f)
        {
            const float sg = p.sub * 1.1f / comp;
            v4 c = ramp(ps, ds);
            for (int i = 0; i < quads; ++i) { const v4 q = sin4(c), y = sg * q * (1.35f - 0.35f * q * q); ((v4*)a)[i] += y; ((v4*)b)[i] += y; c += 4 * ds; }
            ps = turn(ps + (float)n * ds);
        }
        // the filter: 40 Hz to 18 kHz over the knob, follows the keyboard a little
        const float oct = p.cutoff * 8.8f + c.tone + p.env * 5.0f * env * (0.4f + 0.6f * bright) + (semi - 60) * 0.03f + p.touch * (vel - 0.7f) * 1.6f;
        const float fc = clampf(40.0f * exp2q(oct), 25.0f, std::min(18000.0f, 0.40f * sr)), x = kPi * fc / sr, x2 = x * x;
        const float gTo = x * (15 - x2) / (15 - 6 * x2), k = 1.9f - 1.72f * p.reso;
        if (g == 0) g = gTo;
        const float g0 = g + 0.5f * (gTo - g); g = gTo;
        const float a1 = 1 / (1 + g0 * (g0 + k)), a2 = g0 * a1, a3 = g0 * a2;
        float z0[2] = { ic[0][0], ic[0][1] }, z1[2] = { ic[1][0], ic[1][1] };
        const float dr = 1 + p.drive * p.drive * 9, dp = 1 / (1 + p.drive * 1.6f);
        const float w = 0.5f + 0.5f * p.wide, u = 1 - w, pl = std::min(1.0f, 1 - pan), pr = std::min(1.0f, 1 + pan);
        for (int i = 0; i < n; ++i)
        {
            amp += st;
            const float x0 = (w * a[i] + u * b[i]) * comp, x1 = (w * b[i] + u * a[i]) * comp;
            const float d0 = x0 - z1[0], d3 = x1 - z1[1];
            const float e0 = a1 * z0[0] + a2 * d0, e1 = a1 * z0[1] + a2 * d3;
            float o[2] = { z1[0] + a2 * z0[0] + a3 * d0, z1[1] + a2 * z0[1] + a3 * d3 };
            z0[0] = 2 * e0 - z0[0]; z0[1] = 2 * e1 - z0[1]; z1[0] = 2 * o[0] - z1[0]; z1[1] = 2 * o[1] - z1[1];
            if (p.drive > 0.004f) { o[0] = shape(o[0] * dr) * dp; o[1] = shape(o[1] * dr) * dp; }
            L[i] += o[0] * amp * pl; R[i] += o[1] * amp * pr;
        }
        ic[0][0] = z0[0]; ic[0][1] = z0[1]; ic[1][0] = z1[0]; ic[1][1] = z1[1];
    }
};

}  // namespace cz
