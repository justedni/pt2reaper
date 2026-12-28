// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rpp.h"

#include "config.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <random>
#include <sstream>

namespace reaper {

std::string rppQuote(const std::string& s)
{
    if (s.find('"') == std::string::npos) return "\"" + s + "\"";
    if (s.find('\'') == std::string::npos) return "'" + s + "'";
    if (s.find('`') == std::string::npos) return "`" + s + "`";
    std::string t = s;
    std::replace(t.begin(), t.end(), '`', '\'');
    return "`" + t + "`";
}

std::string newGuid()
{
    static std::mt19937_64 rng{std::random_device{}()};
    uint64_t a = rng(), b = rng();
    char buf[64];
    std::snprintf(buf, sizeof buf, "{%08X-%04X-%04X-%04X-%012llX}",
                  (unsigned)(a >> 32), (unsigned)((a >> 16) & 0xFFFF), (unsigned)(a & 0xFFFF),
                  (unsigned)(b >> 48), (unsigned long long)(b & 0xFFFFFFFFFFFFULL));
    return buf;
}

std::string fmtSeconds(double v)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.14g", v);
    return buf;
}

uint32_t rppColor(uint32_t rgb)
{
#ifdef _WIN32
    rgb = (rgb & 0x00FF00) | (rgb >> 16 & 0xFF) | (rgb & 0xFF) << 16; // Windows: 0xBBGGRR
#endif
    return rgb | 0x1000000;
}

static void writeEnvelope(std::ostringstream& o, const char* tag, const std::vector<EnvPoint>& points,
                          const std::string& indent = "    ")
{
    if (points.empty())
        return;
    o << indent << "<" << tag << "\n"
      << indent << "  EGUID " << newGuid() << "\n"
      << indent << "  ACT 1 -1\n"
      << indent << "  VIS 1 1 1\n"
      << indent << "  LANEHEIGHT 0 0\n"
      << indent << "  ARM 0\n"
      << indent << "  DEFSHAPE 0 -1 -1\n";
    for (const auto& p : points)
        o << indent << "  PT " << fmtSeconds(p.seconds) << " " << fmtSeconds(p.value) << " " << p.shape << "\n";
    o << indent << ">\n";
}

