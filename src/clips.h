// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "session.h"
#include "stats.h"

#include <vector>

struct ClipPart
{
    PTFFormat::track_t t;
    bool muted;
};

std::vector<ClipPart> visibleParts(const std::vector<const PTFFormat::track_t*>& items,
                                   const std::vector<Fade>* fades, Stats& st);

struct ItemFades
{
    int64_t extendStart = 0, extendEnd = 0;
    int64_t fadeIn = 0, fadeOut = 0;
    FadeCurve inCurve, outCurve;
};

std::vector<ItemFades> fadesFor(const std::vector<const PTFFormat::track_t*>& items,
                                const std::vector<Fade>* fades, Stats& st);
