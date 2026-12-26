// SPDX-License-Identifier: MIT
// Progressor for the MPC: chord progressions from every kind of music, played in time into your other tracks.
//
//   touch screen, Q-Links ─► worker thread ─► the list, the song, texts on the screen, files
//                                  │ a finished list of chords
//                                  ▼
//   song position, pads ─► audio thread: Player (groove.h) ─► chords / bass / melody notes
//                                                      ├─► Ports (ports.h): three MIDI inputs for other tracks
//                                                      └─► Sound (sound.h): Progressor's own simple sound
//
// The MPC draws the pages from skins/TUI.json (made by tools/make_skin.py). Texts on them are parameters whose value
// means nothing: it is counted up when the text changes, so that the MPC asks for it again.
#include "mpc_plugin.h"
#include "files.h"
#include "groove.h"
#include "library.h"
#include "palette.h"
#include "ports.h"
#include "sound.h"
#include <chrono>
#include <map>
#include <mutex>
#include <thread>

namespace {

constexpr int ROWS9 = 9, TILES = 16, SLOTS = 24;

// Projects keep parameters by id, automation by number: only ever add at the end.
enum Id {
    Volume, SoundKind, Key, Voicing, Octave, AddRoot, RhythmKind, Gate, Velocity, Strum,
    Bass, BassGate, BassVelocity, BassOctave, Mel, Rate, MelGate, MelVelocity, MelOctave, Swing, Human,
    Source, Follow, KeysIn, KeysPlay, PadBase, Scale, NewLength, TapAdds, TapPlays,
    // From here on: the screen's own.
    TurnCategory, TurnPreset, TurnChord,                  // Q-Links that step through a list
    CategoryRow, PresetRow, SongSlot, NowTile, NowSlot,   // which one is lit; the last value is none
    PlayPreset, PlaySong, Star, Learn,                    // lamps that are also buttons
    CategoryUp, CategoryDown, PresetUp, PresetDown, AddSong, PresetMidi, Surprise,
    Shorter, Longer, Root, MoveLeft, MoveRight, Copy, Remove, Undo, Clear, SongMidi, SaveSong, PageUp, PageDown, KeyDown, KeyUp, Panic,
    Tile0, Cell0 = Tile0 + TILES, Usual0 = Cell0 + CELLS,
    CategoryText = Usual0 + CELLS, PresetText = CategoryText + ROWS9, ChordsText = PresetText + ROWS9,
    CategoryPage = ChordsText + ROWS9, PresetPage, Title, Info, SongInfo, SongPage, SlotInfo, Strip, Status, PadText, Port0, Port1, Port2,
    TileText, TileLength = TileText + TILES, SlotText = TileLength + TILES, SlotLength = SlotText + SLOTS,
    CellText = SlotLength + SLOTS, CountIn = CellText + CELLS, TileSlot, AddChord, PARAMS // since 1.1.0
};
enum { KeysOff, KeysPads, KeysWhite };
enum { FromPreset, FromSong, FromChords, SOURCES };
constexpr int lengths[] = {4, 8, 16, 32};
constexpr const char* bassNames[] = {"Off", "-1 Oct", "-2 Oct", "-1 and -2", "+1 Oct", "-1 and +1", "-2 and +1", "All"};

int64_t clockMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string lengthName(int sixteenths) {
    if (sixteenths % 16 == 0) return std::to_string(sixteenths / 16) + (sixteenths == 16 ? " bar" : " bars");
    if (sixteenths % 4 == 0) return std::to_string(sixteenths / 4) + (sixteenths == 4 ? " beat" : " beats");
    return std::to_string(sixteenths) + "/16";
}
std::string keyText(int note) { return std::string(sharpNames[note % 12]) + std::to_string(note / 12 - 2); } // the MPC calls 60 C3

thread_local bool t_own = false; // this thread is setting a value itself

class Progressor final : public mpc::Plugin {
public:
    static mpc::PluginInfo describe() {
        mpc::PluginInfo i;
        i.name = "Progressor"; i.vendor = "yourmind music"; i.uniqueId = MPC_FOURCC('Y', 'm', 'P', 'g'); i.version = 1100;
        i.isInstrument = true; i.numInputs = 0; i.numOutputs = 2;
        return i;
    }

