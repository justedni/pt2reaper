// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "finder.h"

#include "util.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

static bool hasPtExtension(const fs::path& p)
{
    std::string ext = toLower(pathToUtf8(p.extension()));
    return ext == ".ptx" || ext == ".ptf" || ext == ".pts";
}

// Sessions copied from a Mac can lose their extension: look at the header
static bool hasPtHeader(const fs::path& p)
{
    static const char* const kSkip[] = { ".wav", ".aif", ".aiff", ".sd2", ".bwf", ".mxf", ".mp3", ".mp4", ".m4a",
                                         ".flac", ".ogg", ".mid", ".midi", ".rpp", ".rpp-bak", ".wfm", ".mov",
                                         ".avi", ".jpg", ".png", ".pdf", ".txt" };
    const std::string ext = toLower(pathToUtf8(p.extension()));
    if (std::find(std::begin(kSkip), std::end(kSkip), ext) != std::end(kSkip)
        || pathToUtf8(p.filename()).rfind("._", 0) == 0)
        return false;

    char h[0x12] = {};
    std::ifstream f(p, std::ios::binary);
    return f.read(h, sizeof(h)) && h[0] == '\x03' && std::memcmp(h + 1, "0010111100101011", 16) == 0;
}

bool isPtSession(const fs::path& p)
{
    return hasPtExtension(p) || hasPtHeader(p);
}

fs::path sessionName(const fs::path& p)
{
    return hasPtExtension(p) ? p.stem() : p.filename();
}

std::vector<fs::path> findSessions(const fs::path& folder, bool recursive)
{
    std::vector<fs::path> sessions;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec))
    {
        if (ec)
            break;

        if (it->is_directory(ec))
        {
            if (!recursive || toLower(pathToUtf8(it->path().filename())) == "session file backups")
                it.disable_recursion_pending();
            continue;
        }

        if (it->is_regular_file(ec) && isPtSession(it->path()))
            sessions.push_back(it->path());
    }

    std::sort(sessions.begin(), sessions.end());
    return sessions;
}
