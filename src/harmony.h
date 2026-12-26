// SPDX-License-Identifier: MIT
// Chords: how one is stored, read from text ("Dm7/C:8"), named, and voiced.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

inline int mod(int x, int m) { return (x % m + m) % m; }

// Up to five notes, lowest first. `length` is in sixteenth steps, `bass` a mask of added roots (1: an octave below,
// 2: two below, 4: one above). `family` is the CHORDS page's interval family.
// `type` is its place in chordTypes plus one (0: not known), `slash` says that the lowest note is a written bass (C/E).
struct Chord { int n = 0; int notes[5] = {}; int root = 0; int family = 0; int length = 16; int bass = 0; int type = 0; bool slash = false; };

// The lower 57 bits are what the MPC versions save: do not change them.
inline uint64_t pack(const Chord& c) {
    uint64_t x = uint64_t(c.n) | uint64_t(c.root) << 3 | uint64_t(c.family) << 7 | uint64_t(c.length) << 12 | uint64_t(c.bass & 7) << 54 | uint64_t(c.slash) << 57 | uint64_t(c.type & 63) << 58;
    for (int i = 0; i < c.n; ++i) x |= uint64_t(c.notes[i]) << (19 + 7 * i);
    return x;
}
inline Chord unpack(uint64_t x) {
    Chord c;
    c.n = int(x & 7); if (c.n > 5) c.n = 0;
    c.root = int((x >> 3) & 15); c.family = int((x >> 7) & 31); c.length = int((x >> 12) & 127); c.bass = int((x >> 54) & 7); c.slash = (x >> 57) & 1; c.type = int((x >> 58) & 63);
    for (int i = 0; i < c.n; ++i) c.notes[i] = int((x >> (19 + 7 * i)) & 127);
    return c;
}
inline bool valid(const Chord& c) {
    if (c.n < 3 || c.n > 5 || c.root < 0 || c.root > 11 || c.length < 1 || c.length > 64) return false;
    for (int i = 0; i < c.n; ++i) if (c.notes[i] < 1 || c.notes[i] > 127 || (i && c.notes[i] <= c.notes[i - 1])) return false;
    return true;
}

// The notes that sound: the chord's and its added roots.
struct Voiced { int n = 0; int notes[8] {}; };
inline Voiced withBass(const Chord& c) {
    Voiced out; int root = -1;
    for (int i = 0; i < c.n; ++i) { out.notes[out.n++] = c.notes[i]; if (root < 0 && mod(c.notes[i], 12) == c.root) root = c.notes[i]; }
    if (root < 0 && c.n) root = c.notes[0] - mod(c.notes[0] - c.root, 12);
    for (int bit = 0; bit < 3; ++bit) if (c.bass & (1 << bit)) {
        const int key = root + (bit == 2 ? 12 : -12 * (bit + 1));
        if (key < 0 || key > 127 || std::find(out.notes, out.notes + out.n, key) != out.notes + out.n) continue;
        if (out.n < 8) out.notes[out.n++] = key;
    }
    std::sort(out.notes, out.notes + out.n);
    return out;
}

// ---- Chord types: the text after the root, and the intervals (0 ends the list after the root) ----
struct ChordType { const char* name; int intervals[5]; };
constexpr ChordType chordTypes[] = {
    {"", {0, 4, 7}}, {"m", {0, 3, 7}}, {"5", {0, 7, 12}}, {"7", {0, 4, 7, 10}}, {"maj7", {0, 4, 7, 11}}, {"m7", {0, 3, 7, 10}},
    {"6", {0, 4, 7, 9}}, {"m6", {0, 3, 7, 9}}, {"9", {0, 4, 7, 10, 14}}, {"maj9", {0, 4, 7, 11, 14}}, {"m9", {0, 3, 7, 10, 14}},
    {"69", {0, 4, 7, 9, 14}}, {"add9", {0, 4, 7, 14}}, {"madd9", {0, 3, 7, 14}}, {"sus2", {0, 2, 7}}, {"sus4", {0, 5, 7}},
    {"7sus4", {0, 5, 7, 10}}, {"9sus4", {0, 5, 7, 10, 14}}, {"dim", {0, 3, 6}}, {"dim7", {0, 3, 6, 9}}, {"m7b5", {0, 3, 6, 10}},
    {"aug", {0, 4, 8}}, {"7b9", {0, 4, 7, 10, 13}}, {"7#9", {0, 4, 7, 10, 15}}, {"7#5", {0, 4, 8, 10}}, {"7b5", {0, 4, 6, 10}},
    {"13", {0, 4, 10, 14, 21}}, {"m11", {0, 3, 10, 14, 17}}, {"maj7#11", {0, 4, 7, 11, 18}}, {"mmaj7", {0, 3, 7, 11}},
    {"maj7#5", {0, 4, 8, 11}}, {"dimmaj7", {0, 3, 6, 11}}, {"sus#4", {0, 6, 7}}, {"susb2", {0, 1, 7}}, {"add11", {0, 4, 5, 7}},
};
inline int size(const ChordType& t) { int n = 1; while (n < 5 && t.intervals[n]) ++n; return n; }
inline int mask(const ChordType& t) { int m = 0; for (int i = 0; i < size(t); ++i) m |= 1 << (t.intervals[i] % 12); return m; }

