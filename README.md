<p align="center">
  <img src="Resources/icon.png" width="128" alt="Cadenza icon">
</p>

<h1 align="center">Cadenza</h1>

<p align="center">
  A free, open-source music studio for <b>Windows</b>, <b>macOS</b> and <b>Linux</b>.<br>
  Record, compose with MIDI, mix and export your songs, with no subscription and no account.
</p>

<p align="center">
  <a href="https://github.com/Vakajank-cy/cadenza/releases/latest"><b>Download the latest version</b></a>
</p>

---

## What you can do

- **Tracks**: software instrument, drum machine and audio tracks, each with mute, solo, record-arm and volume.
- **Record**: record your microphone, guitar or any audio input, plus MIDI from a keyboard. You can also play
  notes with your computer keyboard (musical typing). There is an optional one-bar count-in and a metronome.
- **Arrange**: drag regions around, trim them from either edge, split them at the playhead, Alt-drag to copy,
  and drag them onto other tracks. Everything snaps to a grid (bar, beat, 1/8, 1/16 or off).
- **Piano roll**: draw, move, resize and delete notes, edit velocities and quantize. On drum tracks, every row is
  named (Kick, Snare, Hats...).
- **Step sequencer**: program drums on a 16-step grid, or switch back to the piano roll at any time.
- **Built-in instruments**:
  - **Sampled instruments**: Piano, Strings, Harp, Upright Bass, Acoustic Guitar and Electric Bass.
  - **Cadenza Synth**, a 4-oscillator synth with 13 presets (Soft Keys, Warm Pad, Deep Bass, Bright Lead, Pluck,
    Organ and more).
  - **Cadenza Drum Kit**, 12 drum sounds that are synthesised by the app itself, so they are free to use.
- **Song markers**: right-click the ruler to mark Intro, Verse, Chorus, Bridge, Drop, Outro (or your own name); click a marker to jump there.
- **Region tools**: fade in, fade out, gain and reverse for audio regions; transpose and humanize for MIDI regions (right-click a region).
- **Scales in the piano roll**: highlight the notes of C major, A minor, blues, pentatonic and more, so every note fits.
- **Tap tempo**: click TAP in time with the music to set the BPM.
- **Note tools** (piano roll **Tools** button, or right-click a MIDI region): legato, reverse, invert, double/half speed,
  velocity (set, louder, softer, crescendo, decrescendo), make chords (triad in the scale, major, minor, seventh, power
  chord, octave), arpeggiate, strum, set note length, quantize starts and ends, swing, snap to the scale, remove
  duplicates, and **Generate a Melody** in the chosen scale.
- **Piano roll editing**: copy, cut, paste and duplicate notes (Ctrl/Cmd + C/X/V/D), nudge with the arrow keys,
  Ctrl/Cmd-drag to select several notes, Ctrl/Cmd-click a key to select every note of that pitch, Alt + wheel for taller rows.
  14 scales, including Phrygian, Lydian, Mixolydian, Locrian, melodic minor, whole tone and chromatic.
- **More drum patterns**: Reggaeton, Funk, Disco, Drum & Bass, Bossa Nova and a **Random Beat** in the step sequencer.
- **Region tools**: copy, cut and paste regions, repeat them (x2 to x16), merge MIDI regions, give a region its own colour,
  set the cycle to a region, normalize audio and change its pitch without changing its speed.
- **Insert or delete a bar** anywhere in the song (everything after it moves).
- **Track tools**: duplicate a track, move it up or down, reset volume and pan, select all its regions, 16 track colours,
  unmute all, clear all solos, hide all automation.
- **Export MIDI** (`.mid`) of the whole song, **Song Info** (length, tracks, regions, notes...).
- **Safety**: automatic backup every 5 minutes, Save a Backup Copy, Revert to Saved, and a master limiter so songs never clip.
- **Options**: metronome volume and accent, two-bar count-in, normalize exported songs, musical-typing octave, full screen.
- **Automation**: draw volume, pan and effect changes over time (press **A** on a track).
- **Loop and sound library**: drag ready-made drum, bass, chord and melody loops onto your song, preview them,
  or browse your own sound files (press **L**).
- **Mixer**: channel strips with level meters, faders, pan and effect slots, plus a master channel.
- **Groups and sends**: group tracks so their faders move together, and send them to shared reverb or delay buses.
- **Effects**: EQ, compressor, reverb, delay, chorus, phaser, filter and pitch shift.
- **Plugins**: load your own **VST3** (and **AU** on macOS) instruments and effects.
- **Import**: drop WAV, AIFF, FLAC, OGG, MP3 or MIDI files straight onto a track.
- **Export**: save the whole song, or just the cycle range, as **WAV**, **MP3**, **FLAC** or **OGG**, or export **stems** (every track as its own WAV) for mixing elsewhere.
- **English and Lithuanian**: change the language in the View menu.
- **Welcome guide and demo song** the first time you open Cadenza.
- **Undo and redo** for everything, plus a cycle (loop) range, tempo and time-signature settings, and
  follow-playhead.

## Install

| System | File |
|---|---|
| Windows 10/11 (64-bit) | `Cadenza-Setup-x.y.z-Windows.exe` (installer) or the portable `.zip` |
| macOS 12 or newer (Apple Silicon and Intel) | `Cadenza-x.y.z-macOS.dmg`: open it and drag Cadenza to Applications |
| Linux (x86_64) | `Cadenza-x.y.z-Linux-x86_64.AppImage`: make it executable and run it |

