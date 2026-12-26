// SPDX-License-Identifier: MIT
// Notes out. The MPC takes no MIDI from a plugin directly, but it lists every ALSA sequencer port as a MIDI input, so
// Progressor opens three of its own: "Progressor Chords", "Progressor Bass", "Progressor Melody". ALSA's library is
// looked up at run time (it is part of the MPC's system); without it Progressor still plays its own sound.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#ifndef _WIN32
#include <dlfcn.h>
#endif

struct SeqEvent { // snd_seq_event_t
    uint8_t type, flags, tag, queue; uint32_t time[2];
    uint8_t sourceClient, sourcePort, destClient, destPort;
    uint8_t channel, note, velocity, offVelocity; uint32_t duration, pad;
};
static_assert(sizeof(SeqEvent) == 28, "ALSA's layout");

class Ports {
public:
    static constexpr int COUNT = 3;
    std::atomic<bool> open {false};
    std::atomic<int> listeners[COUNT] {};
    char name[24] = "Progressor";

    void start() { // not on the audio thread
#ifndef _WIN32
        if (open || tried) return;
        tried = true;
        void* lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL); // stays loaded
        if (!lib) return;
        auto find = [&](auto& f, const char* symbol) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(lib, symbol)); return f != nullptr; };
        if (!(find(seqOpen, "snd_seq_open") && find(seqClose, "snd_seq_close") && find(setName, "snd_seq_set_client_name") && find(makePort, "snd_seq_create_simple_port") &&
              find(output, "snd_seq_event_output_direct") && find(infoNew, "snd_seq_port_info_malloc") && find(infoFree, "snd_seq_port_info_free") &&
              find(getInfo, "snd_seq_get_port_info") && find(readers, "snd_seq_port_info_get_read_use"))) return;
        if (seqOpen(&seq, "default", 1, 1) < 0) { seq = nullptr; return; } // output, never waiting
        for (slot = 0; slot < 15; ++slot) { bool no = false; if (taken()[slot].compare_exchange_strong(no, true)) break; }
        if (slot) std::snprintf(name, sizeof name, "Progressor %d", slot + 1);
        setName(seq, name);
        const char* names[COUNT] = {"Chords", "Bass", "Melody"};
        for (int i = 0; i < COUNT; ++i) port[i] = makePort(seq, names[i], 1 | 32, 2 | 1 << 20); // readable, others may subscribe
        if (port[0] < 0) { stop(); return; }
        open.store(true, std::memory_order_release);
#endif
    }
    void stop() {
#ifndef _WIN32
        open = false;
        if (seq) { seqClose(seq); seq = nullptr; if (slot < 15) taken()[slot] = false; }
#endif
    }
    void look() { // who listens: for the screen, not on the audio thread
        if (!open) return;
        void* info = nullptr;
        if (infoNew(&info) < 0 || !info) return;
        for (int i = 0; i < COUNT; ++i) listeners[i] = port[i] >= 0 && getInfo(seq, port[i], info) >= 0 ? readers(info) : 0;
        infoFree(info);
    }
    // The audio thread's. Each lane has its own channel, 2 to 4: the MPC mixes up a returning note with a pad held on channel 1.
    void note(int lane, bool on, int key, int velocity) {
        if (!open.load(std::memory_order_acquire)) return;
        if (!write(lane, on, key, velocity) && !on && lost < int(sizeof late / sizeof *late)) late[lost++] = uint16_t(lane << 8 | key); // an end must arrive
    }
    void again() { // once a block: ends that did not get through
        const int n = lost; lost = 0;
        for (int i = 0; i < n; ++i) if (!write(late[i] >> 8, false, late[i] & 127, 0)) late[lost++] = late[i];
    }
    void allOff() { for (int i = 0; i < COUNT; ++i) for (int cc : {123, 120}) write(i, false, cc, -1); }

private:
    void* seq = nullptr; int port[COUNT] {-1, -1, -1}; int slot = 15; bool tried = false;
    uint16_t late[128] {}; int lost = 0;
    int (*seqOpen)(void**, const char*, int, int) = nullptr; int (*seqClose)(void*) = nullptr;
    int (*setName)(void*, const char*) = nullptr; int (*makePort)(void*, const char*, unsigned, unsigned) = nullptr;
    int (*output)(void*, SeqEvent*) = nullptr; int (*infoNew)(void**) = nullptr; void (*infoFree)(void*) = nullptr;
    int (*getInfo)(void*, int, void*) = nullptr; int (*readers)(const void*) = nullptr;
    static std::atomic<bool>* taken() { static std::atomic<bool> t[15]; return t; } // one name for each Progressor in the project

    bool write(int lane, bool on, int key, int velocity) {
        if (port[lane] < 0) return true;
        SeqEvent e {};
        e.queue = 253; e.sourcePort = uint8_t(port[lane]); e.destClient = 254; e.destPort = 253; // now, to whoever listens
        e.channel = uint8_t(1 + lane);
        if (velocity < 0) { e.type = 10; e.duration = uint32_t(key); } // a controller at 0: note and velocity bytes are padding
        else { e.type = on ? 6 : 7; e.note = uint8_t(key); e.velocity = uint8_t(velocity); }
        return output(seq, &e) >= 0;
    }
};
