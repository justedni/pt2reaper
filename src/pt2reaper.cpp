// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

// pt2reaper - convert a Pro Tools session (.ptx / .ptf / .pts) into a REAPER
// project (.RPP) written next to the original session.
//
// The original session and its media are never modified: the generated RPP
// simply references the audio files where they already are (paths relative
// to the session folder), so no audio is copied or rendered.
//
// Parsing is done by libptformat (https://github.com/zamaudio/ptformat),
// the same library Ardour uses for its Pro Tools import.
//
// Source layout: the files in src/ read the session (session, clips, media)
// for any target DAW; src/reaper/ writes the REAPER project.
//
// Usage:  pt2reaper [--convert-sd2 | --convert-all-sd2] [--sws-notes] <session.ptx | folder> [more sessions or folders...]
//         A folder is scanned recursively for Pro Tools sessions.
//         --convert-sd2 converts the Sound Designer II files the sessions use to WAV
//         --convert-all-sd2 also converts the other SD2 files in their folders
//         --sws-notes also saves track comments as SWS track notes
//         pt2reaper --version prints the version.

#include "finder.h"
#include "reaper/convert.h"
#include "util.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace fs = std::filesystem;

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("pt2reaper %s - write a REAPER project next to a Pro Tools session\n"
                    "usage: pt2reaper [--convert-sd2 | --convert-all-sd2] [--sws-notes] <session.ptx|.ptf|.pts | folder> [...]\n"
                    "       folders are scanned recursively for sessions\n"
                    "       --convert-sd2: convert the Sound Designer II files the sessions use\n"
                    "       to WAV (REAPER can't play SD2)\n"
                    "       --convert-all-sd2: also convert the other SD2 files in their folders,\n"
                    "       which no clip uses\n"
                    "       --sws-notes: also save track comments as track notes for the SWS\n"
                    "       extension (without SWS, REAPER warns about them)\n", PT2REAPER_VERSION);
        return 1;
    }

    if (argc == 2 && std::strcmp(argv[1], "--version") == 0)
    {
        std::printf("pt2reaper %s\n", PT2REAPER_VERSION);
        return 0;
    }

    reaper::Options options;
    std::vector<fs::path> sessions;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--convert-sd2") == 0)
        {
            options.convertSd2 = true;
            continue;
        }
        if (std::strcmp(argv[i], "--convert-all-sd2") == 0)
        {
            options.convertSd2 = true;
            options.convertUnusedSd2 = true;
            continue;
        }
        if (std::strcmp(argv[i], "--sws-notes") == 0)
        {
            options.swsTrackNotes = true;
            continue;
        }
        fs::path p = utf8ToPath(argv[i]);
        std::error_code ec;
        if (fs::is_directory(p, ec))
        {
            std::vector<fs::path> found = findSessions(p, true);
            sessions.insert(sessions.end(), found.begin(), found.end());
        }
        else if (fs::is_regular_file(p, ec))
        {
            sessions.push_back(p);
        }
        else
        {
            std::printf("%s: not found\n", argv[i]);
        }
    }

    std::sort(sessions.begin(), sessions.end());

    int failures = 0;
    for (const auto& s : sessions)
    {
        std::printf("%s\n", pathToUtf8(s).c_str());
        const reaper::Result r = reaper::convert(s, options);
        std::printf("%s", reaper::summary(r).c_str());
        if (r.failed())
            ++failures;
    }

    if (sessions.size() > 1)
        std::printf("%zu session(s), %d failed\n", sessions.size(), failures);

    return failures ? 2 : 0;
}
