// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <vector>

bool isPtSession(const std::filesystem::path& p);

// File name without the session extension, if it has one
std::filesystem::path sessionName(const std::filesystem::path& p);

std::vector<std::filesystem::path> findSessions(const std::filesystem::path& folder, bool recursive);
