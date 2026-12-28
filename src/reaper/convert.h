// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "config.h"

#include "stats.h"
#include "util.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace reaper {

struct Result
{
    enum class Status
    {
        Converted,
        AlreadyExists, // an RPP with the same name is next to the session; nothing written
        LoadFailed,    // ptformat couldn't read the session
        WriteFailed    // the RPP couldn't be written
    };

    Status status = Status::LoadFailed;
    std::filesystem::path session;
    std::filesystem::path rpp;
    int loadError = 0; // ptformat's code, when LoadFailed

    int ptVersion = 0;
    int64_t sampleRate = 0;
    size_t tracks = 0;
    size_t mutedTracks = 0;
    size_t inactiveTracks = 0;
    size_t hiddenTracks = 0;
    bool mixerFound = false;
    size_t tempoChanges = 0;
    uint32_t tempoUnread = 0;
    size_t markers = 0;
    size_t regions = 0;
    size_t plugins = 0;
    size_t pluginTracks = 0;
    size_t trackComments = 0;
    bool swsTrackNotes = false;
    size_t markersWithoutPosition = 0;
    size_t markerComments = 0;
    Stats stats;

    // An existing RPP that was kept is not counted as a failure.
    bool failed() const { return status == Status::LoadFailed || status == Status::WriteFailed; }
};

// Writes the RPP next to the session. Never overwrites an existing one.
Result convert(const std::filesystem::path& session, const Options& options);

// The Sound Designer II files a session's clips use, and the size of their WAV
// copies, to ask before converting them; then the other SD2 files in their
// folders. None when its RPP already exists.
struct Sd2Scan
{
    size_t files = 0;
    uintmax_t bytes = 0;
    size_t unusedFiles = 0;
    uintmax_t unusedBytes = 0;
};
Sd2Scan scanSd2(const std::filesystem::path& session);

// What happened, as indented lines ending with a blank line (the session's
// own name is not included).
std::string summary(const Result& r);

} // namespace reaper