// The longest root letter and accidental at `s`: its pitch class, or -1. Moves `s` past it.
inline int readRoot(const char*& s) {
    constexpr int letters[] = {9, 11, 0, 2, 4, 5, 7}; // A to G
    if (*s < 'A' || *s > 'G') return -1;
    int pc = letters[*s++ - 'A'];
    if (*s == '#') { ++pc; ++s; } else if (*s == 'b') { --pc; ++s; }
    return mod(pc, 12);
}

// "Dm7/C:8" as a root-position chord from C3 (48) up, a slash bass under it in C2 to B2. False when it is not one.
inline bool readChord(const std::string& text, Chord& out) {
    const char* s = text.c_str();
    Chord c;
    c.root = readRoot(s);
    if (c.root < 0) return false;
    std::string kind; int slash = -1;
    for (; *s && *s != '/' && *s != ':'; ++s) if (*s != '(' && *s != ')') kind += *s;
    if (*s == '/') { ++s; slash = readRoot(s); if (slash < 0) return false; }
    if (*s == ':') { char* end = nullptr; const long v = std::strtol(s + 1, &end, 10); if (end == s + 1 || v < 1 || v > 64) return false; c.length = int(v); s = end; }
    if (*s) return false;
    const ChordType* type = nullptr;
    for (const auto& t : chordTypes) if (kind == t.name) type = &t;
    if (!type) return false;
    c.type = int(type - chordTypes) + 1;
    int notes[6], n = 0;
    for (int i = 0; i < size(*type); ++i) notes[n++] = 48 + c.root + type->intervals[i];
    if (slash >= 0 && slash != c.root) {
        if (n == 5) { notes[2] = notes[3]; notes[3] = notes[4]; n = 4; } // five notes at most: the one in the middle goes
        for (int i = n; i > 0; --i) notes[i] = notes[i - 1];
        notes[0] = 36 + slash; ++n; c.slash = true;
    }
    c.n = n; std::copy(notes, notes + n, c.notes);
    if (!valid(c)) return false;
    out = c;
    return true;
}

