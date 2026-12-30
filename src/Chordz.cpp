// GreasyCratez Chordz: a chord synth. One key plays a whole chord. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// Signal flow:
//   MIDI -> keys and the eight chord buttons -> src/cz_chord.h: which notes (key lock, voicing dial, spread, double)
//   -> src/cz_engine.h: when they start (block, strum, slop, arp, pattern, harp) -> up to 20 voices (src/cz_voice.h: Analog, FM
//   or Reed; src/cz_more.h: Saws, Organ, Pluck, Mallet or Choir; two layers and a sub, filter) -> src/cz_fx.h: drive -> squeeze -> phaser -> chorus -> tremolo -> echo -> tape ->
//   reverb -> width -> volume -> out. The bass is one voice of its own; it joins before the effects or after them (Bass In FX).
//   The notes the voices play also go out as MIDI (src/cz_midiout.h) when Output is MIDI or Both.
//
// Parameters (the list, order and ids live in tools/panel.py, which writes src/cz_params.h; never reorder them):
//   0 Volume (the MPC nudges parameter 0 on every load, so it is the harmless one), then PLAY, CHORD, SOUND, BASS, MOTION,
//   SPACE, the eight buttons as on / off, and last the display parameters: which buttons and keys are lit, the chord's name,
//   its notes and a line of state. They are worked out about thirty times a second on the audio thread, reported only when they
//   change, never in the two seconds after a load. Nothing in the sound reads them. After those the four of MIDI out:
//   the factory programs stop before them, so picking a program keeps the routing.
//
// Realtime: no allocation, locks, files or logging in process(). Everything is built in the constructor and prepare().
#include "cz_engine.h"
#include "cz_fx.h"
#include "cz_midiout.h"
#include "cz_params.h"
#include "cz_bank.h"
#include "gc_preset_report.h"

#include <memory>

using namespace cz;

class Chordz : public mpc::Plugin {
    std::unique_ptr<Engine> eng;
    std::unique_ptr<Fx> fx;
    MidiOut mout;
    FxSet set_;
    std::atomic<bool> clear{true};
    std::atomic<uint32_t> noteLo{0}, noteHi{0};            // the chord's notes for the screen, a byte each
    float sr = 44100.0f, wheel = 0, bassVol = 0, own = 1;             // own: our own sound, faded by Output
    bool wheelMoved = false;
    int liveClock = 0, liveQuiet = 0, nextShow = 0;
    int wordsOf = -1, wordsIn = 0;                         // the engines and the way of playing whose words are on the screen
    int want[kLive] = {}, shown[kLive] = {};

