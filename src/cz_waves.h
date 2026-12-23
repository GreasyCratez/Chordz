// GreasyCratez Chordz: the drawn waves of the Organ and Choir engines. SPDX-License-Identifier: MIT. Copyright (c) 2026 GreasyCratez
// Built once, in the plugin's constructor, and shared by every Chordz that is loaded (about 0.5 MB). process() only reads them.
#pragma once
#include "cz_dsp.h"

namespace cz {

struct Waves {
    static constexpr int SIZE = 1024, MASK = SIZE - 1;
    static constexpr int REGS = 5, OCTS = 10;                     // organ: five registrations, one set an octave of keys
    static constexpr int VOWELS = 5, ZONES = 17;                  // choir: five vowels, one set each half octave from note 18 up
    float organ[REGS][OCTS][SIZE + 1], choir[VOWELS][ZONES][SIZE + 1];
    float sine[SIZE];

    static int organZone(float semi) { return std::max(0, std::min(OCTS - 1, (int)(semi / 12.0f))); }
    static float choirAt(float semi) { return clampf((semi - 18.0f) / 6.0f, 0.0f, (float)ZONES - 0.001f); }

    Waves()
    {
        const double pi = 3.14159265358979323846;
        for (int i = 0; i < SIZE; ++i) sine[i] = (float)std::sin(2 * pi * i / SIZE);
        // ---- organ: one turn is two turns of the note, so the low 16' pipe fits. Partials over 6 kHz fold down an octave,
        // as the generators of the old organs did; that also keeps the top keys free of aliasing.
        static const int bar[9] = { 1, 3, 2, 4, 6, 8, 10, 12, 16 };      // 16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1'
        static const float reg[REGS][9] = {
            { 0.10f, 0,     1.00f, 0.22f, 0,     0.05f, 0,     0,     0     },     // Flute
            { 0.90f, 0.75f, 1.00f, 0.10f, 0,     0,     0,     0,     0     },     // Jazz
            { 0.80f, 0.35f, 1.00f, 0.70f, 0.30f, 0.45f, 0.10f, 0.15f, 0.35f },     // Gospel
            { 0.55f, 0,     1.00f, 0.80f, 0.60f, 0.70f, 0.45f, 0.40f, 0.60f },     // Chapel
            { 1.00f, 0.80f, 1.00f, 0.90f, 0.80f, 0.80f, 0.75f, 0.75f, 0.85f },     // Full
        };
        for (int o = 0; o < OCTS; ++o)
        {
            const double top = 440.0 * std::pow(2.0, (12 * o + 11 - 69) / 12.0);
            for (int r = 0; r < REGS; ++r)
            {
                float amp[17] = {};
                for (int b = 0; b < 9; ++b) { int h = bar[b]; while (h > 1 && !(h & 1) && 0.5 * h * top > 6000.0) h >>= 1; if (0.5 * h * top < 14000.0) amp[h] += reg[r][b]; }
                draw(organ[r][o], amp, 16, nullptr);
            }
        }
        // ---- choir: a throat pulse through five resonances. The vowel stays where it is while the key moves, so each
        // half octave has its own drawing. One set of phases for all of them, so morphing never cancels.
        struct Vowel { float f[5], g[5]; };
        static const Vowel vow[VOWELS] = {
            { { 320, 750, 2400, 3200, 4300 }, { 1.0f, 0.22f, 0.03f, 0.03f, 0.01f } },       // Oo
            { { 450, 850, 2650, 3300, 4400 }, { 1.0f, 0.50f, 0.06f, 0.06f, 0.02f } },       // Oh
            { { 720, 1150, 2750, 3500, 4600 }, { 1.0f, 0.70f, 0.16f, 0.12f, 0.04f } },      // Ah
            { { 480, 1850, 2650, 3500, 4600 }, { 1.0f, 0.40f, 0.26f, 0.14f, 0.05f } },      // Eh
            { { 300, 2250, 3000, 3700, 4700 }, { 1.0f, 0.26f, 0.22f, 0.14f, 0.05f } },      // Ee
        };
        static const float width[5] = { 90, 110, 170, 220, 280 };
        int phase[129]; Rng rng; for (int h = 0; h < 129; ++h) phase[h] = (int)(rng.uni() * SIZE) & MASK;
        for (int z = 0; z < ZONES; ++z)
        {
            const double f0 = 440.0 * std::pow(2.0, (18 + 6 * z + 3 - 69) / 12.0);
            const double size = 0.92 + 0.22 * z / (ZONES - 1);                         // small throats sing the high notes
            for (int v = 0; v < VOWELS; ++v)
            {
                float amp[129] = {};
                const int last = std::max(1, std::min(128, (int)(5600.0 / f0)));
                for (int h = 1; h <= last; ++h)
                {
                    const double f = h * f0; double a = 0.02;
                    for (int k = 0; k < 5; ++k) { const double q = (f - vow[v].f[k] * size) / (width[k] + 0.35 * f0); a += vow[v].g[k] / (1.0 + q * q); }
                    amp[h] = (float)(a / std::pow((double)h, 0.55));
                }
                draw(choir[v][z], amp, last, phase);
            }
        }
    }

private:
    void draw(float* t, const float* amp, int last, const int* phase)
    {
        double sum = 0;
        for (int h = 1; h <= last; ++h) sum += 0.5 * amp[h] * amp[h];
        const float g = 0.5f / (float)std::sqrt(std::max(sum, 1e-9));                  // every wave equally loud: RMS 0.5
        for (int i = 0; i < SIZE; ++i) t[i] = 0;
        for (int h = 1; h <= last; ++h)
            if (amp[h] > 0) { const float a = g * amp[h]; const int p = phase ? phase[h] : 0; for (int i = 0; i < SIZE; ++i) t[i] += a * sine[(h * i + p) & MASK]; }
        t[SIZE] = t[0];
    }
};
inline const Waves& waves() { static const Waves w; return w; }       // the constructor calls this first, never process()

}  // namespace cz