// ---- Names ----
constexpr const char* sharpNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr const char* flatNames[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
inline bool flatKey(int tonic, bool minor) { // F Bb Eb Ab Db Gb, and their relative minors
    const int major = mod(tonic + (minor ? 3 : 0), 12);
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1 || major == 6;
}
inline const char* keyName(int tonic, bool minor) {
    if (minor && tonic == 1) return "C#"; // C#m and G#m rather than Dbm and Abm
    if (minor && tonic == 8) return "G#";
    return flatKey(tonic, minor) ? flatNames[tonic] : sharpNames[tonic];
}
// A note as the key writes it: Bb in C, D# in E.
inline const char* noteName(int pc, int tonic, bool minor) {
    pc = mod(pc, 12);
    const int step = mod(pc - tonic, 12);
    const bool inKey = minor ? (0b010110101101 >> step) & 1 : (0b101010110101 >> step) & 1;
    if (flatKey(tonic, minor) && !(minor && (tonic == 1 || tonic == 8))) return step == 6 && !minor ? sharpNames[pc] : flatNames[pc];
    if (inKey) return sharpNames[pc];
    const bool flat = minor ? step == 1 : step == 1 || step == 3 || step == 8 || step == 10;
    return flat ? flatNames[pc] : sharpNames[pc];
}
inline const char* chordKind(int m) {
    for (const auto& t : chordTypes) if (mask(t) == m) return t.name;
    if ((m & 0x11) == 0x11 && (m & (1 << 9)) && (m & (1 << 10))) return "13";
    return m & 8 ? "m" : m & 16 ? "" : "sus";
}
inline std::string chordName(const Chord& c, int tonic, bool minor) {
    if (!c.n) return "-";
    int all = 0;
    for (int i = c.slash; i < c.n; ++i) all |= 1 << mod(c.notes[i] - c.root, 12);
    const bool known = c.type > 0 && c.type <= int(std::size(chordTypes));
    std::string out = std::string(noteName(c.root, tonic, minor)) + (known ? chordTypes[c.type - 1].name : chordKind(all));
    if (c.slash) out += std::string("/") + noteName(c.notes[0], tonic, minor);
    return out;
}

// ---- Voicing ----
enum VoicingMode { Piano, Close, RootPosition, Open, VoicingModes };
constexpr const char* voicingNames[] = {"Piano", "Close", "Root", "Open"};

// Moved by semitones and octaves, by whole octaves back into MIDI's range when it leaves it.
inline Chord moved(Chord c, int semitones, int octave) {
    if (!valid(c)) return {};
    int d = semitones + 12 * octave;
    while (c.notes[0] + d < 1) d += 12;
    while (c.notes[c.n - 1] + d > 127) d -= 12;
    for (int i = 0; i < c.n; ++i) c.notes[i] += d;
    c.root = mod(c.root + semitones, 12);
    return c;
}

// The upper voices of one chord: the inversion that moves least from `last`, near the middle of the keyboard.
struct Upper { int n = 0; int notes[5] {}; };
inline Upper nearest(const int* pcs, int n, const Upper& last) {
    Upper best; double lowest = 1e9;
    for (int k = 0; k < n; ++k) for (int from : {48, 60}) {
        Upper u; u.n = n;
        int key = from + pcs[k];
        for (int i = 0; i < n; ++i) { if (i) { key += mod(pcs[(k + i) % n] - key, 12); } u.notes[i] = key; }
        double mean = 0, cost = 0;
        for (int i = 0; i < n; ++i) mean += u.notes[i];
        cost += (last.n ? .35 : 1.) * std::abs(mean / n - 63);
        for (int i = 0; i < n && last.n; ++i) { int d = 99; for (int j = 0; j < last.n; ++j) d = std::min(d, std::abs(u.notes[i] - last.notes[j])); cost += double(d) / n; }
        if (n > 1 && u.notes[n - 1] - u.notes[n - 2] == 1) cost += 1; // a semitone on top is harsh
        if (cost < lowest) { lowest = cost; best = u; }
    }
    return best;
}

// Voices a list of root-position chords one after the other: each depends on those before it.
struct Voicer {
    int mode, semitones, octave;
    Upper last {};
    Chord next(const Chord& c) {
        if (!valid(c)) return {};
        if (mode == RootPosition) return moved(c, semitones, octave);
        const bool slash = c.slash;
        int pcs[5], n = 0;
        for (int i = slash; i < c.n; ++i) { const int pc = mod(c.notes[i] + semitones, 12); if (std::find(pcs, pcs + n, pc) == pcs + n) pcs[n++] = pc; }
        if (n < 3) { // a power chord has no inversion to choose
            Chord out = moved(c, (mode == Close ? 48 : 36) + mod(c.notes[0] + semitones, 12) - c.notes[0], 0);
            out.root = mod(c.root + semitones, 12);
            return moved(out, 0, octave);
        }
        Chord out = c; out.root = mod(c.root + semitones, 12);
        const int low = 36 + mod(c.notes[0] + semitones, 12);
        if (mode != Close && n == 5) { std::copy(pcs + 1, pcs + n, pcs); --n; } // the bass has the root
        std::sort(pcs, pcs + n);
        const Upper u = nearest(pcs, n, last);
        last = u;
        int notes[6], m = 0;
        for (int i = 0; i < n; ++i) notes[m++] = u.notes[i];
        if (mode == Open && notes[m - 2] - 12 > low) notes[m - 2] -= 12;
        if (mode != Close) notes[m++] = low; else out.slash = false;
        std::sort(notes, notes + m);
        out.n = m; std::copy(notes, notes + m, out.notes);
        return moved(out, 0, octave);
    }
};
