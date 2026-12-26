// SPDX-License-Identifier: MIT
// The player: turns a list of chords and the song position into notes for three lanes (chords, bass, melody).
// Runs on the audio thread: no allocation, no locks. Knows nothing of the plugin or of MIDI ports.
#pragma once
#include "harmony.h"

constexpr int TPB = 24, T16 = TPB / 4;      // ticks per beat, per sixteenth
constexpr int MAX_CHORDS = 64;
enum Lane { ChordLane, BassLane, MelodyLane, LANES };

struct Step { int start = 0, length = 0, bass = 36, next = 36; Voiced notes {}; int pool[5] {}, poolN = 0; int third = 4, fifth = 7; };
struct Program {
    int n = 0, total = 0, id = -1;          // total in ticks; id: which preset, to know a new one from an edited one
    Step step[MAX_CHORDS];
    void add(const Chord& c) {
        if (n == MAX_CHORDS || !valid(c)) return;
        Step& s = step[n++]; s = {};
        s.start = total; s.length = c.length * T16; total += s.length; s.notes = withBass(c);
        const int low = c.slash ? mod(c.notes[0], 12) : c.root;
        s.bass = 36 + low;
        s.third = s.fifth = -1;
        for (int i = 0; i < c.n; ++i) {
            const int iv = mod(c.notes[i] - c.root, 12);
            if (iv == 7 || ((iv == 6 || iv == 8) && s.fifth < 0)) s.fifth = iv;
            if (iv == 3 || iv == 4 || ((iv == 5 || iv == 2) && s.third < 0)) s.third = iv;
        }
        if (s.fifth < 0) s.fifth = 7;
        if (s.third < 0) s.third = 12;
        if (c.slash) { // over a slash bass the third and fifth belong to the chord above it
            const int up = mod(c.root - low, 12); s.third = mod(s.third + up, 12); s.fifth = mod(s.fifth + up, 12);
            if (!s.third) s.third = 12;
            if (!s.fifth) s.fifth = 12;
        }
        // The melody uses the hand's notes, not the low one under them.
        const int from = c.n > 3 && c.notes[1] - c.notes[0] > 4 && c.notes[0] < 48 ? 1 : 0;
        for (int i = from; i < c.n; ++i) s.pool[s.poolN++] = c.notes[i];
    }
    void finish() { for (int i = 0; i < n; ++i) step[i].next = step[(i + 1) % n].bass; }
    int at(int tick) const { int i = 0; while (i + 1 < n && step[i + 1].start <= tick) ++i; return i; }
};

struct Rhythm { const char* name; unsigned hits; }; // bit k: the k-th sixteenth of a bar
constexpr unsigned steps() { return 0; }
template <class... T> constexpr unsigned steps(int a, T... rest) { return 1u << a | steps(rest...); }
constexpr Rhythm rhythms[] = {
    {"Hold", 1}, {"Halves", steps(0, 8)}, {"Quarters", steps(0, 4, 8, 12)}, {"Eighths", steps(0, 2, 4, 6, 8, 10, 12, 14)},
    {"Sixteenths", 0xffff}, {"Offbeats", steps(2, 6, 10, 14)}, {"Skank", steps(4, 12)}, {"Charleston", steps(0, 6)},
    {"3-3-2", steps(0, 6, 12)}, {"3-3-2 fast", steps(0, 3, 6, 8, 11, 14)}, {"House", steps(0, 3, 6, 10, 13)},
    {"Garage", steps(0, 3, 7, 10)}, {"Disco", steps(2, 3, 6, 7, 10, 11, 14, 15)}, {"Bossa", steps(0, 3, 6, 10, 12)},
    {"Afro", steps(0, 3, 6, 11, 14)}, {"Strum", steps(0, 4, 6, 10, 12, 14)}, {"Ballad", steps(0, 6, 8, 14)}, {"Push", steps(0, 7, 14)},
};
constexpr int RHYTHMS = int(std::size(rhythms));

