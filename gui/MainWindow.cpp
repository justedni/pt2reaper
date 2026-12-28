// Copyright (c) 2026 justedni
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MainWindow.h"

#include "Worker.h"

#include "finder.h"
#include "sd2.h"
#include "util.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QPushButton>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHeaderView>
#include <QMessageBox>
#include <QThread>

namespace fs = std::filesystem;

namespace {

fs::path toPath(const QString& s)
{
    return utf8ToPath(s.toStdString());
}

QString toQString(const fs::path& p)
{
    return QDir::toNativeSeparators(QString::fromStdString(pathToUtf8(p)));
}

enum Column
{
    SessionColumn = 0,
    ResultColumn = 1
};

}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    ui.setupUi(this);
    setWindowTitle(QStringLiteral("pt2reaper " PT2REAPER_VERSION));

    const reaper::Options defaults;
    ui.panStereoCheckBox->setChecked(defaults.panStereoChildren);
    ui.muteInactiveCheckBox->setChecked(defaults.muteInactiveTracks);
    ui.greyInactiveCheckBox->setChecked(defaults.greyInactiveTracks);
    ui.hideHiddenCheckBox->setChecked(defaults.hideHiddenTracks);
    ui.copyHeightsCheckBox->setChecked(defaults.copyTrackHeights);
    ui.copyColorsCheckBox->setChecked(defaults.copyColors);
    ui.copyAutomationCheckBox->setChecked(defaults.copyAutomation);
    ui.copyClipGainCheckBox->setChecked(defaults.copyClipGain);
    ui.copyRoutingCheckBox->setChecked(defaults.copyRouting);
    ui.swsNotesCheckBox->setChecked(defaults.swsTrackNotes);

    ui.sessionTree->header()->setSectionResizeMode(SessionColumn, QHeaderView::Stretch);
    ui.sessionTree->header()->setSectionResizeMode(ResultColumn, QHeaderView::ResizeToContents);
    ui.sessionTree->header()->setStretchLastSection(false);

    ui.logEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
}

void MainWindow::on_browseSessionButton_clicked()
{
    const QString file = QFileDialog::getOpenFileName(this, tr("Choose a Pro Tools session"), ui.pathEdit->text(),
                                                      tr("Pro Tools sessions (*.ptx *.ptf *.pts);;All files (*)"));
    if (file.isEmpty())
        return;

    ui.pathEdit->setText(QDir::toNativeSeparators(file));
    scanSessions();
}

void MainWindow::on_browseFolderButton_clicked()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Choose a folder of Pro Tools sessions"), ui.pathEdit->text());
    if (folder.isEmpty())
        return;

    ui.pathEdit->setText(QDir::toNativeSeparators(folder));
    scanSessions();
}

void MainWindow::on_pathEdit_editingFinished()
{
    scanSessions();
}

void MainWindow::on_subfoldersCheckBox_toggled(bool)
{
    scanSessions();
}

void MainWindow::scanSessions()
{
    m_sessions.clear();
    ui.sessionTree->clear();

    const QString text = ui.pathEdit->text().trimmed();
    const QFileInfo info(text);
    fs::path root;
    if (!text.isEmpty() && info.isDir())
    {
        root = toPath(info.absoluteFilePath());
        m_sessions = ::findSessions(root, ui.subfoldersCheckBox->isChecked());
    }
    else if (!text.isEmpty() && info.isFile() && isPtSession(toPath(text)))
    {
        const fs::path session = toPath(info.absoluteFilePath());
        root = session.parent_path();
        m_sessions.push_back(session);
    }

    for (const auto& s : m_sessions)
    {
        auto* item = new QTreeWidgetItem(ui.sessionTree);
        const fs::path rel = s.lexically_relative(root);
        item->setText(SessionColumn, toQString(rel.empty() ? s : rel));
        item->setToolTip(SessionColumn, toQString(s));
    }

    if (!text.isEmpty() && m_sessions.empty())
    {
        auto* item = new QTreeWidgetItem(ui.sessionTree);
        item->setText(SessionColumn, info.exists() ? tr("No Pro Tools session found") : tr("Not found"));
        item->setDisabled(true);
    }

    ui.convertButton->setEnabled(!m_sessions.empty());
}