    Progressor() : Plugin(describe()), lib(Library::get()), player(Sender {this}) {
        using namespace mpc;
        auto names = [](auto& list) { std::vector<std::string> v; for (auto* s : list) v.push_back(s); return v; };
        std::vector<std::string> rhythmList, bassList;
        for (auto& r : rhythms) rhythmList.push_back(r.name);
        for (auto& b : basses) bassList.push_back(b.name);
        add(Volume, floatParam("volume", "Volume", -60, 6, 0, "dB", 1, 2.5f)); // number 0: the MPC wiggles it when it loads
        add(SoundKind, choiceParam("sound", "Sound", names(timbreNames), EPiano));
        add(Key, choiceParam("key", "Key", names(flatNames)));
        add(Voicing, choiceParam("voicing", "Voicing", names(voicingNames)));
        add(Octave, intParam("octave", "Octave", -2, 2, 0));
        add(AddRoot, choiceParam("addroot", "Added Root", names(bassNames)));
        add(RhythmKind, choiceParam("rhythm", "Rhythm", rhythmList));
        add(Gate, intParam("gate", "Chord Length", 5, 100, 95, "%"));
        add(Velocity, intParam("velocity", "Chord Velocity", 1, 127, 100));
        add(Strum, intParam("strum", "Strum", 0, 80, 0, "ms"));
        add(Bass, choiceParam("bass", "Bass", bassList));
        add(BassGate, intParam("bassgate", "Bass Length", 5, 100, 90, "%"));
        add(BassVelocity, intParam("bassvelocity", "Bass Velocity", 1, 127, 105));
        add(BassOctave, intParam("bassoctave", "Bass Octave", -2, 2, 0));
        add(Mel, choiceParam("melody", "Melody", names(melodyNames)));
        add(Rate, choiceParam("rate", "Melody Rate", names(rateNames), 3));
        add(MelGate, intParam("melgate", "Melody Length", 5, 100, 70, "%"));
        add(MelVelocity, intParam("melvelocity", "Melody Velocity", 1, 127, 95));
        add(MelOctave, intParam("meloctave", "Melody Octave", -2, 3, 1));
        add(Swing, intParam("swing", "Swing", 50, 75, 50, "%"));
        add(Human, intParam("human", "Human", 0, 100, 0, "%"));
        add(Source, choiceParam("source", "MPC Play Plays", {"Preset", "Song"}));
        add(Follow, choiceParam("follow", "With MPC Play", {"Off", "On"}, 1));
        add(KeysIn, choiceParam("keysin", "Pads", {"Off", "Pads", "White Keys"}, KeysPads));
        add(KeysPlay, choiceParam("keysplay", "Pads Play", {"Preset", "Song", "Chords"}));
        add(PadBase, intParam("padbase", "Pad 1", 0, 112, 36));
        add(Scale, choiceParam("scale", "Scale", names(scaleNames)));
        add(NewLength, choiceParam("newlength", "New Length", {"1 beat", "2 beats", "1 bar", "2 bars"}, 2));
        add(TapAdds, boolParam("tapadds", "Tap Adds", true));
        add(TapPlays, boolParam("autoplay", "Auto Play", false)); // "tapplays" and on before 1.1.0
        const char* turns[] = {"Category", "Preset", "Chord"};
        for (int i = 0; i < 3; ++i) hidden(TurnCategory + i, intParam(turns[i], turns[i], 0, 127, 64));
        const char* lamps[] = {"category row", "preset row", "song slot", "now tile", "now slot"};
        const int size[] = {ROWS9, ROWS9, SLOTS, TILES, SLOTS};
        for (int i = 0; i < 5; ++i) {
            std::vector<std::string> v; for (int j = 0; j <= size[i]; ++j) v.push_back(j < size[i] ? std::to_string(j + 1) : "-");
            hidden(CategoryRow + i, choiceParam(lamps[i], lamps[i], v, size[i]));
        }
        const char* buttons[] = {"play preset", "play song", "star", "learn", "category up", "category down", "preset up", "preset down", "add to song", "preset midi",
            "surprise", "shorter", "longer", "root", "move left", "move right", "copy", "remove", "undo", "clear", "song midi", "save song", "page up", "page down", "key down", "key up", "panic"};
        static_assert(std::size(buttons) == Tile0 - PlayPreset);
        for (int i = PlayPreset; i < Tile0; ++i) hidden(i, boolParam(buttons[i - PlayPreset], buttons[i - PlayPreset], false));
        many(Tile0, TILES, "tile", 1); many(Cell0, CELLS, "cell", 1);
        for (int i = 0; i < CELLS; ++i) { const auto id = "usual " + std::to_string(i + 1); hidden(Usual0 + i, choiceParam(id.c_str(), id.c_str(), {"0", "1", "2", "3"})); }
        many(CategoryText, ROWS9, "category", 255); many(PresetText, ROWS9, "preset", 255); many(ChordsText, ROWS9, "chords", 255);
        many(CategoryPage, TileText - CategoryPage, "text", 255);
        many(TileText, TILES, "tile text", 255); many(TileLength, TILES, "tile length", 255);
        many(SlotText, SLOTS, "slot text", 255); many(SlotLength, SLOTS, "slot length", 255); many(CellText, CELLS, "cell text", 255);
        add(CountIn, choiceParam("countin", "Count-In", {"Auto", "1 bar", "2 bars"}));
        { std::vector<std::string> v; for (int j = 0; j <= TILES; ++j) v.push_back(j < TILES ? std::to_string(j + 1) : "-"); hidden(TileSlot, choiceParam("tile slot", "tile slot", v, 0)); }
        hidden(AddChord, boolParam("add chord", "add chord", false));

        for (int i = 0; i < PARAMS; ++i) { told[i] = getNormalised(i); touched[i] = false; downUntil[i] = 0; lastTap[i] = 0; }
        home = homeFolder();
        category = 1; choosePreset(lib.first(0)); showPreset();
        std::lock_guard<std::mutex> held(model);
        refresh(true);
        for (const auto& [i, plain] : pushes) tell(i, plain);
        pushes.clear();
        ready = true;
    }
    ~Progressor() override {
        quit = true;
        if (worker.joinable()) worker.join();
        ports.stop();
        delete[] fresh.exchange(nullptr); delete[] old.exchange(nullptr); delete[] current;
    }

    // ---- The host's side ----
    void prepare(double rate, int) override {
        player.sampleRate = rate; sound.prepare(rate);
        if (!worker.joinable()) { ports.start(); worker = std::thread([this] { while (!quit) { tick(clockMs()); std::this_thread::sleep_for(std::chrono::milliseconds(10)); } }); }
    }
    void reset() override { player.silence(); sound.clear(); }

    void parameterChanged(int i, float plain) override {
        if (!ready || t_own || loading || i == CountIn || i == TileSlot) return;
        if (i < TurnCategory) { if (i == Key || i == Voicing || i == Octave || i == AddRoot || i == Scale || i == Source || i == PadBase || i == NewLength) stale = true; return; }
        const float value = getNormalised(i);
        if (i <= TurnChord) { // count steps of a 1/127 turn; a jump only says where the knob is now
            const float d = value - told[i].exchange(value);
            if (std::abs(d) < .13f && d != 0) turned[i - TurnCategory] += std::clamp(int(std::lround(d * 127)), -6, 6);
            turnedAt = clockMs();
            return;
        }
        if (i <= SongSlot) { if (int(plain) != int(std::lround(param(i).toPlain(told[i])))) touched[i] = true; told[i] = value; return; }
        if (i <= NowSlot || (i >= Usual0 && i != AddChord)) return; // only shown
        const int64_t now = clockMs();
        const bool lamp = i <= Learn;
        if (!lamp && plain < .5f) return;
        if (now - lastTap[i] < (lamp ? 300 : 160)) return; // the MPC may report one tap twice
        lastTap[i] = now; touched[i] = true;
        if (!lamp) downUntil[i] = now + 90;
    }
    bool formatValue(int i, float plain, std::string& out) override {
        if (i == PadBase) { out = keyText(int(plain)); return true; }
        if (i == Volume && plain <= -59.9f) { out = "Off"; return true; }
        if (i == Volume) { char b[24]; std::snprintf(b, sizeof b, "%.1f dB", double(plain)); out = b; return true; }
        if (i < TurnCategory && !param(i).unit.empty()) { out = std::to_string(int(std::lround(plain))) + " " + param(i).unit; return true; }
        if ((i == Octave || i == BassOctave || i == MelOctave) && plain > .5f) { out = "+" + std::to_string(int(std::lround(plain))); return true; }
        if (i >= TurnCategory && i <= TurnChord) {
            std::lock_guard<std::mutex> held(model);
            if (i == TurnCategory) out = categoryName(category);
            else if (i == TurnPreset) { const auto* q = lib.at(preset); out = q ? q->name : "-"; }
            else out = slot < int(song.size()) ? std::to_string(slot + 1) + "  " + songName(slot) : "-";
            return true;
        }
        if (i >= CategoryText && i < CountIn) { std::lock_guard<std::mutex> held(model); out = text[i]; return true; }
        return false;
    }

