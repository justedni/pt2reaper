// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MainWindow.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("pt2reaper"));
    QApplication::setApplicationVersion(QStringLiteral(PT2REAPER_VERSION));

    MainWindow window;
    window.show();
    return app.exec();
}