reaper::Options MainWindow::options() const
{
    reaper::Options o;
    o.panStereoChildren = ui.panStereoCheckBox->isChecked();
    o.muteInactiveTracks = ui.muteInactiveCheckBox->isChecked();
    o.greyInactiveTracks = ui.greyInactiveCheckBox->isChecked();
    o.hideHiddenTracks = ui.hideHiddenCheckBox->isChecked();
    o.copyTrackHeights = ui.copyHeightsCheckBox->isChecked();
    o.copyColors = ui.copyColorsCheckBox->isChecked();
    o.copyAutomation = ui.copyAutomationCheckBox->isChecked();
    o.copyClipGain = ui.copyClipGainCheckBox->isChecked();
    o.copyRouting = ui.copyRoutingCheckBox->isChecked();
    o.swsTrackNotes = ui.swsNotesCheckBox->isChecked();
    return o;
}

void MainWindow::setRunning(bool running)
{
    ui.pathEdit->setEnabled(!running);
    ui.browseSessionButton->setEnabled(!running);
    ui.browseFolderButton->setEnabled(!running);
    ui.subfoldersCheckBox->setEnabled(!running);
    ui.optionsGroup->setEnabled(!running);
    ui.convertButton->setEnabled(!running && !m_sessions.empty());
}

void MainWindow::log(const QString& text)
{
    ui.logEdit->appendPlainText(text);
}

void MainWindow::on_convertButton_clicked()
{
    if (m_thread || m_sessions.empty())
        return;

    // Sound Designer II files: offer WAV copies
    reaper::Options o = options();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    size_t sd2Sessions = 0;
    reaper::Sd2Scan sd2;
    for (const auto& s : m_sessions)
    {
        const reaper::Sd2Scan scan = reaper::scanSd2(s);
        sd2Sessions += scan.files ? 1 : 0;
        sd2.files += scan.files;
        sd2.bytes += scan.bytes;
        sd2.unusedFiles += scan.unusedFiles;
        sd2.unusedBytes += scan.unusedBytes;
    }
    QApplication::restoreOverrideCursor();
    if (sd2.files)
    {
        QMessageBox box(QMessageBox::Question, tr("Sound Designer II files"),
                        tr("%n session(s) use Sound Designer II (SD2) audio files, which REAPER can't play: ", nullptr, (int)sd2Sessions)
                            + tr("%n file(s), %1 MB as WAV.", nullptr, (int)sd2.files).arg((double)sd2.bytes / (1 << 20), 0, 'f', 0)
                            + tr("\n\nConvert them to WAV files in a \"%1\" folder next to each session? "
                                 "The SD2 files are left as they are.").arg(QString::fromUtf8(kSd2Folder)),
                        QMessageBox::Cancel, this);
        QPushButton* convert = box.addButton(tr("Convert to WAV"), QMessageBox::AcceptRole);
        QPushButton* skip = box.addButton(tr("Keep SD2"), QMessageBox::RejectRole);
        box.setDefaultButton(convert);
        if (sd2.unusedFiles)
            box.setCheckBox(new QCheckBox(tr("Also convert the %n SD2 file(s) next to them that no clip uses, %1 MB as WAV",
                                             nullptr, (int)sd2.unusedFiles)
                                              .arg((double)sd2.unusedBytes / (1 << 20), 0, 'f', 0)));
        box.exec();
        if (box.clickedButton() != convert && box.clickedButton() != skip)
            return;
        o.convertSd2 = box.clickedButton() == convert;
        o.convertUnusedSd2 = o.convertSd2 && box.checkBox() && box.checkBox()->isChecked();
    }

    ui.logEdit->clear();
    m_converted = 0;
    m_alreadyExisting.clear();
    m_failed.clear();
    for (int i = 0; i < ui.sessionTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem* item = ui.sessionTree->topLevelItem(i);
        item->setText(ResultColumn, tr("Waiting"));
        item->setForeground(ResultColumn, palette().text());
    }

    setRunning(true);

    qRegisterMetaType<reaper::Result>();
    m_thread = new QThread(this);
    auto* worker = new Worker(m_sessions, o);
    worker->moveToThread(m_thread);

    connect(m_thread, &QThread::started, worker, &Worker::process);
    connect(worker, &Worker::sessionStarted, this, &MainWindow::sessionStarted);
    connect(worker, &Worker::sessionFinished, this, &MainWindow::sessionFinished);
    connect(worker, &Worker::finished, m_thread, &QThread::quit);
    connect(m_thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, this, &MainWindow::conversionFinished);

    m_thread->start();
}

