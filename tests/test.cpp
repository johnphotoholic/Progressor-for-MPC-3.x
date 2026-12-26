// The plugin as the MPC would drive it: a fake host with a transport, a fake ALSA, and the worker's own thread.
#include "../src/Progressor.cpp"
#include <dlfcn.h>
#include <set>
static int failed = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
static VstTimeInfo info; static std::atomic<int> updates, automates;
static VstIntPtr hostCall(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) {
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime) return VstIntPtr(&info);
    if (op == audioMasterUpdateDisplay) ++updates;
    if (op == audioMasterAutomate) ++automates;
    return 0;
}
struct Ev { unsigned char type, flags, tag, queue; unsigned time[2]; unsigned char sc, sp, dc, dp, ch, note, vel, off; unsigned dur, pad; };
struct Note { double beat, end; int lane, key, vel; };
static std::vector<Note> notes; static double songBeat; static std::map<std::pair<int, int>, size_t> on; static int doubles = 0, orphans = 0;
static void hook(int, const Ev* e) {
    if (e->type == 6) { if (on.count({e->sp, e->note})) ++doubles; on[{e->sp, e->note}] = notes.size(); notes.push_back({songBeat, -1, e->sp, e->note, e->vel}); CHECK(e->ch == e->sp + 1); CHECK(e->dc == 254 && e->dp == 253 && e->queue == 253); }
    if (e->type == 7) { auto it = on.find({e->sp, e->note}); if (it == on.end()) ++orphans; else { notes[it->second].end = songBeat; on.erase(it); } }
}
struct Rig {
    AEffect* e; Progressor* p; float l[512], r[512]; double ppq = 0, bpm = 120, from = 0, to = 0; bool rec = false, play = false, loop = false; float peak = 0;
    Rig() { e = VSTPluginMain(hostCall); p = static_cast<Progressor*>(static_cast<mpc::Plugin*>(e->object)); e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100); e->dispatcher(e, effSetBlockSize, 0, 128, nullptr, 0); e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0); settle(); }
    ~Rig() { e->dispatcher(e, effClose, 0, 0, nullptr, 0); }
    void block(int n = 128) {
        info = {}; info.sampleRate = 44100; info.tempo = bpm; info.ppqPos = ppq; info.cycleStartPos = from; info.cycleEndPos = to;
        info.flags = kVstTempoValid | kVstPpqPosValid | kVstCyclePosValid | (play ? kVstTransportPlaying : 0) | (loop ? kVstTransportCycleActive : 0) | (rec ? kVstTransportRecording : 0);
        songBeat = ppq; float* out[] = {l, r}; e->processReplacing(e, nullptr, out, n);
        for (int i = 0; i < n; ++i) { CHECK(std::isfinite(l[i])) ; peak = std::max(peak, std::abs(l[i])); if (!std::isfinite(l[i])) break; }
        ppq += n * bpm / 60 / 44100; if (play && loop && ppq >= to) ppq -= to - from;
    }
    void beats(double b) { const int n = int(b * 60 / bpm * 44100 / 128 + .5); for (int i = 0; i < n; ++i) block(); }
    void settle(int ms = 60) { for (int i = 0; i < ms / 10; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); if (!play) block(); } }
    void set(int i, float plain) { e->setParameter(e, i, p->param(i).toNormalised(plain)); }
    void tap(int i) { settle(330); set(i, p->param(i).kind == mpc::Param::Kind::Bool && p->getBool(i) ? 0 : 1); settle(); }
    void start(double at = 0) { ppq = at; play = true; }
    void stop() { play = false; block(); block(); }
    std::string text(int i) { char b[256] = ""; e->dispatcher(e, effGetParamDisplay, i, 0, b, 0); return b; }
    void midi(int st, int k, int v) { VstMidiEvent m {}; m.type = kVstMidiType; m.byteSize = sizeof m; m.midiData[0] = char(st); m.midiData[1] = char(k); m.midiData[2] = char(v); VstEvents ev {}; ev.numEvents = 1; ev.events[0] = reinterpret_cast<VstEvent*>(&m); e->dispatcher(e, effProcessEvents, 0, 0, &ev, 0); }
    void openPreset(const char* cat, const char* name) {
        for (int guard = 0; guard < 8; ++guard) { for (int r = 0; r < ROWS9; ++r) if (text(CategoryText + r) == cat) { set(CategoryRow, float(r)); settle(); goto found; } tap(CategoryDown); if (guard == 5) while (text(CategoryPage)[0] != '1') tap(CategoryUp); }
        found: while (text(PresetPage).rfind("1 ", 0) != 0) tap(PresetUp);
        for (int guard = 0; guard < 60; ++guard) { for (int r = 0; r < ROWS9; ++r) if (text(PresetText + r) == name) { set(PresetRow, float(r)); settle(); return; } tap(PresetDown); }
        CHECK(!"preset found");
    }
};
static void clear() { notes.clear(); doubles = orphans = 0; }
static std::set<int> keysAt(double beat, int lane) { std::set<int> s; for (auto& n : notes) if (n.lane == lane && std::abs(n.beat - beat) < .02) s.insert(n.key); return s; }