    // What parameters cannot hold: the song, and the preset by name, so that a later library may have others around it.
    void saveExtraState(std::vector<uint8_t>& out) override {
        std::lock_guard<std::mutex> held(model);
        std::string s = "PROGRESSOR 1\n";
        const auto* q = lib.at(preset);
        if (q) s += "preset " + lib.genres[size_t(q->genre)] + "|" + q->name + "|" + std::to_string(preset - lib.first(q->genre)) + "\n";
        s += "category " + categoryName(category) + "\n";
        if (q && q->genre == lib.mine) s += "kept " + std::to_string(q->key) + " " + std::to_string(q->minor) + " " + std::to_string(q->raw) + hexed(q->chords) + "\n"; // the file may be gone
        s += "slot " + std::to_string(slot) + "\nsong" + hexed(song) + "\n";
        out.assign(s.begin(), s.end());
    }
    void loadExtraState(const uint8_t* data, size_t size) override {
        std::istringstream in(std::string(reinterpret_cast<const char*>(data), size));
        std::string line;
        if (!std::getline(in, line) || line.rfind("PROGRESSOR", 0) != 0) return;
        std::lock_guard<std::mutex> held(model);
        int found = -1, openCategory = -1; std::string lostName;
        while (std::getline(in, line)) {
            std::istringstream words(line); std::string what; words >> what;
            if (what == "preset") {
                const auto a = line.find('|'), b = line.rfind('|');
                if (a == std::string::npos || b <= a) continue;
                const std::string genre = line.substr(7, a - 7), name = line.substr(a + 1, b - a - 1); const int place = std::atoi(line.c_str() + b + 1);
                for (int g = 0; g < int(lib.genres.size()); ++g) if (lib.genres[size_t(g)] == genre) {
                    const int from = lib.first(g), n = lib.number(g);
                    for (int i = 0; i < n; ++i) if (const auto* q = lib.at(from + i); q && q->name == name && !q->gone && (found < 0 || i == place)) found = from + i;
                    lostName = name;
                }
            } else if (what == "category") { for (int c = 0; c < categories(); ++c) if (line.substr(9) == categoryName(c)) openCategory = c; }
            else if (what == "kept" && found < 0) {
                auto q = std::make_unique<Preset>(); int minor = 0, raw = 0;
                if (words >> q->key >> minor >> raw && q->key >= 0 && q->key < 12) { q->minor = minor; q->raw = raw; q->name = lostName; q->chords = unhexed(words); if (q->n()) found = lib.add(q.release()); }
            } else if (what == "slot") words >> slot;
            else if (what == "song") song = unhexed(words);
        }
        slot = std::clamp(slot, 0, std::max(0, int(song.size()) - 1)); undo = {};
        if (found >= 0) preset = found;
        tilePick = 0;
        for (auto& t : touched) t = false; // taps from before are not meant for this song
        for (auto& t : turned) t = 0;
        category = openCategory >= 0 ? openCategory : categoryOf(preset);
        buildList(); showPreset(); restored = true;
    }

