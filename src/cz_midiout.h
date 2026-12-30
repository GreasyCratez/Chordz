// GreasyCratez Chordz: MIDI out. SPDX-License-Identifier: MIT
// Port: after src/seq_out.c of Chordsmith (github.com/jacob-sabella/mpc-vst-chordsmith), Copyright (c) 2026 Jacob Sabella, MIT:
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files
//   (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge,
//   publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so,
//   subject to the following conditions: The above copyright notice and this permission notice shall be included in all copies or
//   substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
//   BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
//   ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// MPC OS ignores the MIDI a plugin sends the VST way, so the notes leave through an ALSA sequencer port of our own,
// "Chordz MIDI Out". The MPC finds it like a plugged-in keyboard, and any track can take it as its MIDI input.
//
//   MidiPort   the port, shared by every Chordz in the project. libasound is loaded at run time: without it (or on a PC) there
//              is no port and nothing else changes.
//   MidiOut    one a plugin: looks at which voices are held after every tick and sends what changed, so strum, slop, arp, patterns,
//              harp and the bass moves all go out as they are played. Also keeps our own notes from coming back in as keys.
//
// Audio thread: no locks, no allocation. The port is opened and closed with the plugin.
#pragma once
#include "cz_engine.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#if defined(__linux__)
  #include <dlfcn.h>
#endif

namespace cz {

class MidiPort {
  public:
    // kind: 0x90 note on, 0x80 note off, 0xB0 controller, 0xD0 pressure, 0xE0 bend (b = -8192..8191). false: refused, try again.
    using Tap = bool (*)(int kind, int ch, int a, int b);
    static Tap& tap() { static Tap t = nullptr; return t; }       // the probe listens here instead of a real port

    static bool acquire()
    {
        State& s = state();
        std::lock_guard<std::mutex> hold(s.lock);
        ++s.users;
        if (tap()) return true;
#if defined(__linux__)
        if (!s.seq && load(s))
        {
            if (s.open(&s.seq, "default", 1 /* output */, 1 /* never block */) < 0) s.seq = nullptr;
            else
            {
                s.name(s.seq, "Chordz");
                s.port = s.create(s.seq, "MIDI Out", 1u << 0 | 1u << 5 /* read, subscribe */, 1u << 1 | 1u << 20 /* MIDI, application */);
                if (s.port < 0) { s.close(s.seq); s.seq = nullptr; }
            }
        }
#endif
        return s.seq != nullptr;
    }
    static void release()
    {
        State& s = state();
        std::lock_guard<std::mutex> hold(s.lock);
        if (s.users > 0 && --s.users == 0 && s.seq) { s.close(s.seq); s.seq = nullptr; s.port = -1; }
    }
    // Audio thread. The port only changes when the first plugin is made or the last one goes.
    static bool send(int kind, int ch, int a, int b)
    {
        if (tap()) return tap()(kind, ch, a, b);
        State& s = state();
        if (!s.seq) return true;                                  // no port: nothing to try again
        Event e;
        std::memset(&e, 0, sizeof e);
        e.queue = 253;                                            // direct
        e.srcPort = (uint8_t)s.port; e.dstClient = 254; e.dstPort = 253;         // to whoever subscribed
        e.ch = (uint8_t)(ch & 15);
        if (kind == 0x90 || kind == 0x80) { e.type = kind == 0x90 ? 6 : 7; e.note = (uint8_t)a; e.vel = (uint8_t)b; }
        else { e.type = kind == 0xB0 ? 10 : kind == 0xD0 ? 12 : 13; e.param = kind == 0xB0 ? (uint32_t)a : 0u; e.value = b; }
        return s.direct(s.seq, &e) >= 0;
    }

  private:
    struct Event {                                                // snd_seq_event_t, the same since ALSA 1.0
        uint8_t type, flags, tag, queue; uint32_t sec, nsec; uint8_t srcClient, srcPort, dstClient, dstPort;
        uint8_t ch, note, vel, offVel; uint32_t param; int32_t value;
    };
    static_assert(sizeof(Event) == 28, "snd_seq_event_t");
    struct State {
        std::mutex lock; int users = 0, port = -1; void* lib = nullptr; void* seq = nullptr;
        int (*open)(void**, const char*, int, int) = nullptr;
        int (*name)(void*, const char*) = nullptr;
        int (*create)(void*, const char*, unsigned, unsigned) = nullptr;
        int (*direct)(void*, Event*) = nullptr;
        int (*close)(void*) = nullptr;
    };
    static State& state() { static State s; return s; }
#if defined(__linux__)
    static bool load(State& s)
    {
        if (s.lib) return true;
        void* lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        auto get = [&](auto& f, const char* symbol) { void* p = dlsym(lib, symbol); std::memcpy(&f, &p, sizeof p); return p != nullptr; };
        if (get(s.open, "snd_seq_open") && get(s.name, "snd_seq_set_client_name") && get(s.create, "snd_seq_create_simple_port")
            && get(s.direct, "snd_seq_event_output_direct") && get(s.close, "snd_seq_close")) { s.lib = lib; return true; }
        dlclose(lib);
        return false;
    }
#endif
};

// The MPC feeds a new port back into the plugin's own track unless told otherwise, so every note we send can return, on the
// channel it was sent on. Played as a key it would start more chords, and those more. Two rules make that impossible:
//   1. what comes in on a channel we send on is dropped, unless it is the channel the keys use;
//   2. nothing is ever sent on the channel the keys use.
// (The MPC also merges an echo with a held key of the same note and channel, whose release then never arrives.)
class MidiOut {
  public:
    static constexpr int SLOTS = Engine::VOICES + 1;
    const bool open;
    std::atomic<int> keys{-1};                                    // the channel the keys play on, -1 = none played yet

