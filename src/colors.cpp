// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "colors.h"

#include <algorithm>
#include <cmath>
#include <iterator>

// Stored value: 25 + 24 * row + column. The 24th slot of each row is unused.
static constexpr uint16_t kFirst = 25;
static constexpr int kRowSlots = 24;
static constexpr int kRows = 3;

static constexpr uint32_t kPalette[kRows][kRowSlots] = {
    {0x2C00FC, 0x5600FC, 0x8800FC, 0xBF00FC, 0xBE00C0, 0xBD0088, 0xBD0054, 0xBC000D, 0xBD1E0D, 0xBD520E, 0xBE8911, 0xC0C514,
     0x89C511, 0x57C610, 0x2EC60F, 0x1CC60E, 0x1EC654, 0x20C488, 0x23C3C1, 0x27C1FD, 0x2184FC, 0x1C4AFC, 0x1900FC, 0},
    {0x1E00A3, 0x3700A3, 0x5500A3, 0x7400A4, 0x7C0089, 0x7B0066, 0x7A0046, 0x7A000B, 0x7A120B, 0x7A310C, 0x7B510D, 0x898010,
     0x66800E, 0x48800D, 0x2D800C, 0x18800C, 0x158033, 0x167F51, 0x1A8C7E, 0x1D8DA4, 0x1969A4, 0x1646A3, 0x1423A3, 0},
    {0x14005F, 0x21005F, 0x31005F, 0x41005F, 0x4B0057, 0x470042, 0x470031, 0x47000B, 0x470C0B, 0x471C0B, 0x472C0C, 0x574D0F,
     0x424A0C, 0x324A0C, 0x234A0C, 0x154B0B, 0x0F4A1D, 0x0F4A2C, 0x14594C, 0x16595F, 0x14475F, 0x13355F, 0x11225F, 0},
};

bool ptColorRgb(uint16_t color, uint32_t& rgb)
{
    if (color < kFirst)
        return false;
    const int i = color - kFirst;
    const int row = i / kRowSlots;
    const int column = i % kRowSlots;
    if (row >= kRows || column == kRowSlots - 1)
        return false;
    rgb = kPalette[row][column];
    return true;
}

// Read on Pro Tools 10: 16 colours, then the same again from the 17th track.
static constexpr uint16_t kDefaultClipColors[] = {
    25 + 48 + 20, // row 3, column 21
    25 + 48 + 14, // row 3, column 15
    25 + 48 + 2,  // row 3, column 3
    25 + 24 + 8,  // row 2, column 9
    25 + 48 + 17, // row 3, column 18
    25 + 48 + 11, // row 3, column 12
    25 + 48 + 0,  // row 3, column 1
    25 + 48 + 5,  // row 3, column 6
    25 + 48 + 21, // row 3, column 22
    25 + 48 + 8,  // row 3, column 9
    25 + 24 + 2,  // row 2, column 3
    25 + 24 + 16, // row 2, column 17
    25 + 24 + 5,  // row 2, column 6
    25 + 24 + 20, // row 2, column 21
    25 + 24 + 11, // row 2, column 12
    25 + 24 + 17, // row 2, column 18
};

uint16_t ptDefaultClipColor(size_t position)
{
    return kDefaultClipColors[position % std::size(kDefaultClipColors)];
}

// Measured on Pro Tools 10 screenshots: the clip body keeps the swatch's hue,
// at a lightness of 0.70 and a saturation of 0.41 (HLS), within 17/255.
static constexpr double kClipLightness = 0.70;
static constexpr double kClipSaturation = 0.41;

static double hueOf(uint32_t rgb)
{
    const double r = (rgb >> 16 & 0xFF) / 255.0;
    const double g = (rgb >> 8 & 0xFF) / 255.0;
    const double b = (rgb & 0xFF) / 255.0;
    const double hi = std::max({r, g, b});
    const double lo = std::min({r, g, b});
    if (hi == lo)
        return 0.0;
    double h = 0.0;
    if (hi == r)
        h = (g - b) / (hi - lo);
    else if (hi == g)
        h = 2.0 + (b - r) / (hi - lo);
    else
        h = 4.0 + (r - g) / (hi - lo);
    h /= 6.0;
    return h < 0.0 ? h + 1.0 : h;
}

static uint32_t fromHls(double h, double l, double s)
{
    const double q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
    const double p = 2.0 * l - q;
    auto channel = [&](double t)
    {
        t -= std::floor(t);
        double v = p;
        if (t < 1.0 / 6.0)
            v = p + (q - p) * 6.0 * t;
        else if (t < 0.5)
            v = q;
        else if (t < 2.0 / 3.0)
            v = p + (q - p) * (2.0 / 3.0 - t) * 6.0;
        return (uint32_t)std::lround(std::clamp(v, 0.0, 1.0) * 255.0);
    };
    return channel(h + 1.0 / 3.0) << 16 | channel(h) << 8 | channel(h - 1.0 / 3.0);
}

bool ptClipRgb(uint16_t color, uint32_t& rgb)
{
    uint32_t swatch = 0;
    if (!ptColorRgb(color, swatch))
        return false;
    rgb = fromHls(hueOf(swatch), kClipLightness, kClipSaturation);
    return true;
}
