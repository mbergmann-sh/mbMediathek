// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "appsettings.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;
class QListWidget;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    SettingsDialog(const AppSettings &s, const QStringList &senders, QWidget *parent = nullptr);
    AppSettings result() const;

private:
    AppSettings m_s;
    QComboBox *m_language;
    QComboBox *m_theme;
    QComboBox *m_country;
    QCheckBox *m_tray, *m_closeToTray, *m_notifications;

public:
    QString theme() const;

private:
    // film list
    QLineEdit *m_url, *m_diffUrl;
    QCheckBox *m_autoUpdate, *m_loadTrailer, *m_loadAd, *m_loadSign, *m_loadLive;
    QSpinBox *m_days, *m_updateHours;
    QListWidget *m_senders;
    // programs
    QLineEdit *m_player, *m_ffmpeg, *m_ffmpegArgs;
    QComboBox *m_resolution;
    // downloads
    QLineEdit *m_dir, *m_pattern;
    QCheckBox *m_limitField, *m_subtitles, *m_infoFile, *m_aboSubfolder, *m_showSaveDialog;
    QSpinBox *m_fieldLen, *m_parallel, *m_bandwidth;
    // abos
    QCheckBox *m_searchAbos, *m_autoStartAbos;
};