    // ---- The audio thread ----
    void process(mpc::ProcessContext& ctx) override {
        ports.again();
        for (int l = 0; l < LANES; ++l) for (auto& e : echo[l]) if (e.age > 0) e.age -= ctx.numFrames;
        if (!old.load(std::memory_order_acquire)) if (Program* p = fresh.exchange(nullptr, std::memory_order_acq_rel)) {
            Program* was = current; current = p;
            const Program& a = p[playSource];
            if (!was || std::memcmp(&a, &was[playSource], sizeof a)) player.swapped(was && a.id != was[playSource].id);
            old.store(was, std::memory_order_release); // the worker frees it
        }
        Settings& s = player.set;
        const Settings before = s;
        s.rhythm = getInt(RhythmKind); s.gate = getInt(Gate); s.velocity = getInt(Velocity); s.strum = getInt(Strum);
        s.bass = getInt(Bass); s.bassGate = getInt(BassGate); s.bassVelocity = getInt(BassVelocity); s.bassOctave = getInt(BassOctave);
        s.melody = getInt(Mel); s.rate = getInt(Rate); s.melodyGate = getInt(MelGate); s.melodyVelocity = getInt(MelVelocity); s.melodyOctave = getInt(MelOctave);
        s.swing = getInt(Swing); s.human = getInt(Human); s.countIn = getInt(CountIn);
        if (s.rhythm != before.rhythm || s.bass != before.bass || s.melody != before.melody || s.bassOctave != before.bassOctave || s.melodyOctave != before.melodyOctave) player.swapped(false);
        timbre = getInt(SoundKind);

        Transport t;
        t.playing = ctx.transport.playing && ctx.transport.ppqValid; t.bpm = ctx.transport.tempoValid ? ctx.transport.bpm : 120;
        t.ppq = ctx.transport.ppqPos; t.recording = ctx.transport.recording; if (ctx.transport.timeSigDenominator > 0 && ctx.transport.timeSigNumerator > 0) t.bar = ctx.transport.timeSigNumerator * 4. / ctx.transport.timeSigDenominator; t.cycling = ctx.transport.cycling; t.loopFrom = ctx.transport.cycleStartPpq; t.loopTo = ctx.transport.cycleEndPpq;
        watch(t, ctx.numFrames);
        if (t.playing != wasPlaying) { wasPlaying = t.playing; if (t.playing) playSource = getInt(Source); }

        for (uint32_t in = orderIn.load(std::memory_order_acquire); orderOut != in; ++orderOut) {
            const Order& o = orders[orderOut % std::size(orders)];
            switch (o.what) {
                case Order::Start: playSource = o.source; player.stop(); player.start(true); break;
                case Order::Stop: player.stop(); break;
                case Order::Tap: heldKey = -1; player.press(o.step, 110, .9); break;
                case Order::Quiet: player.stop(); player.release(); player.silence(); ports.allOff(); sound.clear(); heldKey = -1; break;
            }
        }
        for (int i = 0; i < ctx.numMidiEvents; ++i) hear(ctx.midi[i]);

        player.block(current ? &current[playSource] : nullptr, t, ctx.numFrames, getInt(Follow) == 1);
        nowRunning = player.running(); nowSource = playSource; nowChord = player.holding() ? heldChord : player.playing; nowHeldSource = player.holding() ? heldSource : -1;
        const float db = get(Volume);
        sound.render(ctx.outputs[0], ctx.outputs[1], ctx.numFrames, db <= -59.9f ? 0 : std::pow(10.f, db / 20));
    }

private:
    // What the MPC said about its transport after its last start, for "Progressor/Last start.txt": the first blocks, then
    // every change. The audio thread fills it while playing, the worker writes it after the stop.
    struct Job { fs::path path; std::string bytes; fs::path second; std::string more; std::string done; bool whole = false; std::shared_ptr<Preset> own; };
    struct Seen { double seconds, ppq, bpm, loopFrom, loopTo; bool recording, cycling, still; };
    void watch(const Transport& t, int frames) {
        if (seenDone.load(std::memory_order_acquire)) return;
        if (!t.playing) { if (seenN) seenDone.store(true, std::memory_order_release); return; }
        const double block = frames * t.bpm / 60 / player.sampleRate, step = t.ppq - seenLast.ppq;
        const Seen s {seenSeconds, t.ppq, t.bpm, t.loopFrom, t.loopTo, t.recording, t.cycling, seenN && std::abs(step) < block * .5};
        if (seenN < int(std::size(seen)) && (seenN < 3 || s.recording != seenLast.recording || s.cycling != seenLast.cycling || s.still != seenLast.still || (!s.still && std::abs(step - block) > .05) || (seenLast.ppq < 0 && t.ppq >= 0))) seen[seenN++] = s;
        seenLast = s; seenSeconds += frames / player.sampleRate;
    }
    void writeSeen(Job& job) { // under `model`
        if (!seenDone.load(std::memory_order_acquire)) return;
        if (seenFiles < 20 && !home.empty() && job.path.empty()) {
            ++seenFiles; std::string s = "What the MPC told Progressor after its last start\r\nseconds, beat, tempo, recording, loop\r\n"; char b[160];
            for (int i = 0; i < seenN; ++i) { const auto& x = seen[i]; std::snprintf(b, sizeof b, "%8.3f  %9.4f  %6.2f  %s  %s %g-%g%s\r\n", x.seconds, x.ppq, x.bpm, x.recording ? "rec" : "-  ", x.cycling ? "loop" : "-   ", x.loopFrom, x.loopTo, x.still ? "  standing still" : ""); s += b; }
            job.path = home / "Last start.txt"; job.bytes = s; job.whole = true;
        }
        seenN = 0; seenSeconds = 0; seenDone.store(false, std::memory_order_release);
    }
    struct Sender { Progressor* p; void operator()(int lane, bool on, int key, int velocity, int offset) const { p->play(lane, on, key, velocity, offset); } };
    void play(int lane, bool on, int key, int velocity, int offset) {
        ports.note(lane, on, key, velocity);
        if (on) sound.start(lane, key, velocity, offset, timbre); else sound.end(lane, key, offset);
        if (on && ports.open.load(std::memory_order_relaxed)) { auto& e = echo[lane][echoAt[lane]++ % 64]; e = {int(player.sampleRate / 4), key, velocity}; }
    }
    // Pads and keys. When the MPC sends Progressor's own notes back into its track (MIDI input "All Ports"), they are not
    // pads: a note that went out just now with the same velocity is dropped, and so is its end.
    void hear(const mpc::MidiEvent& e) {
        if (e.isAllNotesOff()) { if (heldKey >= 0) { heldKey = -1; player.release(); } return; }
        const int key = e.note();
        if (e.isNoteOn()) {
            for (auto& lane : echo) for (auto& x : lane) if (x.age > 0 && x.key == key && x.velocity == e.velocity()) { x.age = 0; ++returned[key]; return; }
            if (learning.exchange(false)) learned = key;
            const int kind = getInt(KeysIn); int i;
            if (kind == KeysOff || !current) return;
            if (kind == KeysPads) i = key - (learned >= 0 ? learned.load() : getInt(PadBase));
            else { constexpr int white[] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6}; if (white[key % 12] < 0) return; i = white[key % 12] + 7 * (key / 12 - 5); } // from the MPC's C3
            heldSource = getInt(KeysPlay); const Program& p = current[heldSource];
            if (!p.n) return;
            heldKey = key; heldChord = mod(i, p.n); player.press(p.step[heldChord], e.velocity());
        } else if (e.isNoteOff()) {
            if (returned[key] > 0) { --returned[key]; return; }
            if (key == heldKey) { heldKey = -1; player.release(); }
        }
    }

    // ---- The worker: everything else. `model` is held while the lists change, never while the host is called. ----
    void tick(int64_t now) {
        Job job;
        {
            std::lock_guard<std::mutex> held(model);
            if (!loadedOwn) { loadedOwn = true; if (!home.empty()) { lib.loadOwn(home / "Presets"); loadStars(); } stale = true; restored = true; }
            bool any = restored.exchange(false);
            if (any) { for (int i = 0; i < PARAMS; ++i) told[i] = getNormalised(i); for (int i = CategoryUp; i <= AddChord; i = i == Usual0 - 1 ? int(AddChord) : i + 1) put(i, 0); if (!wasPlaying) player_stop(); again = true; }
            for (int i = CategoryRow; i <= AddChord; i = i == Usual0 - 1 ? int(AddChord) : i + 1) if (touched[i].exchange(false)) { act(i, job); any = true; }
            for (int i = 0; i < 3; ++i) {
                left[i] += turned[i].exchange(0); const int by = left[i] / 2; left[i] -= by * 2;
                if (by) { turn(i, by); any = true; }
            }
            if (turnedAt && now - turnedAt > 350) for (int i = 0; i < 3; ++i) { turnedAt = 0; left[i] = 0; put(TurnCategory + i, 64, true); }
            if (const int k = learned.load(); k >= 0) { put(PadBase, float(std::clamp(k, 0, 112)), true); learned = -1; say("Pad 1 is " + keyText(k)); any = true; }
            if (messageUntil && now > messageUntil) { messageUntil = 0; message.clear(); any = true; }
            if (messageNew) { messageNew = false; messageUntil = now + 3500; }
            if (now - lookedAt > 700) { lookedAt = now; ports.look(); any = true; }
            const bool changed = stale.exchange(false);
            if (changed || any) refresh(changed);
            lamps(now);
            for (int i = 0; i < ordered; ++i) {
                const uint32_t in = orderIn.load(std::memory_order_relaxed);
                orders[in % std::size(orders)] = waiting[i]; orderIn.store(in + 1, std::memory_order_release); // sixteen in a tick do not happen
            }
            ordered = 0;
        }
        if (job.path.empty()) { std::lock_guard<std::mutex> held(model); writeSeen(job); }
        if (!job.path.empty()) run(job);
        bool words = false;
        for (const auto& [i, plain] : pushes) { tell(i, plain); words |= i >= CategoryText; if (i < TurnCategory) stale = true; }
        pushes.clear();
        // Only after a new text, and not often: the MPC rebuilds the page.
        if (words || again) again = true;
        if (again && now - displayedAt >= 100) { again = false; displayedAt = now; requestDisplayUpdate(); }
    }
    void put(int i, float plain, bool always = false) { // for the end of this tick
        const float value = param(i).toNormalised(plain);
        if (always || std::abs(value - getNormalised(i)) > 1e-5f) pushes.emplace_back(i, plain);
    }
    void tell(int i, float plain) {
        t_own = true;
        const float value = param(i).toNormalised(plain);
        told[i] = value; values_[size_t(i)]->store(value, std::memory_order_relaxed); notifyHostParameterChanged(i);
        t_own = false;
    }
    void say(const std::string& s) { message = s; messageNew = true; }

