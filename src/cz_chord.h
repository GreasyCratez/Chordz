// GreasyCratez Chordz: which notes a key plays. SPDX-License-Identifier: MIT. Copyright (c) 2026 GreasyCratez
//
//   key + the eight buttons (+ the key lock) -> a chord recipe -> a ladder of chord notes up the keyboard -> the voicing dial
//   picks where on the ladder the chord stands -> spread and double -> up to 8 notes; the bass dial picks one more, low down.
// Pure functions on small arrays: no state, no allocation.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace cz {

enum { DIM = 1, MIN = 2, MAJ = 4, SUS = 8, SIX = 16, M7 = 32, MAJ7 = 64, NINE = 128 };       // the buttons, as bits

struct Recipe {
    int root = 0;                                 // pitch class, C = 0
    int type = 0;                                 // which triad: an index into typeOf[]
    int six = 0, seven = 0, nine = 0;             // semitones over the root; 0 = not there
    int seven2 = 0;                               // m7 and M7 held together
    int n = 0, iv[8] = {};                        // the notes, as semitones over the root
    bool on = false;
};

struct Type { const char* name; int n, iv[4]; };
// index = the four type buttons as bits (dim 1, min 2, maj 4, sus 8). Two together make the less common chords.
static const Type typeOf[16] = {
    { "", 0, {} },             { "dim", 3, { 0, 3, 6 } },  { "m", 3, { 0, 3, 7 } },         { "susb2", 3, { 0, 1, 7 } },
    { "", 3, { 0, 4, 7 } },    { "aug", 3, { 0, 4, 8 } },  { "5", 3, { 0, 7, 12 } },        { "8", 2, { 0, 12 } },
    { "sus4", 3, { 0, 5, 7 } }, { "4ths", 3, { 0, 5, 10 } }, { "m11", 4, { 0, 3, 5, 7 } },  { "8", 2, { 0, 12 } },
    { "sus2", 3, { 0, 2, 7 } }, { "8", 2, { 0, 12 } },     { "8", 2, { 0, 12 } },           { "8", 2, { 0, 12 } },
};
static const int scaleOf[7][7] = {
    { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 },
    { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 3, 5, 7, 8, 11 },
};

inline int mod12(int x) { return ((x % 12) + 12) % 12; }

// key: 0 = off, 1..12 = C..B. With the key off and no button there is no chord: single notes.
inline Recipe cook(int note, int mask, int key, int scale)
{
    Recipe c;
    c.root = mod12(note);
    const int type = mask & 15;
    int six = 9, sev = 10, sevM = 11, nine = 14;
    if (!mask && !key) return c;
    c.on = true;
    c.type = type ? type : MAJ;                                  // an extension alone sits on a major chord
    if (!type && key)
    {
        const int* s = scaleOf[scale];
        const int rel = mod12(note - (key - 1));
        int d = -1;
        for (int i = 0; i < 7; ++i) if (s[i] == rel) d = i;
        if (d >= 0)                                              // thirds stacked inside the key
        {
            auto up = [&](int k) { return s[(d + k) % 7] + 12 * ((d + k) / 7) - s[d]; };
            const int third = up(2), fifth = up(4);
            c.type = third == 3 ? (fifth == 6 ? DIM : MIN) : fifth == 8 ? (DIM | MAJ) : MAJ;
            six = up(5); sev = sevM = up(6); nine = up(8);
        }
        else c.type = rel == 6 || (rel == 11 && s[2] == 3) ? DIM : MAJ;          // a borrowed chord
    }
    if (mask & SIX) c.six = six;
    if (mask & M7) c.seven = sev;
    if (mask & MAJ7) { if (c.seven && c.seven != sevM) c.seven2 = sevM; else c.seven = sevM; }
    if (mask & NINE) c.nine = nine;
    const Type& t = typeOf[c.type];
    for (int i = 0; i < t.n; ++i) c.iv[c.n++] = t.iv[i];
    for (int x : { c.six, c.seven, c.seven2, c.nine })
    {
        bool have = x == 0;
        for (int i = 0; i < c.n; ++i) have = have || mod12(c.iv[i]) == mod12(x);
        if (!have && c.n < 8) c.iv[c.n++] = x;
    }
    return c;
}

struct Notes { int n = 0, v[8] = {}; };
inline bool same(const Notes& a, const Notes& b) { if (a.n != b.n) return false; for (int i = 0; i < a.n; ++i) if (a.v[i] != b.v[i]) return false; return true; }