Cadenza is not code-signed yet, so the first time you run it:

- **Windows**: click **More info**, then **Run anyway**.
- **macOS**: right-click Cadenza.app and choose **Open**.

Your songs are saved as `.cadenza` files in `Documents/Cadenza`.

## Keyboard shortcuts

| Key | Action | Key | Action |
|---|---|---|---|
| Space | Play / pause | Ctrl/Cmd + Z | Undo (add Shift to redo) |
| Return | Go to the beginning | Ctrl/Cmd + T | Split at the playhead |
| R | Record | Ctrl/Cmd + D | Duplicate |
| C | Cycle (loop) on/off | Ctrl/Cmd + S | Save |
| M | Metronome | Ctrl/Cmd + B | Export |
| E | Piano roll | Delete | Delete the selection |
| X | Mixer | Ctrl/Cmd + wheel | Zoom |
| K | Musical typing keyboard | Shift + wheel | Scroll sideways |
| Z | Zoom to fit | Alt + drag | Copy a region |
| G | Change the snap | Ctrl/Cmd + C / X / V | Copy, cut, paste |
| Left / Right | Nudge regions, or move by a bar | Ctrl/Cmd + L | Cycle to the selection |
| Up / Down | Select the track above / below | Ctrl/Cmd + Shift + D | Duplicate track |
| Home / End | Start / end of the song | Ctrl/Cmd + I | Song info |
| , / . | Previous / next marker | + / - | Tempo up / down |
| F11 | Full screen | Ctrl/Cmd + drag (piano roll) | Select notes |

## Build it yourself

You need CMake 3.22+ and a C++20 compiler: Visual Studio 2022, Xcode 15+ or GCC 11+.

```bash
git clone --recurse-submodules https://github.com/Vakajank-cy/cadenza.git
cd cadenza
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

On Linux, install the JUCE dependencies first:

```bash
sudo apt install libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev \
  libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev \
  libxi-dev libgl1-mesa-dev libgtk-3-dev libcurl4-openssl-dev
```

Every push is built for all three systems by GitHub Actions (`.github/workflows/build.yml`). Pushing a `v*` tag
publishes a release.

## How it is made

Cadenza is written in C++ on top of [Tracktion Engine](https://github.com/Tracktion/tracktion_engine), the audio
engine behind the Waveform DAW, and [JUCE](https://juce.com). The code is organised like this:

| File | What it does |
|---|---|
| `Source/Main.cpp` | The app, the main window, the menus and the shortcuts |
| `Source/Session.h` | The open song: new/open/save/export, adding tracks, routing inputs |
| `Source/Arrange.h` | The timeline: ruler, track headers, lanes, regions, playhead |
| `Source/PianoRoll.h` | The MIDI note editor |
| `Source/Mixer.h` | The mixer and level meters |
| `Source/Plugins.h` | Effect menus, plugin windows and the plugin scanner |
| `Source/Instruments.h` | Synth presets and the synthesised drum kit |
| `Source/TransportBar.h` | Play/record buttons, the position display and tempo |
| `Source/ClipTools.h` | Note tools (legato, chords, arpeggio, swing...), scales and markers |
| `Source/EditTools.h` | Song-wide tools: region clipboard, bars, merge, normalize, tracks, MIDI export |

## Changes

### 1.3.0
- 50 new features: note tools (legato, reverse, invert, speed, velocity, chords, arpeggio, strum, note length,
  swing, snap to scale, remove duplicates, melody generator), note copy/paste/nudge/rubber-band selection,
  7 more scales, 5 more drum patterns and a random beat, region copy/cut/paste/repeat/merge/colour/normalize/pitch,
  insert and delete bars, duplicate and move tracks, MIDI export, song info, autosave and backups, master limiter,
  metronome volume, two-bar count-in, full screen, and many new keyboard shortcuts (see above)
- The self test also checks all the new tools

### 1.2.0
- Export stems (every track as its own WAV)
- Audio regions: fade in, fade out, gain and reverse
- MIDI regions: transpose and humanize
- Song markers on the ruler (Intro, Verse, Chorus...)
- Scale highlighting in the piano roll
- Tap tempo
- The self test also checks stems, region tools and markers


## Windows installer

The Windows installer is made with [Nova Setup](https://github.com/Vakajank-cy/nova-setup). It needs no administrator rights, replaces an older Cadenza installation, and adds Cadenza to **Settings → Apps** with an uninstaller. If Windows SmartScreen warns you, choose **More info → Run anyway**. See the [code signing policy](CODE_SIGNING.md).

## License

Cadenza is free software under the **GNU Affero General Public License v3.0**; see [LICENSE](LICENSE).
Tracktion Engine is used under the GPLv3 and JUCE under the AGPLv3.

## Credits

- Sampled instruments come from the [VSCO-2 Community Edition](https://github.com/sgossner/VSCO-2-CE) library (CC0).
- MP3 export uses the [shine](https://github.com/toots/shine) encoder (LGPL).
- Audio engine: [Tracktion Engine](https://github.com/Tracktion/tracktion_engine) (GPLv3) and [JUCE](https://juce.com) (AGPLv3).