    // ---- Lists ----
    // Categories: 0 the stars, then the library's, the user's own last.
    int categories() const { return int(lib.genres.size()) + 1; }
    std::string categoryName(int c) const { return c <= 0 ? "Favourites" : lib.genres[size_t(std::min(c - 1, int(lib.genres.size()) - 1))]; }
    int categoryOf(int i) const { const auto* q = lib.at(i); return q ? q->genre + 1 : 1; }
    void buildList() {
        list.clear();
        if (!category) { for (int i : stars) if (const auto* q = lib.at(i); q && !q->gone) list.push_back(i); return; }
        const int from = lib.first(category - 1), n = lib.number(category - 1);
        for (int i = 0; i < n; ++i) if (!lib.at(from + i)->gone) list.push_back(from + i);
    }
    void choosePreset(int i) { if (lib.at(i)) { if (preset != i) tilePick = 0; preset = i; stale = true; } buildList(); }
    int placeInList() const { const auto it = std::find(list.begin(), list.end(), preset); return it == list.end() ? -1 : int(it - list.begin()); }
    void showPreset() { const int i = placeInList(); presetTop = i < 0 ? 0 : i / ROWS9 * ROWS9; categoryTop = category / ROWS9 * ROWS9; }
    void openCategory(int c) { category = std::clamp(c, 0, categories() - 1); buildList(); showPreset(); }

    void turn(int what, int by) {
        if (what == 0) { openCategory(category + by); if (!list.empty()) { choosePreset(list[0]); showPreset(); } }
        else if (what == 1) { if (!list.empty()) { const int at = placeInList(); choosePreset(list[size_t(std::clamp(at < 0 ? 0 : at + by, 0, int(list.size()) - 1))]); showPreset(); } }
        else if (!song.empty()) { slot = std::clamp(slot + by, 0, int(song.size()) - 1); }
    }

    // ---- The song ----
    void keep() { undo = song; undoSlot = slot; canUndo = true; }
    Chord slotChord(int i) const { return i >= 0 && i < int(song.size()) ? unpack(song[size_t(i)]) : Chord {}; }
    bool minorNow() const { return scaleMinor[getInt(Scale)]; }
    std::string songName(int i) const { return chordName(slotChord(i), getInt(Key), minorNow()); }
    std::string cellName(int i) const { const Chord c = cell(i); return c.n ? chordName(c, getInt(Key), minorNow()) : ""; }
    int transpose(const Preset& q) const { return mod(getInt(Key) - q.key + 5, 12) - 5; }
    template <class Each> void presetChords(const Preset& q, Each each) const {
        Voicer voicer {getInt(Voicing), transpose(q), getInt(Octave)};
        for (uint64_t x : q.chords) { Chord c = q.raw ? moved(unpack(x), voicer.semitones, voicer.octave) : voicer.next(unpack(x)); c.bass |= getInt(AddRoot); each(c); }
    }
    std::string presetName(const Preset& q, int i) const { // as written, C/E included, whatever the voicing
        const int d = transpose(q); return chordName(moved(unpack(q.chords[size_t(i)]), d, 0), mod(q.key + d, 12), q.minor);
    }
    static Chord moved(const Chord& c, int semitones, int octave) { return ::moved(c, semitones, octave); }
    Chord cell(int i) const { return paletteChord(i, getInt(Key), getInt(Scale), lengths[getInt(NewLength)]); }
    Chord cellVoiced(int i) const { // alone, so every cell is voiced as a first chord
        const Chord c = cell(i); if (!c.n) return c;
        Voicer voicer {getInt(Voicing), 0, getInt(Octave)}; Chord out = voicer.next(c); out.bass |= getInt(AddRoot); return out;
    }
    void setSlot(const Chord& c) { keep(); song[size_t(slot)] = pack(c); stale = true; }
    void insert(const Chord& c) {
        if (int(song.size()) >= MAX_CHORDS) { say("The song is full: 64 chords"); return; }
        keep(); slot = song.empty() ? 0 : slot + 1; song.insert(song.begin() + slot, pack(c)); stale = true;
    }

    struct Order { enum { Start, Stop, Tap, Quiet } what = Stop; int source = 0; Step step; };
    void order(const Order& o) { // goes out at the end of the tick, after the chords it is about
        if (ordered < int(std::size(waiting))) waiting[ordered++] = o;
    }
    void hearChord(const Chord& c) { if (!valid(c) || nowRunning) return; Order o; o.what = Order::Tap; Program p; p.add(c); p.finish(); o.step = p.step[0]; order(o); }
    void player_stop() { Order o; o.what = Order::Stop; order(o); }
    void playPressed(int source) {
        Order o;
        if (nowRunning && nowSource == source) o.what = Order::Stop;
        else { o.what = Order::Start; o.source = source; put(Source, float(source)); if (source == FromSong && song.empty()) { say("The song is empty: add a preset or chords"); return; } }
        order(o);
    }

