# pt2reaper

<a href="https://github.com/justedni/pt2reaper/actions/workflows/build-windows.yml?query=event%3Apush"><img src="https://github.com/justedni/pt2reaper/actions/workflows/build-windows.yml/badge.svg" /></a>
<a href="https://github.com/justedni/pt2reaper/actions/workflows/build-macos.yml?query=event%3Apush"><img src="https://github.com/justedni/pt2reaper/actions/workflows/build-macos.yml/badge.svg" /></a>
<a href="https://github.com/justedni/pt2reaper/actions/workflows/build-linux.yml?query=event%3Apush"><img src="https://github.com/justedni/pt2reaper/actions/workflows/build-linux.yml/badge.svg" /></a>

Writes a REAPER project (`.RPP`) next to an existing Pro Tools session (`.ptx`, `.ptf` or `.pts`).

The session and its media are left untouched: the RPP refers to the audio files where they
already are, using paths relative to the session folder. Nothing is copied or rendered.

Session parsing uses [ptformat](https://github.com/zamaudio/ptformat), the library behind
Ardour's Pro Tools import.

## Build

You need CMake 3.16 or later, a C++17 compiler and git.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

CMake fetches ptformat from the fork [justedni/ptformat](https://github.com/justedni/ptformat)
(branch `pt2reaper-features`) at a pinned commit. The fork adds what pt2reaper needs and upstream
ptformat does not read yet: the track list, the mixer and its automation, solo, sends and routing,
fades, the tempo map, clip state and gain, markers, colours and MIDI controller data, plus fixes such as
MIDI track names in sessions with aux or instrument tracks. pt2reaper will switch to upstream ptformat once these
changes are merged there.

The window version, `pt2reaper_gui`, is built too when CMake finds Qt 6 (Core, Gui and Widgets).
Point CMake at Qt with `-DCMAKE_PREFIX_PATH`, for example:

```
cmake -S . -B build -DCMAKE_PREFIX_PATH=C:/Qt/6.11.2/msvc2022_64
```

On Windows, the build copies the few Qt files the window needs next to `pt2reaper_gui.exe`.
Without Qt, only the console program is built.

## Use

### Window

Choose a session or a folder of sessions (with or without its subfolders), tick the options you
want, and click Convert. Each session's result is shown in the list, and the details in the log
below it. A session whose REAPER project already exists is not converted, and is reported. If the
sessions use Sound Designer II files, you're asked whether to convert them to WAV first, and
whether to also convert the SD2 files next to them that no clip uses.

The macOS app needs macOS 13 or later. It is not signed, so macOS asks for confirmation the first
time: allow it in System Settings > Privacy & Security. On Linux, the window uses your
distribution's Qt 6 (`libqt6widgets6` on Debian and Ubuntu).

### Console

```
pt2reaper "MySong/MySong.ptx"        # -> MySong/MySong.RPP
pt2reaper /Volumes/Sessions          # converts every session found, recursively
pt2reaper --convert-sd2 OldSongs     # also converts the SD2 files the sessions use to WAV
pt2reaper --convert-all-sd2 OldSongs # same, plus the unused SD2 files in the same folders
pt2reaper --version                  # prints the version
```

- An existing `.RPP` is never overwritten.
- Folders named `Session File Backups` are skipped.
- Tracks that Pro Tools stores but no longer lists are skipped and reported.
- Each session's summary lists what was converted, and any audio files that couldn't be found.

The console program uses the default options. They, and the other settings, are in
`src/reaper/config.h` (REAPER output) and `src/config.h` (media lookup, default tempo).

## What gets converted

- **Audio clips:** timeline position, offset into the file and length, sample-exact at the
  session's sample rate.
- **Track order** as in Pro Tools, audio and MIDI tracks interleaved. Tracks without clips are
  kept.
- **Multichannel tracks** (stereo, 5.1...): Pro Tools stores these as one mono file per channel.
  Each one becomes a REAPER folder track, which carries the fader and mute, with one mono child
  track per channel, panned like the Pro Tools channel pans. When a channel plays an interleaved
  stereo file, the child track plays only its own channel of it.
- **Mixer state** of audio and MIDI tracks: fader level, pan, mute, solo, solo safe (REAPER's solo
  defeat) and active state. Inactive tracks are muted and drawn in grey in REAPER
  (`kMuteInactiveTracks`, `kGreyInactiveTracks`).
- **Automation** of audio and aux tracks' volume, pan and mute becomes REAPER track envelopes with
  the same points. A stereo track's pan automation goes to its channel tracks.
- **Aux tracks** become empty REAPER tracks with their mixer state. A stereo aux's two pans become
  one pan, between them.
- **Master fader:** the first one's level and volume automation go to REAPER's master track, which
  is shown in the track list when it has automation.
- **Sends and routing** (Pro Tools 7 and later): a send becomes a send to the aux tracks whose input
  is the send's bus, pre- or post-fader, with its volume, pan and mute automation. A track whose
  output is such a bus sends to those aux tracks instead of the master. Sends to a hardware output
  are skipped.
- **Track view:** tracks hidden in Pro Tools are hidden in REAPER, and track heights are copied
  (`kHideHiddenTracks`, `kCopyTrackHeights`).
- **Fades and crossfades**, with their exact lengths and placement. A crossfade becomes two
  overlapping items with a fade-out and a fade-in, as REAPER does it. Fade shapes become
  REAPER's nearest shape.
- **Overlapping clips:** Pro Tools plays only the clip on top, so the hidden parts of the clips
  underneath are trimmed.
- **Muted clips** become muted items.
- **Clip gain** (Pro Tools 10 and later), fixed or drawn as a line, becomes the item's take volume
  envelope.
- **Colours** of tracks and clips (Pro Tools 7 and later), as Pro Tools draws them with the colour
  palette's sliders in their default position, and clips filled with the lighter shade Pro Tools
  uses. Tracks without a colour of their own get Pro Tools' default colour for audio or MIDI tracks;
  clips without one get Pro Tools' default for their track's position in the session.
- **Tempo and meter changes** become REAPER's tempo and time signature markers. Pro Tools stores
  a tempo ramp as steps, and it is converted as such.
- **Markers** keep their name and Pro Tools number. Bar|Beat markers are placed through the tempo
  map, so they stay on their bar. Selection memory locations become regions. Memory locations
  without a time, and marker comments, are left out and counted in the summary.
- **MIDI tracks, notes, controllers** (CCs such as volume or sustain), **pitch bend, mono aftertouch
  and program changes**, embedded in the RPP and timed with the session's tempo (120 BPM if it can't
  be read). A MIDI track's volume automation is MIDI volume (CC 7) in Pro Tools, so it stays in the
  MIDI data. Instrument tracks are converted when they hold MIDI.
- **Plugins:** each track's inserts, by slot, are listed in the REAPER project's notes, with
  inactive and multi-mono ones marked. Their settings are not converted.
- **Media lookup:** `Audio Files/`, `Fade Files/`, `Rendered Files/` and the session folder
  first, then a case-insensitive search of the whole session folder. Names stored without an
  extension (Pro Tools 5 era), or ending in `.L` or `.R`, are tried with `.wav`, `.aif`, `.aiff`,
  `.bwf` and `.mxf`. A file whose name a copy to Windows changed (`*` becomes `#%`) is found when
  it's the only one that differs only by punctuation. REAPER asks you to locate any missing file
  when you open the project.
- **Sound Designer II files**, are converted to WAV in an `Audio Files (WAV)` folder next to the session,
  if you choose to, losslessly: the files the session's clips use, and if you also choose to,
  the other SD2 files in their folders. Their format comes from the file's resource fork,
  which a copy to Windows keeps in a `._` file next to it, or else from the length the
  session stores for the file. An unused file without a fork takes the format of the
  session's other SD2 files, when they all have the same.
- **Sessions without an extension**, as a copy from a Mac can leave them, are found by their
  header. The RPP takes the session's whole file name.

ptformat reads sessions it identifies as Pro Tools 5 to 12, which includes current `.ptx` files.
Sessions saved on PowerPC Macs (big-endian) are read too.

## Not converted

Plugins themselves (only listed) and their automation, aux tracks and routing in sessions without a track list (Pro Tools 6
and earlier), VCAs, MIDI poly aftertouch, and alternate playlists.

## Source layout

- `src/`: reads a Pro Tools session (through ptformat) into what any target DAW needs: the mixer,
  track view, fades, tempo map, the parts of each clip that actually play, and the media files.
- `src/reaper/`: writes the REAPER project from it.
- `src/pt2reaper.cpp`: the console program. `gui/`: the window version (Qt).

The split leaves room for converting to other DAWs later.

## License

pt2reaper is free software, licensed under the GNU General Public License, version 3 or (at your
option) any later version. See [LICENSE](LICENSE).

ptformat is licensed under the LGPL-2.1 (version 2.1 or later), which allows it to be combined
with GPL-3.0 code.

The window version uses Qt, under the LGPL-3.0 ([licenses/LGPL-3.0.txt](licenses/LGPL-3.0.txt)).
The Windows and macOS downloads include the Qt libraries unmodified, with a notice saying where
Qt's source code is.

Pro Tools is a trademark of Avid Technology. REAPER is a trademark of Cockos. pt2reaper is not
affiliated with or endorsed by either company. It reads the session format as reverse-engineered
by ptformat and this project.

## AI disclaimer

The code of pt2reaper (and also the ptformat changes it relies on), was written with the help of Claude Opus 5.5 (Anthropic).
The Pro Tools format was decoded from test sessions I made in Pro Tools (versions 8 and 10, Mac and Windows),
and each finding was checked against Pro Tools itself. I review every change before it is pushed.
