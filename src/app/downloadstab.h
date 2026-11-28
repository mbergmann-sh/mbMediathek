// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include <QAbstractTableModel>
#include <QWidget>

class AppContext;
class DownloadManager;
class QTableView;
class QLabel;

class DownloadTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { ColNr, ColAbo, ColSender, ColThema, ColTitle, ColState, ColProgress, ColSize, ColSpeed,
                  ColRemaining, ColFile, ColCount };
    explicit DownloadTableModel(DownloadManager *dm, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;

private:
    DownloadManager *m_dm;
};

class DownloadsTab : public QWidget
{
    Q_OBJECT
public:
    explicit DownloadsTab(AppContext *ctx, QWidget *parent = nullptr);

signals:
    void statusMessage(const QString &text);

private:
    QList<int> selectedIds() const;
    void playFile();
    void openFolder();
    void showContextMenu(const QPoint &pos);
    void updateSummary();

    AppContext *m_ctx;
    DownloadTableModel *m_model;
    QTableView *m_table;
    QLabel *m_summary;
};

QString formatBytes(qint64 bytes);
