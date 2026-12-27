// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

// Folders searched (relative to the session folder) before falling back to a recursive search of the whole session folder
inline const std::vector<std::string> kMediaFolders =
{
    "Audio Files",
    "Fade Files",
    "Rendered Files",
    ".",
    "..",
    "../Audio Files"
};

// Extensions tried when the session stores a name without one (old PT5 SD2-era sessions do that)
inline const std::vector<std::string> kTryExtensions = {".wav", ".aif", ".aiff", ".bwf", ".mxf"};

// Tempo used when the session's tempo can't be read. MIDI positions are in
// ticks, so they depend on it.
inline constexpr double kMidiTempoBpm = 120.0;