    void run(Job& job) {
        const fs::path got = job.path.empty() ? fs::path() : job.whole ? (writeWhole(job.path, job.bytes) ? job.path : fs::path()) : writeNew(job.path.parent_path(), job.path.stem().string(), job.path.extension().string().c_str(), job.bytes);
        if (!got.empty() && !job.second.empty()) writeNew(job.second.parent_path(), job.second.stem().string(), job.second.extension().string().c_str(), job.more);
        std::lock_guard<std::mutex> held(model);
        if (got.empty()) { say("Could not write to the drive"); return; }
        if (job.own) { auto* q = new Preset; q->name = got.stem().string(); q->key = job.own->key; q->minor = job.own->minor; q->raw = true; q->chords = job.own->chords; q->file = got; lib.add(q); buildList(); say("Saved in My presets: " + q->name); }
        else if (!job.done.empty()) say(job.done + got.filename().string());
        restoredText = true;
    }
    void midi(Job& job, const Chords& chords, const std::string& name, int tonic, bool minor) {
        if (chords.empty()) { say("Nothing to save yet"); return; }
        if (home.empty()) { say("No drive to write to"); return; }
        const auto file = fileName(name);
        job.path = home / "MIDI" / (file + ".mid"); job.bytes = midiFile(chords, name); job.done = "Saved: Progressor/MIDI/";
        job.second = home / "Pad Progressions" / (file + ".progression"); job.more = progressionFile(chords, file, tonic, minor);
    }
    std::string starFile() const { std::string s; for (int i : stars) if (const auto* q = lib.at(i)) s += lib.genres[size_t(q->genre)] + "|" + q->name + "\n"; return s; }
    void loadStars() {
        std::ifstream f(home / "Favourites.txt"); std::map<std::string, int> all;
        if (!f) return;
        for (int i = 0; i < lib.size(); ++i) { const auto* q = lib.at(i); all.emplace(lib.genres[size_t(q->genre)] + "|" + q->name, i); }
        for (std::string line; std::getline(f, line);) if (const auto it = all.find(trimmed(line)); it != all.end() && std::find(stars.begin(), stars.end(), it->second) == stars.end()) stars.push_back(it->second);
    }

    void act(int i, Job& job) {
        const auto* q = lib.at(preset); const int row = int(std::lround(param(i).toPlain(told[i]))), n = int(song.size());
        if (i >= Tile0 && i < Tile0 + TILES) { int k = tileTop + i - Tile0, j = 0; if (q && k < q->n()) tilePick = k; if (q && k < q->n()) presetChords(*q, [&](const Chord& c) { if (j++ == k) hearChord(c); }); return; }
        if (i >= Cell0 && i < Usual0) { const Chord c = cellVoiced(i - Cell0); if (!c.n) return; hearChord(c); if (getBool(TapAdds)) insert(c); return; }
        switch (i) {
            case CategoryRow: if (row < ROWS9 && categoryTop + row < categories()) { category = categoryTop + row; buildList(); const int at = placeInList(); presetTop = at < 0 ? 0 : at / ROWS9 * ROWS9; } break;
            case PresetRow:
                if (row >= ROWS9 || presetTop + row >= int(list.size())) break;
                choosePreset(list[size_t(presetTop + row)]);
                if (getBool(TapPlays) && !(nowRunning && nowSource == FromPreset) && !wasPlaying) { Order o; o.what = Order::Start; o.source = FromPreset; put(Source, FromPreset); order(o); }
                break;
            case SongSlot: if (row < SLOTS && songTop() + row < n) { slot = songTop() + row; hearChord(slotChord(slot)); } break;
            case PlayPreset: playPressed(FromPreset); break;
            case PlaySong: playPressed(FromSong); break;
            case Star: {
                const auto it = std::find(stars.begin(), stars.end(), preset);
                if (it == stars.end()) { stars.push_back(preset); say("Added to Favourites"); } else { stars.erase(it); say("Taken out of Favourites"); }
                if (!category) buildList();
                if (!home.empty()) { job.path = home / "Favourites.txt"; job.bytes = starFile(); job.whole = true; }
                break;
            }
            case Learn: learning = !learning; if (learning) say("Hit pad 1 now"); break;
            case CategoryUp: categoryTop = std::max(0, categoryTop - ROWS9); break;
            case CategoryDown: if (categoryTop + ROWS9 < categories()) categoryTop += ROWS9; break;
            case PresetUp: presetTop = std::max(0, presetTop - ROWS9); break;
            case PresetDown: if (presetTop + ROWS9 < int(list.size())) presetTop += ROWS9; break;
            case AddSong:
                if (!q) break;
                if (n + q->n() > MAX_CHORDS) { say("No room: a song has 64 chords"); break; }
                keep(); presetChords(*q, [&](const Chord& c) { song.push_back(pack(c)); });
                slot = int(song.size()) - 1; stale = true; say("Added. The song has " + std::to_string(song.size()) + " chords");
                break;
            case AddChord: { // the one chosen among the tiles
                if (!q || tilePick >= q->n()) break;
                if (n >= MAX_CHORDS) { say("The song is full: 64 chords"); break; }
                keep(); int k = 0; presetChords(*q, [&](const Chord& c) { if (k++ == tilePick) song.push_back(pack(c)); });
                slot = int(song.size()) - 1; stale = true; say("Added " + songName(slot) + ". The song has " + std::to_string(song.size()) + (song.size() == 1 ? " chord" : " chords"));
                break;
            }
            case PresetMidi: if (q) { Chords cs; presetChords(*q, [&](const Chord& c) { cs.push_back(c); }); midi(job, cs, q->name, getInt(Key), q->minor); } break;
            case Surprise:
                if (list.empty()) break;
                shuffle = shuffle * 1103515245u + uint32_t(clockMs()) + 12345u; choosePreset(list[(shuffle >> 8) % list.size()]); showPreset();
                if (!nowRunning && !wasPlaying && getBool(TapPlays)) { Order o; o.what = Order::Start; o.source = FromPreset; put(Source, FromPreset); order(o); }
                break;
            case Shorter: case Longer: if (n) {
                Chord c = slotChord(slot); constexpr int grid[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64}; int k = 0;
                while (k < 11 && grid[k] < c.length) ++k;
                if (i == Longer) { if (grid[k] <= c.length && k < 11) ++k; } else if (k) --k;
                c.length = grid[k]; setSlot(c);
            } break;
            case Root: if (n) { Chord c = slotChord(slot); constexpr int next[] = {1, 2, 3, 4, 0, 0, 0, 0}; c.bass = next[c.bass & 7]; setSlot(c); hearChord(c); } break;
            case MoveLeft: if (slot > 0 && n) { keep(); std::swap(song[size_t(slot)], song[size_t(slot - 1)]); --slot; stale = true; } break;
            case MoveRight: if (slot + 1 < n) { keep(); std::swap(song[size_t(slot)], song[size_t(slot + 1)]); ++slot; stale = true; } break;
            case Copy: if (n) insert(slotChord(slot)); break;
            case Remove: if (n) { keep(); song.erase(song.begin() + slot); slot = std::clamp(slot, 0, std::max(0, n - 2)); stale = true; } break;
            case Undo: if (canUndo) { std::swap(song, undo); std::swap(slot, undoSlot); slot = std::clamp(slot, 0, std::max(0, int(song.size()) - 1)); stale = true; } break;
            case Clear: if (n) { keep(); song.clear(); slot = 0; stale = true; say("Cleared. UNDO brings it back"); } break;
            case SongMidi: { Chords cs; for (int k = 0; k < n; ++k) cs.push_back(slotChord(k)); midi(job, cs, "Song", getInt(Key), minorNow()); break; }
            case SaveSong: {
                if (!n || home.empty()) { say(n ? "No drive to write to" : "The song is empty"); break; }
                auto own = std::make_shared<Preset>(); own->key = getInt(Key); own->minor = minorNow(); own->raw = true; own->chords = song;
                job.path = home / "Presets" / "My Song.prg"; job.bytes = Library::savedText(*own); job.own = own; break;
            }
            case PageUp: slot = std::max(0, slot - SLOTS); break;
            case PageDown: if ((slot / SLOTS + 1) * SLOTS < n) slot = std::min(n - 1, slot + SLOTS); break;
            case KeyDown: case KeyUp: if (n) { keep(); for (auto& x : song) x = pack(moved(unpack(x), i == KeyUp ? 1 : -1, 0)); stale = true; } break;
            case Panic: { Order o; o.what = Order::Quiet; order(o); say("All notes off"); break; }
            default: break;
        }
    }
    int songTop() const { return slot / SLOTS * SLOTS; }