void MainWindow::sessionStarted(int index)
{
    QTreeWidgetItem* item = ui.sessionTree->topLevelItem(index);
    if (!item)
        return;

    item->setText(ResultColumn, tr("Converting..."));
    ui.sessionTree->scrollToItem(item);
}

void MainWindow::sessionFinished(int index, const reaper::Result& r)
{
    QTreeWidgetItem* item = ui.sessionTree->topLevelItem(index);
    const QString rppName = QString::fromStdString(pathToUtf8(r.rpp.filename()));
    QString result;
    bool error = true;

    log(toQString(r.session));
    switch (r.status)
    {
        case reaper::Result::Status::Converted:
        {
            ++m_converted;
            error = false;
            result = tr("Converted");
            if (!r.stats.missing.empty())
                result += tr(", %n audio file(s) not found", nullptr, (int)r.stats.missing.size());
            if (!r.stats.sd2Kept.empty())
                result += tr(", %n SD2 file(s) REAPER can't play", nullptr, (int)r.stats.sd2Kept.size());
            if (!r.stats.sd2Failed.empty())
                result += tr(", %n SD2 file(s) not converted", nullptr, (int)r.stats.sd2Failed.size());
            log(QString::fromStdString(reaper::summary(r)));
            break;
        }

        case reaper::Result::Status::AlreadyExists:
            m_alreadyExisting << toQString(r.rpp);
            result = tr("Not converted: %1 already exists").arg(rppName);
            log(tr("  error: %1 already exists next to the session; rename or remove it to convert again\n").arg(rppName));
            break;

        case reaper::Result::Status::LoadFailed:
        case reaper::Result::Status::WriteFailed:
        {
            const QString text = QString::fromStdString(reaper::summary(r));
            m_failed << toQString(r.session);
            result = tr("Failed: %1").arg(text.section('\n', 0, 0).trimmed().remove(QStringLiteral("error: ")));
            log(text);
            break;
        }
    }

    if (item)
    {
        item->setText(ResultColumn, result);
        if (error)
            item->setForeground(ResultColumn, Qt::red);
    }
}

void MainWindow::conversionFinished()
{
    m_thread->deleteLater();
    m_thread = nullptr;
    setRunning(false);

    if (m_closing)
        return;

    log(tr("%1 converted, %2 not converted because the RPP already exists, %3 failed")
            .arg(m_converted)
            .arg(m_alreadyExisting.size())
            .arg(m_failed.size()));

    if (m_alreadyExisting.isEmpty() && m_failed.isEmpty())
        return;

    auto shortList = [](const QStringList& list)
    {
        const int shown = 10;
        QString s = QStringList(list.mid(0, shown)).join('\n');
        if (list.size() > shown)
            s += tr("\n... and %1 more").arg(list.size() - shown);
        return s;
    };

    QString message;
    if (!m_alreadyExisting.isEmpty())
    {
        message += tr("These REAPER projects already exist, so their sessions were not converted. "
                      "pt2reaper never overwrites a project; rename or remove it to convert the session again:\n\n")
                 + shortList(m_alreadyExisting) + "\n";
    }
    if (!m_failed.isEmpty())
    {
        if (!message.isEmpty())
            message += "\n";
        message += tr("These sessions could not be converted (see the log for the reason):\n\n") + shortList(m_failed) + "\n";
    }

    QMessageBox::warning(this, tr("Some sessions were not converted"), message.trimmed());
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (m_thread)
    {
        m_closing = true;
        m_thread->requestInterruption();
        m_thread->wait();
    }
    event->accept();
}
