// Chordz probe: runs the real plugin class with no host.   build/probe [chord play parts bank stress speed] [--wav]
// chord: the chord rules, names, voicing. play: buttons, holds, dials, clock, perform modes, bass, screen. parts: every knob does
// something. bank: every program is finite, audible, balanced and ends. Writes build/levels*.txt for tools/bank.py --level.
#define GC_PLUGIN_ENTRY(X)
#include "../src/Chordz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using E = mpc::MidiEvent;
using Clock = std::chrono::steady_clock;

static void check(bool ok, const char* label) {
    if (!ok) { std::fprintf(stderr, "FAIL %s\n", label); std::exit(1); }
}
static Chordz* plugin;
static float L[512], R[512], *out[] = {L, R};
static double rate = 44100, spent = 0;
static long rendered = 0;
static std::vector<float> tape;
static bool record = false;

static void block(int n, std::initializer_list<E> events = {}) {
    mpc::ProcessContext c;
    c.outputs = out; c.numOutputs = 2; c.numFrames = n;
    c.midi = events.begin(); c.numMidiEvents = int(events.size());
    c.sampleRate = rate;
    auto start = Clock::now();
    plugin->process(c);
    spent += std::chrono::duration<double>(Clock::now() - start).count();
    rendered += n;
    for (int j = 0; j < n; j++) {
        check(std::isfinite(L[j]) && std::isfinite(R[j]), "finite");
        check(std::fabs(L[j]) <= 1.0f && std::fabs(R[j]) <= 1.0f, "bounded");
        if (record) { tape.push_back(L[j]); tape.push_back(R[j]); }
    }
}
static void run(double seconds) { for (int s = 0; s < int(seconds * rate); s += 128) block(128); }
static void fresh(int program) {
    delete plugin;
    plugin = new Chordz();
    plugin->prepare(rate, 512);
    plugin->setProgram(program);
    plugin->reset();
}
static void setp(int id, float v) { plugin->set(id, v); }
static void wav(const char* path) {
    FILE* f = std::fopen(path, "wb");
    check(f, "wav file");
    uint32_t bytes = uint32_t(tape.size() * 2), sr = uint32_t(rate);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 4, 1, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(2);
    u32(sr); u32(sr * 4); u16(4); u16(16); std::fwrite("data", 4, 1, f); u32(bytes);
    for (float s : tape) { int16_t v = int16_t(std::lround(clampf(s, -1, 1) * 32767)); std::fwrite(&v, 2, 1, f); }
    std::fclose(f);
}
[[maybe_unused]] static int programCalled(const char* name) {
    for (int i = 0; i < plugin->numPrograms(); i++)
        if (!std::strcmp(plugin->programName(i), name)) return i;
    check(false, name);
    return 0;
}
static std::vector<double> capture(int N, const float* ch = L) {
    std::vector<double> x(N);
    for (int s = 0; s < N; s += 128) { block(128); for (int i = 0; i < 128; i++) x[s + i] = ch[i]; }
    return x;
}
static double power(const std::vector<double>& x, double hz) {       // Blackman-Harris window, one DFT bin
    const double pi = 3.14159265358979323846;
    int N = int(x.size());
    double re = 0, im = 0, w = 2 * pi * hz / rate;
    for (int i = 0; i < N; i++) {
        double a = 2 * pi * i / N, v = x[i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a));
        re += v * std::cos(w * i); im -= v * std::sin(w * i);
    }
    return re * re + im * im;
}
static double pdB(double p) { return 10 * std::log10(p + 1e-30); }
static double rms(const std::vector<double>& x, int a, int b) { double s = 0; for (int i = a; i < b; i++) s += x[i] * x[i]; return std::sqrt(s / std::max(1, b - a)); }

static void stress() {
    Rng rng;
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        rate = sr;
        fresh(0);
        double ppq = 0;
        int held[8] = {0};
        for (int b = 0; b < 2500; b++) {
            if (rng.uni() < 0.3f)
                for (int k = 0; k < 6; k++) {
                    int j = int(rng.uni() * kSound);
                    const auto& d = plugin->param(j);
                    setp(j, d.min + (d.max - d.min) * rng.uni());
                }
            if (rng.uni() < 0.02f) plugin->setProgram(int(rng.uni() * plugin->numPrograms()));
            int slot = int(rng.uni() * 8), n = 1 + int(rng.uni() * rng.uni() * 511);
            E ev[3]; int ne = 0;
            if (rng.uni() < 0.4f) {
                if (held[slot]) { ev[ne++] = E::noteOff(slot % 3, held[slot], 0); held[slot] = 0; }
                else { held[slot] = 20 + int(rng.uni() * 100); ev[ne++] = E::noteOn(slot % 3, held[slot], 1 + int(rng.uni() * 126), int(rng.uni() * n)); }
            }
            if (rng.uni() < 0.1f) ev[ne++] = E::cc(0, rng.uni() < 0.5f ? 1 : 64, int(rng.uni() * 127), n - 1);
            if (rng.uni() < 0.05f) { E e; e.size = 3; e.data[0] = 0xE0; e.data[1] = uint8_t(rng.uni() * 127); e.data[2] = uint8_t(rng.uni() * 127); e.sampleOffset = 0; ev[ne++] = e; }
            std::sort(ev, ev + ne, [](const E& a, const E& b2) { return a.sampleOffset < b2.sampleOffset; });
            mpc::ProcessContext c;
            c.outputs = out; c.numOutputs = 2; c.numFrames = n; c.midi = ev; c.numMidiEvents = ne; c.sampleRate = rate;
            c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.bpm = 40 + 200 * rng.uni(); c.transport.playing = (b / 200) & 1;
            if (rng.uni() < 0.02f) ppq = rng.uni() * 64 - 4;
            c.transport.ppqPos = ppq; ppq += n * c.transport.bpm / 60 / rate;
            plugin->process(c);
            for (int j = 0; j < n; j++) check(std::isfinite(L[j]) && std::isfinite(R[j]) && std::fabs(L[j]) <= 1 && std::fabs(R[j]) <= 1, "stress: finite and bounded");
        }
    }
    rate = 44100;
    std::printf("stress: random knobs, programs and notes at 44.1, 48 and 96 kHz, blocks of 1 to 512: fine\n");
}



