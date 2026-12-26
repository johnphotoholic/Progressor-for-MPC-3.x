# Progressor for the MPC

Chord progressions from every kind of music, played in time into your other tracks. By yourmind music.

![Progressor: famous chord progressions, played into your MPC tracks](docs/screenshots/banner.png)

- **2,965 presets in 46 categories**: styles from Pop, Neo Soul and Jazz to Drill, Afrobeats and Techno, and moods such as Hopeful, Sad or Mystery
- **Three parts at once**: chords, a bass line and a melody or arpeggio, each for its own track
- **Works with any instrument track**, and with Harmonic Link
- **Build your own song** of up to 64 chords
- **A simple sound of its own**, so you can browse without setting anything up

Progressor is for standalone MPCs with MPC OS 3.10.1 or later. It has been used on an MPC XL with MPC OS 3.11. Other models have not been tried yet. For the small MPC Sample there is a [separate version](https://github.com/johnphotoholic/Progressor).

**Contents:** [Install](#install) · [Set up your MPC](#set-up-your-mpc) · [Record the chords](#record-the-chords) · [The pages](#the-pages) · [If something does not work](#if-something-does-not-work)

## Install

1. On the MPC, open **Preferences > Enhancements (Beta)**. Switch on **Enable Enhancements** and **External Plugin Support**.
2. Download `Progressor-1.1.0-mpc-sdk.zip` from the [releases](https://github.com/johnphotoholic/Progressor-for-MPC-3.x/releases) and unpack it. It works on every supported MPC.
3. Copy the folder `yourmind music - VST - Progressor` into a folder named `VST2 Plugins` at the top of your MPC's drive. Make `VST2 Plugins` if it is not there. Copy the whole folder, not only what is inside it.
4. Restart the MPC.

You should now have `<your drive>/VST2 Plugins/yourmind music - VST - Progressor/`, with folders named `VST` and `Plugin Skins` inside.

**To update:** replace the whole folder with the new one and restart the MPC. Your own presets and favourites are kept in another folder.

## Set up your MPC

You can play Progressor's own sound right away. To play **other tracks** with it, the MPC needs a few settings. An MPC does not pass on MIDI from a plugin, so Progressor opens its own MIDI ports. The MPC lists them like connected keyboards:

| Port | Plays | MIDI channel |
| --- | --- | --- |
| **Progressor Chords** | the chords | 2 |
| **Progressor Bass** | the bass line | 3 |
| **Progressor Melody** | the melody or arpeggio | 4 |

### Step 1: Load Progressor

Put Progressor on a plugin track of its own. The three ports exist only while it is loaded, so do this first.

### Step 2: Preferences > MIDI

Find the three Progressor ports and set each one like this:

| Setting | Set it to |
| --- | --- |
| **Track** | **On** |
| **Global** | **Off** |

Global must be off for all three. If it is on, every track records the chords, the bass and the melody together.

### Step 3: The track that should play the chords

Open the track with your instrument, or with Harmonic Link, and set:

| Setting | Set it to |
| --- | --- |
| **MIDI Input Port** | **Progressor Chords** |
| **MIDI channel** | **Any** |
| **MIDI Monitor** | **Merge** |

### Step 4: Bass and melody (optional)

Do the same on two more tracks, one with **Progressor Bass** and one with **Progressor Melody** as its MIDI Input Port.

### Step 5: All your other tracks

A new track listens to **all** MIDI inputs, so it also receives Progressor's notes. On every track that Progressor should not play, set **MIDI Input Port** to your keyboard or controller.

### Step 6: Press PLAY

Press **PLAY** in Progressor, or start the MPC. You should hear the other track. To hear only that track, set **SOUND** to **Off** in Progressor.

A second Progressor in the same project gets its own ports, named *Progressor 2 Chords* and so on.

## Record the chords

1. Arm the track that receives the chords.
2. Start recording on the MPC. Progressor plays along and the track records the notes.
3. When you are done, open **SETUP** in Progressor and set **With MPC Play** to **Off**. Otherwise the chords play twice: once from the track and once from Progressor.

**Count-in:** Progressor is meant to stay silent during the count-in and start with the recording. This is **COUNT-IN: Auto** on the SETUP page. If it starts too early, set COUNT-IN to **1 bar** or **2 bars**, the same as your MPC's count-in. If it then also waits when you only press Play, set it back to Auto after recording.

## The pages

![The PRESETS page](docs/screenshots/progressor.png)

- **PRESETS**: categories on the left, their progressions beside them with the chords written out. Tap one to choose it, then press PLAY. If a preset is playing, it changes to the one you choose. Tap a chord to choose and hear it (while something plays, it is only chosen). ADD CHORD puts that one chord at the end of your song, ADD PRESET all of them. The star keeps a preset in Favourites. SURPRISE picks one from the open category.
- **SONG**: up to 64 chords. Tap one to select and hear it, then change its length, move it, copy it, remove it or add a deep root. KEY UP and KEY DOWN move the whole song. SAVE PRESET keeps the song in the category My presets.
- **CHORDS**: every chord that fits the key. Brighter ones are those that songs in the presets most often go to next.
- **GROOVE**: 18 rhythms, strum and velocity for the chords, 32 bass lines, 27 melodies, swing and human feel.
- **SETUP**: playing with the pads, following the MPC's Play, the count-in, the three outputs and a short version of the routing steps above.

| SONG | GROOVE |
| --- | --- |
| ![The SONG page](docs/screenshots/song.png) | ![The GROOVE page](docs/screenshots/groove.png) |

**Q-Links on PRESETS:** category, preset, key, voicing, octave, added root, sound, volume.

**Pads:** pad 1 plays the first chord, pad 2 the second, and so on, for as long as you hold them. If pad 1 does not play the first chord, use LEARN PAD 1 on the SETUP page.

**With the MPC's Play:** Progressor starts at the song position, so it is in the right chord wherever you start or loop. *MPC Play Plays* on the SETUP page chooses the preset or the song.

## Your files

Progressor makes a folder named `Progressor` on your drive:

| Where | What |
| --- | --- |
| `Progressor/MIDI/` | what MIDI FILE writes |
| `Progressor/Pad Progressions/` | the same chords as a chord list for the MPC's Pad Perform |
| `Progressor/Presets/` | songs you saved as presets |
| `Progressor/Favourites.txt` | your starred presets |
| `Progressor/Last start.txt` | what the MPC told Progressor at the last start, useful when you report a count-in problem |

## If something does not work

| Problem | Check |
| --- | --- |
| Progressor is not in the browser | The folder's place and both switches from [Install](#install), then restart the MPC |
| The Progressor ports are not in the lists | Progressor must be loaded on a track |
| The other track is silent | **Track** is on for the port in Preferences > MIDI, the track's MIDI Input Port is the Progressor port, and Monitor is on Merge. The SETUP page shows whether the MPC is listening to a port |
| One track records chords, bass and melody together | **Global** is off for all three ports, and the track's MIDI Input Port is one port, not *All Ports* |
| Tracks play along that should not | Set their MIDI Input Port to your keyboard |
| Everything plays twice | Set With MPC Play to Off after recording |
| A note hangs | ALL NOTES OFF on the SETUP page |
| The MPC does not start properly | Take the folder off the drive and restart |

If it still does not work, open an [issue](https://github.com/johnphotoholic/Progressor-for-MPC-3.x/issues) with your MPC model and MPC OS version.

## Building

This repository is a plugin project for Akai's [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) 1.2. Clone it into the SDK as `plugins/Progressor` and run `python3 tools/build.py plugins/Progressor` in the SDK's folder.

`tools/make_skin.py` draws the pages. `tests/` holds a test with a simulated MPC: compile `fake_alsa.c` as `libasound.so.2` and `test.cpp`, and run the test with that library's folder in `LD_LIBRARY_PATH`. The release zips are packed with `tools/sdk_release.py` from [Open MPC](https://github.com/open-mpc/mpc-vst-plugins).

Progressor loads the MPC's own ALSA library to open its MIDI ports. It uses no network and starts no other programs.

## Sources and licence

Progressor is released under the [MIT licence](LICENSE).

The progressions are based in part on the McGill Billboard annotations (Burgoyne, Wild and Fujinaga, ISMIR 2011, CC0) and on [free-midi-chords](https://github.com/ldrolez/free-midi-chords) (MIT, see `licences/`). The rest was written for Progressor. Song titles only say which well-known progression a preset is like. No recordings, melodies or MIDI files of songs are included.
