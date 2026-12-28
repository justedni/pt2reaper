# pt2reaper

<a href="https://github.com/justedni/pt2reaper/actions/workflows/build-windows.yml?query=event%3Apush"><img src="https://github.com/justedni/pt2reaper/actions/workflows/build-windows.yml/badge.svg" /></a>
<a href="https://github.com/justedni/pt2reaper/actions/workflows/build-macos.yml?query=event%3Apush"><img src="https://github.com/justedni/pt2reaper/actions/workflows/build-macos.yml/badge.svg" /></a>
<a href="https://github.com/justedni/pt2reaper/actions/workflows/build-linux.yml?query=event%3Apush"><img src="https://github.com/justedni/pt2reaper/actions/workflows/build-linux.yml/badge.svg" /></a>

Convert a Pro Tools session (`.ptx`, `.ptf` or `.pts`) to a REAPER project (`.RPP`). The project gets created next to the original session, without touching any of your original files and media. Nothing is copied or rendered (except the optional SD2 to WAV conversion).

![Pro Tools session converted to REAPER](docs/screen.png)

Session parsing uses [ptformat](https://github.com/zamaudio/ptformat), the library behind Ardour's Pro Tools import.

## What gets converted

- **Audio clips:** timeline position, offset into the file and length, sample-exact at the session's sample rate.
- **Tracks:** same order as in Pro Tools (audio and MIDI tracks interleaved). Multichannel tracks (stereo, 5.1) become folder tracks, which carry the fader and mute, with one mono child track per channel (panned).
- **Mixer state** of audio and MIDI tracks: fader level, pan, mute, solo, solo safe (REAPER's solo defeat) and active state. Inactive tracks are muted and drawn in grey in REAPER.
- **Automation:** volume, pan and mute for audio and aux tracks; they become REAPER track envelopes with the same points.
- **Aux tracks** become empty REAPER tracks with their mixer state.
- **Master fader:** level and volume automation go to REAPER's master track.
- **Sends and routing** (Pro Tools 7 and later): sends are routed to aux tracks (with volume, pan and mute automation). Sends to a hardware output are skipped.
- **Track view:** tracks hidden in Pro Tools are hidden in REAPER, and track heights are copied.
- **Fades and crossfades**, with their exact lengths and placement. A crossfade becomes two overlapping items with a fade-out and a fade-in, as REAPER does it. Fade shapes become REAPER's nearest shape.
- **Overlapping clips:** Pro Tools plays only the clip on top, so the hidden parts of the clips underneath are trimmed.
- **Muted clips** become muted items.
- **Clip gain** (Pro Tools 10 and later), fixed or drawn as a line, becomes the item's take volume envelope.
- **Colours** of tracks and clips are saved (Pro Tools 7 and later).
- **Tempo and meter changes** become REAPER's tempo and time signature markers.
- **Markers** keep their name and Pro Tools number. Bar|Beat markers are placed through the tempo map, so they stay on their bar. Selection memory locations become regions. Memory locations without a time are left out and counted in the summary. Comments are listed in the REAPER project's notes.
- **MIDI tracks, notes, controllers** (CCs such as volume or sustain), **pitch bend, mono aftertouch and program changes**, embedded in the RPP and timed with the session's tempo. A MIDI track's volume automation is MIDI volume (CC 7) in Pro Tools, so it stays in the MIDI data. Instrument tracks are converted when they hold MIDI.
- **Media lookup:** `Audio Files/`, `Fade Files/`, `Rendered Files/` and the session folder first, then a case-insensitive search of the whole session folder. Names stored without an extension (Pro Tools 5 era), or ending in `.L` or `.R`, are tried with `.wav`, `.aif`, `.aiff`, `.bwf` and `.mxf`. REAPER asks you to locate any missing file when you open the project.
- **Sound Designer II files** are converted to WAV in an `Audio Files (WAV)` folder next to the session, if you choose to, losslessly (your original SD2 files are untouched). By default, only the files that are used in the session are converted, but you can also convert the unused ones.
- **Sessions without an extension** are found by their header.
- **Track comments** are listed in the REAPER project's notes. If you have the [SWS extension](https://www.sws-extension.org), an option (off by default) also saves them as its track notes. Without SWS, REAPER shows a warning when it opens a project that has them.
- **Plugins:** each track's inserts, by slot, are listed in the REAPER project's notes, with inactive and multi-mono ones marked. Their settings are not converted.

ptformat reads sessions it identifies as Pro Tools 5 to 12, which includes current `.ptx` files. Sessions saved on PowerPC Macs (big-endian) are read too.

## Not converted

- Plugins: they are not currently converted, only listed in the conversion summary (and inside the project notes in REAPER).
- VCAs, MIDI poly aftertouch, and alternate playlists.
- Aux tracks and routing in sessions without a track list (Pro Tools 6 and earlier).

## Build

You need CMake 3.16 or later, a C++17 compiler and git.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

CMake fetches ptformat from the fork [justedni/ptformat](https://github.com/justedni/ptformat) (branch `pt2reaper-features`) at a pinned commit.

The window version, `pt2reaper_gui`, is built too when CMake finds Qt 6 (Core, Gui and Widgets). Point CMake at Qt with `-DCMAKE_PREFIX_PATH`, for example:

```
cmake -S . -B build -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/msvc2022_64
```

On Windows, the build copies the few Qt files the window needs next to `pt2reaper_gui.exe`. Without Qt, only the console program is built.

## Use

### GUI

Choose a session or a folder of sessions (with or without its subfolders), tick the options you want, and click Convert. Each session's result is shown in the list, and the details in the log below it. A session whose REAPER project already exists is not converted, and is reported. If the sessions use SD2 (Sound Designer II) files, you're asked whether to convert them to WAV first, and whether to also convert the SD2 files next to them that no clip uses.

The macOS app needs macOS 13 or later. It is not signed, so macOS asks for confirmation the first time: allow it in System Settings > Privacy & Security. On Linux, the window uses your distribution's Qt 6 (`libqt6widgets6` on Debian and Ubuntu).

### Console

```
pt2reaper "MySong/MySong.ptx"        # -> MySong/MySong.RPP
pt2reaper /Volumes/Sessions          # converts every session found, recursively
pt2reaper --convert-sd2 OldSongs     # also converts the SD2 files the sessions use to WAV
pt2reaper --convert-all-sd2 OldSongs # same, plus the unused SD2 files in the same folders
pt2reaper --sws-notes MySong.ptx     # also saves track comments as SWS track notes
```

- An existing `.RPP` is never overwritten.
- Folders named `Session File Backups` are skipped.
- Tracks that Pro Tools stores but no longer lists are skipped and reported.
- Each session's summary lists what was converted, and any audio files that couldn't be found.

The console program uses the default options. They, and the other settings, are in `src/reaper/config.h` (REAPER output) and `src/config.h` (media lookup, default tempo).

## Source layout

- `src/`: reads a Pro Tools session (through ptformat) into what any target DAW needs: the mixer, track view, fades, tempo map, the parts of each clip that actually play, and the media files.
- `src/reaper/`: writes the REAPER project from it.
- `src/pt2reaper.cpp`: the console program. `gui/`: the window version (Qt).

The split leaves room for converting to other DAWs later.

## License

pt2reaper is free software, licensed under the GNU General Public License, version 3 or (at your option) any later version. See [LICENSE](LICENSE).

ptformat is licensed under the LGPL-2.1 (version 2.1 or later), which allows it to be combined with GPL-3.0 code.

The window version uses Qt, under the LGPL-3.0 ([licenses/LGPL-3.0.txt](licenses/LGPL-3.0.txt)).
The Windows and macOS downloads include the Qt libraries unmodified, with a notice saying where Qt's source code is.

Pro Tools is a trademark of Avid Technology. REAPER is a trademark of Cockos. pt2reaper is not affiliated with or endorsed by either company. It reads the session format as reverse-engineered by ptformat and this project.

## AI disclaimer

The code of pt2reaper (and also the ptformat changes it relies on) was written with the help of Claude Opus 5.5 (Anthropic).
The Pro Tools format was decoded from test sessions I made in Pro Tools (versions 8 and 10, Mac and Windows), and each finding was checked against Pro Tools itself. I review every change before it is pushed.