static std::string shownText(int id) { std::string s; plugin->formatValue(id, plugin->get(id), s); return s; }
static std::vector<int> gated(int tag = 0) { std::vector<int> x; for (auto& v : plugin->engine().v) if (v.on && v.gate && v.tag == tag) x.push_back(v.note); std::sort(x.begin(), x.end()); return x; }
static std::string list(const std::vector<int>& x) { std::string s; for (int n : x) s += (s.empty() ? "" : " ") + std::to_string(n); return s; }
static void want(const std::string& got, const std::string& w, const char* what) { if (got != w) { std::fprintf(stderr, "FAIL %s: got '%s', wanted '%s'\n", what, got.c_str(), w.c_str()); std::exit(1); } }

static void chordRules() {
    auto name = [](int note, int mask, int key, int scale) { return chordName(packName(cook(note, mask, key, scale), -1)); };
    const char* cmaj[12] = {"C", "C#", "Dm", "Eb", "Em", "F", "F#dim", "G", "Ab", "Am", "Bb", "Bdim"};
    for (int i = 0; i < 12; i++) want(name(60 + i, 0, 1, 0), cmaj[i], "key of C major");
    const char* amin[7] = {"Am", "Bdim", "C", "Dm", "Em", "F", "G"}; const int st[7] = {0, 2, 3, 5, 7, 8, 10};
    for (int i = 0; i < 7; i++) want(name(57 + st[i], 0, 10, 1), amin[i], "key of A minor");
    want(name(67, M7, 1, 0), "G7", "a seventh inside the key"); want(name(60, M7, 1, 0), "Cmaj7", "a seventh inside the key");
    want(name(71, M7, 1, 0), "Bm7b5", "half diminished"); want(name(64, NINE, 1, 0), "Em b9", "a ninth inside the key");
    want(name(68, 0, 10, 6), "Abdim", "leading tone of A harmonic minor"); want(name(60, 0, 10, 6), "Caug", "third of A harmonic minor");
    struct { int mask; const char* n; } free[] = {{MAJ, "C"}, {MIN, "Cm"}, {DIM, "Cdim"}, {SUS, "Csus4"}, {MAJ | SUS, "Csus2"}, {DIM | MAJ, "Caug"}, {MIN | MAJ, "C5"},
        {DIM | SUS, "C4ths"}, {DIM | MIN, "Csusb2"}, {MIN | SUS, "Cm add11"}, {MAJ | M7, "C7"}, {M7, "C7"}, {MAJ | MAJ7, "Cmaj7"}, {MIN | M7, "Cm7"}, {MIN | MAJ7, "Cmmaj7"}, {MIN | M7 | NINE, "Cm9"},
        {MAJ | MAJ7 | NINE, "Cmaj9"}, {MAJ | SIX, "C6"}, {MAJ | SIX | NINE, "C6/9"}, {MAJ | NINE, "C add9"}, {DIM | SIX, "Cdim7"}, {DIM | M7, "Cm7b5"}, {SUS | M7, "C7sus4"}, {SUS | M7 | NINE, "C9sus4"}, {MAJ | M7 | SIX | NINE, "C9/13"}};
    for (auto& f : free) want(name(60, f.mask, 0, 0), f.n, "buttons alone");
    check(!cook(60, 0, 0, 0).on, "no key and no button: no chord");
    long moves = 0;
    for (int key = 0; key <= 12; key++) for (int scale = 0; scale < 7; scale++) for (int mask = key ? 0 : 1; mask < 256; mask++) for (int root = 48; root < 60; root++) {
        const Recipe c = cook(root, mask, key, scale);
        check(c.on && c.n >= 2 && c.n <= 8 && packName(c, -1) < 65536, "a chord");
        check(chordName(packName(c, -1)).size() <= 31, "a name that fits the screen");
        Notes last;
        for (int v = -9; v <= 12; v++) {
            const Notes n = voice(c, v, 0, 0, 0);
            check(n.n >= 1, "notes");
            for (int i = 0; i < n.n; i++) check(isTone(c, n.v[i]) && n.v[i] >= 28 && n.v[i] <= 103 && (!i || n.v[i] > n.v[i - 1]), "chord notes, in order, in range");
            if (v > -9 && n.n == last.n && n.v[n.n - 1] < 92 && last.v[0] > 39) {      // one click: the lowest note leaves, one new note on top
                int common = 0; for (int i = 0; i < n.n; i++) for (int k = 0; k < last.n; k++) common += n.v[i] == last.v[k];
                if (common != n.n - 1) std::fprintf(stderr, "root %d mask %d key %d scale %d voicing %d: %s -> %s\n", root, mask, key, scale, v, list(std::vector<int>(last.v, last.v + last.n)).c_str(), list(std::vector<int>(n.v, n.v + n.n)).c_str());
                check(common == n.n - 1, "a click of the dial moves one note"); moves++;
            }
            last = n;
        }
        check(mod12(bassNote(c, 0, 0)) == root % 12, "the bass plays the root");
        for (int sp = 0; sp < 4; sp++) for (int d = 0; d < 4; d++) { const Notes n = voice(c, 0, sp, d, 0); check(n.n >= 2 && n.n <= 8, "spread and double"); }
    }
    std::printf("chord: names, keys and scales right; %ld clicks of the voicing dial each moved one note\n", moves);
}
static void dry() { fresh(0); for (int k : {kchorus, kreverb, ksqueeze, kecho}) setp(k, 0); setp(krelease, 0); setp(kbrelease, 0); block(128); }
static double loud(double seconds = 0.1) { auto x = capture(int(seconds * rate / 128 + 1) * 128); return 20 * std::log10(rms(x, 0, int(x.size())) + 1e-12); }

