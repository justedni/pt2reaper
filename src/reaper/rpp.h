// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "session.h"

#include <string>
#include <vector>

namespace reaper {

// An envelope point in REAPER's units. shape: 0 linear, 1 square.
struct EnvPoint
{
    double seconds = 0.0;
    double value = 0.0;
    int shape = 0;
};

// A REAPER track, ready to write.
struct OutTrack
{
    std::string name;
    std::string comment; // written as an SWS track note
    double pan = 0.0;
    double volume = 1.0; // linear
    bool mute = false;
    bool solo = false;
    bool soloDefeat = false; // REAPER's name for Pro Tools' solo safe
    bool inactive = false;
    bool grey = false; // drawn in grey (inactive)
    uint32_t color = 0; // 0xRRGGBB, 0 = REAPER's default (grey takes priority)
    bool hidden = false;
    int height = 0;
    int folderDepth = 0; // REAPER ISBUS: 1 = folder start, -1 = closes folder
    bool mainSend = true; // to the master (or the parent folder)
    struct Receive
    {
        size_t source = 0; // the sending track's index
        double volume = 1.0; // linear
        double pan = 0.0;
        bool mute = false;
        bool preFader = false;
        std::vector<EnvPoint> volumeEnv; // linear gain
        std::vector<EnvPoint> panEnv;    // 1 left, -1 right
        std::vector<EnvPoint> muteEnv;   // 1 plays, 0 muted
    };
    std::vector<Receive> receives;
    std::vector<EnvPoint> volumeEnv; // linear gain
    std::vector<EnvPoint> panEnv;    // REAPER's envelope: 1 left, -1 right
    std::vector<EnvPoint> muteEnv;   // 1 plays, 0 muted
    std::vector<std::string> items; // pre-rendered <ITEM> blocks
};

// REAPER strings: quote with ", ' or ` depending on what the string contains.
std::string rppQuote(const std::string& s);
std::string newGuid();
std::string fmtSeconds(double v);
// A 0xRRGGBB colour as REAPER stores it: in the platform's order, flagged as set.
uint32_t rppColor(uint32_t rgb);

// The whole project: the master (when master.name is set), tempo map, markers
// and regions, then the tracks with their items and comments.
std::string renderRpp(const std::vector<OutTrack>& tracks, const OutTrack& master, int64_t sr, const TempoMap& tempo,
                      const std::vector<Marker>& markers, const std::string& notes);

} // namespace reaper
