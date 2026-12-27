// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <set>
#include <string>

struct Stats
{
    size_t audioItems = 0;
    size_t midiItems = 0;
    std::set<std::string> missing;
    std::set<std::string> dropped;
    std::set<std::string> multichannelFiles;
    // Sound Designer II files: converted to WAV, left as they are, or whose conversion failed
    std::set<std::string> sd2Converted;
    std::set<std::string> sd2Kept;
    std::set<std::string> sd2Failed;
    std::set<std::string> sd2Unused; // converted, though no clip uses them
    size_t fades = 0;
    size_t crossfades = 0;
    size_t skippedFades = 0;
    size_t hiddenClips = 0;
    size_t mutedClips = 0;
    size_t sends = 0;
    size_t routedOutputs = 0;
    size_t unroutedSends = 0;
};
