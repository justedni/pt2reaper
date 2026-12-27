// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "reaper/convert.h"

#include <QObject>

#include <filesystem>
#include <vector>

Q_DECLARE_METATYPE(reaper::Result)

class Worker : public QObject
{
    Q_OBJECT

public:
    Worker(std::vector<std::filesystem::path> sessions, const reaper::Options& options);

public slots:
    void process();

signals:
    void sessionStarted(int index);
    void sessionFinished(int index, const reaper::Result& result);
    void finished();

private:
    std::vector<std::filesystem::path> m_sessions;
    reaper::Options m_options;
};