    static mpc::PluginInfo infoForHost() {
        mpc::PluginInfo i;
        i.name = "Chordz";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('C', 'h', 'd', 'z');     // == "uid" in plugin.json
        i.version = 2010;                               // 0.2.1 = X*10000 + Y*1000 + Z*10
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 441000;
        return i;
    }
    static int pick(float x, int n) { return std::min(n - 1, std::max(0, int(x + 0.5f))); }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }

    // ---- parameters -> settings, once a block ------------------------------------------------------------------
    void derive(const float* p, const mpc::ProcessContext& ctx) {
        auto pc = [&](int k) { return p[k] * 0.01f; };
        const int wh = pick(p[kwheel], 6);
        const float w = wheelMoved ? wheel : 0.0f;
        Set& s = eng->s;
        s.voicing = std::min(12, whole(p[kvoicing]) + (wh == 0 ? whole(w * 9) : 0));
        s.bassDial = std::min(9, whole(p[kbassdial]) + (wh == 4 ? whole(w * 6) : 0));
        s.spread = pick(p[kspread], 4); s.dbl = pick(p[kdouble], 4); s.follow = p[kfollow] > 0.5f;
        s.perform = pick(p[kperform], 8); s.feel = pc(kfeel); s.rate = pick(p[krate], 8); s.key = pick(p[kkey], 13); s.scale = pick(p[kscale], 7);
        s.order = pick(p[korder], 4); s.pattern = pick(p[kpattern], 12); s.gate = pc(kgate); s.swing = pc(kswing);
        static const int zones[] = {-1, 24, 36, 48};
        s.zone = zones[pick(p[kzone], 4)]; s.layout = pick(p[klayout], 2); s.hold = p[khold] > 0.5f;
        s.shift = 12 * whole(p[koct]) + whole(p[ktrans]); s.tune = p[ktune]; s.bend = float(whole(p[kbend]));
        s.tone = pc(ktone) + (wh == 2 ? w : 0); s.bassLevel = pc(kbasslevel);
        s.vib = sat(pc(kvibrato) + (wh == 1 ? w : 0)); s.vibHz = p[kvrate];
        s.bmode = pick(p[kbmode], 4); s.bmove = pick(p[kbmove], 6); s.glide = pc(kglide);
        s.mask = 0;
        for (int b = 0; b < 8; b++) if (p[kdim + b] > 0.5f) s.mask |= 1 << b;
        Patch& c = s.chord;
        c.engine = pick(p[kengine], ENGINES); c.shape = pc(kshape); c.color = pc(kcolor); c.sub = pc(ksub); c.detune = pc(kdetune); c.wide = pc(kwide);
        c.cutoff = pc(kcutoff); c.reso = pc(kreso); c.env = pc(kenv); c.touch = pc(ktouch); c.drive = 0;
        c.attack = pc(kattack); c.decay = pc(kdecay); c.sustain = pc(ksustain); c.release = pc(krelease);
        Patch& b = s.bass;
        b.engine = pick(p[kbengine], ENGINES); b.shape = pc(kbshape); b.color = pc(kbcolor); b.sub = pc(kbsub); b.detune = 0.05f; b.wide = 0;
        b.cutoff = pc(kbcutoff); b.reso = pc(kbreso); b.env = pc(kbenv); b.touch = c.touch * 0.6f; b.drive = pc(kbdrive);
        b.attack = pc(kbattack); b.decay = pc(kbdecay); b.sustain = pc(kbsustain); b.release = pc(kbrelease);

        const mpc::Transport& t = ctx.transport;
        float bpm = float(t.bpm);
        if (!t.tempoValid || !(bpm >= 20 && bpm <= 400)) bpm = 120;
        eng->transport(t.valid && t.playing && t.ppqValid && std::isfinite(t.ppqPos), t.ppqPos, bpm);

        FxSet& f = set_;
        const float all = pc(kfx);                                              // FX scales every amount at once
        f.sr = sr; f.amp = 1; f.morph = 0; f.drive = pc(kdrive); f.squeeze = pc(ksqueeze); f.wah = 0; f.rotary = false;
        f.cMix = sat(pc(kchorus) * all); f.cType = pick(p[kctype], 5); f.cHz = p[kcrate]; f.cDepth = pc(kcdepth);
        f.pMix = sat(pc(kphaser) * all); f.pHz = p[kprate]; f.pDepth = pc(kpdepth); f.pFb = pc(kpfb);
        static const int tt[] = {0, 1, 3};
        static const float tb[] = {4, 2, 1, 0.75f, 0.5f, 1.0f / 3, 0.25f};      // beats a turn
        f.tType = tt[pick(p[kttype], 3)]; f.tHz = bpm / (60.0f * tb[pick(p[ktrate], 7)]); f.tShape = pc(ktshape);
        f.tDepth = sat(pc(ktremolo) * all + (wh == 3 ? w : 0));
        f.lofi = sat(pc(ktape) * all); f.lcut = 70; f.hcut = 4600; f.mono = 0.25f; f.wow = 0.62f; f.flutter = 0.4f; f.tape = 0.5f; f.drops = 0.25f;
        f.dust = 0; f.hiss = 0.35f; f.hum = 0; f.warp = 0.15f; f.bits = 0; f.rate = 0; f.alias = 1; f.pump = 0;
        static const float eb[] = {0.25f, 1.0f / 3, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
        const int et = pick(p[ketime], 9);
        f.eMix = sat(pc(kecho) * all); f.eTape = et == 8; f.eSamples = (et < 7 ? eb[et] * 60.0f / bpm : et == 7 ? 0.105f : 0.34f) * sr;
        f.eFb = pc(kerep); f.eTone = pc(ketone);
        f.rMix = sat(pc(kreverb) * all); f.rSize = pc(krsize); f.rDamp = pc(krdamp); f.air = pc(kair);
        f.width = pc(kwidth); f.volume = dB(p[kvolume]);
        eng->block();
    }
    void route(const float* p, int frames) {                                    // where the MIDI goes, once a block
        const int what = pick(p[ksend], 3), mode = p[koutput] < 0.5f ? 0 : what == 0 ? 3 : what, c = pick(p[kchordch], 16), l = pick(p[kmidibass], 17);
        const int ch = c ? c : -1, low = l == 0 ? -1 : l == 1 ? ch : l - 1;      // chord: Off, Ch 2...; bass: Off, As chord, Ch 2...; here channels count from 0, -1 = not sent
        mout.block(mode & 1 ? ch : -1, mode & 2 ? low : -1, frames, sr);
    }

    void midi(const mpc::MidiEvent& e) {
        if (e.status() < 0x80 || e.status() == 0xF0 || !mout.accept(e.status(), e.channel(), e.note() & 127, e.velocity())) return;
        event(e);
        mout.sync(*eng);
    }
    void event(const mpc::MidiEvent& e) {
        if (e.isNoteOn()) { eng->noteOn(e.note() & 127, float(e.velocity()) / 127.0f); return; }
        if (e.isNoteOff()) { eng->noteOff(e.note() & 127); return; }
        if (e.isPitchBend()) { eng->bend = float(e.pitchBend()) / 8192.0f; mout.control(0xE0, 0, e.pitchBend()); return; }
        if (e.isAftertouch()) { eng->press = float(e.data[1] & 127) / 127.0f; mout.control(0xD0, 0, e.data[1] & 127); return; }
        if (!e.isController()) return;
        const int cc = e.controller(), v = e.controllerValue();
        if (cc == 1) {
            wheel = float(v) / 127.0f; wheelMoved = true;
            const int wh = pick(get(kwheel), 6);
            if (wh != 0 && wh != 4) mout.control(0xB0, 1, v);                   // on a dial it already changes the notes
        }
        else if (cc == 64) eng->setPedal(v >= 64);
        else if (cc == 121) { eng->bend = eng->press = 0; wheel = 0; wheelMoved = false; eng->setPedal(false); }
        else if (cc == 120 || cc == 123) eng->allOff(cc == 120);
    }

    void put(int k, float v) {                                                  // a pad moved a knob: tell the screen
        v = std::min(param(k).max, std::max(param(k).min, v));
        if (get(k) == v) return;
        set(k, v);
        notifyHostParameterChanged(k);
    }
    void pads() {                                                               // the four pads after the eight buttons
        int* a = eng->ask;
        if (a[0] | a[1]) put(kvoicing, float(whole(get(kvoicing)) + a[1] - a[0]));
        if (a[2] & 1) put(khold, get(khold) > 0.5f ? 0.0f : 1.0f);
        if (a[3] & 1) put(kbmode, get(kbmode) > 0.5f ? 0.0f : 1.0f);
        a[0] = a[1] = a[2] = a[3] = 0;
    }

    // ---- the screen: lit buttons, lit keys, the chord in words ----------------------------------------------------
    static int hash(uint32_t a, uint32_t b) { uint32_t h = (a * 2654435761u) ^ (b * 40503u + 77u); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return int(h & 0xFFFF); }
    void show(int frames) {
        if (liveQuiet > 0) { liveQuiet -= frames; return; }
        if ((liveClock -= frames) > 0) return;
        liveClock = int(sr / 30);
        const Engine& g = *eng;
        // Shape and Feel read differently with another engine or way of playing: once the knob has settled, ask for their words again
        const int words = g.s.chord.engine + 16 * g.s.bass.engine + 256 * g.s.perform;
        if (words != wordsOf) { wordsIn = wordsOf < 0 ? 0 : 6; wordsOf = words; }
        else if (wordsIn > 0 && --wordsIn == 0) requestDisplayUpdate();
        const int m = g.active && !g.fromHeld ? g.mask : g.nowMask();
        auto w = [&](int k) -> int& { return want[k - kSound]; };
        w(kltype) = m & 15; w(klext) = m >> 4;
        // two octaves of keys: the chord folded so its lowest note is in the first one; 1 = chord, 2 = bass
        int key[24] = {}, lowest = 127;
        for (const Voice& a : g.v) if (a.on && a.gate) lowest = std::min(lowest, a.note);
        const int base = 12 * (lowest / 12);
        for (const Voice& a : g.v) if (a.on && a.gate) { int k = a.note - base; while (k > 23) k -= 12; if (k >= 0) key[k] = 1; }
        if (g.low.on && g.low.gate) key[mod12(g.low.note)] = 2;
        for (int j = 0; j < kGroups; j++) w(klkey0 + j) = key[3 * j] + 3 * key[3 * j + 1] + 9 * key[3 * j + 2];
        const bool chord = g.active && !g.fromHeld;
        w(ksname) = packName(g.recipe, chord ? -1 : g.single >= 0 && g.nHeld ? g.single : -1);
        if (!chord && !(g.single >= 0 && g.nHeld)) w(ksname) = 0;
        uint32_t lo = 0, hi = 0;
        if (g.active) for (int i = 0; i < g.notes.n; i++) (i < 4 ? lo : hi) |= uint32_t(g.notes.v[i]) << (8 * (i & 3));
        noteLo.store(lo, std::memory_order_relaxed); noteHi.store(hi, std::memory_order_relaxed);
        w(ksnotes) = lo | hi ? std::max(1, hash(lo, hi)) : 0;
        w(ksinfo) = hash(uint32_t(g.s.key * 8 + g.s.scale), uint32_t(g.s.perform * 64 + g.s.bmode * 4 + (g.s.hold ? 1 : 0)));
        w(kchordto) = mout.state(false); w(kbassto) = mout.state(true);
        int sent = 0;
        for (int i = 0; i < kLive && sent < 8; i++) {                           // at most eight reports a look
            const int j = (nextShow + i) % kLive;
            if (want[j] == shown[j]) continue;
            shown[j] = want[j];
            set(kSound + j, float(want[j]));
            notifyHostParameterChanged(kSound + j);
            if (++sent == 8) nextShow = (j + 1) % kLive;
        }
    }

  public:
    Chordz() : mpc::Plugin(infoForHost()), eng(std::make_unique<Engine>()), fx(std::make_unique<Fx>()) {
        std::vector<float> seed(Count);
        for (int j = 0; j < Count; j++) {
            auto d = descriptor(j);
            if (j >= kSound && j < kSound + kLive) d.automatable = false;
            addParam(d);
            seed[j] = d.def;
        }
        for (const auto& program : factoryBank) {
            std::vector<float> v(seed.begin(), seed.begin() + kSound + kLive);    // the routing is not part of a program
            for (int j = 0; j < program.count; j++) v[program.values[j].id] = program.values[j].value;
            addProgram(program.name, v);
        }
        eng->reset(sr); fx->reset(sr);
    }

    bool formatValue(int index, float value, std::string& out) override {
        char b[48];
        const int n = whole(value);
        auto word = [&](const char* s) { out = s; return true; };
        auto print = [&](const char* f, double x) { std::snprintf(b, sizeof b, f, x); out = b; return true; };
        auto two = [&](const char* lo, const char* hi, const char* mid) {
            if (n == 0) out = mid; else { std::snprintf(b, sizeof b, "%s %d", n < 0 ? lo : hi, std::abs(n)); out = b; }
            return true;
        };
        const int perform = pick(get(kperform), 8);
        switch (index) {
            case kvoicing: case kbassdial: std::snprintf(b, sizeof b, n ? "%+d" : "0", n); return word(b);
            case kfeel:                                                         // what the knob is right now
                if (perform == STRUM || perform == STRUM2) return print("%.0f ms", Engine::strumMs(value * 0.01f));
                if (perform == HARP) return print("%.0f ms", Engine::harpMs(value * 0.01f));
                break;
            case ktone: return two("Dark", "Open", "Even");
            case kenv: case kbenv: return two("Down", "Up", "Off");
            case kshape: case kbshape: {
                const int e = pick(get(index == kshape ? kengine : kbengine), ENGINES);
                if (e == FM) { static const char* r[] = {"1 : 1/2", "1 : 1", "1 : 2", "1 : 3", "1 : 4", "1 : 5", "1 : 7", "1 : 11", "1 : 14"}; return word(r[std::min(8, int(value * 0.08999f))]); }
                if (e == REED) { if (n <= 0) return word("Tine"); if (n >= 100) return word("Reed"); break; }
                auto named = [&](std::initializer_list<const char*> names) {     // the named places along the knob, a number between them
                    const float at = value * 0.01f * float(names.size() - 1); const int k = whole(at);
                    if (std::fabs(at - float(k)) > 0.17f) return false;
                    out = *(names.begin() + k); return true;
                };
                if (e == SAWS) return print("%.0f ct", 100 * (0.03 + 0.62 * value * value * 1e-4));
                if (e == ORGAN) { if (named({"Flute", "Jazz", "Gospel", "Chapel", "Full"})) return true; break; }
                if (e == PLUCK) { if (named({"Nylon", "Steel", "Wire"})) return true; break; }
                if (e == MALLET) { if (named({"Wood", "Vibes", "Glass", "Bell"})) return true; break; }
                if (e == CHOIR) { if (named({"Oo", "Oh", "Ah", "Eh", "Ee"})) return true; break; }
                if (n <= 3) return word("Triangle");
                if (n >= 31 && n <= 36) return word("Saw");
                if (n >= 64 && n <= 69) return word("Square");
                if (n >= 97) return word("Pulse");
                break;
            }
            case ktrans: std::snprintf(b, sizeof b, n ? "%+d st" : "0 st", n); return word(b);
            case koct: std::snprintf(b, sizeof b, n ? "%+d" : "0", n); return word(b);
            case kbend: if (n == 0) return word("Off"); break;
            case ksname: out = chordName(n); return true;
            case ksnotes: {
                out.clear();
                const uint32_t w[2] = {noteLo.load(std::memory_order_relaxed), noteHi.load(std::memory_order_relaxed)};
                for (int i = 0; n && i < 8; i++) {
                    const int k = int((w[i >> 2] >> (8 * (i & 3))) & 255);
                    if (!k) continue;
                    const std::string s = noteName(k);
                    if (out.size() + s.size() + 1 > 31) break;                  // the MPC shows 31 characters at most
                    if (!out.empty()) out += ' ';
                    out += s;
                }
                return true;
            }
            case ksinfo: {
                const int k = pick(get(kkey), 13);
                static const char* sc[] = {"major", "minor", "dorian", "phrygian", "lydian", "mixolydian", "harm. minor"};
                if (k) std::snprintf(b, sizeof b, "%s %s   ", pcName[k - 1], sc[pick(get(kscale), 7)]); else std::snprintf(b, sizeof b, "Free   ");
                out = b;
                out += param(kperform).display(float(perform));
                if (get(khold) > 0.5f) out += "   Hold";
                return true;
            }
            case kchordto: case kbassto: {                                      // the value is all it needs: 16 * what + channel
                const char* who = index == kchordto ? "Chord" : "Bass";
                static const char* what[] = {"%s: not sent", "%s: no MIDI port", "%s: Ch %d is your keys'", "%s: sent on Ch %d"};
                std::snprintf(b, sizeof b, what[(n >> 4) & 3], who, (n & 15) + 1);
                return word(b);
            }
            default: break;
        }
        if (index >= kSound && index < kSound + kLive) { out.clear(); return true; }                      // the lamps: no text
        const char* u = unitOf[index];
        if (!*u) return false;
        out = param(index).display(value) + " " + u;                            // the MPC shows only this text, so the unit goes in it
        return true;
    }
    void prepare(double, int) override { reset(); }
    void reset() override { clear.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1) return;
        float p[Count];
        for (int j = 0; j < Count; j++) {
            const float x = get(j);
            p[j] = std::isfinite(x) ? x : param(j).def;
        }
        const float rate = ctx.sampleRate >= 16000 && ctx.sampleRate <= 192000 ? float(ctx.sampleRate) : 44100.0f;
        const bool anew = clear.exchange(false, std::memory_order_acq_rel) || sr != rate;
        if (anew) {
            sr = rate;
            eng->reset(sr); fx->reset(sr);
            wheel = 0; wheelMoved = false;
            liveQuiet = int(2 * sr);
            for (int& x : shown) x = -1;
            wordsOf = -1; wordsIn = 0;
            mout.sync(*eng);
        }
        derive(p, ctx);
        route(p, ctx.numFrames);
        mout.sync(*eng);
        const float ownTo = pick(p[koutput], 3) == 1 && mout.open ? 0.0f : 1.0f;
        if (anew) { bassVol = set_.volume; own = ownTo; }                                         // the first bass note must not fade in
        const bool through = p[kbassfx] > 0.5f;
        const float volK = timeCoef(0.012f, sr);
        int event = 0, done = 0;
        while (done < ctx.numFrames) {
            while (event < ctx.numMidiEvents && ctx.midi[event].sampleOffset <= done) midi(ctx.midi[event++]);
            int n = std::min(TICK, ctx.numFrames - done);
            if (event < ctx.numMidiEvents) n = std::min(n, std::max(1, ctx.midi[event].sampleOffset - done));
            float l[TICK], r[TICK], bl[TICK], br[TICK];
            eng->render(l, r, bl, br, n);
            mout.sync(*eng);
            if (through) for (int i = 0; i < n; i++) { l[i] += bl[i]; r[i] += br[i]; bl[i] = br[i] = 0; }
            fx->process(set_, l, r, n, eng->sounding > 0);
            for (int i = 0; i < n; i++) {
                bassVol += volK * (set_.volume - bassVol);
                own += volK * (ownTo - own);
                if (std::fabs(ownTo - own) < 1e-4f) own = ownTo;                 // exactly 1 when on: the sound is what it was
                ctx.outputs[0][done + i] = own * guard(l[i] + bl[i] * bassVol);
                if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = own * guard(r[i] + br[i] * bassVol);
            }
            done += n;
        }
        while (event < ctx.numMidiEvents) midi(ctx.midi[event++]);
        pads();
        show(ctx.numFrames);
    }
    static float guard(float v) {                                               // untouched up to -2.5 dB, never over 1
        const float a = std::fabs(v);
        if (a <= 0.75f) return v;
        const float o = 0.75f + 0.25f * shape((a - 0.75f) * 4.0f);
        return v < 0 ? -o : o;
    }

    // for the probe
    Engine& engine() { return *eng; }
};
GC_PLUGIN_ENTRY(Chordz)
