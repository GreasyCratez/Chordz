// GreasyCratez Chordz: keys and buttons in, chord and bass out. SPDX-License-Identifier: MIT. Copyright (c) 2026 GreasyCratez
//
//   held keys, held buttons -> cz_chord.h (which notes) -> perform: block, strum, slop, arp, pattern or harp (when) -> 20 voices
//   the bass: one voice of its own, with its own dial and its own moves.
// No allocation, no locks: fixed arrays, called from process() only.
#pragma once
#include "cz_chord.h"
#include "cz_voice.h"

namespace cz {

enum { BLOCK, STRUM, STRUM2, SLOP, ARP, ARP2, PATTERNS, HARP };
enum { B_OFF, B_CHORDS, B_ALWAYS, B_SOLO };

struct Set {
    int voicing = 0, bassDial = 0, spread = 0, dbl = 0, perform = 0, rate = 3, key = 1, scale = 0, order = 0, pattern = 0;
    int zone = 36, layout = 0, shift = 0, bmode = 1, bmove = 0, mask = 0;
    bool follow = false, hold = false;
    float feel = 0.35f, gate = 0.6f, swing = 0, tone = 0, bassLevel = 0.7f, vib = 0, vibHz = 5.2f, bend = 2, tune = 0, glide = 0;
    Patch chord, bass;
};

// One character a step, at the Rate. X loud, x soft, l the lower half, h the upper half, - still sounding, . silence.
static const char* const patternOf[12] = {
    "X..x..X...x.X...", "..X...X...X...X.", "X..X..X.X..X..X.", "X--...X-........", "l.X.l.X.l.X.l.Xx", "lhxhlhxhlhxhlhxh",
    "X--X--X-..X--X-.", "l...x...x...", "l.hlh.lhh.lh.hl.", "X.xX.xX.xX.xX.xx", "X.xxX.xxX.xxX.xx", "X------.x--.l-h-",
};

struct Engine {
    static constexpr int VOICES = 20, QUEUE = 40, HELD = 24;
    Set s;
    Voice v[VOICES], low;
    const Waves& drawn = waves();                 // built on the first call, which is here
    std::vector<float> strings = std::vector<float>((size_t)(VOICES + 1) * 2 * More::STRING, 0.0f);      // Pluck: two strings a voice
    struct Due { long at; int note; float vel, pan, off; };
    Due due[QUEUE]; int nDue = 0;
    struct Key { int note; float vel; };
    Key held[HELD]; int nHeld = 0;
    int pressed = 0;                              // buttons held on the pads or keys, as bits
    int mask = 0, seenMask = 0;                   // the buttons of the chord that sounds; the last touch buttons seen
    bool active = false, fromHeld = false, pedal = false, tail = false;
    int root = 60; float vel = 0.8f;
    Recipe recipe; Notes notes; int bass = 36, single = -1;
    float bend = 0, press = 0, sr = 44100, vibP = 0;
    double freeBeat = 0, beat = 0, lastEnd = -1; long step = -1, bstep = -1; bool playing = false, wasPlaying = false; float bpm = 120;
    int walk = 0, strums = 0, bassRoot = 36;
    int64_t clock = 0; Rng rng; double seenLen = 0, seenBass = 0;
    int ask[4] = {};                              // for the plugin: voicing -1 / +1, hold, bass on and off
    int sounding = 0;

    void reset(float rate)
    {
        sr = rate; nDue = nHeld = 0; pressed = 0; mask = 0; active = fromHeld = pedal = tail = false; bend = press = 0; single = -1;
        recipe = Recipe{}; notes = Notes{};
        for (int i = 0; i < VOICES; ++i) { v[i] = Voice{}; v[i].rng.s = 0x9E3779B9u * (uint32_t)(i + 1); v[i].more.str = strings.data() + (size_t)i * 2 * More::STRING; }
        low = Voice{}; low.rng.s = 77777u; low.more.str = strings.data() + (size_t)VOICES * 2 * More::STRING;
        freeBeat = beat = 0; lastEnd = -1; step = bstep = -1; walk = strums = 0; ask[0] = ask[1] = ask[2] = ask[3] = 0; sounding = 0;
    }

    int nowMask() const { return pressed ? pressed : s.mask; }
    bool chords() const { return s.key != 0 || nowMask() != 0; }
    bool clocked() const { return s.perform == ARP || s.perform == ARP2 || s.perform == PATTERNS; }