enum Degree { R, Fifth, Oct, Third, Lead, LeadDown, Next, Low, HighFifth }; // Lead, LeadDown: a semitone under or over the next chord's bass, Next: that bass early
struct BassHit { int at; Degree what; };
struct BassLine { const char* name; int n; BassHit hit[16]; };
constexpr BassLine basses[] = { // projects keep the number: only add at the end
    {"Off", 0, {}}, {"Hold", 1, {{0, R}}}, {"Quarters", 4, {{0, R}, {4, R}, {8, R}, {12, R}}},
    {"Eighths", 8, {{0, R}, {2, R}, {4, R}, {6, R}, {8, R}, {10, R}, {12, R}, {14, R}}},
    {"Offbeats", 4, {{2, R}, {6, R}, {10, R}, {14, R}}},
    {"Octaves", 8, {{0, R}, {2, Oct}, {4, R}, {6, Oct}, {8, R}, {10, Oct}, {12, R}, {14, Oct}}},
    {"Root Fifth", 2, {{0, R}, {8, Fifth}}}, {"3-3-2", 3, {{0, R}, {6, R}, {12, R}}},
    {"Bossa", 4, {{0, R}, {6, Fifth}, {8, Fifth}, {14, R}}}, {"808", 3, {{0, R}, {7, R}, {10, R}}},
    {"Funk", 6, {{0, R}, {3, R}, {6, Oct}, {8, R}, {11, Fifth}, {14, Oct}}},
    {"Walking", 4, {{0, R}, {4, Third}, {8, Fifth}, {12, Lead}}}, {"Reggae", 4, {{0, R}, {6, R}, {8, Third}, {12, Fifth}}},
    {"House", 5, {{2, R}, {5, R}, {8, Oct}, {10, R}, {14, Fifth}}},
    {"Sixteenths", 16, {{0, R}, {1, R}, {2, R}, {3, R}, {4, R}, {5, R}, {6, R}, {7, R}, {8, R}, {9, R}, {10, R}, {11, R}, {12, R}, {13, R}, {14, R}, {15, R}}},
    {"Gallop", 12, {{0, R}, {2, R}, {3, R}, {4, R}, {6, R}, {7, R}, {8, R}, {10, R}, {11, R}, {12, R}, {14, R}, {15, R}}},
    {"Rolling", 12, {{1, R}, {2, R}, {3, R}, {5, R}, {6, R}, {7, R}, {9, R}, {10, R}, {11, R}, {13, R}, {14, R}, {15, R}}},
    {"Disco Run", 8, {{0, R}, {2, Oct}, {4, R}, {6, Oct}, {8, Fifth}, {10, HighFifth}, {12, R}, {14, Lead}}},
    {"Motown", 8, {{0, R}, {3, R}, {4, Fifth}, {6, R}, {8, R}, {10, Third}, {12, Fifth}, {14, Lead}}},
    {"Soul", 5, {{0, R}, {6, R}, {7, Fifth}, {10, Oct}, {14, Lead}}},
    {"Slap", 7, {{0, R}, {3, Oct}, {4, R}, {7, Oct}, {10, R}, {11, Oct}, {14, Fifth}}},
    {"Neo Soul", 5, {{0, R}, {3, Fifth}, {7, Oct}, {10, R}, {15, Lead}}},
    {"Boogie", 8, {{0, R}, {2, R}, {4, Third}, {6, Third}, {8, Fifth}, {10, Fifth}, {12, Oct}, {14, Fifth}}},
    {"Walk Up", 4, {{0, R}, {4, Third}, {8, Fifth}, {12, Oct}}},
    {"Walk Down", 4, {{0, Oct}, {4, Fifth}, {8, Third}, {12, LeadDown}}},
    {"Tumbao", 3, {{0, R}, {6, Fifth}, {12, Next}}},
    {"Samba", 8, {{0, R}, {3, Fifth}, {4, Fifth}, {7, R}, {8, R}, {11, Fifth}, {12, Fifth}, {15, R}}},
    {"Dembow", 6, {{0, R}, {3, R}, {6, Fifth}, {8, R}, {11, R}, {14, Oct}}},
    {"Garage", 5, {{0, R}, {3, Oct}, {7, R}, {10, Fifth}, {13, R}}},
    {"Trap Roll", 5, {{0, R}, {6, R}, {10, R}, {11, R}, {14, Low}}},
    {"Drill", 5, {{0, R}, {3, R}, {7, Oct}, {10, Fifth}, {14, Lead}}},
    {"Acid", 11, {{0, R}, {2, Oct}, {3, R}, {5, R}, {6, Third}, {8, R}, {10, Oct}, {11, Fifth}, {13, R}, {14, R}, {15, Oct}}},
    {"Deep", 3, {{0, R}, {10, R}, {13, Low}}},
};
constexpr int BASSES = int(std::size(basses));