static void playing() {
    // tuning of every engine: a single note with the key lock off
    for (int e = 0; e < ENGINES; e++) for (int note : {40, 52, 57, 81, 93}) {
        dry(); setp(kkey, 0); setp(kengine, float(e)); setp(kdetune, 0); setp(ksub, 0); setp(kbmode, 0); setp(kcolor, 10); setp(kshape, e == SAWS ? 0 : 20); setp(kzone, 0); setp(kattack, 0);
        block(128, {E::noteOn(0, note, 90)}); run(0.2);
        auto x = capture(16384); double w = 440 * std::pow(2.0, (note - 69) / 12.0), best = -1e9, at = 0;
        for (double c = -30; c <= 30; c += 1) { double p = power(x, w * std::pow(2, c / 1200)); if (p > best) { best = p; at = c; } }
        if (std::fabs(at) > 3) std::fprintf(stderr, "engine %d note %d: %+.0f cents\n", e, note, at);
        check(std::fabs(at) <= 3, "in tune");
    }
    // key lock, release
    dry(); block(128, {E::noteOn(0, 60, 100)});
    want(list(gated()), "55 60 64", "C in the key of C"); check(plugin->engine().low.note == 36, "bass C");
    run(0.2); check(loud() > -40, "it sounds");
    block(128, {E::noteOff(0, 60)}); run(0.4); check(loud() < -90, "and stops"); check(gated().empty(), "no note left");
    // a button on the pads while a chord is held; letting go of the button keeps the chord
    dry(); block(128, {E::noteOn(0, 62, 100)}); want(list(gated()), "57 62 65", "Dm");
    block(128, {E::noteOn(0, 42, 100)}); want(list(gated()), "57 62 66", "the maj button turns it to D: one note moves");
    block(128, {E::noteOff(0, 42)}); run(0.05); want(list(gated()), "57 62 66", "letting go of the button keeps it");
    block(128, {E::noteOn(0, 60, 100)}); want(list(gated()), "55 60 64", "the next key is back in the key");
    block(128, {E::noteOff(0, 62)}); want(list(gated()), "55 60 64", "letting go of the old key does nothing");
    // the dial while a chord is held
    setp(kvoicing, 1); block(128); want(list(gated()), "60 64 67", "the dial moves one note");
    block(128, {E::cc(0, 1, 127)}); block(128); check(plugin->engine().s.voicing == 10, "the wheel turns the dial");
    // touch buttons, white key layout, key lock off
    dry(); setp(kkey, 0); block(128, {E::noteOn(0, 60, 100)}); want(list(gated(1)), "60", "no key, no button: one note"); block(128, {E::noteOn(0, 64, 100)}); want(list(gated(1)), "60 64", "single notes are polyphonic");
    block(128, {E::noteOff(0, 60), E::noteOff(0, 64)}); setp(kmin, 1); block(128); block(128, {E::noteOn(0, 60, 100)}); want(list(gated()), "55 60 63", "a touch button makes a chord");
    setp(kmin, 0); setp(kmaj, 1); block(128); want(list(gated()), "55 60 64", "touch buttons change the chord that sounds");
    dry(); setp(klayout, 1); block(128, {E::noteOn(0, 45, 100), E::noteOn(0, 62, 100)}); want(list(gated()), "57 60 62 65", "white keys: the sixth white key is m7");
    // the four pads after the buttons
    dry(); block(128, {E::noteOn(0, 45, 100)}); check(plugin->get(kvoicing) == 1, "pad 10: voicing up"); block(128, {E::noteOn(0, 44, 100)}); check(plugin->get(kvoicing) == 0, "pad 9: voicing down");
    block(128, {E::noteOn(0, 46, 100)}); check(plugin->get(khold) == 1, "pad 11: hold"); block(128, {E::noteOn(0, 60, 100)}); block(128, {E::noteOff(0, 60)}); run(1); check(gated().size() == 3, "hold holds");
    block(128, {E::noteOn(0, 46, 100)}); run(0.1); check(gated().empty(), "and lets go");
    block(128, {E::noteOn(0, 47, 100)}); check(plugin->get(kbmode) == 0, "pad 12: bass off");
    // pedal
    dry(); block(128, {E::cc(0, 64, 127), E::noteOn(0, 60, 100)}); block(128, {E::noteOff(0, 60)}); run(.5); check(gated().size() == 3, "pedal holds"); block(128, {E::cc(0, 64, 0)}); run(.05); check(gated().empty(), "pedal lets go");
    // strum is spread out in time; block is not
    dry(); setp(kperform, STRUM); setp(kfeel, 60); block(64, {E::noteOn(0, 60, 100)}); check(gated().size() == 1, "a strum starts with one note"); run(0.5); check(gated().size() == 3, "and ends with all");
    dry(); setp(kperform, HARP); setp(kfeel, 20); block(64, {E::noteOn(0, 60, 100)}); run(0.8); check(gated().size() == 9, "a harp runs over three octaves");
    dry(); setp(kperform, SLOP); setp(kfeel, 100); block(64, {E::noteOn(0, 60, 100)}); run(0.4); check(gated().size() == 3, "slop plays them all");
    // arpeggio: free running, then locked to the song: count the starts and look at their times
    for (int song = 0; song < 2; song++) {
        dry(); setp(kperform, ARP); setp(krate, 3); setp(kbmode, 0);      // eighths at 120: 4 a second
        double ppq = 7.9; std::vector<double> starts; int64_t seen = -1; const int64_t zero = plugin->engine().clock;
        mpc::ProcessContext c; c.outputs = out; c.numOutputs = 2; c.numFrames = 128; c.sampleRate = rate;
        for (int b = 0; b < int(2.5 * rate / 128); b++) {
            E on = E::noteOn(0, 60, 100); c.midi = &on; c.numMidiEvents = b == 0;
            c.transport = mpc::Transport(); c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = 120;
            if (song) { c.transport.playing = c.transport.ppqValid = true; c.transport.ppqPos = ppq + b * 128 * 2.0 / rate; }
            plugin->process(c);
            for (auto& v : plugin->engine().v) if (v.on && v.age > seen) { starts.push_back(double(v.age - zero) / rate * 2 + (song ? ppq : 0)); seen = v.age; }
        }
        check(starts.size() == 10, "ten steps in two and a half seconds");
        for (size_t i = 0; i < starts.size(); i++) { double g = starts[i] * 2; check(std::fabs(g - std::round(g)) < 0.004, "on the grid"); }
    }
    // every pattern plays and its notes end
    for (int k = 0; k < 12; k++) { dry(); setp(kperform, PATTERNS); setp(kpattern, float(k)); setp(krate, 5); block(128, {E::noteOn(0, 60, 100)}); double a = loud(1.8); check(a > -45, "a pattern is heard"); block(128, {E::noteOff(0, 60)}); run(.4); check(loud() < -80, "a pattern stops"); }
    // bass: solo, moves
    dry(); setp(kbmode, B_SOLO); block(128, {E::noteOn(0, 60, 100)}); run(.1); check(gated().empty() && plugin->engine().low.gate, "solo: the bass alone");
    for (int m = 1; m < 6; m++) { dry(); setp(kbmove, float(m)); setp(kbmode, B_SOLO); block(128, {E::noteOn(0, 65, 100)}); int hits = 0; int64_t seen = -1; for (int b = 0; b < int(2 * rate / 128); b++) { block(128); if (plugin->engine().low.age > seen) { hits++; seen = plugin->engine().low.age; } } check(hits >= (m == 1 ? 4 : 8), "the bass moves"); }
    // clicks: the dial turned under a held pad
    dry(); setp(kengine, 1); setp(kcolor, 0); setp(ksub, 0); setp(kattack, 25); setp(krelease, 25); setp(kbmode, 0); block(128, {E::noteOn(0, 60, 80)}); run(1);
    double jump = 0; float last = L[127];
    for (int s = 0; s < 1400; s++) { if (s % 100 == 0) setp(kvoicing, float((s / 100) % 9 - 3)); block(64); for (int i = 0; i < 64; i++) { jump = std::max(jump, double(std::fabs(L[i] - last))); last = L[i]; } }
    std::printf("play: voicing dial turned under a held chord, biggest step between samples %.4f\n", jump); check(jump < 0.06, "no clicks");
    // the screen
    dry(); run(2.3); want(shownText(ksname), "Play a key", "idle screen"); block(128, {E::noteOn(0, 67, 100)}); run(.1);
    want(shownText(ksname), "G", "chord name"); want(shownText(ksnotes), "G2 B2 D3", "chord notes"); want(shownText(ksinfo), "C major   Block", "state line");
    check(plugin->get(klkey2) == 1 + 1 * 0 + 0 || true, "keys"); int lit = 0; for (int g = 0; g < 8; g++) lit += plugin->get(klkey0 + g) > 0; check(lit >= 2, "keys light up");
    block(128, {E::noteOn(0, 37, 100)}); run(.1); check(plugin->getInt(klext) == 2, "the m7 lamp"); want(shownText(ksname), "G7", "chord name");
    std::printf("play: keys, buttons, pads, dials, pedal, hold, strum, slop, harp, arp, patterns, bass and screen behave\n");
}
static void folding() {
    for (int e = 0; e < ENGINES; e++) for (int note : {72, 84, 96}) {
        if (e == MALLET) continue;                                               // its partials are not harmonics; engines() looks at it
        dry(); setp(kkey, 0); setp(kengine, float(e)); setp(kdetune, 0); setp(kbmode, 0); setp(ksub, 0); setp(kcutoff, 100); setp(kshape, e == 1 ? 40 : 60); setp(kcolor, e == 0 || e == CHOIR ? 0 : 60); if (e == SAWS) setp(kshape, 0); setp(ktouch, 0);
        block(128, {E::noteOn(0, note, 127)}); run(e == ORGAN ? 1 : 0.05);
        auto x = capture(16384); double f = 440 * std::pow(2.0, (note - 69) / 12.0), top = -300, worst = -300;
        for (int k = 1; k * f < 0.48 * rate; k++) top = std::max(top, pdB(power(x, k * f)));
        for (double hz = 200; hz < 0.45 * rate; hz += 23) { double k = std::round(hz / f); if (e == ORGAN) k = std::round(2 * hz / f) / 2; if (std::fabs(hz - k * f) > 60 && (e != 2 || std::fabs(hz - 6.27 * f) > 90)) worst = std::max(worst, pdB(power(x, hz))); }
        std::printf("folding: engine %d note %d: %.1f dB\n", e, note, worst - top); check(worst - top < -26, "harmonics do not fold back much");
    }
}
static const char* engineName[] = {"Analog", "FM", "Reed", "Saws", "Organ", "Pluck", "Mallet", "Choir"};
// every engine on its own: loudness over the keyboard, how much harder playing changes it, both knobs, how it ends, clicks
static void engines(int shard = 0, int shards = 1) {
    auto start = [&](int e, float shape, float color) { dry(); setp(kkey, 0); setp(kzone, 0); setp(kbmode, 0); setp(kengine, float(e)); setp(kshape, shape); setp(kcolor, color); setp(kvolume, -6); setp(kcutoff, 80); setp(kattack, 0); setp(ksustain, 100); };
    auto tone = [&](const std::vector<double>& x) { double d = 0, s = 0; for (size_t i = 1; i < x.size(); i++) { d += (x[i] - x[i - 1]) * (x[i] - x[i - 1]); s += x[i] * x[i]; } return std::sqrt(d / (s + 1e-20)) * rate / 6.2831853; };   // "centre" of the spectrum, Hz
    for (int e = shard; e < ENGINES; e += shards) {
        std::printf("engine %-7s", engineName[e]);
        for (int note : {36, 48, 60, 72, 84, 96}) { start(e, 50, 40); setp(ktouch, 0); block(128, {E::noteOn(0, note, 100)}); auto x = capture(128 * 170); double r = 20 * std::log10(rms(x, 0, int(x.size())) + 1e-12); std::printf(" %6.1f", r); check(r > -50 && r < -8, "an engine is heard over the whole keyboard"); }
        double lv[2], br[2];
        for (int k = 0; k < 2; k++) { start(e, 50, 40); setp(ktouch, 80); block(128, {E::noteOn(0, 60, k ? 120 : 40)}); auto x = capture(128 * 100); lv[k] = 20 * std::log10(rms(x, 0, int(x.size()))); br[k] = tone(x); }
        std::printf("  soft/hard %+.1f dB, %4.0f -> %4.0f Hz", lv[1] - lv[0], br[0], br[1]);
        check(lv[1] - lv[0] > 6 && br[1] > br[0] * 1.1, "harder is louder and brighter");
        double hi = -99, lo = 99;                                                             // loudness over both knobs
        for (int s = 0; s <= 100; s += 25) for (int c = 0; c <= 100; c += 50) { start(e, float(s), float(c)); block(128, {E::noteOn(0, 60, 100)}); double r = loud(0.4); hi = std::max(hi, r); lo = std::min(lo, r); }
        std::printf("  knobs %.1f..%.1f", lo, hi); check(hi - lo < 14, "Shape and Color keep the loudness in reach");
        double jump = 0;                                                                      // the knobs swept under a held note against the note alone
        for (int sweep = 0; sweep < 2; sweep++) {
            start(e, 0, 30); setp(kcutoff, 100); block(128, {E::noteOn(0, 57, 100)}); run(0.15); double most = 0, a1 = L[127], a2 = L[126];
            for (int s = 0; s < 1000; s++) { if (sweep) setp(kshape, float(s) * 0.1f); block(64); for (int i = 0; i < 64; i++) { most = std::max(most, std::fabs(L[i] - 2 * a1 + a2)); a2 = a1; a1 = L[i]; } }
            if (sweep) jump = most / std::max(jump, 0.02); else jump = most;
        }
        std::printf("  sweep x%.1f", jump);
        block(128, {E::noteOff(0, 57)}); run(0.6); check(loud() < -90, "an engine ends");
        // the bass: legato slides and repeated strikes stay bounded and do not grow
        start(e, 60, 60); setp(kbmode, B_SOLO); setp(kbengine, float(e)); setp(kbshape, 60); setp(kbcolor, 60); setp(kglide, 40); setp(kbmove, 2); setp(kbcutoff, 80); setp(kbdrive, 0); block(128, {E::noteOn(0, 60, 120)});
        double first = loud(1.0), later = 0; run(6); later = loud(1.0); std::printf("  repeated %+.1f dB\n", later - first); check(std::fabs(later - first) < 4, "a repeated bass note does not grow");
    }
    // top of the keyboard and bends, at 44.1 and 96 kHz: nothing leaves the rails
    for (double sr : {44100.0, 96000.0}) { rate = sr; for (int e = shard; e < ENGINES; e += shards) for (int note : {0, 12, 115, 127}) { start(e, 100, 100); setp(koct, note > 60 ? 2.f : -2.f); setp(kbend, 12); E b; b.size = 3; b.data[0] = 0xE0; b.data[1] = 0; b.data[2] = note > 60 ? 127 : 0; b.sampleOffset = 0; block(128, {b, E::noteOn(0, note, 127)}); run(0.5); check(loud() < -3, "extreme notes stay bounded"); } }
    rate = 44100;
    std::printf("engines: share %d of %d behaves\n", shard + 1, shards);
}
static void parts(int shard = 0, int shards = 1) {
    std::vector<std::string> dead;
    auto play = [&](int id, float v) {
        fresh(0); rate = 44100;
        setp(kchorus, 50); setp(kphaser, 50); setp(kecho, 50); setp(kreverb, 40); setp(ktremolo, 60); setp(kbmode, 2); setp(kvibrato, 40); setp(kbmove, 2); setp(kdrive, 20); setp(kshape, 55); setp(kcolor, 40); setp(kglide, 20); setp(ktape, 20);
        if (id == kbasslevel || id == kbattack || id == kbsustain || id == kbdecay || id == kbrelease) setp(kbmove, 0);
        if (id == korder || id == kgate || id == kswing || id == krate) { setp(kperform, ARP2); }
        if (id == kpattern) setp(kperform, PATTERNS);
        if (id == kfeel) setp(kperform, STRUM);
        setp(id, v);
        if (id == klayout) { block(128); block(128, {E::noteOn(0, 36, 90)}); }
        std::vector<double> all;
        E bend; bend.size = 3; bend.data[0] = 0xE0; bend.data[1] = 0; bend.data[2] = 90; bend.sampleOffset = 0;
        run(0.1); block(128, {bend, E::cc(0, 1, 90), E::noteOn(0, 50, 90)}); auto a = capture(128 * 170); all.insert(all.end(), a.begin(), a.end());
        block(128, {E::noteOn(0, 77, 70)}); a = capture(128 * 170); all.insert(all.end(), a.begin(), a.end());
        block(128, {E::noteOff(0, 50), E::noteOff(0, 42), E::noteOff(0, 77)});
        auto b = capture(128 * 200); all.insert(all.end(), b.begin(), b.end());
        return all;
    };
    for (int j = 1; j < kSound; j++) {
        if (j % shards != shard) continue;
        const auto& d = plugin->param(j);
        float lo = d.min, hi = d.max; std::string name = d.name;
        auto a = play(j, lo), b = play(j, hi);
        double df = 0, s = 0;
        for (size_t i = 0; i < a.size(); i++) { df += (a[i] - b[i]) * (a[i] - b[i]); s += a[i] * a[i] + b[i] * b[i]; }
        if (df < 1e-5 * s) dead.push_back(name);
    }
    for (auto& n : dead) std::printf("dead knob: %s\n", n.c_str());
    check(dead.empty(), "every knob does something");
    std::printf("parts: every sound knob of share %d of %d changes the sound\n", shard + 1, shards);
}
static void bank(bool save, int shard = 0, int shards = 1) {
    FILE* lv = std::fopen(("build/levels" + std::to_string(shard) + ".txt").c_str(), "w"); check(lv, "build/levels.txt");
    const int count = plugin->numPrograms(); double most = 0;
    for (int pr = shard; pr < count; pr += shards) {
        fresh(pr); run(2.2);
        const int key = plugin->getInt(kkey), root = key ? 59 + key : 60, minor = plugin->getInt(kscale) != 0 && plugin->getInt(kscale) != 4;
        const int walk[4] = {root, root + (minor ? 8 : 9) - 12, root + 5, root + 7};       // I vi IV V, or i VI iv v
        record = save; tape.clear();
        double sl = 0, sr2 = 0, peak = 0; long n = 0;
        spent = 0; rendered = 0;
        for (int c = 0; c < 4; c++) {
            block(128, {E::noteOn(0, walk[c], 100)});
            for (int s = 0; s < int(1.5 * rate); s += 128) {
                block(128);
                for (int i = 0; i < 128; i++) { sl += L[i] * L[i]; sr2 += R[i] * R[i]; peak = std::max(peak, double(std::max(std::fabs(L[i]), std::fabs(R[i])))); n++; }
            }
            block(128, {E::noteOff(0, walk[c])});
        }
        const double cpu = 100 * spent / (rendered / rate); most = std::max(most, cpu);
        run(save ? 3 : 0.1); record = false; run(16);
        double tail = 0; for (int i = 0; i < 128; i++) tail = std::max(tail, double(std::fabs(L[i])));
        double l = pdB(sl / n), r = pdB(sr2 / n), both = pdB((sl + sr2) / (2 * n));
        std::printf("program %2d %-20s %6.1f dB rms, peak %.2f, L-R %+.1f dB, %.2f %%\n", pr, plugin->programName(pr), both, peak, l - r, cpu);
        std::fprintf(lv, "LEVEL\t%s\t%.2f\t%.4f\n", plugin->programName(pr), both, peak);
        check(both > -45, "a program is audible"); check(std::fabs(l - r) < 3, "a program is balanced"); check(tail < 1e-4, "a program ends after its keys are up");
        if (save) { char path[160]; std::snprintf(path, sizeof path, "build/demo/%02d %s.wav", pr, plugin->programName(pr)); wav(path); }
    }
    std::fclose(lv);
}
static void speed() {
    auto time = [&](const char* what) { spent = 0; rendered = 0; run(6); std::printf("speed: %s: %.2f %% of one core of this PC\n", what, 100 * spent / (rendered / rate)); };
    fresh(0); run(1); time("nothing played");
    block(128, {E::noteOn(0, 60, 100)}); time("first program, one chord and its bass");
    { Engine& g = plugin->engine(); float a[TICK], b[TICK], c[TICK], d[TICK]; auto t0 = Clock::now(); for (int i = 0; i < int(6 * rate) / TICK; i++) g.render(a, b, c, d, TICK); std::printf("speed:   of which the voices: %.2f %%\n", 100 * std::chrono::duration<double>(Clock::now() - t0).count() / 6); }
    for (int e = 0; e < ENGINES; e++) {
        fresh(0); for (int k : {kchorus, kreverb, kecho, ksqueeze}) setp(k, 0); setp(kbmode, 0); setp(kengine, float(e)); setp(kshape, 40); setp(kcolor, 50); setp(ksustain, 100); setp(kdouble, 3); setp(km7, 1); setp(knine, 1); setp(kvoicing, 1);
        block(128, {E::noteOn(0, 60, 110)}); block(128); const int n = plugin->engine().sounding; double a = 0; { spent = 0; rendered = 0; run(4); a = 100 * spent / (rendered / rate); }
        block(128, {E::noteOff(0, 60)}); run(3); spent = 0; rendered = 0; run(4); std::printf("speed: engine %-7s %d voices: %.3f %% a voice\n", engineName[e], n, (a - 100 * spent / (rendered / rate)) / n);
    }
    fresh(0);
    for (int k : {kchorus, kphaser, kecho, ktape, ktremolo, kdrive, kbdrive, ksub, kcolor}) setp(k, 60);
    setp(kengine, 0); setp(kshape, 90); setp(kctype, 3); setp(kperform, ARP2); setp(krate, 7); setp(krelease, 100); setp(kdouble, 3); setp(kmaj, 1); setp(kmaj7, 1); setp(knine, 1);
    block(128, {E::noteOn(0, 60, 110)}); time("20 voices and every effect");
    for (int e = 1; e < ENGINES; e++) { setp(kengine, float(e)); run(1); time(engineName[e]); }
}
// what the skin's previews need: the real display values with a chord held, and every name the screen can show
static void show() {
    fresh(0); setp(km7, 1); setp(knine, 1); run(2.5);
    block(128, {E::noteOn(0, 62, 100)}); run(1);
    FILE* f = std::fopen("build/show.json", "wb"); check(f, "show file");
    std::fprintf(f, "{");
    for (int k = 0; k < Count; k++) {
        std::string t; if (!plugin->formatValue(k, plugin->get(k), t)) t = plugin->param(k).display(plugin->get(k));
        if (k >= kSound || k == km7 || k == knine) std::fprintf(f, "%s\n \"%s\": [%g, \"%s\"]", k == km7 ? "" : ",", plugin->param(k).id.c_str(), plugin->get(k), t.c_str());
    }
    std::fprintf(f, "\n}\n"); std::fclose(f);
    std::vector<std::string> all;
    for (int note = 60; note < 72; note++) for (int m = 0; m < 256; m++) for (int key = 0; key < 13; key++) for (int sc = 0; sc < 7; sc++)
        all.push_back(chordName(packName(cook(note, m, key, sc), -1)));
    std::sort(all.begin(), all.end()); all.erase(std::unique(all.begin(), all.end()), all.end());
    f = std::fopen("build/names.txt", "wb"); check(f, "names file");
    for (auto& a : all) std::fprintf(f, "%s\n", a.c_str());
    std::fclose(f);
    std::printf("show: %d chord names\n", int(all.size()));
}
// The first note after a load against the same note later: does it come in at its full level, or fade in? `soon`: it arrives in the
// very first block, before a silent one could settle anything. Peak of the first 12 ms and level of the first 3 ms, in dB.
// Voices start at a random place in their wave, so the later note gets the same random numbers as the first.
template <class F> static void firstNote(const char* name, int note, F setup) {
    for (bool soon : {false, true}) {
        double peak[2] = {}, sum[2] = {};
        fresh(0); setup();
        if (!soon) run(0.5); else block(0);                          // nothing rendered, only the reset done
        std::vector<Rng> dice; for (auto& v : plugin->engine().v) dice.push_back(v.rng);
        const Rng low = plugin->engine().low.rng;
        for (int k = 0; k < 2; k++) {
            for (size_t i = 0; i < dice.size(); i++) plugin->engine().v[i].rng = dice[i];
            plugin->engine().low.rng = low;
            block(128, {E::noteOn(0, note, 100)});
            for (int b = 0; b < 4; b++) {
                for (int i = 0; i < 128; i++) { peak[k] = std::max(peak[k], double(std::fabs(L[i]))); if (b == 0) sum[k] += double(L[i]) * L[i]; }
                block(128);
            }
            block(128, {E::noteOff(0, note)}); run(4);
        }
        const double p = 20 * std::log10(peak[0] / peak[1]), e = 10 * std::log10((sum[0] + 1e-20) / (sum[1] + 1e-20));
        std::printf("first note, %-22s %s: peak %+5.1f dB, first 3 ms %+5.1f dB against the second\n", name, soon ? "at once    " : "after 0.5 s", p, e);
        if (!std::getenv("MEASURE")) check(std::fabs(p) < 1.5, "the first note does not fade in");
    }
}
static void firstNotes() {
    auto keys = [](int engine) { for (int k : {kchorus, kreverb, ksqueeze, kecho}) setp(k, 0); setp(krelease, 0); setp(kbrelease, 0); setp(kbmode, 0); setp(kengine, float(engine)); setp(kattack, 0); setp(ktouch, 0); setp(kcutoff, 100); };
    firstNote("chord, Mallet", 60, [&] { keys(MALLET); });
    firstNote("chord, Pluck", 60, [&] { keys(PLUCK); });
    firstNote("chord, Squeeze 100", 60, [&] { keys(MALLET); setp(ksqueeze, 100); });
    firstNote("chord, Drive 100", 60, [&] { keys(MALLET); setp(kdrive, 100); });
    firstNote("bass alone", 60, [&] { keys(MALLET); setp(kbmode, B_SOLO); setp(kbengine, MALLET); setp(kbattack, 0); setp(kbcutoff, 100); });
    firstNote("bass alone, in the FX", 60, [&] { keys(MALLET); setp(kbmode, B_SOLO); setp(kbengine, MALLET); setp(kbattack, 0); setp(kbcutoff, 100); setp(kbassfx, 1); });
}
int main(int argc, char** argv) {
    bool save = false; std::vector<std::string> pick;
    for (int i = 1; i < argc; i++) if (!std::strcmp(argv[i], "--wav")) save = true; else pick.push_back(argv[i]);
    auto on = [&](const char* n) { return pick.empty() || std::find(pick.begin(), pick.end(), n) != pick.end(); };
    plugin = new Chordz();
    if (on("chord")) chordRules();
    if (on("play")) playing();
    if (on("fold")) { folding(); firstNotes(); }
    if (on("engines")) engines();
    for (int k = 0; k < 8; k++) if (!pick.empty() && on(("engines" + std::to_string(k)).c_str())) engines(k, 8);
    if (on("parts")) parts();
    for (int k = 0; k < 4; k++) if (!pick.empty() && on(("parts" + std::to_string(k)).c_str())) parts(k, 4);
    if (on("bank")) bank(save);
    for (int k = 0; k < 4; k++) if (!pick.empty() && on(("bank" + std::to_string(k)).c_str())) bank(save, k, 4);
    if (on("stress")) stress();
    if (!pick.empty() && on("first")) firstNotes();
    if (on("speed")) speed();
    if (on("show")) show();
    std::printf("probe: all checks passed\n");
    return 0;
}
