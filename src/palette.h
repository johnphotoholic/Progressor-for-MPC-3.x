// SPDX-License-Identifier: MIT
// The CHORDS grid: the chords of a key and scale, some borrowed ones, and which of them usually come next. "Usually" is
// counted in the preset library itself.
#pragma once
#include "library.h"

constexpr int COLS = 7, ROWS = 6, CELLS = COLS * ROWS, SCALES = 8;
constexpr const char* scaleNames[] = {"Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Locrian", "Harmonic minor"};
constexpr bool scaleMinor[] = {false, true, true, true, false, false, true, true};
constexpr int scales[][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10}, {0, 1, 3, 5, 6, 8, 10}, {0, 2, 3, 5, 7, 8, 11}};
constexpr const char* rowNames[] = {"Triads", "Sevenths", "Ninths", "Sus, sixth", "Borrowed", "Colour"};

inline int typeWith(int want) { for (int i = 0; i < int(std::size(chordTypes)); ++i) if (mask(chordTypes[i]) == want) return i; return -1; }
inline int typeNamed(const char* name) { for (int i = 0; i < int(std::size(chordTypes)); ++i) if (!strcmp(chordTypes[i].name, name)) return i; return -1; }
inline Chord makeChord(int root, int type, int length) {
    Chord c;
    if (type < 0) return c;
    const auto& t = chordTypes[type];
    c.n = size(t); c.root = mod(root, 12); c.length = length; c.type = type + 1;
    for (int i = 0; i < c.n; ++i) c.notes[i] = 48 + c.root + t.intervals[i];
    return c;
}
// Cell `i` in root position; an empty chord where the scale has none.
inline Chord paletteChord(int i, int tonic, int scale, int length) {
    if (i < 0 || i >= CELLS) return {};
    const int row = i / COLS, d = i % COLS; const int* s = scales[scale];
    if (row >= 4) {
        struct Borrowed { int root; const char* type; };
        constexpr Borrowed major[] = {{5, "m"}, {10, ""}, {8, ""}, {3, ""}, {2, "7"}, {4, "7"}, {9, "7"}, {1, "maj7"}, {5, "m6"}, {10, "9"}, {8, "maj7"}, {6, "m7b5"}, {1, "dim7"}, {0, "7"}};
        constexpr Borrowed minor[] = {{7, "7"}, {5, ""}, {1, ""}, {0, ""}, {2, "7"}, {0, "7"}, {11, "dim7"}, {7, "7b9"}, {7, "7#9"}, {5, "9"}, {1, "maj7"}, {8, "7"}, {0, "m6"}, {0, "mmaj7"}};
        const auto& b = (scaleMinor[scale] ? minor : major)[(row - 4) * COLS + d];
        return makeChord(tonic + b.root, typeNamed(b.type), length);
    }
    auto step = [&](int up) { return mod(s[mod(d + up, 7)] - s[d], 12); };
    int m = 1 | 1 << step(2) | 1 << step(4), type = typeWith(m);
    if (row == 1 || row == 2) { const int seven = typeWith(m | 1 << step(6)); if (seven >= 0) type = seven; }
    if (row == 2) { const int nine = typeWith(m | 1 << step(6) | 1 << step(1)); if (nine >= 0) type = nine; else return {}; }
    if (row == 3) {
        type = -1;
        if (step(4) == 7) type = typeWith(1 | 1 << step(3) | 1 << 7);
        if (type < 0 || step(3) != 5) type = step(4) == 7 ? typeWith(m | 1 << step(5)) : -1;
    }
    return makeChord(tonic + s[d], type, length);
}

// What follows what, in one genre or in all: a chord is its root over the tonic and one of five kinds.
class NextChords {
public:
    static int kind(int type) { // of chordTypes: major, minor, diminished, sus, seventh
        if (type < 0) return -1;
        const int m = mask(chordTypes[type]);
        if ((m & 0x48) == 0x48 && !(m & 0x80)) return 2;
        if (m & 8 && !(m & 16)) return 1;
        if (!(m & 16)) return 3;
        return m & 1 << 10 ? 4 : 0;
    }
    void count(int genre, bool minor) {
        if (genre == genre_ && minor == minor_) return;
        genre_ = genre; minor_ = minor;
        for (auto& row : table) row.fill(0);
        const auto& lib = Library::get();
        const int from = genre < 0 ? 0 : lib.first(genre), to = genre < 0 ? lib.builtIn() : from + lib.number(genre);
        for (int i = from; i < to; ++i) {
            const Preset* q = lib.at(i);
            if (q->minor != minor) continue;
            for (int j = 0; j < q->n(); ++j) {
                const Chord a = unpack(q->chords[size_t(j)]), b = unpack(q->chords[size_t((j + 1) % q->n())]);
                if (!j) table[60][size_t(id(a, q->key))]++;
                if (a.root != b.root || a.type != b.type) table[size_t(id(a, q->key))][size_t(id(b, q->key))]++;
            }
        }
    }
    // 0 to 1: how usual `next` is after `last` (or as a first chord), against the most usual one.
    float likely(const Chord& last, const Chord& next, int tonic) const {
        const auto& row = table[last.n && last.type ? size_t(id(last, tonic)) : 60];
        const int top = *std::max_element(row.begin(), row.end());
        return top < 1 || !next.type ? 0 : float(row[size_t(id(next, tonic))]) / float(top);
    }
private:
    static int id(const Chord& c, int tonic) { return mod(c.root - tonic, 12) * 5 + std::max(0, kind(c.type - 1)); }
    std::array<std::array<int, 60>, 61> table {};
    int genre_ = -2; bool minor_ = false;
};
