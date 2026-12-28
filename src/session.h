// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The session as pt2reaper uses it, read from ptformat: mixer state, view,
// fades and the tempo map, keyed the way the conversion looks them up.

#include "config.h"
#include "util.h"

#include "ptformat/ptformat.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Pro Tools MIDI and tempo positions: 960000 ticks per quarter note.
inline constexpr double kPtTicksPerQuarter = 960000.0;

inline constexpr uint16_t kNoPath = PTFFormat::NO_PATH;

// An automation breakpoint, in the unit of its parameter.
struct AutoPoint
{
    double seconds = 0.0;
    double value = 0.0;
};

struct TrackMix
{
    bool valid = false;
    bool mute = false;
    bool solo = false;
    bool soloSafe = false;
    bool active = true;
    double volumeDb = 0.0;
    std::vector<double> pans; // per channel, -1..1
    uint16_t color = PTFFormat::COLOR_NONE; // Pro Tools palette colour (colors.h)
    // Automation, empty when the parameter has none: volume in dB, mute 0 or 1,
    // pans per channel from -1 (left) to 1 (right).
    std::vector<AutoPoint> volumeAuto;
    std::vector<AutoPoint> muteAuto;
    std::vector<std::vector<AutoPoint>> panAuto;
    // Routing (Pro Tools 7 and later): I/O path ids, shared by inputs,
    // outputs and buses. kNoPath when unknown.
    uint16_t input = kNoPath;
    uint16_t output = kNoPath;
    struct Send
    {
        uint16_t path = kNoPath;
        double volumeDb = 0.0;
        double pan = 0.0; // -1..1
        bool mute = false;
        bool preFader = false;
        std::vector<AutoPoint> volumeAuto; // dB
        std::vector<AutoPoint> muteAuto;
        std::vector<AutoPoint> panAuto;    // -1..1
    };
    std::vector<Send> sends;
};

struct TrackView
{
    bool shown = true;
    int height = 0; // in pixels
};

// A fade curve as Pro Tools stores it. slope: 1 Equal Power, 2 Equal Gain
// (0 not read). shape.type: 0 Standard, 1 S-Curve, 2 Preset Curve, whose
// preset is the number in Pro Tools' menu minus 4: -3 is the most convex
// (holds the level longest), 0 linear, +3 the most concave.
struct FadeCurve
{
    uint8_t slope = 0;
    PTFFormat::fade_shape_t shape;
};

// A fade or crossfade on one channel, in samples. Pro Tools places it at a
// cut (a region boundary); it covers [cut - pre, cut - pre + length].
struct Fade
{
    int64_t cut = 0;
    int64_t pre = 0;
    int64_t length = 0;
    uint8_t kind = 0; // 1 crossfade, 2 fade-out, 3 fade-in
    FadeCurve in, out;
};

// Tempo and meter, in PT ticks.
struct TempoMap
{
    double quarterBpm = 0.0; // the first tempo; 0 = unknown
    // Tempo changes after the first (constant tempo from each tick on),
    // sorted by tick.
    struct Change { int64_t tick; double quarterBpm; };
    std::vector<Change> changes;
    struct Meter { int64_t tick; uint32_t bar, num, den; };
    std::vector<Meter> meters; // empty = 4/4
    uint32_t unread = 0; // tempo entries not understood (from the first one on)

    double bpmAt(int64_t tick) const;
    // Seconds from the session start to a position in PT ticks.
    double seconds(double tick) const;
};

// A memory location with a position: a marker, or a selection (start to end).
struct Marker
{
    uint16_t number = 0;
    bool selection = false;
    double start = 0.0; // seconds
    double end = 0.0;
    std::string name;
};

struct SessionLayout
{
    TempoMap tempo;
    std::map<uint16_t, std::vector<Fade>> fades;                   // by session channel (0x1014 numbering)
    struct Entry { uint16_t type; std::string name; };
    std::vector<Entry> order;                                      // session track order (empty if unknown)
    std::map<std::string, std::vector<uint16_t>> audioChannels;    // audio track name -> channel indices
    std::vector<std::string> audioOrder;                           // audio tracks in 0x1015 order
    std::map<std::string, TrackMix> mix;                           // by track name
    std::map<std::string, TrackView> view;                         // by track name
    std::vector<Marker> markers;                                   // sorted by position
    size_t markersWithoutPosition = 0;                             // memory locations with no time
    std::vector<std::pair<std::string, std::string>> markerComments; // "number name" -> comment (one line)
    struct Plugin { int slot; std::string name; bool active; bool multiMono; }; // slot 0 = insert A
    std::vector<std::pair<std::string, std::vector<Plugin>>> plugins; // inserts by track, in session order
    std::vector<std::pair<std::string, std::string>> comments;     // track name -> comment (one line), in session order
};

SessionLayout readLayout(const PTFFormat& ptf);

// Loads a session with every position at its own sample rate. 0 on success,
// otherwise ptformat's error code, which loadError describes.
int loadSession(PTFFormat& ptf, const std::filesystem::path& session);
const char* loadError(int rc);