int main() {
    const std::string home = "/tmp/progressor-test-" + std::to_string(getpid());
    setenv("PROGRESSOR_HOME", home.c_str(), 1); fs::remove_all(home + "");
    void* a = dlopen("libasound.so.2", RTLD_NOW); auto h = reinterpret_cast<void (**)(int, const Ev*)>(dlsym(a, "fake_hook")); *h = hook;
    const auto& lib = Library::get();
    CHECK(lib.builtIn() == 2965 && lib.genres.size() == 47 && lib.bad == 0);
    {
        Rig r; CHECK(r.text(Port0) == "The MPC is listening"); CHECK(r.text(Port1) != "The MPC is listening");
        CHECK(!strcmp(static_cast<const char*>(dlsym(a, "fake_names")), "Progressor"));
        r.openPreset("Soul", "What's Going On");
        CHECK(r.text(Title) == "What's Going On"); CHECK(r.text(TileText + 3) == "F/G"); CHECK(r.text(ChordsText) .size() > 3);
        // With the MPC's play: four chords, one a bar, the same twice in a loop of four bars
        clear(); r.loop = true; r.to = 16; r.start(); r.beats(31.9); r.stop();
        CHECK(on.empty()); CHECK(!doubles && !orphans);
        int strikes = 0; for (double b : {0., 4., 8., 12.}) { auto k = keysAt(b, 0); strikes += k.size() >= 4; } CHECK(strikes == 4);
        std::set<int> want; Voicer v {Piano, 0, 0}; Chord c; readChord("Cmaj7", c); c = v.next(c); for (int i = 0; i < c.n; ++i) want.insert(c.notes[i]); CHECK(keysAt(0, 0) == want);
        size_t perRound = 0; for (auto& n : notes) perRound += n.lane == 0; CHECK(perRound % 2 == 0 && perRound == 2 * (keysAt(0, 0).size() + keysAt(4, 0).size() + keysAt(8, 0).size() + keysAt(12, 0).size()));
        for (auto& n : notes) CHECK(n.lane == 0); // bass and melody are off
        r.loop = false;
        // Key and the third chord heard first when starting in the middle
        r.set(Key, 2); r.settle(); CHECK(r.text(TileText) == "Dmaj7"); r.set(Key, 0); r.settle();
        clear(); r.start(9); r.beats(1); CHECK(!notes.empty() && notes[0].beat < 9.05); CHECK(r.text(Info).size()); r.stop();
        // Every rhythm, bass and melody: on the grid, nothing hanging, nothing doubled
        for (int k = 0; k < std::max({RHYTHMS, BASSES, MELODIES * RATES}); ++k) {
            r.set(RhythmKind, float(k % RHYTHMS)); r.set(Bass, float(k % BASSES)); r.set(Mel, float(k % MELODIES)); r.set(Rate, float(k / MELODIES % RATES));
            clear(); r.start(); r.beats(16); r.stop();
            CHECK(on.empty()); CHECK(!doubles && !orphans);
            const double grid = 1. / rateTicks[0];
            for (auto& n : notes) { const double x = n.beat / grid, off = std::abs(x - std::round(x)) * grid; const double block = 128 * 2. / 44100; if (off > block + 1e-6) { CHECK(off <= block); break; } if (n.end <= n.beat) { CHECK(n.end > n.beat); break; } }
            for (int hits = 0, s = 0; s < 64; ++s) { hits = int(keysAt(s / 4., 0).size() > 0); const unsigned m = rhythms[k % RHYTHMS].hits; const bool expect = k % RHYTHMS ? m >> (s % 16) & 1 : s % 16 == 0; if (bool(hits) != expect) { CHECK(bool(hits) == expect); printf("  rhythm %s step %d\n", rhythms[k % RHYTHMS].name, s); break; } }
        }
        // Every bass line and melody is one of its own, and stays in reach
        CHECK(BASSES == 33 && MELODIES == 28); r.set(RhythmKind, 0); r.set(Rate, 3);
        for (int lane = 1; lane < 3; ++lane) { std::set<std::vector<int>> all; for (int k = 1; k < (lane == 1 ? BASSES : MELODIES); ++k) {
            r.set(Bass, lane == 1 ? float(k) : 0.f); r.set(Mel, lane == 2 ? float(k) : 0.f); clear(); r.start(); r.beats(15.9); r.stop(); std::vector<int> v; bool fits = true;
            for (auto& n : notes) if (n.lane == lane) { v.push_back(int(n.beat * 4 + .5) * 128 + n.key); fits &= lane == 1 ? n.key >= 23 && n.key <= 72 : n.key >= 48 && n.key <= 108; }
            CHECK(!v.empty() && fits); if (!all.insert(v).second || !fits) { CHECK(!"another one"); printf("  lane %d number %d\n", lane, k); }
        } }
        // Count-ins. What an MPC tells during one is not known, so every likely way: nothing before the recording, the first
        // chord right at it, once, and never early.
        r.set(RhythmKind, 0); r.set(Bass, 0); r.set(Mel, 0);
        for (double tempo : {93., 120., 171.}) for (int way = 0; way < 7; ++way) {
            r.bpm = tempo; r.loop = way == 2; r.from = way == 2 ? 8 : 0; r.to = 24; r.rec = way != 5; const double start = way == 2 ? 8 : 0, block = 128 * tempo / 60 / 44100;
            r.set(CountIn, way >= 3 ? 1.f : 0.f); clear();
            if (way == 0) { r.start(-4); r.beats(12); }                                                                           // before 0
            if (way == 1) { r.start(0); for (int i = 0; i < int(4 / block); ++i) { r.block(); r.ppq = 0; } CHECK(notes.empty()); r.beats(8); } // standing still
            if (way == 2) { r.start(4); r.beats(12); }                                                                            // before the loop
            if (way == 3) { r.start(0); for (int i = 0; i < int(4 / block); ++i) r.block(); CHECK(notes.empty()); r.ppq = 0; r.beats(8); } // runs, then back; one bar set
            if (way == 4) { r.start(4); r.beats(12); }                                                                            // runs on; one bar set
            if (way == 5) { r.rec = true; r.start(4); r.beats(3.9); CHECK(notes.empty()); r.beats(.2); CHECK(!notes.empty()); }
            if (way == 6) { r.rec = false; r.start(0); r.beats(4.5); }                                                            // not recording: no wait
            r.stop(); if (getenv("SHOW")) { printf("%g way %d:", tempo, way); for (size_t i = 0; i < notes.size() && i < 9; ++i) printf(" %.3f-%.3f/%d", notes[i].beat, notes[i].end, notes[i].key); puts(""); }
            const double at = way == 4 || way == 5 ? 8 : start;
            CHECK(!notes.empty() && notes[0].beat >= at - 1e-9 && notes[0].beat <= at + 2 * block + 1e-9); CHECK(on.empty() && !doubles && !orphans);
            size_t first = 0; for (auto& n : notes) first += n.beat < at + 1; if (!(first >= 3 && first <= 7)) { CHECK(first >= 3 && first <= 7); printf("  way %d: %zu\n", way, first); }
            if (way < 5) for (auto& n : notes) if (n.beat < at + 1) CHECK(n.end > at + 3.5);
        }
        r.rec = r.loop = false; r.from = 0; r.bpm = 120; r.set(CountIn, 0);
        CHECK(fs::exists(home + "/Last start.txt"));
        // Swing: odd sixteenths late, by half a sixteenth at 75
        r.set(RhythmKind, 4); r.set(Bass, 0); r.set(Mel, 0); r.set(Swing, 75); clear(); r.start(); r.beats(4); r.stop();
        { bool ok = false, wrong = false; for (auto& n : notes) { ok |= std::abs(n.beat - .375) < .01; wrong |= std::abs(n.beat - .25) < .01; } CHECK(ok && !wrong); } r.set(Swing, 50); r.set(RhythmKind, 0);
        // Tempo changes that push the position back, and jumps
        clear(); r.start(); for (int i = 0; i < 3000; ++i) { r.block(); if (i % 97 == 0) { r.bpm = 80 + i % 90; r.ppq -= .06; } if (i % 701 == 0) r.ppq += 7.3; } r.stop(); r.bpm = 120; CHECK(on.empty() && !doubles && !orphans);
        // Choosing never starts it; one chord of a preset, stopped and playing
        CHECK(!r.p->getBool(TapPlays)); r.settle(); clear(); r.set(PresetRow, r.p->getInt(PresetRow) == 3 ? 4.f : 3.f); r.settle(); r.beats(1); r.tap(Surprise); r.beats(1); CHECK(notes.empty() && !r.p->getBool(PlayPreset));
        r.openPreset("Soul", "What's Going On"); CHECK(r.p->getInt(TileSlot) == 0); r.tap(Tile0 + 2); CHECK(r.p->getInt(TileSlot) == 2 && !notes.empty()); r.tap(AddChord); CHECK(r.text(SlotText) == r.text(TileText + 2) && r.text(SlotText + 1).empty());
        r.beats(3); r.tap(PlayPreset); CHECK(r.p->getBool(PlayPreset)); r.beats(1); clear(); r.tap(Tile0 + 1); r.tap(AddChord); CHECK(r.p->getInt(TileSlot) == 1 && r.text(SlotText + 1) == r.text(TileText + 1)); CHECK(!doubles && r.p->getBool(PlayPreset)); r.tap(PlayPreset); r.tap(Clear); clear();
        // The song: twice the preset, then edits and undo
        r.tap(AddSong); r.tap(AddSong); CHECK(r.text(SongInfo).find("8 chords") != std::string::npos || r.text(SongInfo).find("8 chords") != std::string::npos); CHECK(r.text(SlotText + 7) == "F/G");
        r.tap(Remove); r.settle(4000); CHECK(r.text(SongInfo) == "7 chords, 7 bars"); r.tap(Undo); CHECK(r.text(SlotText + 7) == "F/G");
        r.tap(Shorter); CHECK(r.text(SlotInfo) == "2 beats" || r.text(SlotInfo) == "3 beats"); r.tap(KeyUp); CHECK(r.text(SlotText) == "Dbmaj7" || r.text(SlotText) == "C#maj7"); r.tap(KeyDown); CHECK(r.text(SlotText) == "Cmaj7");
        r.tap(Cell0); CHECK(r.text(SlotText + 8) == "C");
        // Preview while stopped, on and off
        clear(); r.peak = 0; r.settle(400); r.tap(PlaySong); CHECK(r.p->getBool(PlaySong)); r.beats(6); CHECK(notes.size() > 5 && r.peak > .02); r.tap(PlaySong); r.settle(); CHECK(!r.p->getBool(PlaySong)); r.block(); CHECK(on.empty());
        // The song with MPC play
        clear(); r.start(); r.beats(4); r.stop(); CHECK(keysAt(0, 0).size() >= 4);
        // Pads: pad 1 and on; its own notes coming back are not pads
        r.tap(PlayPreset); r.tap(PlayPreset); r.settle(400);
        clear(); r.midi(0x90, 38, 90); r.block(); CHECK(on.size() >= 4); { auto sent = notes; for (auto& n : sent) r.midi(0x90, n.key, n.vel); r.block(); CHECK(notes.size() == sent.size()); for (auto& n : sent) r.midi(0x80, n.key, 0); r.block(); CHECK(on.size() >= 4); }
        r.beats(1); r.midi(0x80, 38, 0); r.block(); CHECK(on.empty() && !doubles && !orphans);
        r.tap(Learn); r.midi(0x90, 60, 100); r.block(); r.midi(0x80, 60, 0); r.block(); r.settle(); CHECK(r.text(PadText) == "C3");
        // Files
        r.tap(SongMidi); r.tap(PresetMidi); r.tap(SaveSong); r.tap(Star); r.settle(100);
        CHECK(fs::exists(home + "/MIDI/Song.mid")); CHECK(fs::exists(home + "/MIDI/What's Going On.mid")); CHECK(fs::exists(home + "/Pad Progressions/Song.progression")); CHECK(fs::exists(home + "/Presets/My Song.prg")); CHECK(fs::exists(home + "/Favourites.txt"));
        // Q-Links step through the list and come to rest in the middle
        const auto before = r.text(Title); r.set(TurnPreset, 66); r.settle(); const auto after = r.text(Title); CHECK(before != after); r.settle(500); CHECK(r.p->getInt(TurnPreset) == 64); CHECK(r.text(TurnPreset) == after);
        // Saved and opened in another
        void* data = nullptr; const auto n = r.e->dispatcher(r.e, effGetChunk, 0, 0, &data, 0); std::vector<char> chunk(static_cast<char*>(data), static_cast<char*>(data) + n);
        Rig two; CHECK(!strcmp(static_cast<const char*>(dlsym(a, "fake_names")) + 32, "Progressor 2"));
        two.e->dispatcher(two.e, effSetChunk, 0, VstIntPtr(chunk.size()), chunk.data(), 0); two.settle(200);
        CHECK(two.text(Title) == after); CHECK(two.text(SlotText + 8) == "C"); CHECK(two.text(PadText) == "C3"); CHECK(two.text(Star) == r.text(Star)); CHECK(!two.p->getBool(PlaySong));
        for (int i = CategoryText; i < PARAMS; ++i) if (i != Port0 && two.text(i) != r.text(i) && i != Info && i != SongInfo && i != Strip && i != Status) printf("  differs %s: %s / %s\n", two.p->param(i).name.c_str(), two.text(i).c_str(), r.text(i).c_str());
        // At rest the screen is left alone
        r.settle(4000); const int u = updates, m = automates; r.settle(1500); CHECK(updates == u && automates == m);
        // Random taps everywhere, playing
        srand(5); r.start(); for (int i = 0; i < 6000; ++i) { r.set(rand() % PARAMS, float(rand() % 60)); r.block(); if (i % 40 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(12)); } r.stop(); r.settle(200); r.set(TapPlays, 0); r.settle(100);
        r.tap(Panic); r.settle(1500); CHECK(on.empty()); CHECK(!doubles && !orphans);
    }
    if (FILE* f = fopen("tests/project-1.0.0.bin", "rb")) { // saved with Bass Funk, Melody Random, Tap To Hear on
        std::vector<char> old(1 << 16); old.resize(fread(old.data(), 1, old.size(), f)); fclose(f);
        Rig r; r.e->dispatcher(r.e, effSetChunk, 0, VstIntPtr(old.size()), old.data(), 0); r.settle(200);
        CHECK(r.text(Bass) == "Funk" && r.text(Mel) == "Random" && r.text(RhythmKind) == "House" && r.text(Key) == "Eb"); CHECK(!r.p->getBool(TapPlays)); CHECK(r.p->getInt(CountIn) == 0); CHECK(r.text(SlotText) != "" && r.text(Title) == "What's Going On");
    } else CHECK(!"project-1.0.0.bin");
    { Rig r; CHECK(r.text(Title) == lib.at(lib.first(0))->name); }
    printf("%d checks, %d failed\n", checks, failed); return failed != 0;
}
