// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clips.h"

#include <algorithm>
#include <tuple>
#include <utility>

std::vector<ClipPart> visibleParts(const std::vector<const PTFFormat::track_t*>& items,
                                   const std::vector<Fade>* fades, Stats& st)
{
    // PT5/6: the start of a clip hidden under the clip before it
    auto underFade = [&](int64_t start) {
        if (fades)
        {
            for (const Fade& fd : *fades)
            {
                if (start >= fd.cut - fd.pre && start <= fd.cut - fd.pre + fd.length)
                    return true;
            }
        }
        return false;
    };

    std::vector<PTFFormat::track_t> trimmed;
    trimmed.reserve(items.size());
    for (const auto* t : items)
    {
        trimmed.push_back(*t);
        const int64_t h = t->hidden_head;
        if (h > 0 && h < t->reg.length && !underFade(t->reg.startpos))
        {
            trimmed.back().reg.startpos += h;
            trimmed.back().reg.sampleoffset += h;
            trimmed.back().reg.length -= h;
        }
    }
    std::vector<const PTFFormat::track_t*> clips;
    for (size_t i = 0; i < trimmed.size(); ++i)
        clips.push_back(&trimmed[i]);
    auto orig = [&](const PTFFormat::track_t* t) { return items[t - trimmed.data()]; };
    // On top: a clip flagged as such, then the one that starts later, then
    // the one stored first
    auto rank = [&](const PTFFormat::track_t* t)
    {
        return std::make_tuple(orig(t)->overlap == 1 ? 1 : 0, t->reg.startpos, -(t - trimmed.data()));
    };

    std::vector<ClipPart> out;
    for (const auto* a : clips)
    {
        std::vector<std::pair<int64_t, int64_t>> parts = {{a->reg.startpos, a->reg.startpos + a->reg.length}};
        const auto ra = rank(a);
        for (const auto* b : clips)
        {
            if (b == a || rank(b) <= ra)
                continue;
            const int64_t bs = b->reg.startpos, be = b->reg.startpos + b->reg.length;
            std::vector<std::pair<int64_t, int64_t>> next;
            for (auto [s, e] : parts)
            {
                if (be <= s || bs >= e)
                {
                    next.push_back({s, e});
                    continue;
                }

                if (s < bs)
                    next.push_back({s, bs});
                if (be < e)
                    next.push_back({be, e});
            }
            parts.swap(next);
        }
        const auto& o = orig(a)->reg; // counted against the clip as placed
        if (parts.size() != 1 || parts[0].first != o.startpos || parts[0].second != o.startpos + o.length)
            ++st.hiddenClips;

        const bool muted = orig(a)->muted;
        for (auto [s, e] : parts)
        {
            PTFFormat::track_t t = *a;
            t.reg.sampleoffset += s - a->reg.startpos;
            t.reg.startpos = s;
            t.reg.length = e - s;
            out.push_back({std::move(t), muted});
        }
    }
    return out;
}

std::vector<ItemFades> fadesFor(const std::vector<const PTFFormat::track_t*>& items,
                                const std::vector<Fade>* fades, Stats& st)
{
    std::vector<ItemFades> out(items.size());
    if (!fades) return out;
    for (const Fade& f : *fades)
    {
        if (f.length <= 0 || f.pre > f.length)
        {
            ++st.skippedFades;
            continue;
        }

        const int64_t fadeStart = f.cut - f.pre, fadeEnd = f.cut - f.pre + f.length;
        int left = -1, right = -1;
        for (size_t i = 0; i < items.size(); ++i)
        {
            const auto& r = items[i]->reg;
            const int64_t end = r.startpos + r.length;
            if (f.kind != 3 && (end == f.cut || (f.kind == 1 && left < 0 && end > fadeStart && end < f.cut)))
                left = (int)i;
            if (f.kind != 2 && (r.startpos == f.cut || (f.kind == 1 && right < 0 && r.startpos > f.cut && r.startpos < fadeEnd)))
                right = (int)i;
        }
        if (left < 0 && right < 0)
        {
            ++st.skippedFades;
            continue;
        }
        if (left >= 0)
        {
            const int64_t end = items[left]->reg.startpos + items[left]->reg.length;
            out[left].extendEnd = fadeEnd - end;
            out[left].fadeOut = fadeEnd - std::max(fadeStart, items[left]->reg.startpos);
            out[left].outCurve = f.out;
        }
        if (right >= 0)
        {
            // Can't start before the beginning of the file.
            const auto& r = items[right]->reg;
            int64_t ext = std::min<int64_t>(r.startpos - fadeStart, r.sampleoffset);
            out[right].extendStart = ext;
            out[right].fadeIn = std::min(fadeEnd, r.startpos + r.length) - (r.startpos - ext);
            out[right].inCurve = f.in;
        }

        if (f.kind == 1)
            ++st.crossfades;
        else
            ++st.fades;
    }
    return out;
}
