// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "sd2.h"
#include "util.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class MediaResolver
{
public:
    explicit MediaResolver(std::filesystem::path sessionDir, int sessionRate = 0, bool convertSd2 = false)
        : _dir(std::move(sessionDir)), _rate(sessionRate), _convertSd2(convertSd2) {}

    // Returns the path relative to the session folder, or empty if not found.
    std::string resolve(const std::string& name);

    // Channel count of a resolved file (path relative to the session folder),
    // read from its WAV / RF64 / AIFF header. 0 if unknown.
    int channels(const std::string& rel);

    // The audio files' lengths in samples, by the names the session uses
    void setLengths(std::unordered_map<std::string, int64_t> lengths) { _lengths = std::move(lengths); }

    // Sound Designer II files. When converting, rel (the file the session calls name)
    // becomes its WAV copy in kSd2Folder, made once.
    enum class Sd2 { None, Converted, Kept, Failed };
    Sd2 sd2(std::string& rel, const std::string& name);
    // The size of an SD2 file's WAV copy, 0 if it isn't one.
    uintmax_t sd2WavSize(const std::string& rel, const std::string& name);

    // The SD2 files no clip uses, in the folders of those sd2() or
    // sd2WavSize() found, with the format of those if they have none.
    std::vector<std::pair<std::string, Sd2Format>> unusedSd2();
    // Converts one of them like sd2() does: rel becomes its WAV copy.
    Sd2 convertSd2(std::string& rel, const Sd2Format& f);

private:
    static int readChannelCount(const std::filesystem::path& p);
    std::string relative(const std::filesystem::path& p) const;
    size_t depthOf(const std::filesystem::path& p) const;
    void buildIndex();

    std::filesystem::path _dir;
    int _rate = 0;
    bool _convertSd2 = false;
    std::unordered_map<std::string, int64_t> _lengths;
    bool _indexed = false;
    std::unordered_map<std::string, std::filesystem::path> _index;
    std::unordered_map<std::string, std::filesystem::path> _looseIndex;
    std::unordered_map<std::string, std::string> _cache;
    std::unordered_map<std::string, int> _channels;
    std::unordered_map<std::string, std::pair<Sd2, std::string>> _sd2;
    std::unordered_map<std::string, Sd2Format> _sd2Formats;

    bool readUsedSd2(const std::string& rel, const std::string& name, Sd2Format& f);

    int64_t lengthOf(const std::string& name) const;
};
