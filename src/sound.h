// SPDX-License-Identifier: MIT
// Progressor's own sound, so that it can be heard before anything is routed: 28 simple voices.
//   note -> (FM piano | two saws and a filter | plucked saw | drawbars) -> envelope -> pan -> soft limit -> volume
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

enum Timbre { Silent, EPiano, WarmPad, Pluck, Organ, TIMBRES };
constexpr const char* timbreNames[] = {"Off", "E-Piano", "Warm Pad", "Pluck", "Organ"};

class Sound {
public:
    void prepare(double rate) {
        sr = float(rate);
        for (int i = 0; i <= SIZE; ++i) table[i] = float(std::sin(2 * M_PI * i / SIZE));
        clear();
    }
    void clear() { for (auto& v : voice) v.on = false; }
    void start(int lane, int key, int velocity, int offset, int timbre) {
        if (!timbre) return;
        Voice* best = nullptr; float quiet = 1e9f;
        for (auto& v : voice) { if (!v.on) { best = &v; break; } const float x = v.level + (v.going ? 0 : 4.f); if (x < quiet) { quiet = x; best = &v; } }
        Voice& v = *best; v = Voice(); v.on = true; v.lane = lane; v.key = key; v.wait = offset;
        v.kind = lane == 1 ? BASS : lane == 2 ? (timbre == WarmPad ? Pluck : timbre) : timbre;
        const float hz = 440.f * std::pow(2.f, float(key - 69) / 12), vel = float(velocity) / 127;
        v.step = hz / sr; v.amp = (.25f + .75f * vel * vel) * (lane == 1 ? .34f : lane == 2 ? .16f : .15f); v.bright = vel;
        const float pan = lane == 1 ? 0 : std::clamp(float(key - 62) / 50, -.5f, .5f);
        v.left = std::sqrt(.5f * (1 - pan)); v.right = std::sqrt(.5f * (1 + pan));
        const float low = std::min(1.f, 220.f / hz);
        v.fall = v.kind == EPiano ? decay(1.2f + 2.4f * low) : v.kind == Pluck ? decay(.55f + .6f * low) : v.kind == BASS ? decay(4.f) : 1;
        v.modFall = v.kind == Pluck ? decay(.16f) : decay(.5f);
        v.rise = v.kind == WarmPad ? 1 / (.12f * sr) : 1 / (.003f * sr);
        v.release = decay(v.kind == WarmPad ? .7f : v.kind == Organ ? .06f : .18f);
    }
    void end(int lane, int key, int offset) { for (auto& v : voice) if (v.on && !v.going && v.endAt < 0 && v.lane == lane && v.key == key) v.endAt = offset; }
    void render(float* l, float* r, int n, float gain) {
        for (auto& v : voice) if (v.on) play(v, l, r, n);
        for (int i = 0; i < n; ++i) { level += .002f * (gain - level); l[i] = soft(l[i]) * level; r[i] = soft(r[i]) * level; }
    }
private:
    static constexpr int SIZE = 2048, BASS = 9;
    struct Voice {
        bool on = false, going = false; int lane = 0, key = 0, kind = 0, wait = 0, endAt = -1;
        float step = 0, a = 0, b = 0, c = 0, amp = 0, bright = 0, left = 0, right = 0;
        float level = 0, body = 1, mod = 1, attack = 0, fall = 1, modFall = 1, rise = 1, release = 1, tail = 1, f1 = 0, f2 = 0;
    };
    Voice voice[28]; float table[SIZE + 1] {}, sr = 44100, level = 0;
    float decay(float seconds) const { return std::exp(-6.9f / (seconds * sr)); } // to -60 dB
    float wave(float x) const { x -= std::floor(x); const float p = x * SIZE; const int i = int(p); return table[i] + (table[i + 1] - table[i]) * (p - float(i)); }
    static float saw(float x, float d) { // without the worst of the aliasing
        float y = 2 * x - 1;
        if (x < d) { const float t = x / d; y -= t + t - t * t - 1; } else if (x > 1 - d) { const float t = (x - 1) / d; y -= t * t + t + t + 1; }
        return y;
    }
    static float soft(float x) { x = std::clamp(x, -1.5f, 1.5f); return x - x * x * x * (4.f / 27); }
    static void turn(float& x, float d) { x += d; if (x >= 1) x -= 1; }
    void play(Voice& v, float* l, float* r, int n) {
        const float hz = v.step * sr;
        for (int i = 0; i < n; ++i) {
            if (v.wait > 0) { --v.wait; if (v.endAt > 0) --v.endAt; continue; }
            if (v.endAt >= 0 && v.endAt-- == 0) { v.going = true; v.endAt = -1; }
            float x = 0;
            switch (v.kind) {
                case EPiano: x = wave(v.a + .16f * v.bright * v.mod * wave(v.a) + .018f * v.mod * v.mod * v.bright * wave(v.b)) ; turn(v.b, std::min(.45f, v.step * 14)); break;
                case WarmPad: case Pluck: case BASS: {
                    const float d = v.step; x = saw(v.a, d);
                    if (v.kind == WarmPad) { x = .5f * (x + saw(v.b, d)); turn(v.b, d * 1.006f); }
                    const float top = v.kind == WarmPad ? 500 + hz * 1.6f : v.kind == BASS ? 120 + hz * (1.2f + 2.5f * v.mod) : 300 + hz * 1.5f + 5200 * v.bright * v.mod;
                    const float k = std::min(.9f, 6.2832f * top / sr);
                    v.f1 += k * (x - v.f1); v.f2 += k * (v.f1 - v.f2); x = v.f2 * 1.3f;
                    if (v.kind == BASS) { x = .55f * x + .8f * wave(v.b); turn(v.b, v.step); }
                    break;
                }
                default: x = .55f * wave(v.a) + .35f * wave(2 * v.a) + .22f * wave(3 * v.a) + .1f * wave(4 * v.a);
            }
            turn(v.a, v.step);
            v.attack = std::min(1.f, v.attack + v.rise); v.body *= v.fall; v.mod *= v.modFall;
            if (v.going) v.tail *= v.release;
            v.level = v.attack * v.body * v.tail;
            x *= v.level * v.amp; l[i] += x * v.left; r[i] += x * v.right;
            if (v.level < .0004f && v.attack >= 1) { v.on = false; return; }
        }
        if (v.endAt >= 0) v.endAt = 0;
    }
};