    // the eight buttons as notes: two rows of four pads, or eight white keys. 8..11: voicing down, up, hold, bass
    int button(int note) const
    {
        if (s.zone < 0) return -1;
        const int k = note - s.zone;
        if (k < 0 || k > 12) return -1;
        if (s.layout == 0) return k > 11 ? -1 : k < 4 ? k + 4 : k < 8 ? k - 4 : k;           // the lower pads are the extensions, as on the screen
        static const int white[13] = { 0, 8, 1, 9, 2, 3, 10, 4, 11, 5, -2, 6, 7 };
        return white[k];
    }

    // ---- voices ----------------------------------------------------------------------------------------------------------
    void sound(int note, float vl, float pan, float off, long gate, int tag, int key)
    {
        int best = 0; float low2 = 1e9f;
        for (int i = 0; i < VOICES; ++i)
        {
            const float x = !v[i].on ? -1.0f : v[i].env + (v[i].gate ? 10.0f : 0.0f) - 1e-7f * (float)(clock - v[i].age);
            if (x < low2) { low2 = x; best = i; }
        }
        Voice& a = v[best];
        a.kill();
        a.start(note, vl, pan, off, gate, false);
        a.age = clock; a.tag = tag; a.key = key;
    }
    void hush(int tag, int key = -1) { for (Voice& a : v) if (a.on && a.gate && a.tag == tag && (key < 0 || a.key == key)) a.stop(); }
    static float place(int i, int n) { return n > 1 ? 0.34f * (((i & 1) ? 1.0f : -1.0f) * (float)(i + 1) / (float)n) : 0.0f; }
    void later(long at, int note, float vl, float pan, float off) { if (nDue < QUEUE) due[nDue++] = { at, note, vl, pan, off }; }

    // ---- starting a chord ------------------------------------------------------------------------------------------------
    static float strumMs(float feel) { return 1.0f + 160.0f * feel * std::sqrt(feel); }
    static float harpMs(float feel) { return 14.0f + 150.0f * feel * feel; }
    int spreadOut(int* out) const                                // the notes a strum, an arp or a harp runs over
    {
        int n = 0;
        const int octs = s.perform == STRUM2 || s.perform == ARP2 ? 2 : s.perform == HARP ? 3 : 1;
        for (int o = 0; o < octs; ++o)
            for (int i = 0; i < notes.n && n < 24; ++i)
            {
                const int x = notes.v[i] + 12 * o;
                bool have = x > 108;
                for (int k = 0; k < n; ++k) have = have || out[k] == x;
                if (!have) out[n++] = x;
            }
        std::sort(out, out + n);
        return n;
    }
    void play(bool onlyNew)
    {
        int run[32]; const int n = spreadOut(run);
        const bool down = s.order == 1 || (s.order == 2 && (strums & 1));
        const float ms = 0.001f * sr;
        int order[32];
        for (int i = 0; i < n; ++i) order[i] = down ? n - 1 - i : i;
        if (s.order == 3) for (int i = n - 1; i > 0; --i) std::swap(order[i], order[(int)(rng.uni() * (float)(i + 1)) % (i + 1)]);
        ++strums;
        int k = 0;
        for (int i = 0; i < n; ++i)
        {
            const int note = run[order[i]];
            if (onlyNew)
            {
                bool had = false;
                for (Voice& a : v) had = had || (a.on && a.gate && a.tag == 0 && a.note == note);
                if (had) continue;
            }
            const float pan = place(order[i], n);
            if (s.perform == SLOP)
            {
                const float f = s.feel;
                later((long)(rng.uni() * 170.0f * f * std::sqrt(f) * ms), note, sat(vel * (1 - 0.45f * f * rng.uni())), pan, 0.22f * f * rng.bi());
            }
            else if (s.perform == BLOCK) sound(note, vel, pan, 0, -1, 0, root);
            else later((long)((float)k * (s.perform == HARP ? harpMs(s.feel) : strumMs(s.feel)) * ms), note, sat(vel * (0.88f + 0.12f * rng.uni())), pan, 0);
            ++k;
        }
    }
    void bassOn(int note, float vl)
    {
        const bool legato = low.on && low.gate;
        low.start(note, vl, 0, 0, s.bmove ? (long)(0.8 * bassLen() * 60.0 / bpm * sr) : -1, legato || s.glide > 0.004f);
        low.age = clock;
    }
    double bassLen() const { return s.bmove == 1 ? 1.0 : s.bmove == 5 ? 0.25 : 0.5; }