    // Every text and lamp from the lists; `chords`: also what the audio thread plays.
    void refresh(bool chords) {
        const auto* q = lib.at(preset); const int n = int(song.size());
        for (int r = 0; r < ROWS9; ++r) {
            text[CategoryText + r] = categoryTop + r < categories() ? categoryName(categoryTop + r) : "";
            const Preset* p = presetTop + r < int(list.size()) ? lib.at(list[size_t(presetTop + r)]) : nullptr;
            text[PresetText + r] = p ? p->name : ""; std::string line;
            for (int i = 0; p && i < p->n(); ++i) { const auto name = presetName(*p, i); if (line.size() + name.size() > 40) { line += " ..."; break; } line += (i ? "  " : "") + name; }
            text[ChordsText + r] = line;
        }
        auto pages = [](int top, int size, int per) { return std::to_string(top / per + 1) + " / " + std::to_string(std::max(1, (size + per - 1) / per)); };
        text[CategoryPage] = pages(categoryTop, categories(), ROWS9); text[PresetPage] = list.empty() ? (category ? "Empty" : "Star a preset") : pages(presetTop, int(list.size()), ROWS9);
        put(CategoryRow, float(category >= categoryTop && category < categoryTop + ROWS9 ? category - categoryTop : ROWS9));
        const int at = placeInList(); put(PresetRow, float(at >= presetTop && at < presetTop + ROWS9 ? at - presetTop : ROWS9));
        put(SongSlot, float(n ? slot % SLOTS : SLOTS));
        put(Star, std::find(stars.begin(), stars.end(), preset) != stars.end());
        if (q) {
            int all = 0; for (uint64_t x : q->chords) all += unpack(x).length;
            text[Title] = q->name;
            text[Info] = lib.genres[size_t(q->genre)] + "   " + keyName(getInt(Key), q->minor) + (q->minor ? " minor" : " major") + "   " + lengthName(all) + (q->by.empty() ? "" : "   " + q->by);
            for (int i = 0; i < TILES; ++i) { const int k = tileTop + i; text[TileText + i] = k < q->n() ? presetName(*q, k) : ""; text[TileLength + i] = k < q->n() ? lengthName(unpack(q->chords[size_t(k)]).length) : ""; }
        }
        if (!message.empty()) text[Info] = message;
        int total = 0; for (uint64_t x : song) total += unpack(x).length;
        text[SongInfo] = !message.empty() ? message : n ? std::to_string(n) + (n == 1 ? " chord, " : " chords, ") + lengthName(total) : "Empty. Add presets, or tap chords on the CHORDS page";
        text[SongPage] = pages(songTop(), n, SLOTS);
        for (int i = 0; i < SLOTS; ++i) { const int k = songTop() + i; text[SlotText + i] = k < n ? songName(k) : ""; text[SlotLength + i] = k < n ? lengthName(slotChord(k).length) + (slotChord(k).bass ? " +R" : "") : ""; }
        text[SlotInfo] = n ? lengthName(slotChord(slot).length) : "-";
        std::string strip = n ? "" : "Tap a chord to hear it and add it to the song";
        for (int k = std::max(0, n - 12); k < n; ++k) strip += songName(k) + "   ";
        text[Strip] = !message.empty() ? message : strip;
        text[Status] = message;
        text[PadText] = learning ? "Hit pad 1" : keyText(getInt(PadBase));
        for (int i = 0; i < 3; ++i) text[Port0 + i] = !ports.open ? "No MIDI ports on this system" : ports.listeners[i] > 0 ? "The MPC is listening" : "Not switched on yet (step 1)";
        next.count(-1, minorNow());
        for (int i = 0; i < CELLS; ++i) {
            text[CellText + i] = cellName(i);
            const float x = text[CellText + i].empty() ? 0 : next.likely(n ? slotChord(n - 1) : Chord {}, cell(i), getInt(Key));
            put(Usual0 + i, x > .5f ? 3 : x > .2f ? 2 : x > .06f ? 1 : 0);
        }
        for (int i = CategoryText; i < CountIn; ++i) if (text[i] != shown[i]) { shown[i] = text[i]; counter = counter % 255 + 1; put(i, float(counter), true); }
        // The Q-Link rows show a name too.
        const std::string names = categoryName(category) + "|" + (q ? q->name : "") + "|" + std::to_string(slot) + (n ? songName(slot) : "");
        if (names != shownNames) { shownNames = names; again = true; }
        if (!chords) return;
        auto* p = new Program[SOURCES];
        if (q) presetChords(*q, [&](const Chord& c) { p[FromPreset].add(c); });
        for (uint64_t x : song) p[FromSong].add(unpack(x));
        for (int i = 0; i < CELLS; ++i) { const Chord c = cellVoiced(i); if (c.n) p[FromChords].add(c); }
        for (int i = 0; i < SOURCES; ++i) p[i].finish();
        p[FromPreset].id = preset;
        delete[] old.exchange(nullptr); delete[] fresh.exchange(p, std::memory_order_acq_rel);
    }
    // What plays, and buttons that spring back.
    void lamps(int64_t now) {
        for (int i = CategoryUp; i <= AddChord; i = i == Usual0 - 1 ? int(AddChord) : i + 1) if (int64_t t = downUntil[i]; t && now >= t) { downUntil[i] = 0; put(i, 0, true); }
        const bool on = nowRunning; const int source = nowSource, held = nowHeldSource, chord = nowChord;
        put(PlayPreset, on && source == FromPreset); put(PlaySong, on && source == FromSong); put(Learn, learning);
        const int preset_ = held == FromPreset || (held < 0 && on && source == FromPreset) ? chord : -1, song_ = held == FromSong || (held < 0 && on && source == FromSong) ? chord : -1;
        const auto* q = lib.at(preset); const int top = q && preset_ >= 0 ? preset_ / TILES * TILES : 0;
        if (top != tileTop) { tileTop = top; refresh(false); }
        put(TileSlot, float(q && tilePick < q->n() && tilePick >= tileTop && tilePick < tileTop + TILES ? tilePick - tileTop : TILES));
        put(NowTile, float(preset_ >= tileTop && preset_ < tileTop + TILES ? preset_ - tileTop : TILES));
        put(NowSlot, float(song_ >= songTop() && song_ < songTop() + SLOTS ? song_ - songTop() : SLOTS));
        if (restoredText) { restoredText = false; refresh(false); }
    }

