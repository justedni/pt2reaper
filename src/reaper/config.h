// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// REAPER conversion settings.

namespace reaper {

// Overwrite an existing .RPP next to the session. Off by default so that a
// project you've already started working on in REAPER is never clobbered.
inline constexpr bool kOverwriteExistingRpp = false;

// Suffix added to the session name: "MySong.ptx" -> "MySong.RPP".
inline constexpr const char* kRppSuffix = "";

// REAPER MIDI resolution written to the RPP.
inline constexpr int kRppPpq = 960;

// Options the user can change, per conversion.
struct Options
{
    // Multichannel tracks (stereo, 5.1...) are stored by Pro Tools as one mono
    // file per channel. They become a REAPER folder track (the "bus" you mix
    // with) containing one mono child track per channel. When the session has
    // no pans for a stereo pair, its children are panned hard left / hard right.
    bool panStereoChildren = true;

    // Inactive Pro Tools tracks make no sound. REAPER has no equivalent, so
    // they are muted and drawn in grey.
    bool muteInactiveTracks = true;
    bool greyInactiveTracks = true;

    // Hide tracks that are hidden in Pro Tools, and copy the track heights
    // (Pro Tools pixels: mini 23, small 43, medium 97...).
    bool hideHiddenTracks = true;
    bool copyTrackHeights = true;

    // Copy the track and clip colours. Tracks without a colour get Pro Tools'
    // default one for their type, clips without one Pro Tools' default for
    // their track's position in the session.
    bool copyColors = true;

    // Copy the volume, pan and mute automation of audio tracks as track
    // envelopes.
    bool copyAutomation = true;

    // Copy clip gain (Pro Tools 10 and later) as the item's take volume
    // envelope.
    bool copyClipGain = true;

    // Copy sends, and outputs routed to a bus, to the aux tracks listening to
    // that bus (Pro Tools 7 and later), pre- or post-fader.
    bool copyRouting = true;

    // Also save track comments as track notes for the SWS extension. Without
    // SWS, REAPER warns about them when it opens the project.
    bool swsTrackNotes = false;

    // Convert the Sound Designer II files the session uses, to WAV files
    // in kSd2Folder. Off, the project refers to the SD2 files.
    bool convertSd2 = false;
    // With it, also convert the other SD2 files in their folders, which no
    // clip uses.
    bool convertUnusedSd2 = false;
};

} // namespace reaper
