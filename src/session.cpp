// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "session.h"

#include <algorithm>

double TempoMap::bpmAt(int64_t tick) const
{
    double bpm = quarterBpm > 0 ? quarterBpm : kMidiTempoBpm;
    for (const auto& c : changes)
        if (c.tick <= tick) bpm = c.quarterBpm;
    return bpm;
}

double TempoMap::seconds(double tick) const
{
    double sec = 0, from = 0, bpm = quarterBpm > 0 ? quarterBpm : kMidiTempoBpm;
    for (const auto& c : changes) {
        if (c.tick >= tick) break;
        sec += (c.tick - from) / kPtTicksPerQuarter * 60.0 / bpm;
        from = (double)c.tick;
        bpm = c.quarterBpm;
    }
    return sec + (tick - from) / kPtTicksPerQuarter * 60.0 / bpm;
}

// Breakpoints in seconds; none when the parameter never changes.
static std::vector<AutoPoint> autoPoints(const PTFFormat::automation_t& a, double sr)
{
    std::vector<AutoPoint> out;
    bool changes = false;
    for (const auto& p : a)
    {
        changes = changes || p.value != a.front().value;
        out.push_back({p.pos / sr, p.value});
    }
    if (!changes)
        out.clear();
    return out;
}

static std::string oneLine(std::string text)
{
    std::replace(text.begin(), text.end(), '\r', ' ');
    std::replace(text.begin(), text.end(), '\n', ' ');
    return text;
}

SessionLayout readLayout(const PTFFormat& ptf)
{
    SessionLayout L;
    const double sr = ptf.sessionrate() > 0 ? (double)ptf.sessionrate() : 48000.0;

    for (const auto& a : ptf.audio_tracks())
    {
        if (!L.audioChannels.count(a.name)) L.audioOrder.push_back(a.name);
        L.audioChannels[a.name] = a.channels;
    }

    // Mixer state (PT5 to 9: also whether the track is shown, which the track
    // list's view replaces below).
    for (const auto& m : ptf.mixer())
    {
        TrackMix t;
        t.valid = true;
        t.mute = m.mute;
        t.solo = m.solo;
        t.soloSafe = m.solo_safe;
        t.active = m.active;
        t.volumeDb = m.volume;
        for (double p : m.pans) t.pans.push_back(std::clamp(p, -1.0, 1.0));
        t.color = m.color;
        t.volumeAuto = autoPoints(m.volume_automation, sr);
        t.muteAuto = autoPoints(m.mute_automation, sr);
        for (const auto& p : m.pan_automation) t.panAuto.push_back(autoPoints(p, sr));
        t.input = m.input_path;
        t.output = m.output_path;
        // A send's pan: the middle of its pans (a stereo send at full width: 0),
        // and so its automation when the channels' points share their times
        for (const auto& s : m.sends)
            if (s.active)
            {
                double pan = 0.0;
                for (double p : s.pans) pan += p / s.pans.size();
                TrackMix::Send d{s.path, s.volume, std::clamp(pan, -1.0, 1.0), s.mute, s.pre_fader,
                                 autoPoints(s.volume_automation, sr), autoPoints(s.mute_automation, sr), {}};
                const auto& pa = s.pan_automation;
                bool aligned = !pa.empty();
                for (const auto& c : pa)
                {
                    aligned = aligned && c.size() == pa[0].size();
                    for (size_t i = 0; aligned && i < c.size(); ++i)
                        aligned = c[i].pos == pa[0][i].pos;
                }
                if (aligned)
                {
                    PTFFormat::automation_t mid = pa[0];
                    for (size_t i = 0; i < mid.size(); ++i)
                    {
                        double v = 0.0;
                        for (const auto& c : pa) v += c[i].value / pa.size();
                        mid[i].value = std::clamp(v, -1.0, 1.0);
                    }
                    d.panAuto = autoPoints(mid, sr);
                }
                t.sends.push_back(std::move(d));
            }
        L.mix[m.name] = t;
        if (m.has_view) L.view[m.name] = {m.shown, 0};
    }

    for (const auto& t : ptf.plugins())
    {
        std::vector<SessionLayout::Plugin> list;
        for (const auto& p : t.plugins) list.push_back({p.slot, p.name, p.active, p.multi_mono});
        L.plugins.emplace_back(t.track, std::move(list));
    }

    for (const auto& c : ptf.track_comments())
        L.comments.emplace_back(c.track, oneLine(c.comment));

    // Fades and crossfades; ptformat's track is the session channel.
    for (const PTFFormat::fade_t& f : ptf.fades())
    {
        Fade fd;
        fd.cut = f.cut;
        fd.pre = f.cut - f.start;
        fd.length = f.length;
        fd.kind = f.kind;
        fd.in = {f.slope, f.in};
        fd.out = {f.slope, f.out};
        L.fades[f.track].push_back(fd);
    }

    // Tempo and meter. A tempo's BPM counts beats of its beat length
    // (180 half notes, say), converted to quarter notes.
    const auto& tempos = ptf.tempos();
    for (size_t k = 0; k < tempos.size(); ++k)
    {
        const double q = tempos[k].bpm * tempos[k].beat / kPtTicksPerQuarter;
        if (k == 0)
            L.tempo.quarterBpm = q;
        else
            L.tempo.changes.push_back({tempos[k].tick, q});
    }

    L.tempo.unread = ptf.tempos_unread();
    for (const auto& m : ptf.meters())
        L.tempo.meters.push_back({m.tick, m.bar, m.num, m.den});

    // Memory locations. Absolute ones are in samples, Bar|Beat ones in ticks,
    // placed through the tempo map.
    for (const auto& m : ptf.markers())
    {
        if (!m.comment.empty())
            L.markerComments.emplace_back(std::to_string(m.number) + " " + oneLine(m.name), oneLine(m.comment));
        if (m.kind != 1 && m.kind != 2)
        {
            ++L.markersWithoutPosition;
            continue;
        }
        Marker k;
        k.number = m.number;
        k.selection = m.kind == 2;
        k.start = m.absolute ? m.start / sr : L.tempo.seconds((double)m.start);
        k.end = m.absolute ? m.end / sr : L.tempo.seconds((double)m.end);
        k.name = m.name;
        L.markers.push_back(k);
    }
    std::stable_sort(L.markers.begin(), L.markers.end(), [](const Marker& a, const Marker& b) { return a.start < b.start; });

    // Track order and view, from the track list (PT7 and later): it replaces
    // the PT5-9 view read above where it has one.
    for (const auto& t : ptf.tracklist())
    {
        L.order.push_back({t.type, t.name});
        if (t.has_view) L.view[t.name] = {t.shown, t.height};
    }

    return L;
}

int loadSession(PTFFormat& ptf, const std::filesystem::path& session)
{
    // ptformat resamples positions to a target rate; load once to learn the
    // session rate, then again at that rate so everything stays sample-exact.
    int rc = ptf.load(session.string(), 48000);
    if (rc == 0 && ptf.sessionrate() > 0 && ptf.sessionrate() != 48000) rc = ptf.load(session.string(), ptf.sessionrate());
    return rc;
}

const char* loadError(int rc)
{
    switch (rc)
    {
        case -1: return "cannot decrypt session";
        case -2: return "cannot detect Pro Tools version";
        case -3: return "unsupported Pro Tools session version";
        case -4: return "cannot parse session";
        default: return "unknown error";
    }
}
