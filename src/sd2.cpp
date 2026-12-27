// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sd2.h"

#include "util.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

uint32_t be(const std::string& d, size_t p, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; ++i)
        v = v << 8 | (unsigned char)d[p + i];
    return v;
}

std::string readFile(const fs::path& p, uintmax_t limit)
{
    std::error_code ec;
    const uintmax_t size = fs::file_size(p, ec);
    if (ec || size == 0 || size > limit)
        return {};
    std::ifstream f(p, std::ios::binary);
    std::string d((size_t)size, '\0');
    return f.read(d.data(), (std::streamsize)size) ? d : std::string();
}

// AppleDouble: u32 magic, u32 version, 16 bytes, u16 entry count, then per
// entry u32 id, offset, length. 2 is the resource fork, 9 the Finder info
// (file type first).
void appleDouble(const fs::path& p, std::string& fork, std::string& type)
{
    const std::string d = readFile(p.parent_path() / utf8ToPath("._" + pathToUtf8(p.filename())), 16 << 20);
    if (d.size() < 26 || be(d, 0, 4) != 0x00051607)
        return;
    const uint32_t n = be(d, 24, 2);
    for (uint32_t i = 0; i < n && 26 + 12 * (i + 1) <= d.size(); ++i)
    {
        const uint32_t id = be(d, 26 + 12 * i, 4), off = be(d, 30 + 12 * i, 4), len = be(d, 34 + 12 * i, 4);
        if ((uint64_t)off + len > d.size())
            continue;
        if (id == 2)
            fork = d.substr(off, len);
        else if (id == 9 && len >= 4)
            type = d.substr(off, 4);
    }
}

// A resource fork's named 'STR ' resources (Pascal strings).
std::map<std::string, std::string> strings(const std::string& r)
{
    std::map<std::string, std::string> out;
    if (r.size() < 16)
        return out;
    const uint32_t data = be(r, 0, 4), map = be(r, 4, 4), mapLen = be(r, 12, 4);
    if ((uint64_t)map + mapLen > r.size() || mapLen < 28)
        return out;
    const uint32_t types = map + be(r, map + 24, 2), names = map + be(r, map + 26, 2);
    if (types + 2 > r.size())
        return out;
    const uint32_t nTypes = be(r, types, 2) + 1;
    for (uint32_t i = 0; i < nTypes && types + 2 + 8 * (i + 1) <= r.size(); ++i)
    {
        const size_t t = types + 2 + 8 * i;
        if (r.compare(t, 4, "STR ") != 0)
            continue;
        const uint32_t count = be(r, t + 4, 2) + 1, refs = types + be(r, t + 6, 2);
        for (uint32_t j = 0; j < count && refs + 12 * (j + 1) <= r.size(); ++j)
        {
            const size_t e = refs + 12 * j;
            const uint32_t nameOff = be(r, e + 2, 2), at = data + (be(r, e + 4, 4) & 0xffffff);
            if (nameOff == 0xffff || names + nameOff >= r.size() || at + 5 > r.size())
                continue;
            const size_t nameLen = (unsigned char)r[names + nameOff];
            const size_t strLen = (unsigned char)r[at + 4];
            if (names + nameOff + 1 + nameLen > r.size() || at + 5 + strLen > r.size())
                continue;
            out[r.substr(names + nameOff + 1, nameLen)] = r.substr(at + 5, strLen);
        }
    }
    return out;
}

bool hasAudioHeader(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    char h[4] = {};
    if (!f.read(h, 4))
        return false;
    const std::string id(h, 4);
    return id == "RIFF" || id == "RF64" || id == "BW64" || id == "FORM" || id == "fLaC" || id == "OggS";
}

} // namespace

bool readSd2(const fs::path& p, int64_t length, int sessionRate, Sd2Format& f, const Sd2Format* guess)
{
    const std::string ext = toLower(pathToUtf8(p.extension()));
    if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".bwf" || ext == ".mxf" || hasAudioHeader(p))
        return false;

    std::string fork, type;
    appleDouble(p, fork, type);
#ifdef __APPLE__
    if (fork.empty())
        fork = readFile(utf8ToPath(pathToUtf8(p) + "/..namedfork/rsrc"), 16 << 20);
