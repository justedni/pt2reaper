// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "media.h"

#include "config.h"
#include "sd2.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>
#include <vector>

namespace fs = std::filesystem;

// A name without its punctuation: copies to Windows replace the characters it doesn't allow in names
static std::string looseKey(const std::string& name)
{
    std::string k;
    for (char c : toLower(name))
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (unsigned char)c >= 0x80 || c == '.' || c == '_')
            k += c;
    return k;
}

std::string MediaResolver::resolve(const std::string& name)
{
    auto cached = _cache.find(name);
    if (cached != _cache.end()) return cached->second;

    std::string result;
    // Without a known audio extension, the name plus each of them: "x.R" may be "x.R.wav"
    std::vector<std::string> candidates = {name};
    const std::string ext = toLower(pathToUtf8(utf8ToPath(name).extension()));
    if (std::find(kTryExtensions.begin(), kTryExtensions.end(), ext) == kTryExtensions.end())
    {
        for (const auto& e : kTryExtensions)
        {
            candidates.push_back(name + e);
        }
    }

    // 1) Conventional folders, exact name.
    for (const auto& folder : kMediaFolders)
    {
        for (const auto& c : candidates)
        {
            fs::path p = _dir / utf8ToPath(folder) / utf8ToPath(c);
            std::error_code ec;
            if (fs::is_regular_file(p, ec))
            {
                result = relative(p);
                break;
            }
        }
        if (!result.empty())
            break;
    }

    // 2) Case-insensitive recursive search of the session folder.
    if (result.empty())
    {
        buildIndex();
        for (const auto& c : candidates)
        {
            auto it = _index.find(toLower(c));
            if (it != _index.end())
            {
                result = relative(it->second);
                break;
            }
        }
    }

    // 3) Ignoring punctuation, when only one file matches.
    if (result.empty())
    {
        for (const auto& c : candidates)
        {
            auto it = _looseIndex.find(looseKey(c));
            if (it != _looseIndex.end() && !it->second.empty())
            {
                result = relative(it->second);
                break;
            }
        }
    }

    _cache[name] = result;
    return result;
}

int64_t MediaResolver::lengthOf(const std::string& name) const
{
    auto it = _lengths.find(name);
    return it == _lengths.end() ? 0 : it->second;
}

bool MediaResolver::readUsedSd2(const std::string& rel, const std::string& name, Sd2Format& f)
{
    if (!readSd2(_dir / utf8ToPath(rel), lengthOf(name), _rate, f))
        return false;
    _sd2Formats[rel] = f;
    return true;
}

uintmax_t MediaResolver::sd2WavSize(const std::string& rel, const std::string& name)
{
    Sd2Format f;
    std::error_code ec;
    const uintmax_t size = fs::file_size(_dir / utf8ToPath(rel), ec);
    return !ec && readUsedSd2(rel, name, f) ? 44 + size + (size & 1) : 0;
}

MediaResolver::Sd2 MediaResolver::sd2(std::string& rel, const std::string& name)
{
    auto cached = _sd2.find(rel);
    if (cached == _sd2.end())
    {
        std::pair<Sd2, std::string> r{Sd2::None, rel};
        Sd2Format f;
        if (readUsedSd2(rel, name, f))
            r.first = _convertSd2 ? convertSd2(r.second, f) : Sd2::Kept;
        cached = _sd2.emplace(rel, r).first;
    }
    rel = cached->second.second;
    return cached->second.first;
}

MediaResolver::Sd2 MediaResolver::convertSd2(std::string& rel, const Sd2Format& f)
{
    // Already converted by an earlier run if the size is right
    const fs::path src = _dir / utf8ToPath(rel);
    const fs::path folder = _dir / utf8ToPath(kSd2Folder);
    const fs::path dst = folder / utf8ToPath(pathToUtf8(src.filename()) + ".wav");
    std::error_code ec;
    const uintmax_t size = fs::file_size(src, ec);
    fs::create_directories(folder, ec);
    const bool done = fs::file_size(dst, ec) == 44 + size + (size & 1) && !ec;
    if (!done && !sd2ToWav(src, f, dst))
        return Sd2::Failed;
    rel = relative(dst);
    return Sd2::Converted;
}

