// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ui_MainWindow.h"

#include "Worker.h"

#include <QMainWindow>
#include <QStringList>

#include <filesystem>
#include <vector>

class QThread;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void on_browseSessionButton_clicked();
    void on_browseFolderButton_clicked();
    void on_pathEdit_editingFinished();
    void on_subfoldersCheckBox_toggled(bool checked);
    void on_convertButton_clicked();

    void sessionStarted(int index);
    void sessionFinished(int index, const reaper::Result& result);
    void conversionFinished();

private:
    void scanSessions();
    void setRunning(bool running);
    reaper::Options options() const;
    void log(const QString& text);

    Ui::MainWindow ui;

    std::vector<std::filesystem::path> m_sessions;
    QThread* m_thread = nullptr;
    bool m_closing = false;

    int m_converted = 0;
    QStringList m_alreadyExisting;
    QStringList m_failed;
};
