// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "downloadmanager.h"
#include "film.h"

#include <QDialog>
#include <QHash>
#include <QVector>

class AppContext;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QNetworkReply;
class QRadioButton;
class QToolButton;

// "Save film" dialog (like MediathekView's): choose quality, target folder (with a history
// of used folders), file name, subtitles, info file and whether to start right away.
// With several films the folder, quality and options apply to all; file names follow
// the pattern from the settings.
class SaveFilmDialog : public QDialog
{
    Q_OBJECT
public:
    SaveFilmDialog(AppContext *ctx, const QVector<Film> &films, QWidget *parent = nullptr);
    ~SaveFilmDialog() override;

    // Downloads to create, filled from the dialog (valid after exec() == Accepted).
    QVector<DownloadItem> items() const;
    bool startImmediately() const;

    void accept() override;

    // Saves the films: shows the dialog (or, if switched off in the settings, uses the
    // defaults directly). Returns the number of new downloads, or -1 if cancelled.
    static int saveFilms(AppContext *ctx, const QVector<Film> &films, QWidget *parent, bool forceDialog = false);
    // "Change download" for a download that has not finished. Returns true if changed.
    static bool editDownload(AppContext *ctx, int id, QWidget *parent);

private:
    Resolution resolution() const;
    QString targetDir() const;
    void updateFileName();
    void updateSpaceInfo();
    void requestSizes();
    void chooseFolder();
    void clearHistory();
    void fillFolders();
    static QString formatSize(qint64 bytes);

    AppContext *m_ctx;
    QVector<Film> m_films;
    QButtonGroup *m_quality;
    class QGroupBox *m_qualityBox = nullptr;
    bool m_edit = false;
    QRadioButton *m_res[3] = {};
    QLabel *m_sizeLabel[3] = {};
    qint64 m_size[3] = {-1, -1, -1};
    QComboBox *m_folder;
    QToolButton *m_browse, *m_clear;
    QLineEdit *m_fileName = nullptr;
    QLabel *m_space, *m_exists;
    QCheckBox *m_subtitle, *m_info, *m_start;
    QString m_autoName;          // last generated file name (to keep manual edits)
    QVector<QNetworkReply *> m_replies;
};