    void cookNow()
    {
        if (fromHeld)
        {
            notes = Notes{}; int x[HELD]; for (int i = 0; i < nHeld; ++i) x[i] = held[i].note + s.shift;
            std::sort(x, x + nHeld);
            for (int i = 0; i < nHeld && notes.n < 8; ++i) if (!notes.n || notes.v[notes.n - 1] != x[i]) notes.v[notes.n++] = x[i];
            return;
        }
        recipe = cook(root, mask, s.key, s.scale);
        if (!recipe.on) return;                                  // the last button and the key lock went off under a held chord: keep it
        const int oct = s.follow ? 12 * ((root + 1200 - 60) / 12 - 100) : 0;
        notes = voice(recipe, s.voicing, s.spread, s.dbl, s.shift + oct);
        bass = bassNote(recipe, s.bassDial, s.shift);
    }
    void startClock(bool fresh)
    {
        if (!fresh) return;
        walk = 0;
        if (!playing) { freeBeat = 0; beat = 0; step = -1; }
        else
        {   // the song runs: a key a little late still catches its step, an early one waits for the next
            long k = stepAt(beat, len());
            step = beat - onset(k, len()) < 0.35 * len() ? k - 1 : k;
        }
    }
    void begin(bool chord)
    {
        const bool fresh = !active;
        fromHeld = !chord;
        nDue = 0;
        active = true; tail = false;
        single = -1;
        cookNow();
        if (s.bmode != B_SOLO)
        {
            if (clocked()) { startClock(fresh); if (fresh) hush(0); }
            else { hush(0); play(false); }
        }
        else hush(0);
        if (chord ? s.bmode != B_OFF : s.bmode >= B_ALWAYS) bassFrom(chord ? bass : lowNote(root), fresh);
    }
    int lowNote(int n) const { int b = 31; while (mod12(b) != mod12(n + s.shift)) ++b; return b + 12 * (s.bassDial / 3); }
    void bassFrom(int note, bool fresh)
    {
        bassRoot = note;
        if (!s.bmove) { bassOn(note, vel); return; }
        const double L = bassLen();
        if (!playing && fresh && !clocked()) { freeBeat = beat = 0; }
        const long k = stepAt(beat, L);
        bstep = !playing && fresh ? k - 1 : beat - onset(k, L) < 0.35 * L ? k - 1 : k;
    }
    void end()                                                   // every key is up
    {
        if (s.hold || pedal) { tail = true; return; }
        finish();
    }
    void finish() { active = tail = false; nDue = 0; hush(0); hush(1); low.stop(); single = -1; }

    // ---- events -----------------------------------------------------------------------------------------------------------
    void noteOn(int note, float vl)
    {
        const int b = button(note);
        if (b == -2) return;
        if (b >= 8) { ++ask[b - 8]; return; }
        if (b >= 0) { pressed |= 1 << b; if (active && !fromHeld) { mask = pressed; change(); } return; }
        for (int i = 0; i < nHeld; ++i) if (held[i].note == note) { for (int k = i; k + 1 < nHeld; ++k) held[k] = held[k + 1]; --nHeld; break; }
        if (nHeld == HELD) { for (int k = 0; k + 1 < nHeld; ++k) held[k] = held[k + 1]; --nHeld; }
        held[nHeld++] = { note, vl };
        if (tail && nHeld == 1 && !chords()) finish();
        root = note; vel = vl;
        if (chords()) { hush(1); mask = nowMask(); seenMask = s.mask; begin(true); return; }
        if (clocked() && s.bmode != B_SOLO) { begin(false); return; }
        if (active) { hush(0); active = false; nDue = 0; }
        single = note + s.shift;
        if (s.bmode != B_SOLO) { hush(1, note); sound(clampi(note + s.shift), vl, 0, 0, -1, 1, note); }
        if (s.bmode >= B_ALWAYS) bassFrom(lowNote(note), !low.gate);
    }
    static int clampi(int n) { return n < 12 ? 12 : n > 115 ? 115 : n; }
    void noteOff(int note)
    {
        const int b = button(note);
        if (b == -2 || b >= 8) return;
        if (b >= 0) { pressed &= ~(1 << b); return; }            // letting go of a button leaves the chord that sounds alone
        bool had = false;
        for (int i = 0; i < nHeld; ++i) if (held[i].note == note) { for (int k = i; k + 1 < nHeld; ++k) held[k] = held[k + 1]; --nHeld; had = true; break; }
        if (!had) return;
        if (!pedal && !s.hold) hush(1, note);
        if (nHeld == 0) { end(); return; }
        if (active && fromHeld) cookNow();
    }
    void setPedal(bool on)
    {
        pedal = on;
        if (on || s.hold) return;
        for (Voice& a : v) if (a.on && a.gate && a.tag == 1) { bool h = false; for (int i = 0; i < nHeld; ++i) h = h || held[i].note == a.key; if (!h) a.stop(); }
        if (nHeld == 0) finish();
    }
    void allOff(bool now)
    {
        nHeld = 0; pressed = 0; pedal = false; finish();
        if (now) { for (Voice& a : v) a.kill(); low.kill(); }
    }