inline bool isTone(const Recipe& c, int note)
{
    const int pc = mod12(note - c.root);
    for (int i = 0; i < c.n; ++i) if (mod12(c.iv[i]) == pc) return true;
    return false;
}
inline int climb(const Recipe& c, int note, int clicks)          // from a chord note, `clicks` chord notes up or down
{
    for (; clicks > 0; --clicks) do ++note; while (!isTone(c, note));
    for (; clicks < 0; ++clicks) do --note; while (!isTone(c, note));
    return note;
}

// The chord as played. Voicing 0 stands on the first chord note from G3 (55) up, so neighbouring chords share a place and
// move by small steps; every click of the dial moves exactly one note.
inline Notes voice(const Recipe& c, int voicing, int spread, int dbl, int shift)
{
    int v[16], n = 0;
    int base = 55;
    while (!isTone(c, base)) ++base;
    base = climb(c, base, voicing);
    for (int i = 0; i < c.n; ++i) v[n++] = i ? climb(c, v[i - 1], 1) : base;
    if (spread == 1 && n > 2) v[n - 2] -= 12;                    // drop 2
    if (spread == 2) for (int i = 1; i < n; i += 2) v[i] += 12;  // every second note an octave up
    if (spread == 3 && n > 1) { v[0] -= 12; v[n - 1] += 12; if (n > 3) v[1] += 12; }
    std::sort(v, v + n);
    if (dbl & 1) v[n++] = v[0] - 12;
    if (dbl & 2) v[n++] = v[c.n > 0 ? c.n - 1 : 0] + 12;
    Notes out;
    for (int i = 0; i < n; ++i) { v[i] += shift; while (v[i] < 28) v[i] += 12; while (v[i] > 103) v[i] -= 12; }
    std::sort(v, v + n);
    for (int i = 0; i < n && out.n < 8; ++i) if (!out.n || out.v[out.n - 1] != v[i]) out.v[out.n++] = v[i];
    return out;
}
// The bass: the root between G1 (31) and F#2 (42), then up or down the chord with its own dial.
inline int bassNote(const Recipe& c, int dial, int shift)
{
    int b = 31;
    while (mod12(b) != c.root) ++b;
    b = climb(c, b, dial) + shift;
    while (b < 21) b += 12;
    while (b > 72) b -= 12;
    return b;
}

// ---- the chord's name, packed in 16 bits so a display parameter can carry it ------------------------------------------
inline int packName(const Recipe& c, int single)                 // single >= 0: just that note
{
    if (single >= 0) return (1 << 14) | (single & 127);
    if (!c.on) return 0;
    const int six = c.six == 0 ? 0 : c.six == 8 ? 1 : 2;
    const int sev = c.seven2 ? 3 : c.seven == 0 ? 0 : c.seven == 11 ? 2 : 1;
    const int nine = c.nine == 0 ? 0 : c.nine == 13 ? 1 : 2;
    return (2 << 14) | c.root | (c.type << 4) | (six << 8) | (sev << 10) | (nine << 12);
}
static const char* const pcName[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
inline std::string noteName(int n) { char b[8]; std::snprintf(b, sizeof b, "%s%d", pcName[mod12(n)], n / 12 - 2 + 0); return b; }
inline std::string chordName(int code)
{
    const int kind = code >> 14;
    if (kind == 0) return "Play a key";
    if (kind == 1) return noteName(code & 127);
    const int type = (code >> 4) & 15, six = (code >> 8) & 3, sev = (code >> 10) & 3, nine = (code >> 12) & 3;
    std::string s = pcName[(code & 15) % 12];
    const bool sus = type == SUS || type == (MAJ | SUS) || type == (DIM | MIN);
    const std::string t = typeOf[type].name;
    if (type == DIM && sev == 1 && !six) { s += "m7b5"; return nine ? s + (nine == 1 ? " b9" : " 9") : s; }
    if (type == DIM && six == 2 && !sev) { s += "dim7"; return nine ? s + (nine == 1 ? " b9" : " 9") : s; }
    if (!sus && type != (MIN | SUS)) { s += t; if (!t.empty() && (t.back() == '5' || t.back() == '8' || t.back() == 's') && (six || sev)) s += " "; }
    const bool full = nine == 2 && sev && sev != 3;              // a plain ninth on a seventh is written as one number
    if (type == (MIN | SUS)) s += sev == 2 ? "m maj11" : sev ? "m11" : "m add11";       // minor with the fourth
    else if (sev == 2) s += full ? "maj9" : "maj7";
    else if (sev == 1) s += full ? "9" : "7";
    else if (sev == 3) s += "7/M7";
    if (sus) s += t;
    if (six == 2) s += sev ? "/13" : nine == 2 ? "6/9" : "6";
    if (six == 1) s += " b6";
    if (nine == 1) s += " b9";
    if (nine == 2 && !full && !(six == 2 && !sev)) s += " add9";
    return s;
}

}  // namespace cz