std::string renderRpp(const std::vector<OutTrack>& tracks, const OutTrack& master, int64_t sr, const TempoMap& tempo,
                      const std::vector<Marker>& markers, const std::string& notes)
{
    const double bpm = tempo.quarterBpm > 0 ? tempo.quarterBpm : kMidiTempoBpm;
    std::ostringstream o;
    o << "<REAPER_PROJECT 0.1 \"7.0\" 0\n"
      << "  SAMPLERATE " << sr << " 1 0\n";
    if (!master.name.empty())
    {
        // Field 1: the master shown in the track list, when it has automation
        if (!master.volumeEnv.empty())
            o << "  MASTERTRACKVIEW 1 0.6667 0.5 0.5 0 0 0 0 0 0 0 0 0 0 0\n";
        o << "  MASTER_VOLUME " << fmtSeconds(master.volume) << " 0 -1 -1 1\n";
        writeEnvelope(o, "MASTERVOLENV2", master.volumeEnv, "  ");
    }
    o
      << "  TEMPO " << fmtSeconds(bpm) << " "
      << (tempo.meters.empty() ? 4 : tempo.meters[0].num) << " "
      << (tempo.meters.empty() ? 4 : tempo.meters[0].den) << "\n";
    // Tempo and meter changes: square (stepped) tempo envelope points; a
    // meter change carries its time signature (numerator | denominator << 16).
    if (tempo.meters.size() > 1 || !tempo.changes.empty())
    {
        std::map<int64_t, const TempoMap::Meter*> at;
        for (const auto& c : tempo.changes)
            at[c.tick] = nullptr;
        for (const auto& m : tempo.meters)
            at[m.tick] = &m;
        if (!at.count(0)) at[0] = nullptr;
        o << "  <TEMPOENVEX\n"
          << "    ACT 1 -1\n"
          << "    VIS 1 0 1\n";
        for (const auto& [tick, m] : at)
        {
            o << "    PT " << fmtSeconds(tempo.seconds((double)tick)) << " " << fmtSeconds(tempo.bpmAt(tick)) << " 1";
            if (m) o << " " << (m->num | m->den << 16) << " 0 1";
            o << "\n";
        }
        o << "  >\n";
    }
    // Project notes: each line after a "|"
    if (!notes.empty())
    {
        o << "  <NOTES 0 2\n";
        std::istringstream in(notes);
        for (std::string line; std::getline(in, line);)
            o << "    |" << line << "\n";
        o << "  >\n";
    }
    // Markers keep their Pro Tools number. A selection becomes a region: its
    // start, then its end with an empty name (flag 1 = region).
    for (const auto& m : markers)
    {
        o << "  MARKER " << m.number << " " << fmtSeconds(m.start) << " " << rppQuote(m.name) << " " << (m.selection ? 1 : 0) << "\n";
        if (m.selection)
            o << "  MARKER " << m.number << " " << fmtSeconds(m.end) << " \"\" 1\n";
    }
    // Track comments, as the SWS extension's track notes. It finds a track by its
    // GUID, all zeros for the master.
    std::string trackNotes;
    auto addTrackNote = [&](const std::string& guid, const std::string& comment)
    {
        if (!comment.empty())
            trackNotes += "    <S&M_TRACKNOTES " + guid + "\n      |" + comment + "\n    >\n";
    };
    addTrackNote("{00000000-0000-0000-0000-000000000000}", master.comment);
    for (const auto& t : tracks)
    {
        const std::string guid = newGuid();
        addTrackNote(guid, t.comment);
        int isbusA = 0, isbusB = 0;
        if (t.folderDepth == 1)
        {
            isbusA = 1;
            isbusB = 1;
        }
        else if (t.folderDepth == -1)
        {
            isbusA = 2;
            isbusB = -1;
        }
        o << "  <TRACK " << guid << "\n"
          << "    NAME " << rppQuote(t.name) << "\n";
        // Grey is the same in REAPER's RGB and BGR color orders; 0x1000000 = custom color.
        if (t.grey)
            o << "    PEAKCOL " << rppColor(0x808080) << "\n";
        else if (t.color)
            o << "    PEAKCOL " << rppColor(t.color) << "\n";
        o << "    VOLPAN " << fmtSeconds(t.volume) << " " << fmtSeconds(t.pan) << " -1 -1 1\n"
          << "    MUTESOLO " << (t.mute ? 1 : 0) << " " << (t.solo ? 2 : 0) << " " << (t.soloDefeat ? 1 : 0) << "\n"
          << "    ISBUS " << isbusA << " " << isbusB << "\n";
        // Field 1 = shown in mixer, field 4 = shown in track list.
        if (t.hidden)
            o << "    SHOWINMIX 0 0.6667 0.5 0 0.5 0 0 0\n";
        if (t.height > 0)
            o << "    TRACKHEIGHT " << t.height << " 0\n";
        o << "    NCHAN 2\n"
          << "    TRACKID " << guid << "\n";
        if (!t.mainSend)
            o << "    MAINSEND 0 0\n";
        // Mode 0 post-fader, 3 pre-fader (post-FX); channels 1-2 to 1-2. A
        // send's envelopes follow its line.
        for (const auto& r : t.receives)
        {
            o << "    AUXRECV " << r.source << " " << (r.preFader ? 3 : 0) << " " << fmtSeconds(r.volume) << " "
              << fmtSeconds(r.pan) << " " << (r.mute ? 1 : 0) << " 0 0 0 0 -1:U 0 -1 ''\n";
            writeEnvelope(o, "AUXVOLENV", r.volumeEnv);
            writeEnvelope(o, "AUXPANENV", r.panEnv);
            writeEnvelope(o, "AUXMUTEENV", r.muteEnv);
        }
        writeEnvelope(o, "VOLENV2", t.volumeEnv);
        writeEnvelope(o, "PANENV2", t.panEnv);
        writeEnvelope(o, "MUTEENV", t.muteEnv);
        for (const auto& it : t.items)
            o << it;
        o << "  >\n";
    }
    if (!trackNotes.empty())
        o << "  <EXTENSIONS\n" << trackNotes << "  >\n";
    o << ">\n";
    return o.str();
}

} // namespace reaper