    // A button, the key lock or a dial moved while the chord sounds: only the notes that differ move.
    void change()
    {
        const Notes was = notes; const int wasBass = bass;
        cookNow();
        if (!same(was, notes) && !clocked() && s.bmode != B_SOLO)
        {
            int run[32]; const int n = spreadOut(run);
            for (Voice& a : v) if (a.on && a.gate && a.tag == 0) { bool keep = false; for (int i = 0; i < n; ++i) keep = keep || run[i] == a.note; if (!keep) a.stop(); }
            nDue = 0;
            play(true);
        }
        if (bass != wasBass && s.bmode != B_OFF) { if (s.bmove) bassRoot = bass; else if (low.gate) { low.note = bass; bassRoot = bass; if (s.glide <= 0.004f) low.start(bass, vel, 0, 0, -1, false); } }
    }
    void block()                                                 // once a block, after the settings are in
    {
        if (tail && !s.hold && !pedal && nHeld == 0) finish();
        if (active && !fromHeld)
        {
            if (s.mask != seenMask && !pressed && (s.mask || s.key)) mask = s.mask;      // a touch button changed under the chord
            change();
        }
        seenMask = s.mask;
    }

    // ---- the clock ----------------------------------------------------------------------------------------------------------
    double len() const { static const double b[] = { 2, 1, 2.0 / 3, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 }; return b[s.rate]; }
    double onset(long k, double L) const { return ((double)k + ((k & 1) ? 0.34 * s.swing : 0.0)) * L; }
    long stepAt(double b, double L) const { long k = (long)std::floor(b / L); if (b < onset(k, L)) --k; return k; }
    void transport(bool run, double ppq, float tempo)
    {
        bpm = tempo; playing = run;
        if (run)
        {
            if (!wasPlaying || std::fabs(ppq - lastEnd) > 0.02) { step = stepAt(ppq - 1e-4, len()); bstep = stepAt(ppq - 1e-4, bassLen()); }     // started or jumped
            beat = ppq;
        }
        else { if (wasPlaying) { freeBeat = beat; } beat = freeBeat; }
        if (seenLen != len()) { seenLen = len(); step = stepAt(beat - 1e-4, seenLen); }             // another rate counts in other steps
        if (seenBass != bassLen()) { seenBass = bassLen(); bstep = stepAt(beat - 1e-4, seenBass); }
        wasPlaying = run;
    }
    void hit(const int* run, int n, int from, int to, float vl, long gate, float roll)
    {
        for (int i = from, k = 0; i < to; ++i, ++k)
            if (roll > 0.5f && k) { if (nDue < QUEUE) later((long)((float)k * roll), -run[i], vl, place(i, n), (float)gate); }     // a negative note: `off` holds its length
            else sound(run[i], vl, place(i, n), 0, gate, 0, root);
    }
    void tickStep(long k)
    {
        int run[32]; const int n = spreadOut(run);
        if (!n) return;
        const float period = (float)(len() * 60.0 / bpm * sr);
        if (s.perform == PATTERNS)
        {
            const char* p = patternOf[s.pattern]; const int L = (int)std::strlen(p);
            const int at = (int)(playing ? ((k % L) + L) % L : (walk++) % L);
            const char ch = p[at];
            if (ch == '.' || ch == '-') return;
            int ties = 0; while (ties < L - 1 && p[(at + 1 + ties) % L] == '-') ++ties;
            const long gate = (long)(period * ((float)ties + s.gate));
            const float soft = 1 - 0.55f * s.feel;
            const int half = std::max(1, n / 2);
            hit(run, n, ch == 'h' ? half : 0, ch == 'l' ? half : n, sat(vel * (ch == 'x' ? soft : ch == 'X' ? 1.0f : lerp(1.0f, soft, 0.5f))), gate, strumMs(s.feel) * 0.12f * 0.001f * sr);
            return;
        }
        int i; bool accent;
        if (s.order == 3) { i = (int)(rng.uni() * (float)n) % n; accent = (walk % 4) == 0; ++walk; }
        else
        {
            const int cyc = s.order == 2 && n > 2 ? 2 * n - 2 : n, w = walk++ % cyc;
            accent = w == 0;
            i = s.order == 1 ? n - 1 - w : w < n ? w : cyc - w;
        }
        sound(run[i], sat(vel * (accent ? 1.0f : 1 - 0.6f * s.feel)), place(i, n), 0, (long)(period * s.gate), 0, root);
    }
    void bassStep(long k)
    {
        const int fifth = recipe.on && !fromHeld ? climbFifth() : 7;
        const int i = (int)(((k % 16) + 16) % 16);
        int n = bassRoot; bool go = true; float vl = vel;
        if (s.bmove == 3) n += (i & 1) ? 12 : 0;
        else if (s.bmove == 4) { static const int f[8] = { 0, 0, 1, 0, 2, 0, 1, 2 }; n += f[i & 7] == 1 ? fifth : f[i & 7] == 2 ? 12 : 0; }
        else if (s.bmove == 5) { static const char p[] = "X..x..X.x..X.oxo"; go = p[i] != '.'; if (p[i] == 'o') n += 12; if (p[i] != 'X') vl *= 0.8f; }
        if (go) bassOn(n, vl);
    }
    int climbFifth() const { const Type& t = typeOf[recipe.type]; for (int i = 0; i < t.n; ++i) if (t.iv[i] >= 6 && t.iv[i] <= 8) return t.iv[i]; return 7; }

