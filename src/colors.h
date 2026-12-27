// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Pro Tools colours: a track or clip stores a position in Pro Tools' colour
// palette (3 rows of 23 swatches), or PTFFormat::COLOR_NONE when it uses the
// default colour.

#include <cstddef>
#include <cstdint>

// The colours Pro Tools draws for tracks without a colour of their own.
inline constexpr uint16_t kPtDefaultAudioColor = 94; // row 3, column 22
inline constexpr uint16_t kPtDefaultMidiColor = 75;  // row 3, column 3
inline constexpr uint16_t kPtDefaultAuxColor = 86;   // row 3, column 14

// The palette colour as 0xRRGGBB, as Pro Tools draws it with the palette's
// Saturation and Brightness sliders in their default position. False when the
// value is not a palette colour (not set, or not understood).
bool ptColorRgb(uint16_t color, uint32_t& rgb);

// The colour of a clip without one of its own, by its track's position in the
// session (from 0). Pro Tools picks it this way, whatever the track's colour.
uint16_t ptDefaultClipColor(size_t position);

// The colour Pro Tools fills a clip with: the palette colour's hue, lighter.
bool ptClipRgb(uint16_t color, uint32_t& rgb);
