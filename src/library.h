// SPDX-License-Identifier: MIT
// The preset library: the built-in one (presets/library.txt) and the user's own files.
#pragma once
#include "harmony.h"
#include "library_data.h"
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;
constexpr int PRESET_CHORDS = 64, OWN_PRESETS = 1024;
constexpr const char* MINE_NAME = "My presets";

struct Preset {
    std::string name, by;
    int genre = 0, key = 0;
    bool minor = false;
    bool raw = false; // voiced by hand: played as it is, only transposed
    std::vector<uint64_t> chords;
    fs::path file;    // the user's own, when it is alone in its file
    std::atomic<bool> gone {false};
    int n() const { return int(chords.size()); }
};

inline std::string upper(std::string s) { for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }
inline std::string lower(std::string s) { for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
inline std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// "Name | Am | Am F C:8 G:8 | who"
inline bool readLine(const std::string& line, Preset& q) {
    std::vector<std::string> part; std::istringstream in(line);
    for (std::string s; std::getline(in, s, '|');) part.push_back(trimmed(s));
    if (part.size() < 3 || part.size() > 4 || part[0].empty()) return false;
    const char* k = part[1].c_str();
    q.key = readRoot(k);
    if (q.key < 0 || (*k && strcmp(k, "m") != 0)) return false;
    q.minor = *k == 'm'; q.name = part[0].substr(0, 80); q.by = part.size() == 4 ? part[3].substr(0, 80) : "";
    std::istringstream words(part[2]);
    for (std::string word; words >> word;) {
        Chord c;
        if (q.n() == PRESET_CHORDS || !readChord(word, c)) return false;
        q.chords.push_back(pack(c));
    }
    return q.n() > 0;
}

// One for the whole process. The built-in part never changes once made; the user's part only grows, and a preset is
// never freed, so the audio thread may hold on to one.
class Library {
public:
    std::vector<std::string> genres;
    std::vector<int> start, count; // the built-in presets of each genre, in one run
    int mine = 0, bad = 0;

    static Library& get() { static Library* one = new Library; return *one; }
    int builtIn() const { return int(factory.size()); }
    int size() const { return builtIn() + own.load(std::memory_order_acquire); }
    const Preset* at(int i) const { return i < 0 || i >= size() ? nullptr : i < builtIn() ? factory[size_t(i)] : owned[size_t(i - builtIn())]; }
    int first(int genre) const { return genre == mine ? builtIn() : start[size_t(genre)]; }
    int number(int genre) const { return genre == mine ? own.load(std::memory_order_acquire) : count[size_t(genre)]; }

    int add(Preset* q) { // the user's; its number, or -1
        std::lock_guard<std::mutex> held(lock);
        const int i = own.load();
        if (i >= OWN_PRESETS) { delete q; return -1; }
        q->genre = mine;
        owned[size_t(i)] = q; own.store(i + 1, std::memory_order_release);
        return builtIn() + i;
    }
    // Once in a process: <folder>/*.txt and the MPC version's *.prg, and those one folder down.
    void loadOwn(const fs::path& folder) {
        { std::lock_guard<std::mutex> held(lock); if (loaded) return; loaded = true; }
        std::error_code ec; std::vector<fs::path> files;
        fs::recursive_directory_iterator it(folder, ec), end;
        for (; !ec && it != end && files.size() < 2000; it.increment(ec)) {
            std::error_code e;
            if (it.depth() > 2) it.disable_recursion_pending();
            const auto kind = upper(it->path().extension().string());
            if (it->path().filename().string()[0] != '.' && (kind == ".TXT" || kind == ".PRG") && it->is_regular_file(e) && it->file_size(e) < 1000000) files.push_back(it->path());
        }
        std::sort(files.begin(), files.end());
        for (const auto& path : files) {
            if (upper(path.extension().string()) == ".PRG") { auto* q = new Preset; if (readSaved(path, *q)) add(q); else { delete q; ++bad; } continue; }
            std::ifstream f(path); std::vector<Preset*> got;
            for (std::string line; std::getline(f, line);) {
                line = trimmed(line);
                if (line.empty() || line[0] == ';' || line[0] == '[') continue;
                auto* q = new Preset; if (readLine(line, *q)) got.push_back(q); else { delete q; ++bad; }
            }
            if (got.size() == 1) got[0]->file = path;
            for (auto* q : got) add(q);
        }
    }
    // A preset voiced by hand: "PRG3 <key> <chords>", then per chord: root family length bass n notes... The MPC
    // version reads and writes the same; NAMES at the end is new and it passes over it.
    static std::string savedText(const Preset& q) {
        std::ostringstream out, names;
        out << "PRG3 " << q.key << " " << q.n() << "\n";
        for (uint64_t x : q.chords) {
            const Chord c = unpack(x);
            out << c.root << " " << c.family << " " << c.length << " " << c.bass << " " << c.n;
            for (int j = 0; j < c.n; ++j) out << " " << c.notes[j];
            out << "\n"; names << " " << c.type * 2 + c.slash;
        }
        out << (q.minor ? "MINOR" : "MAJOR") << "\nNAMES" << names.str() << "\n";
        return out.str();
    }
    static bool readSaved(const fs::path& path, Preset& q) {
        std::ifstream f(path); std::string word; int n = 0;
        if (!(f >> word >> q.key >> n) || word != "PRG3" || q.key < 0 || q.key > 11 || n < 1 || n > PRESET_CHORDS) return false;
        std::vector<Chord> cs;
        for (int i = 0; i < n; ++i) {
            Chord c;
            if (!(f >> c.root >> c.family >> c.length >> c.bass >> c.n) || c.family < 0 || c.family > 31 || c.bass < 0 || c.bass > 7 || c.n < 3 || c.n > 5) return false;
            for (int j = 0; j < c.n; ++j) if (!(f >> c.notes[j])) return false;
            if (!valid(c)) return false;
            c.slash = c.notes[0] < 48 && mod(c.notes[0], 12) != c.root;
            cs.push_back(c);
        }
        while (f >> word) {
            if (word == "MINOR") q.minor = true;
            if (word == "NAMES") for (auto& c : cs) { int x; if (!(f >> x) || x < 0 || x > 127) break; c.type = x / 2; c.slash = x & 1; }
        }
        for (const auto& c : cs) q.chords.push_back(pack(c));
        q.raw = true; q.name = path.stem().string(); q.file = path;
        return true;
    }

private:
    std::vector<Preset*> factory;
    std::array<Preset*, OWN_PRESETS> owned {};
    std::atomic<int> own {0};
    std::mutex lock; bool loaded = false;

    Library() {
        std::istringstream in(std::string(reinterpret_cast<const char*>(kLibrary), sizeof kLibrary - 1));
        for (std::string line; std::getline(in, line);) {
            if (line.empty() || line[0] == ';') continue;
            if (line[0] == '[') { genres.push_back(line.substr(1, line.find(']') - 1)); start.push_back(builtIn()); count.push_back(0); continue; }
            auto* q = new Preset;
            if (genres.empty() || !readLine(line, *q)) { delete q; ++bad; continue; }
            q->genre = int(genres.size()) - 1;
            factory.push_back(q); ++count.back();
        }
        mine = int(genres.size()); genres.push_back(MINE_NAME); start.push_back(builtIn()); count.push_back(0);
    }
};