    // ---- sound: up to TICK samples. chord on L R, bass on bl br -------------------------------------------------------------
    void render(float* L, float* R, float* bl, float* br, int n)
    {
        const double b1 = beat + (double)n * bpm / (60.0 * sr);
        if (active && s.bmode != B_SOLO && clocked()) { const long k = stepAt(b1 - 1e-9, len()); if (k > step) { step = k; tickStep(k); } }
        if (s.bmove && s.bmode != B_OFF && (active || (nHeld && s.bmode >= B_ALWAYS)))
        { const long k = stepAt(b1 - 1e-9, bassLen()); if (k > bstep) { bstep = k; bassStep(k); } }
        beat = b1; if (!playing) freeBeat = b1; lastEnd = b1;

        for (int i = 0; i < nDue;)
        {
            if ((due[i].at -= n) <= 0)
            {
                const Due d = due[i]; due[i] = due[--nDue];
                if (d.note < 0) sound(-d.note, d.vel, d.pan, 0, (long)d.off, 0, root); else sound(d.note, d.vel, d.pan, d.off, -1, 0, root);
            }
            else ++i;
        }
        for (int i = 0; i < n; ++i) L[i] = R[i] = bl[i] = br[i] = 0;
        vibP += s.vibHz * (float)n / sr; vibP -= std::floor(vibP);
        Common c; c.sr = sr; c.waves = &drawn; c.bend = bend * s.bend + s.tune * 0.01f; c.tone = s.tone * 4.0f;
        const float dep = std::min(1.0f, s.vib + 0.6f * press);
        c.vib = dep * dep * 0.9f * sinT(vibP);
        sounding = 0;
        for (Voice& a : v) if (a.on) { a.render(s.chord, c, 0.38f, 1, L, R, n); ++sounding; }
        c.vib = 0;
        if (low.on)
        {
            const float g = s.glide <= 0.004f ? 1.0f : std::min(1.0f, (float)n / (sr * (0.004f + 0.25f * s.glide * s.glide)));
            low.render(s.bass, c, 1.0f * s.bassLevel * s.bassLevel, g, bl, br, n); ++sounding;
        }
        clock += n;
    }
};

}  // namespace cz
