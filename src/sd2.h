// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <filesystem>

// Folder, in the session folder, for the WAV copies
inline constexpr const char* kSd2Folder = "Audio Files (WAV)";

// Sound Designer II: raw big-endian PCM, with its format in the file's
// resource fork. A copy to Windows keeps that fork in a "._" file next to it.
struct Sd2Format
{
    int bytes = 0; // per sample
    int rate = 0;
    int channels = 0;
};

// Whether the file is SD2, and its format: from its resource fork, else from
// the length the session expects (Pro Tools records mono files at the session
// rate). length is in samples, 0 if unknown; then a file with no format takes
// guess's, if given and its size fits.
bool readSd2(const std::filesystem::path& p, int64_t length, int sessionRate, Sd2Format& f,
             const Sd2Format* guess = nullptr);

// Writes the audio as a WAV file, through a temporary file.
bool sd2ToWav(const std::filesystem::path& src, const Sd2Format& f, const std::filesystem::path& dst);
