// SPDX-License-Identifier: MIT
// Files on the drive that the plugin is on: <drive>/Progressor/{MIDI,Pad Progressions,Presets} and Favourites.txt.
#pragma once
#include "library.h"
#include "mpc_resources.h"

using Chords = std::vector<Chord>;

inline fs::path homeFolder() {
    if (const char* home = std::getenv("PROGRESSOR_HOME")) return home;
    const std::string own = mpc::detail::computePluginFolder();
    if (own.empty()) return {};
    const fs::path plugins = fs::path(own).parent_path();
    return plugins.filename() == "VST2 Plugins" ? plugins.parent_path() / "Progressor" : fs::path(own) / "User";
}
inline std::string fileName(const std::string& s) {
    std::string out;
    for (char c : s) if (static_cast<unsigned char>(c) >= 32 && !strchr("/\\:*?\"<>|~", c)) out += c;
    while (!out.empty() && (out[0] == '.' || out[0] == ' ')) out.erase(0, 1);
    out = trimmed(out.substr(0, 90));
    return out.empty() ? "Progressor" : out;
}
inline bool writeWhole(const fs::path& path, const std::string& bytes) {
    std::error_code ec; fs::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(bytes.data(), std::streamsize(bytes.size())); f.close();
    return bool(f);
}
// `name.ending`, or `name 2.ending` and so on when it is there already: never over an old file. Empty when it failed.
inline fs::path writeNew(const fs::path& folder, const std::string& name, const char* ending, const std::string& bytes) {
    for (int i = 1; i < 1000; ++i) {
        const auto path = folder / (name + (i > 1 ? " " + std::to_string(i) : "") + ending); std::error_code ec;
        if (fs::exists(path, ec)) continue;
        return !ec && writeWhole(path, bytes) ? path : fs::path();
    }
    return {};
}
// A MIDI file, format 0, 480 ticks a quarter. It names no tempo: the project's counts.
inline std::string midiFile(const Chords& chords, const std::string& name) {
    std::string tr;
    auto put = [&](std::initializer_list<int> b) { for (int x : b) tr += char(x); };
    auto wait = [&](unsigned x) { char a[5]; int n = 0; a[n++] = char(x & 127); while (x >>= 7) a[n++] = char((x & 127) | 128); while (n) tr += a[--n]; };
    const std::string label = name.substr(0, 120);
    put({0, 0xff, 3, int(label.size())}); tr += label;
    put({0, 0xff, 0x58, 4, 4, 2, 24, 8});
    for (const auto& c : chords) {
        const auto v = withBass(c);
        for (int j = 0; j < v.n; ++j) { wait(0); put({0x90, v.notes[j], 100}); }
        for (int j = 0; j < v.n; ++j) { wait(j ? 0 : unsigned(c.length) * 120); put({0x80, v.notes[j], 0}); }
    }
    put({0, 0xff, 0x2f, 0});
    std::string b("MThd\0\0\0\6\0\0\0\1\1\340MTrk", 18);
    for (int i = 3; i >= 0; --i) b += char(tr.size() >> (8 * i));
    return b + tr;
}
// An MPC .progression file, as the MPC version writes it. It holds no lengths.
inline std::string progressionFile(const Chords& chords, const std::string& name, int tonic, bool minor) {
    std::ostringstream out;
    out << "{\n    \"progression\": {\n        \"name\": \"" << name << "\",\n        \"rootNote\": \"" << sharpNames[tonic] << "\",\n        \"scale\": \""
        << (minor ? "Minor" : "Major") << "\",\n        \"recordingOctave\": 2,\n        \"chords\": [";
    bool root = false;
    for (size_t i = 0; i < chords.size() && i < 48; ++i) {
        const auto v = withBass(chords[i]);
        const bool first = !root && chords[i].root == tonic; root |= first;
        out << (i ? "," : "") << "\n            {\"name\": \"" << chordName(chords[i], tonic, minor) << "\", \"role\": \"" << (first ? "Root" : "Normal") << "\", \"notes\": [";
        for (int j = 0; j < v.n; ++j) out << (j ? ", " : "") << v.notes[j];
        out << "]}";
    }
    out << "\n        ]\n    }\n}\n";
    return out.str();
}
