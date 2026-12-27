// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "items.h"

#include "colors.h"
#include "config.h"
#include "rpp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <vector>

namespace reaper {

int fadeShape(const FadeCurve& c)
{
    if (c.shape.type == 1)
        return 5; // S-Curve
    if (c.shape.type == 2 && c.shape.preset >= -3 && c.shape.preset <= 3)
    {
        static const int presets[7] = {3, 3, 1, 0, 2, 4, 4};
        return presets[c.shape.preset + 3];
    }
    return c.slope == 2 ? 0 : 1; // Standard (or unknown): Equal Gain is linear
}

static std::string itemColor(const PTFFormat::track_t& t, uint16_t defaultColor)
{
    uint32_t rgb = 0;
    if (defaultColor == PTFFormat::COLOR_NONE)
        return std::string();
    if (!ptClipRgb(t.color, rgb) && !ptClipRgb(defaultColor, rgb))
        return std::string();
    return "      COLOR " + std::to_string(rppColor(rgb)) + " R\n";
}

// Clip gain as the take's volume envelope (gain), from the item's start. Points
// keep their place in the audio, also those before the start of a trimmed clip.
static std::string clipGain(const PTFFormat::region_t& r, double sr, int64_t extendStart, bool copy)
{
    if (!copy || r.gain.empty() || (r.gain.size() == 1 && r.gain.front().value == 0.0))
        return std::string();
    std::ostringstream o;
    o << "      <VOLENV\n"
      << "        EGUID " << newGuid() << "\n"
      << "        ACT 1 -1\n"
      << "        VIS 1 1 1\n"
      << "        LANEHEIGHT 0 0\n"
      << "        ARM 0\n"
      << "        DEFSHAPE 0 -1 -1\n";
    for (const auto& p : r.gain)
        o << "        PT " << fmtSeconds((r.gain_anchor + (int64_t)p.pos - r.sampleoffset + extendStart) / sr) << " " << fmtSeconds(std::pow(10.0, p.value / 20.0)) << " 0\n";
    o << "      >\n";
    return o.str();
}

static std::string sourceTypeFor(const std::string& file)
{
    std::string ext = toLower(pathToUtf8(utf8ToPath(file).extension()));
    if (ext == ".mp3") return "MP3";
    if (ext == ".flac") return "FLAC";
    if (ext == ".ogg") return "VORBIS";
    return "WAVE"; // REAPER's WAVE source also reads AIFF / BWF / RF64
}

std::string audioItem(const PTFFormat::track_t& t, double sr, MediaResolver& media, Stats& st, int channel,
                      const ItemFades& fx, bool muted, uint16_t defaultColor, bool copyGain)
{
    const auto& r = t.reg;
    std::string file = media.resolve(r.wave.filename);
    int chanMode = 0; // REAPER: 3 = left channel only, 4 = right channel only
    if (file.empty())
    {
        st.missing.insert(r.wave.filename);
        file = "Audio Files/" + r.wave.filename; // REAPER will offer to locate it
    }
    else
    {
        switch (media.sd2(file, r.wave.filename))
        {
            case MediaResolver::Sd2::Converted: st.sd2Converted.insert(file); break;
            case MediaResolver::Sd2::Kept: st.sd2Kept.insert(file); break;
            case MediaResolver::Sd2::Failed: st.sd2Failed.insert(file); break;
            case MediaResolver::Sd2::None: break;
        }
        if (channel >= 0)
        {
            int n = media.channels(file);
            if (n == 2 && channel < 2) chanMode = 3 + channel;
            else if (n > 2) st.multichannelFiles.insert(file);
        }
    }
    std::ostringstream o;
    o << "    <ITEM\n"
      << "      POSITION " << fmtSeconds((r.startpos - fx.extendStart) / sr) << "\n"
      << "      LENGTH " << fmtSeconds((r.length + fx.extendStart + fx.extendEnd) / sr) << "\n"
      << "      SOFFS " << fmtSeconds((r.sampleoffset - fx.extendStart) / sr) << "\n"
      << "      FADEIN " << fadeShape(fx.inCurve) << " " << fmtSeconds(fx.fadeIn / sr) << " 0 1 0 0 0\n"
      << "      FADEOUT " << fadeShape(fx.outCurve) << " " << fmtSeconds(fx.fadeOut / sr) << " 0 1 0 0 0\n"
      << "      LOOP 0\n";
    if (muted)
        o << "      MUTE 1 0\n";
    if (chanMode)
        o << "      CHANMODE " << chanMode << "\n";
    o << itemColor(t, defaultColor);
    o << "      IGUID " << newGuid() << "\n"
      << "      NAME " << rppQuote(r.name) << "\n"
      << "      <SOURCE " << sourceTypeFor(file) << "\n"
      << "        FILE " << rppQuote(file) << "\n"
      << "      >\n"
      << clipGain(r, sr, fx.extendStart, copyGain)
      << "    >\n";
    ++st.audioItems;
    st.mutedClips += muted ? 1 : 0;
    return o.str();
}

std::string midiItem(const PTFFormat::track_t& t, const TempoMap& tempo, Stats& st, uint16_t defaultColor)
{
    const auto& r = t.reg;
    // Region placement in PT ticks, through the session's tempo map.
    const double pos = tempo.seconds((double)r.startpos);
    const double len = tempo.seconds((double)(r.startpos + r.length)) - pos;
    const double tickScale = kRppPpq / kPtTicksPerQuarter;

    struct Ev { int64_t tick; int order; uint8_t status, d1, d2; };
    std::vector<Ev> evs;
    for (const auto& n : r.midi) {
        int64_t on = (int64_t)std::llround(n.pos * tickScale);
        int64_t off = (int64_t)std::llround((n.pos + n.length) * tickScale);
        if (off <= on) off = on + 1;
        evs.push_back({on, 1, 0x90, n.note, (uint8_t)std::max<int>(1, n.velocity)});
        evs.push_back({off, 0, 0x80, n.note, 0});
    }
    // Pitch bend starts centred, as Pro Tools shows it: a centre event at the
    // clip's start, unless one is already there
    int64_t firstBend = -1;
    for (const auto& c : r.midi_cc)
        if (c.type == 1 && (firstBend < 0 || (int64_t)c.pos < firstBend))
            firstBend = (int64_t)c.pos;
    if (firstBend > 0)
        evs.push_back({0, -1, 0xE0, 0x00, 0x40});
    // Controllers (volume, sustain...), pitch bend, program changes and
    // aftertouch, before the notes that share their tick
    for (const auto& c : r.midi_cc)
    {
        const int64_t tick = (int64_t)std::llround(c.pos * tickScale);
        const uint8_t v = (uint8_t)std::clamp<int32_t>(c.value, 0, 127);
        if (c.type == 1)
        {
            const int bend = std::clamp<int32_t>(c.value + 8192, 0, 16383);
            evs.push_back({tick, -1, 0xE0, (uint8_t)(bend & 0x7F), (uint8_t)(bend >> 7)});
        }
        else if (c.type == 2)
            evs.push_back({tick, -1, 0xB0, c.controller, v});
        else if (c.type == 3)
            evs.push_back({tick, -1, 0xC0, v, 0});
        else if (c.type == 4)
            evs.push_back({tick, -1, 0xD0, v, 0});
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) {
        return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; // then note-offs, then note-ons
    });

    std::ostringstream o;
    o << "    <ITEM\n"
      << "      POSITION " << fmtSeconds(pos) << "\n"
      << "      LENGTH " << fmtSeconds(len) << "\n"
      << "      LOOP 0\n"
      << itemColor(t, defaultColor)
      << "      IGUID " << newGuid() << "\n"
      << "      NAME " << rppQuote(r.name) << "\n"
      << "      <SOURCE MIDI\n"
      << "        HASDATA 1 " << kRppPpq << " QN\n";
    int64_t last = 0;
    char buf[64];
    for (const auto& e : evs) {
        std::snprintf(buf, sizeof buf, "        E %lld %02x %02x %02x\n",
                      (long long)(e.tick - last), e.status, e.d1, e.d2);
        o << buf;
        last = e.tick;
    }
    // Terminating event fixes the source length to the region length.
    int64_t endTick = (int64_t)std::llround(r.length * tickScale);
    std::snprintf(buf, sizeof buf, "        E %lld b0 7b 00\n", (long long)std::max<int64_t>(0, endTick - last));
    o << buf << "      >\n    >\n";
    ++st.midiItems;
    return o.str();
}

} // namespace reaper