#endif
    const auto s = strings(fork);
    const auto size = s.find("sample-size"), rate = s.find("sample-rate"), ch = s.find("channels");
    if (size != s.end() && rate != s.end() && ch != s.end())
    {
        try
        {
            f.bytes = std::stoi(size->second);
            f.rate = (int)(std::stod(rate->second) + 0.5);
            f.channels = std::stoi(ch->second);
        }
        catch (...)
        {
            f = {};
        }
        if (f.bytes >= 1 && f.bytes <= 4 && f.rate > 0 && f.channels >= 1)
            return true;
    }

    // No format: guess's for a file the session doesn't list, else the file's
    // size over the length the session expects. Without an SD2 type or
    // extension, only 16 or 24 bits, so that any other file is left alone.
    std::error_code ec;
    const uintmax_t bytes = fs::file_size(p, ec);
    const bool sd2 = type == "Sd2f" || ext == ".sd2";
    if (length <= 0 && guess)
    {
        // Another type, or files Windows, Mac OS or REAPER leave next to audio
        static const char* const notAudio[] = {".reapeaks", ".pkf", ".wfm", ".db", ".ini", ".txt", ".tmp", ".mid", ".mp3"};
        const std::string name = pathToUtf8(p.filename());
        if ((!type.empty() && !sd2) || name.empty() || name[0] == '.'
            || std::find(std::begin(notAudio), std::end(notAudio), ext) != std::end(notAudio))
            return false;
        const uintmax_t frame = (uintmax_t)(guess->bytes * guess->channels);
        if (ec || bytes == 0 || frame == 0 || bytes % frame != 0)
            return false;
        f = *guess;
        return true;
    }
    if (ec || length <= 0 || sessionRate <= 0 || bytes % (uintmax_t)length != 0)
        return false;
    const int width = (int)(bytes / (uintmax_t)length);
    if (sd2 ? (width < 1 || width > 4) : (width != 2 && width != 3))
        return false;
    f = {width, sessionRate, 1};
    return true;
}

static bool writeWav(const fs::path& src, const Sd2Format& f, const fs::path& tmp)
{
    std::error_code ec;
    const uintmax_t size = fs::file_size(src, ec);
    const uint32_t frame = (uint32_t)(f.bytes * f.channels);
    if (ec || frame == 0 || size % frame != 0 || size > 0xFFFFFFFFull - 44)
        return false;
    std::ifstream in(src, std::ios::binary);
    std::ofstream out(tmp, std::ios::binary);
    if (!in || !out)
        return false;

    auto le = [&](uint32_t v, int n)
    {
        for (int i = 0; i < n; ++i)
            out.put((char)(v >> (8 * i)));
    };
    const uint32_t data = (uint32_t)size;
    out.write("RIFF", 4);
    le(36 + data + (data & 1), 4);
    out.write("WAVEfmt ", 8);
    le(16, 4);
    le(1, 2); // PCM
    le((uint32_t)f.channels, 2);
    le((uint32_t)f.rate, 4);
    le((uint32_t)f.rate * frame, 4);
    le(frame, 2);
    le((uint32_t)f.bytes * 8, 2);
    out.write("data", 4);
    le(data, 4);

    // Big-endian samples to little-endian; 8-bit SD2 is signed, WAV unsigned
    std::vector<char> buf(frame * 65536);
    for (uintmax_t left = size; left > 0;)
    {
        const size_t n = (size_t)std::min<uintmax_t>(left, buf.size());
        if (!in.read(buf.data(), (std::streamsize)n))
            return false;
        if (f.bytes == 1)
            for (size_t i = 0; i < n; ++i)
                buf[i] = (char)((unsigned char)buf[i] ^ 0x80);
        else
            for (size_t i = 0; i < n; i += f.bytes)
                for (int a = 0, b = f.bytes - 1; a < b; ++a, --b)
                    std::swap(buf[i + a], buf[i + b]);
        out.write(buf.data(), (std::streamsize)n);
        left -= n;
    }
    if (data & 1)
        out.put('\0');
    out.close();
    return (bool)out;
}

bool sd2ToWav(const fs::path& src, const Sd2Format& f, const fs::path& dst)
{
    const fs::path tmp = utf8ToPath(pathToUtf8(dst) + ".tmp");
    std::error_code ec;
    bool ok = writeWav(src, f, tmp);
    if (ok)
    {
        fs::rename(tmp, dst, ec);
        ok = !ec;
    }
    if (!ok)
        fs::remove(tmp, ec);
    return ok;
}
