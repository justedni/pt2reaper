// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tracks.h"

#include "colors.h"
#include "config.h"
#include "items.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>

namespace reaper {

using Placements = std::map<uint16_t, std::vector<const PTFFormat::track_t*>>;

static double dbToGain(double db) { return db <= -144.0 ? 0.0 : std::pow(10.0, db / 20.0); }

// The track's palette colour, or Pro Tools' default for its type. COLOR_NONE
// when colours are not copied.
static uint16_t trackColor(const TrackMix* mix, uint16_t defaultColor, const Options& options)
{
    uint32_t rgb = 0;
    if (!options.copyColors)
        return PTFFormat::COLOR_NONE;
    return mix && ptColorRgb(mix->color, rgb) ? mix->color : defaultColor;
}

static void applyMix(OutTrack& t, const TrackMix* mix)
{
    if (!mix || !mix->valid) return;
    t.volume = dbToGain(mix->volumeDb);
    t.mute = mix->mute;
    t.solo = mix->solo; // solo in place, REAPER's default
}

// Volume and mute envelopes, on the track that holds the fader.
static void applyAutomation(OutTrack& t, const TrackMix* mix, const Options& options)
{
    if (!mix || !options.copyAutomation) return;
    for (const auto& p : mix->volumeAuto)
        t.volumeEnv.push_back({p.seconds, dbToGain(p.value), 0});
    for (const auto& p : mix->muteAuto)
        t.muteEnv.push_back({p.seconds, p.value != 0 ? 0.0 : 1.0, 1});
}

// One channel's pan envelope: REAPER's goes from 1 (left) to -1 (right).
static void applyPanAutomation(OutTrack& t, const TrackMix* mix, size_t channel, const Options& options)
{
    if (!mix || !options.copyAutomation || channel >= mix->panAuto.size()) return;
    for (const auto& p : mix->panAuto[channel])
        t.panEnv.push_back({p.seconds, -p.value, 0});
}

// One Pro Tools audio track: a plain track if mono, otherwise a folder with
// one mono child per channel.
static void emitAudioTrack(const std::string& name, const std::vector<uint16_t>& chans, const Placements& byIndex,
                           const SessionLayout& layout, const TrackMix* mix, uint16_t clipColor, double sr,
                           MediaResolver& media, const Options& options, Stats& st, std::vector<OutTrack>& out)
{
    auto itemsFor = [&](uint16_t ch, OutTrack& t, int channel)
        {
        auto it = byIndex.find(ch);
        if (it == byIndex.end())
            return;
        auto f = layout.fades.find(ch);
        std::vector<ClipPart> parts = visibleParts(it->second, f == layout.fades.end() ? nullptr : &f->second, st);
        std::vector<const PTFFormat::track_t*> ptrs;
        for (const auto& p : parts) ptrs.push_back(&p.t);
        std::vector<ItemFades> fx = fadesFor(ptrs, f == layout.fades.end() ? nullptr : &f->second, st);
        for (size_t i = 0; i < parts.size(); ++i)
            t.items.push_back(audioItem(parts[i].t, sr, media, st, channel, fx[i], parts[i].muted, clipColor,
                                          options.copyClipGain));
    };
    const bool havePans = mix && mix->valid && mix->pans.size() == chans.size();

    if (chans.size() <= 1)
    {
        OutTrack tr;
        tr.name = name;
        applyMix(tr, mix);
        applyAutomation(tr, mix, options);
        if (havePans)
        {
            tr.pan = mix->pans[0];
            applyPanAutomation(tr, mix, 0, options);
        }
        if (!chans.empty())
            itemsFor(chans[0], tr, -1);
        out.push_back(std::move(tr));
        return;
    }

    OutTrack parent;
    parent.name = name;
    parent.folderDepth = 1;
    applyMix(parent, mix); // fader and mute live on the folder, like the PT track
    applyAutomation(parent, mix, options);
    out.push_back(std::move(parent));

    static const char* kStereo[] = {"L", "R"};
    for (size_t c = 0; c < chans.size(); ++c)
    {
        OutTrack ch;
        ch.name = name + "." + (chans.size() == 2 ? std::string(kStereo[c]) : std::to_string(c + 1));
        if (havePans)
        {
            ch.pan = mix->pans[c];
            applyPanAutomation(ch, mix, c, options);
        }
        else if (options.panStereoChildren && chans.size() == 2)
            ch.pan = (c == 0) ? -1.0 : 1.0;
        itemsFor(chans[c], ch, (int)c);
        if (c + 1 == chans.size())
            ch.folderDepth = -1;
        out.push_back(std::move(ch));
    }
}

std::vector<OutTrack> buildTracks(const PTFFormat& ptf, const SessionLayout& layout, double sr,
                                  MediaResolver& media, const Options& options, Stats& st, OutTrack& master)
{
    // Region placements by the session's channel number (one = one mono
    // channel, as in 0x1014; ptformat's index renumbers them).
    Placements byIndex;
    for (const auto& t : ptf.tracks()) byIndex[t.channel].push_back(&t);

    // Audio tracks: name -> channels, in PT order.
    std::vector<std::pair<std::string, std::vector<uint16_t>>> audio;
    std::set<uint16_t> covered;
    for (const auto& name : layout.audioOrder) {
        audio.push_back({name, layout.audioChannels.at(name)});
        covered.insert(audio.back().second.begin(), audio.back().second.end());
    }
    // Fallback (older sessions, or channels the layout missed): consecutive
    // indices sharing a name are one multichannel track.
    std::string prevName;
    int prevIdx = -2;
    bool prevFallback = false;
    for (const auto& [idx, placements] : byIndex) {
        if (covered.count(idx)) { prevFallback = false; continue; }
        const std::string& name = placements.front()->name;
        if (prevFallback && name == prevName && (int)idx == prevIdx + 1)
            audio.back().second.push_back(idx);
        else
            audio.push_back({name, {idx}});
        prevName = name;
        prevIdx = idx;
        prevFallback = true;
    }

    auto mixFor = [&](const std::string& name) -> const TrackMix* {
        auto it = layout.mix.find(name);
        return it == layout.mix.end() ? nullptr : &it->second;
    };

    // Clips without a colour take Pro Tools' default for their track's position.
    std::map<std::string, size_t> position;
    for (const auto& e : layout.order)
        position.emplace(e.name, position.size());
    for (const auto& a : audio)
        position.emplace(a.first, position.size());
    for (const auto& t : ptf.miditracks())
        position.emplace(t.name, position.size());
    auto clipColorFor = [&](const std::string& name) -> uint16_t {
        return options.copyColors ? ptDefaultClipColor(position[name]) : PTFFormat::COLOR_NONE;
    };

    // MIDI tracks with regions, by name.
    std::vector<std::string> midiOrder;
    std::map<std::string, OutTrack> midi;
    {
        std::map<uint16_t, std::vector<const PTFFormat::track_t*>> byMidiIndex;
        for (const auto& t : ptf.miditracks()) byMidiIndex[t.index].push_back(&t);
        for (const auto& [idx, list] : byMidiIndex) {
            const std::string& name = list.front()->name;
            if (!midi.count(name)) midiOrder.push_back(name);
            auto& tr = midi[name];
            tr.name = name;
            for (auto* t : list) tr.items.push_back(midiItem(*t, layout.tempo, st, clipColorFor(name)));
        }
    }

    std::vector<OutTrack> out;

    // Inactive / hidden / height / colour apply to every REAPER track made from
    // one PT track (a folder and its channels). Muting the first one is enough.
    auto applyState = [&](size_t first, const std::string& name, uint16_t defaultColor) {
        if (first >= out.size()) return;
        const TrackMix* mix = mixFor(name);
        auto v = layout.view.find(name);
        const bool inactive = mix && mix->valid && !mix->active;
        if (inactive && options.muteInactiveTracks) out[first].mute = true;
        uint32_t rgb = 0;
        ptColorRgb(trackColor(mix, defaultColor, options), rgb);
        for (size_t i = first; i < out.size(); ++i) {
            out[i].color = rgb;
            out[i].soloDefeat = mix && mix->soloSafe;
            out[i].inactive = inactive;
            out[i].grey = inactive && options.greyInactiveTracks;
            if (v == layout.view.end()) continue;
            if (options.hideHiddenTracks) out[i].hidden = !v->second.shown;
            if (options.copyTrackHeights) out[i].height = v->second.height;
        }
    };

    std::set<std::string> doneAudio, doneMidi;
    std::map<std::string, size_t> head; // PT track -> its first REAPER track
    auto emitAudio = [&](const std::string& name)
    {
        for (const auto& a : audio)
            if (a.first == name && doneAudio.insert(name).second) {
                size_t first = out.size();
                head[name] = first;
                emitAudioTrack(a.first, a.second, byIndex, layout, mixFor(name), clipColorFor(name), sr, media, options, st,
                               out);
                applyState(first, name, kPtDefaultAudioColor);
            }
    };
    auto emitMidi = [&](const std::string& name, bool createEmpty)
    {
        if (doneMidi.count(name)) return;
        auto it = midi.find(name);
        if (it == midi.end() && !createEmpty) return;
        doneMidi.insert(name);
        OutTrack tr = (it != midi.end()) ? std::move(it->second) : OutTrack{};
        tr.name = name;
        applyMix(tr, mixFor(name));
        head[name] = out.size();
        out.push_back(std::move(tr));
        applyState(out.size() - 1, name, kPtDefaultMidiColor);
    };
    // An aux track: an empty track. A stereo one's two pans become their middle.
    auto emitAux = [&](const std::string& name)
    {
        if (head.count(name)) return;
        const TrackMix* mix = mixFor(name);
        OutTrack tr;
        tr.name = name;
        applyMix(tr, mix);
        applyAutomation(tr, mix, options);
        if (mix && mix->valid && mix->pans.size() == 1)
        {
            tr.pan = mix->pans[0];
            applyPanAutomation(tr, mix, 0, options);
        }
        else if (mix && mix->valid && mix->pans.size() == 2)
            tr.pan = (mix->pans[0] + mix->pans[1]) / 2;
        head[name] = out.size();
        out.push_back(std::move(tr));
        applyState(out.size() - 1, name, kPtDefaultAuxColor);
    };
    auto emitMaster = [&](const std::string& name)
    {
        if (!master.name.empty()) return;
        const TrackMix* mix = mixFor(name);
        master.name = name;
        applyMix(master, mix);
        applyAutomation(master, mix, options);
    };

    // Session order when known (audio and MIDI interleaved as in Pro Tools).
    for (const auto& e : layout.order) {
        if (e.type == 0) emitAudio(e.name);
        else if (e.type == 1) emitMidi(e.name, true);  // MIDI track
        else if (e.type == 2) emitAux(e.name);
        else if (e.type == 5) emitMaster(e.name);
        else if (e.type == 7) emitMidi(e.name, false); // instrument track, only if it holds MIDI
    }
    // Tracks missing from the session list are leftovers Pro Tools no longer shows
    if (layout.order.empty()) {
        for (const auto& a : audio) emitAudio(a.first);
        for (const auto& m : midiOrder) emitMidi(m, false);
    } else {
        for (const auto& a : audio)
            if (!doneAudio.count(a.first)) st.dropped.insert(a.first);
        for (const auto& m : midiOrder)
            if (!doneMidi.count(m)) st.dropped.insert(m);
    }

    if (options.swsTrackNotes)
    {
        for (const auto& [name, comment] : layout.comments)
        {
            auto h = head.find(name);
            if (h != head.end())
                out[h->second].comment = comment;
            else if (name == master.name)
                master.comment = comment;
        }
    }

    // Routing: an output to a bus feeds the aux tracks listening to it instead
    // of the master, and sends feed them too.
    if (options.copyRouting)
    {
        std::map<uint16_t, std::vector<size_t>> listeners;
        for (const auto& e : layout.order)
        {
            const TrackMix* mix = mixFor(e.name);
            auto h = head.find(e.name);
            if (e.type == 2 && mix && mix->input != kNoPath && h != head.end())
                listeners[mix->input].push_back(h->second);
        }
        for (const auto& [name, src] : head)
        {
            const TrackMix* mix = mixFor(name);
            if (!mix) continue;
            auto to = listeners.find(mix->output);
            if (mix->output != kNoPath && to != listeners.end())
                for (size_t dst : to->second)
                    if (dst != src)
                    {
                        out[dst].receives.push_back({src, 1.0, 0.0, false});
                        if (out[src].mainSend) ++st.routedOutputs;
                        out[src].mainSend = false;
                    }
            for (const auto& s : mix->sends)
            {
                bool sent = false;
                auto d = listeners.find(s.path);
                if (d != listeners.end())
                    for (size_t dst : d->second)
                        if (dst != src)
                        {
                            OutTrack::Receive r{src, dbToGain(s.volumeDb), s.pan, s.mute, s.preFader, {}, {}, {}};
                            if (options.copyAutomation)
                            {
                                for (const auto& p : s.volumeAuto)
                                    r.volumeEnv.push_back({p.seconds, dbToGain(p.value), 0});
                                for (const auto& p : s.panAuto)
                                    r.panEnv.push_back({p.seconds, -p.value, 0});
                                for (const auto& p : s.muteAuto)
                                    r.muteEnv.push_back({p.seconds, p.value != 0 ? 0.0 : 1.0, 1});
                            }
                            out[dst].receives.push_back(std::move(r));
                            sent = true;
                        }
                ++(sent ? st.sends : st.unroutedSends);
            }
        }
        for (auto& t : out)
            std::sort(t.receives.begin(), t.receives.end(),
                      [](const OutTrack::Receive& a, const OutTrack::Receive& b) { return a.source < b.source; });
    }
    return out;
}

} // namespace reaper
