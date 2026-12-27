// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "clips.h"
#include "media.h"
#include "stats.h"

#include <string>

namespace reaper {

// Pro Tools fade curve -> REAPER fade shape (FADEIN/FADEOUT field 1:
// 0 linear, 1 fast start, 2 fast end, 3 fast start steep, 4 fast end steep,
// 5 slow start/end, 6 slow start/end steep).
int fadeShape(const FadeCurve& c);

// channel: which channel of a multichannel track this item is on (-1 = mono
// track). Pro Tools plays one channel of a stereo file on each channel.
// defaultColor: the Pro Tools colour used when the clip has none of its own;
// COLOR_NONE writes no colour at all.
std::string audioItem(const PTFFormat::track_t& t, double sr, MediaResolver& media, Stats& st, int channel,
                      const ItemFades& fx, bool muted, uint16_t defaultColor, bool copyGain);

std::string midiItem(const PTFFormat::track_t& t, const TempoMap& tempo, Stats& st, uint16_t defaultColor);

} // namespace reaper