    static std::string hexed(const std::vector<uint64_t>& v) { std::string s; char b[20]; for (uint64_t x : v) { std::snprintf(b, sizeof b, " %llx", static_cast<unsigned long long>(x)); s += b; } return s; }
    static std::vector<uint64_t> unhexed(std::istringstream& in) {
        std::vector<uint64_t> v;
        for (std::string w; in >> w && int(v.size()) < MAX_CHORDS;) { const uint64_t x = std::strtoull(w.c_str(), nullptr, 16); if (valid(unpack(x))) v.push_back(x); }
        return v;
    }
    void add(int want, const mpc::Param& p) { if (addParam(p) != want) std::abort(); }
    void hidden(int want, mpc::Param p) { p.automatable = false; for (char& c : p.id) if (c == ' ') c = '_'; p.id = "ui_" + mpc::Param(p).id; add(want, p); }
    void many(int from, int n, const char* name, int top) { for (int i = 0; i < n; ++i) { const auto id = std::string(name) + " " + std::to_string(i + 1); hidden(from + i, top == 1 ? mpc::boolParam(id.c_str(), id.c_str(), false) : mpc::intParam(id.c_str(), id.c_str(), 0, top, 0)); } }

public:
    std::atomic<bool> loading {false};
    void step() { tick(clockMs()); }      // tests: one pass of the worker
    Ports ports;
private:
    Library& lib;
    std::mutex model;
    // the lists: under `model`
    int category = 1, preset = 0, categoryTop = 0, presetTop = 0, tileTop = 0, tilePick = 0, slot = 0, undoSlot = 0;
    std::vector<int> list, stars; std::vector<uint64_t> song, undo; bool canUndo = false, loadedOwn = false;
    std::string text[PARAMS], shown[PARAMS], message, shownNames; bool messageNew = false, restoredText = false; NextChords next;
    // the worker's
    fs::path home; std::vector<std::pair<int, float>> pushes; int counter = 0, left[3] {}; bool again = false; uint32_t shuffle = 1;
    int64_t messageUntil = 0, lookedAt = 0, displayedAt = 0;
    std::thread worker; std::atomic<bool> quit {false}, ready {false};
    // between threads
    std::atomic<float> told[PARAMS]; std::atomic<bool> touched[PARAMS]; std::atomic<int64_t> downUntil[PARAMS], lastTap[PARAMS], turnedAt {0};
    std::atomic<int> turned[3] {}, learned {-1}, nowChord {-1}, nowSource {0}, nowHeldSource {-1};
    std::atomic<bool> stale {true}, restored {false}, learning {false}, nowRunning {false};
    std::atomic<Program*> fresh {nullptr}, old {nullptr};
    Order orders[16], waiting[8]; int ordered = 0; std::atomic<uint32_t> orderIn {0};
    // the audio thread's
    Player<Sender> player; Sound sound; Program* current = nullptr;
    int playSource = 0, heldKey = -1, heldChord = 0, heldSource = 0, timbre = EPiano; std::atomic<bool> wasPlaying {false}; uint32_t orderOut = 0;
    struct Echo { int age = 0, key = 0, velocity = 0; }; Echo echo[LANES][64]; unsigned echoAt[LANES] {}; int returned[128] {};
    Seen seen[40] {}, seenLast {}; int seenN = 0; double seenSeconds = 0; std::atomic<bool> seenDone {false}; int seenFiles = 0;
};

intptr_t (*sdkDispatcher)(AEffect*, VstInt32, VstInt32, VstIntPtr, void*, float) = nullptr;
VstIntPtr dispatch(AEffect* e, VstInt32 what, VstInt32 index, VstIntPtr value, void* ptr, float opt) {
    auto* p = static_cast<Progressor*>(static_cast<mpc::Plugin*>(e->object));
    if (p && what == effGetParamDisplay && ptr && index >= 0 && index < p->numParams()) { mpc::copyString(static_cast<char*>(ptr), 80, p->displayText(index).c_str()); return 0; } // the SDK stops at 31 letters
    if (p && what == effSetChunk) { p->loading = true; const auto r = sdkDispatcher(e, what, index, value, ptr, opt); p->loading = false; return r; } // a project's values are not taps
    return sdkDispatcher(e, what, index, value, ptr, opt);
}

} // namespace

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host) {
    if (host && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    AEffect* e = mpc::detail::createEffect(new Progressor(), host);
    if (e) { sdkDispatcher = e->dispatcher; e->dispatcher = dispatch; }
    return e;
}