    MidiOut() : open(MidiPort::acquire()) {}
    ~MidiOut() { silence(); MidiPort::release(); }
    MidiOut(const MidiOut&) = delete;
    MidiOut& operator=(const MidiOut&) = delete;

    // once a block: the channels 0..15 for the chord and the bass, -1 = not sent
    void block(int chordTo, int bassTo, int frames, float rate)
    {
        now += frames; sr = rate;
        wantChord = chordTo; wantBass = bassTo;
        for (int c = 0; c < 16; ++c) if (late[c][0] | late[c][1] | late[c][2] | late[c][3])      // note offs the port refused
            for (int n = 0; n < 128; ++n) if (late[c][n >> 5] >> (n & 31) & 1) { if (!MidiPort::send(0x80, c, n, 0)) return; late[c][n >> 5] &= ~(1u << (n & 31)); }
    }
    int chordCh() const { return free(wantChord); }
    int bassCh() const { return free(wantBass); }

    // for the screen: 16 * (0 not sent, 1 no port, 2 it is the keys' channel, 3 sent) + the channel
    int state(bool bass) const
    {
        const int ch = bass ? wantBass : wantChord;
        return ch < 0 ? 0 : !open ? 16 : 16 * (free(ch) < 0 ? 2 : 3) + ch;
    }

    // An event from the track: true = a real one, false = our own coming back.
    bool accept(int kind, int ch, int note, int vel)
    {
        const int k = keys.load(std::memory_order_relaxed);
        const bool noteOff = kind == 0x80 || (kind == 0x90 && !vel);
        if (noteOff && down[note] == ch + 1) { down[note] = 0; return true; }       // a key we took always gets its release
        if (ch != k && ((k >= 0 && (ch == wantChord || ch == wantBass)) || now < guard[ch])) return false;
        if (kind == 0x90 && vel)
        {
            down[note] = (uint8_t)(ch + 1);
            if (ch != k) keys.store(ch, std::memory_order_relaxed);
        }
        return true;
    }
    // bend, pressure or the mod wheel, on to the instrument that plays the notes
    void control(int kind, int a, int b)
    {
        const int c = chordCh(), l = bassCh();
        if (c >= 0) put(kind, c, a, b);
        if (l >= 0 && l != c) put(kind, l, a, b);
    }
    // after events and after every tick: note offs first, then note ons
    void sync(const Engine& g)
    {
        const int to[2] = { chordCh(), bassCh() };
        for (int i = 0; i < SLOTS; ++i)
        {
            const Voice& a = voice(g, i); Slot& t = slot[i];
            const int ch = to[i == Engine::VOICES];
            if (t.ch >= 0 && !(a.on && a.gate && ch == t.ch && a.note == t.note && a.serial == t.serial)) { drop(t.ch, t.note); t.ch = -1; }
        }
        for (int i = 0; i < SLOTS; ++i)
        {
            const Voice& a = voice(g, i); Slot& t = slot[i];
            const int ch = to[i == Engine::VOICES];
            if (t.ch >= 0 || ch < 0 || !a.on || !a.gate || a.note < 0 || a.note > 127) continue;
            t = { ch, a.note, a.serial };
            if (ref[ch][a.note]++) put(0x80, ch, a.note, 0);      // two voices on one note: it is struck again
            put(0x90, ch, a.note, std::min(127, std::max(1, (int)(a.vel * 127.0f + 0.5f))));
        }
    }
    void silence() { for (Slot& t : slot) if (t.ch >= 0) { drop(t.ch, t.note); t.ch = -1; } }

  private:
    struct Slot { int ch = -1, note = 0; uint32_t serial = 0; };
    Slot slot[SLOTS];
    uint8_t ref[16][128] = {}, down[128] = {};                    // voices on a note we sent; the channel + 1 of a key that is down
    uint32_t late[16][4] = {};
    int64_t now = 0, guard[16] = {};
    float sr = 44100;
    int wantChord = -1, wantBass = -1;

    int free(int ch) const { return ch == keys.load(std::memory_order_relaxed) ? -1 : ch; }
    static const Voice& voice(const Engine& g, int i) { return i < Engine::VOICES ? g.v[i] : g.low; }
    void drop(int ch, int note) { if (ref[ch][note] && --ref[ch][note] == 0) put(0x80, ch, note, 0); }
    void put(int kind, int ch, int a, int b)
    {
        guard[ch] = now + (int64_t)sr;                            // an echo may still be on its way after a change of channel
        const bool sent = MidiPort::send(kind, ch, a, b);
        if (kind == 0x80 && !sent) late[ch][a >> 5] |= 1u << (a & 31);
        if (kind == 0x90) late[ch][a >> 5] &= ~(1u << (a & 31));
    }
};

}  // namespace cz