std::vector<std::pair<std::string, Sd2Format>> MediaResolver::unusedSd2()
{
    std::set<std::string> used, folders;
    for (const auto& c : _cache)
        used.insert(toLower(c.second));
    for (const auto& u : _sd2Formats)
        folders.insert(pathToUtf8(utf8ToPath(u.first).parent_path()));

    // The used files' format, if they all have the same
    const Sd2Format* guess = nullptr;
    for (const auto& u : _sd2Formats)
    {
        const Sd2Format& f = u.second;
        if (guess && (f.bytes != guess->bytes || f.rate != guess->rate || f.channels != guess->channels))
        {
            guess = nullptr;
            break;
        }
        guess = &f;
    }

    std::vector<std::pair<std::string, Sd2Format>> out;
    for (const auto& folder : folders)
    {
        std::error_code ec;
        for (fs::directory_iterator it(_dir / utf8ToPath(folder), ec), end; !ec && it != end; it.increment(ec))
        {
            Sd2Format f;
            const std::string rel = relative(it->path());
            if (it->is_regular_file(ec) && !used.count(toLower(rel)) && readSd2(it->path(), 0, _rate, f, guess))
                out.emplace_back(rel, f);
        }
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

int MediaResolver::channels(const std::string& rel)
{
    auto cached = _channels.find(rel);
    if (cached != _channels.end()) return cached->second;
    int n = readChannelCount(_dir / utf8ToPath(rel));
    _channels[rel] = n;
    return n;
}

int MediaResolver::readChannelCount(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    unsigned char h[12];
    if (!f.read((char*)h, 12)) return 0;
    const std::string form((const char*)h, 4), kind((const char*)h + 8, 4);
    const bool wav = (form == "RIFF" || form == "RF64" || form == "BW64") && kind == "WAVE";
    const bool aiff = form == "FORM" && (kind == "AIFF" || kind == "AIFC");
    if (!wav && !aiff)
        return 0;

    // Walk the chunks up to "fmt " (WAV, little-endian) or "COMM" (AIFF, big-endian).
    for (int guard = 0; guard < 64; ++guard)
    {
        unsigned char c[8];
        if (!f.read((char*)c, 8))
            return 0;
        const std::string id((const char*)c, 4);
        uint32_t size = wav ? (uint32_t)(c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24)
                            : ((uint32_t)c[4] << 24 | c[5] << 16 | c[6] << 8 | c[7]);
        if ((wav && id == "fmt ") || (aiff && id == "COMM"))
        {
            unsigned char d[4];
            if (!f.read((char*)d, 4))
                return 0;
            return wav ? (d[2] | d[3] << 8) : (d[0] << 8 | d[1]);
        }
        f.seekg(size + (size & 1), std::ios::cur); // chunks are padded to even sizes
    }
    return 0;
}

std::string MediaResolver::relative(const fs::path& p) const
{
    // Lexical, so a linked media folder stays relative to the session.
    fs::path rel = p.lexically_relative(_dir);
    return pathToUtf8(rel.empty() ? p : rel);
}

size_t MediaResolver::depthOf(const fs::path& p) const
{
    fs::path rel = p.lexically_relative(_dir);
    return (size_t)std::distance(rel.begin(), rel.end()) - 1;
}

void MediaResolver::buildIndex()
{
    if (_indexed)
        return;
    _indexed = true;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(_dir, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec))
    {
        if (ec)
            break;
        if (it->is_regular_file(ec))
        {
            std::string key = toLower(pathToUtf8(it->path().filename()));
            // Prefer the shallowest match ("Audio Files/x.wav" over a nested copy).
            auto found = _index.find(key);
            if (found == _index.end() || (size_t)it.depth() < depthOf(found->second))
                _index[key] = it->path();
            // Two files with the same loose key: neither matches
            auto loose = _looseIndex.emplace(looseKey(key), it->path());
            if (!loose.second && loose.first->second != it->path())
                loose.first->second.clear();
        }
    }
}