enum Melody { MelOff, MelTop, MelUp, MelDown, MelUpDown, MelUp2, MelBroken, MelSkip, MelRandom,
    MelDownUp, MelDown2, MelUpDown2, MelTopPedal, MelLowPedal, MelOutIn, MelInOut, MelTwice, MelThrees, MelOctaves,
    MelPhrases, // from here on: the phrases below
};
constexpr const char* melodyNames[] = {"Off", "Top Note", "Up", "Down", "Up Down", "Up 2 Oct", "Broken", "Skipping", "Random",
    "Down Up", "Down 2 Oct", "Up Down 2 Oct", "Top Pedal", "Low Pedal", "Outside In", "Inside Out", "Twice Each", "Rolling 3s", "Octave Jumps",
    "Hook", "Call", "Answer", "Bounce", "Syncopated", "Anthem", "Bells", "Riff", "Waterfall"};
// Sixteen steps of the melody's rate: which of the chord's notes, counted upwards and on into the next octave; -1 holds or rests.
constexpr signed char phrases[][16] = {
    {4, -1, -1, 3, -1, -1, 2, -1, 4, -1, 3, -1, 2, -1, 1, -1}, // Hook
    {0, 1, 2, 4, 3, -1, 2, -1, -1, -1, -1, -1, -1, -1, -1, -1}, // Call
    {-1, -1, -1, -1, -1, -1, -1, -1, 4, 3, 2, -1, 1, 2, 0, -1}, // Answer
    {0, -1, 2, -1, -1, 1, 2, -1, 0, -1, 3, -1, -1, 2, 1, -1}, // Bounce
    {0, -1, -1, 2, -1, -1, 4, -1, 3, -1, -1, 1, -1, -1, 2, -1}, // Syncopated
    {4, -1, -1, -1, 4, -1, 3, -1, 2, -1, -1, -1, 3, -1, -1, -1}, // Anthem
    {5, -1, -1, -1, -1, -1, 3, -1, -1, -1, 4, -1, -1, -1, -1, -1}, // Bells
    {0, 0, 3, -1, 0, 2, -1, 0, 0, 3, -1, 2, -1, 1, 0, -1}, // Riff
    {7, 6, 5, 4, 6, 5, 4, 3, 5, 4, 3, 2, 4, 3, 2, 1}, // Waterfall
};
constexpr int MELODIES = int(std::size(melodyNames));
static_assert(MELODIES == MelPhrases + int(std::size(phrases)));
constexpr const char* rateNames[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
constexpr int rateTicks[] = {24, 12, 8, 6, 4, 3};
constexpr int RATES = int(std::size(rateTicks));

struct Settings {
    int rhythm = 0, gate = 95, velocity = 100, strum = 0;
    int bass = 0, bassGate = 90, bassVelocity = 105, bassOctave = 0;
    int melody = 0, rate = 3, melodyGate = 70, melodyVelocity = 95, melodyOctave = 1;
    int swing = 50, human = 0;
    int countIn = 0; // bars to wait after a start; 0: by what the MPC tells
};

struct Transport { bool playing = false, cycling = false, recording = false; double ppq = 0, bpm = 120, loopFrom = 0, loopTo = 0, bar = 4; };

template <class Send> // send(lane, on, note, velocity, offset in the block)
class Player {
public:
    explicit Player(Send s) : send(s) {}
    double sampleRate = 44100;
    Settings set;

    // ---- What the plugin asks for ----
    void start(bool restart) { active = true; force = true; if (restart) freeTick = 0; }
    void stop() { active = false; silence(); }
    bool running() const { return active; }
    void swapped(bool restart) { if (active && !held) { silence(); force = true; if (restart) freeTick = 0; } }
    // A pad or a tapped chord. `seconds` > 0: let go by itself, and always held rather than in rhythm.
    void press(const Step& s, int velocity, double seconds = 0) {
        silence(); hold = s; held = true; heldVelocity = velocity; heldPlain = seconds > 0; heldTick = 0; heldAt = -1;
        heldLeft = seconds > 0 ? int64_t(seconds * sampleRate) : -1; force = false;
        hitHeld = true;
    }
    void release() { if (held) { held = false; silence(); force = true; } }
    bool holding() const { return held; }

    int playing = -1; // the chord of the program that is on, for the screen

    void block(const Program* p, const Transport& t, int frames, bool follow) {
        const double perSample = std::clamp(t.bpm, 20., 400.) * TPB / 60 / sampleRate; // ticks
        ticksPerSample = perSample; end = now + frames;
        if (t.playing != wasPlaying) {
            wasPlaying = t.playing;
            if (t.playing) { silence(); if (t.recording) tellsRecording = true; active = follow; force = true; sent = t.ppq * TPB; countIn = true; moved = false; startedAt = lastHere = t.ppq; counted = 0; wasRecording = t.recording; }
            else { stop(); countIn = false; }
        }
        if (countIn) countingIn(t, frames * perSample / TPB);
        // Pads win over the progression, which goes on silently under them.
        if (held) {
            if (hitHeld) {
                hitHeld = false; heldTick = 0;
                if (t.playing && !heldPlain) { const double x = std::fmod(t.ppq * TPB, T16); heldTick = x < 0 ? x + T16 : x; } // the next ones on the grid
                fire(hold, 0, 1 << 20, 0, now, false, true); heldAt = 0;
            }
            if (!heldPlain) grid(heldTick, heldTick + frames * perSample, [&](int k, int64_t at) { if (k > heldAt) { heldAt = k; fire(hold, k, 1 << 20, k, at, false, true); } });
            heldTick += frames * perSample;
            if (heldLeft >= 0 && (heldLeft -= frames) <= 0) release();
        }
        const bool on = active && p && p->n && p->total > 0;
        auto run = [&](double from, double to, int64_t base) {
            const int64_t was = now; now = base;
            grid(from, to, [&](int k, int64_t at) {
                if (!on || held || countIn || k < 0) return; // before 0 is a count-in, too
                const int pos = mod(k, p->total), i = p->at(pos); const Step& s = p->step[i];
                playing = i; fire(s, pos - s.start, s.start + s.length - pos, pos, at, force, false); force = false;
            });
            now = was;
        };
        if (t.playing) {
            const double here = t.ppq * TPB, to = here + frames * perSample;
            double from = sent;
            if (std::abs(here - sent) > TPB) { from = here < sent ? here : here - .05; if (t.cycling) from = std::max(from, t.loopFrom * TPB); if (!held) { silence(); force = true; } }
            if (countIn) from = to;
            const double loopFrom = t.loopFrom * TPB, loopTo = t.loopTo * TPB;
            if (!countIn && t.cycling && loopTo - loopFrom >= 1 && here >= loopFrom && here < loopTo && to > loopTo) {
                run(from, loopTo, now); force = true; run(loopFrom, loopFrom + to - loopTo, now + int64_t((loopTo - here) / perSample));
                sent = loopFrom + to - loopTo;
            } else { if (to > from) run(from, to, now); if (!countIn) sent = std::max(from, to); }
        } else if (active) { run(freeTick, freeTick + frames * perSample, now); freeTick += frames * perSample; }
        if (!on || countIn) playing = -1;
        deliver();
        now = end;
    }
    void silence() { // every note off now, nothing left waiting
        waiting = 0;
        for (int l = 0; l < LANES; ++l) for (int k = 0; k < 128; ++k) if (offAt[l][k]) { offAt[l][k] = 0; send(l, false, k, 0, 0); }
    }

private:
    Send send;
    bool active = false, wasPlaying = false, force = false, held = false, heldPlain = false, hitHeld = false;
    double freeTick = 0, sent = 0, heldTick = 0, ticksPerSample = .001; int heldAt = -1, heldVelocity = 100; int64_t heldLeft = -1;
    bool countIn = false, wasRecording = false, tellsRecording = false, moved = false; double startedAt = 0, lastHere = 0, counted = 0; // beats
    Step hold;
    int64_t now = 1, end = 1; // samples, from 1: 0 in offAt means silent
    static constexpr int64_t FOREVER = INT64_MAX;
    int64_t offAt[LANES][128] {};
    struct Wait { int64_t at, off; int lane, note, velocity; };
    Wait wait[256]; int waiting = 0;
    uint32_t seed = 0x9e3779b9;

    // After the MPC starts: silent until its count-in is over. What it tells a plugin during one is not documented, so
    // this takes any of the usual signs: a position before 0, one that stands still, one before the loop while recording.
    // Without a sign the user says how many bars to wait (set.countIn), and the end is a jump back, the start of the
    // recording, or the time. Playing then begins one block late rather than one early: before the recording it is lost.
    void countingIn(const Transport& t, double blockBeats) {
        const double was = lastHere; lastHere = t.ppq;
        const bool began = t.recording && !wasRecording; wasRecording = t.recording;
        moved |= std::abs(t.ppq - startedAt) > blockBeats * .5;
        bool wait = t.ppq < -1e-6 || !moved || (t.recording && t.cycling && startedAt < t.loopFrom - .01 && t.ppq < t.loopFrom - 1e-6);
        double from = t.ppq < 0 ? 0 : std::abs(t.ppq - was) < 1 ? was : t.ppq; // the block before was still silent
        if (startedAt < 0) from = std::max(from, 0.);
        else if (set.countIn && !wait && (t.recording || !tellsRecording)) { // a start without recording has no count-in, if the MPC tells
            const double bars = set.countIn * t.bar; const bool back = t.ppq < was - .5;
            wait = !back && !began && counted < bars + blockBeats * .5;
            if (back) from = t.ppq; else if (!began) from = startedAt + bars;
            if (std::abs(from - t.ppq) > .5) from = t.ppq;
        }
        counted += blockBeats;
        if (wait) return;
        if (t.recording && t.cycling && startedAt < t.loopFrom - .01) from = std::max(from, t.loopFrom);
        countIn = false; force = true; sent = from * TPB;
    }
    template <class Each> void grid(double from, double to, Each each) {
        for (int k = int(std::ceil(from - 1e-9)); k < to - 1e-9; ++k) each(k, now + std::max<int64_t>(0, int64_t((k - from) / ticksPerSample)));
    }
    int random(int n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return n > 0 ? int(seed % unsigned(n)) : 0; }
    // Swing in ticks later: the second sixteenth of each pair comes late, what is around it is stretched along.
    double late(int tick) const {
        const double d = std::clamp((set.swing - 50) / 50., 0., .5), x = mod(tick, 2 * T16) / double(T16);
        return (x < 1 ? x * d : d * (2 - x)) * T16;
    }
    void note(int lane, int key, int velocity, int64_t at, int64_t length, int order, double strum) {
        while (key > 127) key -= 12;
        while (key < 0) key += 12;
        const int loose = set.human;
        if (loose) { at += random(int(loose * .0002 * sampleRate) + 1); velocity += random(loose / 2 + 1) - loose / 4; }
        at += int64_t(order * strum * .001 * sampleRate);
        if (waiting < int(std::size(wait))) wait[waiting++] = {at, length >= FOREVER ? FOREVER : at + std::max<int64_t>(length, int64_t(.012 * sampleRate)), lane, key, std::clamp(velocity, 1, 127)};
    }
    // One tick of one chord: `t` ticks into it, `left` ticks before the next one, `pos` in the progression.
    void fire(const Step& s, int t, int left, int pos, int64_t at, bool again, bool pad) {
        const bool plain = pad && heldPlain;
        auto samples = [&](int ticks, int gate) { return ticks >= 1 << 19 ? FOREVER : int64_t((ticks + late(pos + ticks) - late(pos)) * gate / 100. / ticksPerSample); };
        const bool triplet = rateTicks[set.rate] == 8 || rateTicks[set.rate] == 4;
        const int64_t swung = at + int64_t(late(pos) / ticksPerSample);
        const bool first = t == 0, on16 = t % T16 == 0; const int in = t / T16 % 16;
        auto accent = [&](int v) { v = pad ? v * heldVelocity / 100 : v; return first ? v : v * 9 / 10; };
        // Chords
        if (!set.rhythm || plain) {
            if (first || again) for (int i = 0; i < s.notes.n; ++i) note(ChordLane, s.notes.notes[i], accent(set.velocity), swung, samples(left, set.gate), i, set.strum);
        } else if (on16 && rhythms[set.rhythm].hits >> in & 1) {
            int d = 1; while (!(rhythms[set.rhythm].hits >> (in + d) % 16 & 1)) ++d;
            for (int i = 0; i < s.notes.n; ++i) note(ChordLane, s.notes.notes[i], accent(set.velocity), swung, samples(std::min(d * T16, left), set.gate), i, set.strum);
        }
        // Bass
        const BassLine& line = basses[set.bass]; const int up = 12 * set.bassOctave;
        if (set.bass == 1 || (set.bass && plain)) { if (first || again) note(BassLane, s.bass + up, accent(set.bassVelocity), swung, samples(left, set.bassGate), 0, 0); }
        else if (set.bass && on16) for (int j = 0; j < line.n; ++j) if (line.hit[j].at == in) {
            const int d = (j + 1 < line.n ? line.hit[j + 1].at : 16 + line.hit[0].at) - in;
            int key = s.bass;
            switch (line.hit[j].what) {
                case R: break; case Fifth: key += s.fifth; break; case Oct: key += 12; break; case Third: key += s.third; break;
                case Lead: key = left <= 4 * T16 && !pad ? s.next - 1 : s.bass + s.third; break;
                case LeadDown: key = left <= 4 * T16 && !pad ? s.next + 1 : s.bass + s.third; break;
                case Next: if (left <= 4 * T16 && !pad) key = s.next; break;
                case Low: key -= 12; break; case HighFifth: key += s.fifth + 12; break;
            }
            note(BassLane, key + up, accent(set.bassVelocity), swung, samples(std::min(d * T16, left), set.bassGate), 0, 0);
        }
        // Melody
        const int m = plain ? 0 : set.melody, n = s.poolN, rate = rateTicks[set.rate];
        if (!m || !n) return;
        if (m == MelTop) { if (first || again) note(MelodyLane, s.pool[n - 1] + 12 * set.melodyOctave, accent(set.melodyVelocity), swung, samples(left, set.melodyGate), 0, 0); return; }
        if (t % rate) return;
        const int k = t / rate, n1 = std::max(1, n - 1); int i = 0, o = 0, steps = 1;
        if (m >= MelPhrases) { // these run on over the chord changes
            const auto& line = phrases[m - MelPhrases]; const int at16 = pos / rate % 16;
            if (line[at16] < 0) return;
            while (steps < 16 && line[(at16 + steps) % 16] < 0) ++steps;
            if (m == MelPhrases + 1 || m == MelPhrases + 2) steps = std::min(steps, 2); // call and answer leave room
            i = line[at16] % n; o = line[at16] / n;
        } else
        switch (m) {
            case MelUp: i = k % n; break;
            case MelDown: i = n - 1 - k % n; break;
            case MelUpDown: { const int round = std::max(1, 2 * n - 2), x = k % round; i = x < n ? x : round - x; break; }
            case MelUp2: i = k % n; o = k / n % 2; break;
            case MelBroken: { const int x = k % 4; i = x == 0 ? 0 : x == 2 ? std::min(1, n - 1) : n - 1; break; }
            case MelSkip: i = k * 2 % (n % 2 ? n : n + 1) % n; break;
            case MelDownUp: { const int round = std::max(1, 2 * n - 2), x = k % round; i = n - 1 - (x < n ? x : round - x); break; }
            case MelDown2: { const int x = 2 * n - 1 - k % (2 * n); i = x % n; o = x / n; break; }
            case MelUpDown2: { const int round = 4 * n - 2, y = k % round, x = y < 2 * n ? y : round - y; i = x % n; o = x / n; break; }
            case MelTopPedal: i = k % 2 ? n - 1 : k / 2 % n1; break;
            case MelLowPedal: i = k % 2 ? n - 1 - k / 2 % n1 : 0; break;
            case MelOutIn: { const int x = k % n; i = x % 2 ? n - 1 - x / 2 : x / 2; break; }
            case MelInOut: { const int x = n - 1 - k % n; i = x % 2 ? n - 1 - x / 2 : x / 2; break; }
            case MelTwice: i = k / 2 % n; break;
            case MelThrees: i = (k % 3 + k / 3) % n; break;
            case MelOctaves: i = k / 2 % n; o = k % 2; break;
            default: { uint32_t h = uint32_t(pos / rate + 1) * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; i = int(h % unsigned(n)); o = int(h >> 16) % 4 == 0; } // the same on every round
        }
        note(MelodyLane, s.pool[i] + 12 * (o + set.melodyOctave), accent(set.melodyVelocity), triplet ? at : swung,
             triplet ? int64_t(std::min(steps * rate, left) * set.melodyGate / 100. / ticksPerSample) : samples(std::min(steps * rate, left), set.melodyGate), 0, 0);
    }
    // Sends what is due before the end of the block in order of time, a note's end before a start at the same moment.
    void deliver() {
        for (;;) {
            int64_t best = end; int w = -1, lane = -1, key = -1;
            for (int l = 0; l < LANES; ++l) for (int k = 0; k < 128; ++k) if (offAt[l][k] && offAt[l][k] < best) { best = offAt[l][k]; lane = l; key = k; }
            for (int i = 0; i < waiting; ++i) if (wait[i].at < best) { best = wait[i].at; w = i; }
            const int offset = int(std::max<int64_t>(0, best - now));
            if (w >= 0) {
                const Wait x = wait[w]; for (int i = w + 1; i < waiting; ++i) wait[i - 1] = wait[i];
                --waiting;
                if (offAt[x.lane][x.note]) send(x.lane, false, x.note, 0, offset);
                offAt[x.lane][x.note] = x.off; send(x.lane, true, x.note, x.velocity, offset);
            } else if (lane >= 0) { offAt[lane][key] = 0; send(lane, false, key, 0, offset); }
            else break;
        }
    }
};
