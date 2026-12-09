<p align="center">
  <img src="Resources/icon.png" width="128" alt="Cadenza icon">
</p>

<h1 align="center">Cadenza</h1>

<p align="center">
  A free, open-source music studio for <b>Windows</b>, <b>macOS</b> and <b>Linux</b>.<br>
  Record, compose with MIDI, mix and export your songs, with no subscription and no account.
</p>

<p align="center">
  <a href="https://github.com/SantaNarko/cadenza/releases/latest"><b>Download the latest version</b></a>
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
- **Built-in instruments**:
  - **Cadenza Synth**, a 4-oscillator synth with presets: Soft Keys, Warm Pad, Deep Bass, Bright Lead, Pluck,
    Strings and Organ.
  - **Cadenza Drum Kit**, 12 drum sounds that are synthesised by the app itself, so they are free to use.
- **Mixer**: channel strips with level meters, faders, pan and effect slots, plus a master channel.
- **Effects**: EQ, compressor, reverb, delay, chorus, phaser, filter and pitch shift.
- **Plugins**: load your own **VST3** (and **AU** on macOS) instruments and effects.
- **Import**: drop WAV, AIFF, FLAC, OGG, MP3 or MIDI files straight onto a track.
- **Export**: save the whole song, or just the cycle range, as **WAV**, **FLAC** or **OGG**.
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

## Build it yourself

You need CMake 3.22+ and a C++20 compiler: Visual Studio 2022, Xcode 15+ or GCC 11+.

```bash
git clone --recurse-submodules https://github.com/SantaNarko/cadenza.git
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

## License

Cadenza is free software under the **GNU Affero General Public License v3.0**; see [LICENSE](LICENSE).
Tracktion Engine is used under the GPLv3 and JUCE under the AGPLv3.
