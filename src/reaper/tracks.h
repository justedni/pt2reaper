// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "config.h"
#include "rpp.h"

#include "media.h"
#include "session.h"
#include "stats.h"

#include <vector>

namespace reaper {

// A mono Pro Tools track becomes one REAPER track; a multichannel one a
// folder with one mono child per channel. Tracks missing from the session's
// track list are left out (Stats::dropped). The first master fader becomes
// REAPER's master (master.name empty if there is none).
std::vector<OutTrack> buildTracks(const PTFFormat& ptf, const SessionLayout& layout, double sr,
                                  MediaResolver& media, const Options& options, Stats& st, OutTrack& master);

} // namespace reaper
