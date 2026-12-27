// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "util.h"

#include <algorithm>
#include <cctype>

std::string toLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::string pathToUtf8(const std::filesystem::path& p)
{
    auto u = p.generic_u8string();
    return std::string(u.begin(), u.end());
}

std::filesystem::path utf8ToPath(const std::string& s)
{
#if defined(__cpp_char8_t)
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
#else
    return std::filesystem::u8path(s);
#endif
}
