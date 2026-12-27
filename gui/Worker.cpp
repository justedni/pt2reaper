// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Worker.h"

#include <QThread>

Worker::Worker(std::vector<std::filesystem::path> sessions, const reaper::Options& options)
    : m_sessions(std::move(sessions))
    , m_options(options)
{
}

void Worker::process()
{
    for (size_t i = 0; i < m_sessions.size(); ++i)
    {
        if (QThread::currentThread()->isInterruptionRequested())
            break;

        emit sessionStarted((int)i);
        emit sessionFinished((int)i, reaper::convert(m_sessions[i], m_options));
    }

    emit finished();
}
