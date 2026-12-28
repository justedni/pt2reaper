// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "convert.h"

#include "rpp.h"
#include "tracks.h"

#include "finder.h"
#include "media.h"
#include "sd2.h"
#include "session.h"

#include <fstream>
#include <set>
#include <vector>

namespace reaper {

namespace fs = std::filesystem;

static fs::path rppFor(const fs::path& session)
{
    return session.parent_path() / utf8ToPath(pathToUtf8(sessionName(session)) + kRppSuffix + ".RPP");
}

static std::unordered_map<std::string, int64_t> fileLengths(const PTFFormat& ptf)
{
    std::unordered_map<std::string, int64_t> lengths;
    for (const auto& w : ptf.audiofiles())
        lengths[w.filename] = w.length;
    return lengths;
}

Sd2Scan scanSd2(const fs::path& session)
{
    Sd2Scan scan;
    PTFFormat ptf;
    std::error_code ec;
    if ((!kOverwriteExistingRpp && fs::exists(rppFor(session), ec)) || loadSession(ptf, session) != 0)
        return scan;
    MediaResolver media(session.parent_path(), (int)ptf.sessionrate());
    media.setLengths(fileLengths(ptf));
    std::set<std::string> seen;
    for (const auto& t : ptf.tracks())
    {
        const std::string rel = media.resolve(t.reg.wave.filename);
        if (rel.empty() || !seen.insert(rel).second)
            continue;
        if (const uintmax_t size = media.sd2WavSize(rel, t.reg.wave.filename))
        {
            ++scan.files;
            scan.bytes += size;
        }
    }
    for (const auto& u : media.unusedSd2())
    {
        const uintmax_t size = fs::file_size(session.parent_path() / utf8ToPath(u.first), ec);
        ++scan.unusedFiles;
        scan.unusedBytes += ec ? 0 : 44 + size + (size & 1);
    }
    return scan;
}

// Track or marker comments, for the project notes
static std::string commentNotes(const std::string& title, const std::vector<std::pair<std::string, std::string>>& comments)
{
    if (comments.empty())
        return {};
    std::string s = title + "\n\n";
    for (const auto& [name, comment] : comments)
        s += name + ": " + comment + "\n";
    return s;
}

// The inserts of each track, for the project notes
static std::string pluginNotes(const SessionLayout& layout)
{
    if (layout.plugins.empty())
        return {};
    std::string s = "Pro Tools plugins, by insert slot:\n";
    for (const auto& [track, list] : layout.plugins)
    {
        s += "\n" + track + "\n";
        for (const auto& p : list)
            s += "  " + std::string(1, (char)('A' + p.slot)) + "  " + p.name + (p.multiMono ? " (multi-mono)" : "")
               + (p.active ? "" : " (inactive)") + "\n";
    }
    return s;
}

Result convert(const fs::path& session, const Options& options)
{
    Result r;
    r.session = session;
    r.rpp = rppFor(session);

    std::error_code ec;
    if (!kOverwriteExistingRpp && fs::exists(r.rpp, ec))
    {
        r.status = Result::Status::AlreadyExists;
        return r;
    }

    PTFFormat ptf;
    r.loadError = loadSession(ptf, session);
    if (r.loadError != 0)
    {
        r.status = Result::Status::LoadFailed;
        return r;
    }

    r.ptVersion = ptf.version();
    r.sampleRate = ptf.sessionrate() > 0 ? ptf.sessionrate() : 48000;
    MediaResolver media(session.parent_path(), (int)r.sampleRate, options.convertSd2);
    media.setLengths(fileLengths(ptf));

    SessionLayout layout = readLayout(ptf);
    OutTrack master;
    std::vector<OutTrack> tracks = buildTracks(ptf, layout, (double)r.sampleRate, media, options, r.stats, master);
    if (options.convertSd2 && options.convertUnusedSd2)
    {
        for (auto [rel, f] : media.unusedSd2())
        {
            const std::string src = rel;
            if (media.convertSd2(rel, f) == MediaResolver::Sd2::Converted)
                r.stats.sd2Unused.insert(rel);
            else
                r.stats.sd2Failed.insert(src);
        }
    }

    std::ofstream f(r.rpp, std::ios::binary);
    if (!f)
    {
        r.status = Result::Status::WriteFailed;
        return r;
    }
    std::string notes;
    for (const std::string& part : {commentNotes("Pro Tools track comments:", layout.comments),
                                    commentNotes("Pro Tools marker comments:", layout.markerComments), pluginNotes(layout)})
    {
        if (!notes.empty() && !part.empty())
            notes += "\n";
        notes += part;
    }
    f << renderRpp(tracks, master, r.sampleRate, layout.tempo, layout.markers, notes);
    f.close();

    r.status = Result::Status::Converted;
    r.tracks = tracks.size();
    for (const auto& t : tracks)
    {
        r.mutedTracks += t.mute ? 1 : 0;
        r.inactiveTracks += t.inactive ? 1 : 0;
        r.hiddenTracks += t.hidden ? 1 : 0;
    }
    r.mixerFound = !layout.mix.empty();
    r.tempoChanges = layout.tempo.changes.size();
    r.tempoUnread = layout.tempo.unread;
    for (const auto& m : layout.markers)
    {
        r.regions += m.selection ? 1 : 0;
        r.markers += m.selection ? 0 : 1;
    }
    r.markersWithoutPosition = layout.markersWithoutPosition;
    r.markerComments = layout.markerComments.size();
    r.trackComments = layout.comments.size();
    r.swsTrackNotes = options.swsTrackNotes;
    r.pluginTracks = layout.plugins.size();
    for (const auto& p : layout.plugins)
        r.plugins += p.second.size();
    return r;
}

std::string summary(const Result& r)
{
    using std::to_string;
    const Stats& st = r.stats;
    std::string s;

    switch (r.status)
    {
        case Result::Status::AlreadyExists:
            return "  skipped: " + pathToUtf8(r.rpp.filename()) + " already exists\n\n";
        case Result::Status::LoadFailed:
            return "  error: " + std::string(loadError(r.loadError)) + " (code " + to_string(r.loadError) + ")\n\n";
        case Result::Status::WriteFailed:
            return "  error: cannot write " + pathToUtf8(r.rpp) + "\n\n";
        case Result::Status::Converted:
            break;
    }

    s += "  Pro Tools " + to_string(r.ptVersion) + ", " + to_string(r.sampleRate) + " Hz -> " + pathToUtf8(r.rpp.filename()) + "\n";
    s += "  " + to_string(r.tracks) + " tracks (" + to_string(r.mutedTracks) + " muted, " + to_string(r.inactiveTracks) + " inactive, "
       + to_string(r.hiddenTracks) + " hidden), " + to_string(st.audioItems) + " audio items, " + to_string(st.midiItems) + " MIDI items"
       + (r.mixerFound ? "" : ", no mixer state found") + "\n";

    if (st.fades || st.crossfades || st.skippedFades)
    {
        s += "  " + to_string(st.crossfades) + " crossfades, " + to_string(st.fades) + " fades";
        if (st.skippedFades)
            s += ", " + to_string(st.skippedFades) + " unusual fade(s) skipped";
        s += "\n";
    }

    if (r.tempoChanges || r.tempoUnread)
    {
        s += "  " + to_string(r.tempoChanges) + " tempo change(s)";
        if (r.tempoUnread)
            s += ", " + to_string(r.tempoUnread) + " tempo entr(ies) not understood, left out";
        s += "\n";
    }

    if (r.markers || r.regions || r.markersWithoutPosition)
    {
        s += "  " + to_string(r.markers) + " marker(s), " + to_string(r.regions) + " region(s)";
        if (r.markersWithoutPosition)
            s += ", " + to_string(r.markersWithoutPosition) + " memory location(s) without a position skipped";
        if (r.markerComments)
            s += ", " + to_string(r.markerComments) + " comment(s) listed in the project notes";
        s += "\n";
    }

    if (r.trackComments)
        s += "  " + to_string(r.trackComments) + " track comment(s), listed in the project notes"
           + (r.swsTrackNotes ? " and saved as SWS track notes" : "") + "\n";

    if (r.plugins)
        s += "  " + to_string(r.plugins) + " plugin(s) on " + to_string(r.pluginTracks)
           + " track(s), listed in the project notes\n";

    if (st.hiddenClips)
        s += "  " + to_string(st.hiddenClips) + " clip(s) partly hidden under other clips, trimmed as Pro Tools plays them\n";
    if (st.mutedClips)
        s += "  " + to_string(st.mutedClips) + " muted clip(s), muted in REAPER too\n";
    if (st.sends || st.routedOutputs || st.unroutedSends)
    {
        s += "  " + to_string(st.sends) + " send(s), " + to_string(st.routedOutputs) + " output(s) routed to aux tracks";
        if (st.unroutedSends)
            s += ", " + to_string(st.unroutedSends) + " send(s) to an output no aux track listens to, skipped";
        s += "\n";
    }

    if (!st.dropped.empty())
    {
        s += "  " + to_string(st.dropped.size()) + " track(s) not in the session's track list, skipped:\n";
        for (const auto& d : st.dropped)
            s += "    " + d + "\n";
    }

    if (!st.multichannelFiles.empty())
    {
        s += "  " + to_string(st.multichannelFiles.size()) + " file(s) with more than 2 channels play whole on each channel track:\n";
        for (const auto& m : st.multichannelFiles)
            s += "    " + m + "\n";
    }

    if (!st.sd2Converted.empty())
        s += "  " + to_string(st.sd2Converted.size()) + " Sound Designer II file(s) converted to WAV in \"" + kSd2Folder + "\"\n";
    if (!st.sd2Unused.empty())
        s += "  " + to_string(st.sd2Unused.size()) + " unused Sound Designer II file(s) also converted to WAV\n";
    if (!st.sd2Kept.empty())
    {
        s += "  " + to_string(st.sd2Kept.size()) + " Sound Designer II file(s), which REAPER can't play. To convert them to WAV, "
             "remove the RPP and convert again with SD2 conversion on (--convert-sd2):\n";
        for (const auto& m : st.sd2Kept)
            s += "    " + m + "\n";
    }
    if (!st.sd2Failed.empty())
    {
        s += "  " + to_string(st.sd2Failed.size()) + " Sound Designer II file(s) could not be converted to WAV:\n";
        for (const auto& m : st.sd2Failed)
            s += "    " + m + "\n";
    }

    if (!st.missing.empty())
    {
        s += "  " + to_string(st.missing.size()) + " audio file(s) not found (REAPER will ask to locate them):\n";
        for (const auto& m : st.missing)
            s += "    " + m + "\n";
    }

    s += "\n";
    return s;
}

} // namespace reaper
