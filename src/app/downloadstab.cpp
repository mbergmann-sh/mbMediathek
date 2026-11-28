// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "downloadstab.h"
#include "savefilmdialog.h"
#include "sendericons.h"

#include "appcontext.h"
#include "programs.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QUrl>
#include <QVBoxLayout>

QString formatBytes(qint64 bytes)
{
    if (bytes <= 0)
        return QString();
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 kB").arg(bytes / 1024);
    if (bytes < qint64(1024) * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(double(bytes) / (1024 * 1024), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(double(bytes) / (1024.0 * 1024 * 1024), 0, 'f', 2);
}

namespace {

class ProgressDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        const QVariant v = idx.data(Qt::UserRole);
        if (!v.isValid() || v.toInt() < 0) {
            QStyledItemDelegate::paint(p, opt, idx);
            return;
        }
        QStyleOptionProgressBar bar;
        bar.rect = opt.rect.adjusted(2, 2, -2, -2);
        bar.minimum = 0;
        bar.maximum = 1000;
        bar.progress = v.toInt();
        bar.text = QStringLiteral("%1 %").arg(v.toInt() / 10.0, 0, 'f', 1);
        bar.textVisible = true;
        bar.state = opt.state | QStyle::State_Horizontal;
        QApplication::style()->drawControl(QStyle::CE_ProgressBar, &bar, p);
    }
};

} // namespace

DownloadTableModel::DownloadTableModel(DownloadManager *dm, QObject *parent) : QAbstractTableModel(parent), m_dm(dm)
{
    connect(dm, &DownloadManager::itemChanged, this, [this](int row) {
        emit dataChanged(index(row, 0), index(row, ColCount - 1));
    });
    connect(dm, &DownloadManager::itemAdded, this, [this](int row) {
        beginInsertRows(QModelIndex(), row, row);
        endInsertRows();
    });
    connect(dm, &DownloadManager::itemAboutToBeRemoved, this, [this](int row) { beginRemoveRows(QModelIndex(), row, row); });
    connect(dm, &DownloadManager::itemRemoved, this, [this] { endRemoveRows(); });
}

int DownloadTableModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : m_dm->count(); }
int DownloadTableModel::columnCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : ColCount; }

QVariant DownloadTableModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    static const char *names[] = {QT_TR_NOOP("No."), QT_TR_NOOP("Subscription"), QT_TR_NOOP("Channel"),
                                  QT_TR_NOOP("Topic"), QT_TR_NOOP("Title"), QT_TR_NOOP("Status"),
                                  QT_TR_NOOP("Progress"), QT_TR_NOOP("Size"), QT_TR_NOOP("Speed"),
                                  QT_TR_NOOP("Remaining"), QT_TR_NOOP("File")};
    return tr(names[section]);
}

QVariant DownloadTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_dm->count())
        return QVariant();
    const DownloadItem &it = m_dm->at(index.row());
    if (role == Qt::UserRole && index.column() == ColProgress)
        return it.state == DownloadItem::State::Running || it.state == DownloadItem::State::Finished ? it.permille : -1;
    if (role == Qt::ToolTipRole)
        return it.message.isEmpty() ? it.targetPath() : it.message;
    if (role == Qt::ForegroundRole && it.state == DownloadItem::State::Failed)
        return QColor(Qt::red);
    if (role == Qt::DecorationRole && index.column() == ColSender)
        return SenderIcons::icon(it.sender);
    if (role != Qt::DisplayRole)
        return QVariant();
    switch (index.column()) {
    case ColNr: return index.row() + 1;
    case ColAbo: return it.aboName;
    case ColSender: return it.sender;
    case ColThema: return it.thema;
    case ColTitle: return it.title;
    case ColState:
        return it.message.isEmpty() || it.state == DownloadItem::State::Running
                   ? it.stateText() : it.stateText() + QStringLiteral(": ") + it.message;
    case ColProgress: return it.state == DownloadItem::State::Running && it.permille < 0 ? QStringLiteral("…") : QString();
    case ColSize: {
        if (it.bytesTotal > 0 && it.state == DownloadItem::State::Running)
            return formatBytes(it.bytesDone) + QStringLiteral(" / ") + formatBytes(it.bytesTotal);
        return formatBytes(it.bytesDone > 0 ? it.bytesDone : it.bytesTotal);
    }
    case ColSpeed: return it.speed > 0 ? formatBytes(it.speed) + QStringLiteral("/s") : QString();
    case ColRemaining:
        if (it.remainingSecs < 0)
            return QString();
        return it.remainingSecs >= 60 ? tr("%1 min").arg(it.remainingSecs / 60)
                                      : QStringLiteral("%1 s").arg(it.remainingSecs);
    case ColFile: return it.targetPath();
    }
    return QVariant();
}

DownloadsTab::DownloadsTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
    m_model = new DownloadTableModel(&ctx->downloads, this);
    m_table = new QTableView;
    m_table->setObjectName(QStringLiteral("downloadsTable"));
    m_table->setIconSize(SenderIcons::badgeSize());
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->verticalHeader()->hide();
    m_table->setItemDelegateForColumn(DownloadTableModel::ColProgress, new ProgressDelegate(m_table));
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->horizontalHeader()->setStretchLastSection(true);
    const int cw[] = {40, 110, 140, 180, 280, 120, 130, 130, 110, 80, 200};
    for (int i = 0; i < DownloadTableModel::ColCount; ++i)
        m_table->setColumnWidth(i, cw[i]);

    auto btn = [this](const QString &t, auto fn) {
        auto *b = new QPushButton(t);
        connect(b, &QPushButton::clicked, this, fn);
        return b;
    };
    auto *bar = new QHBoxLayout;
    bar->addWidget(btn(tr("Start"), [this] { for (int id : selectedIds()) m_ctx->downloads.start(id); }));
    bar->addWidget(btn(tr("Stop"), [this] { for (int id : selectedIds()) m_ctx->downloads.stop(id); }));
    bar->addWidget(btn(tr("Remove"), [this] { for (int id : selectedIds()) m_ctx->downloads.remove(id); }));
    bar->addSpacing(16);
    bar->addWidget(btn(tr("Start all"), [this] { m_ctx->downloads.startAll(); }));
    bar->addWidget(btn(tr("Stop all"), [this] { m_ctx->downloads.stopAll(); }));
    bar->addWidget(btn(tr("Remove finished"), [this] { m_ctx->downloads.removeFinished(); }));
    bar->addSpacing(16);
    bar->addWidget(btn(tr("Play film"), [this] { playFile(); }));
    bar->addWidget(btn(tr("Open folder"), [this] { openFolder(); }));
    bar->addStretch();
    m_summary = new QLabel;
    bar->addWidget(m_summary);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(bar);
    lay->addWidget(m_table);

    connect(m_table, &QTableView::doubleClicked, this, &DownloadsTab::playFile);
    connect(m_table, &QTableView::customContextMenuRequested, this, &DownloadsTab::showContextMenu);
    connect(&ctx->downloads, &DownloadManager::itemChanged, this, &DownloadsTab::updateSummary);
    connect(&ctx->downloads, &DownloadManager::itemAdded, this, &DownloadsTab::updateSummary);
    connect(&ctx->downloads, &DownloadManager::itemRemoved, this, &DownloadsTab::updateSummary);
    updateSummary();
}

QList<int> DownloadsTab::selectedIds() const
{
    QList<int> ids;
    for (const QModelIndex &i : m_table->selectionModel()->selectedRows())
        ids << m_ctx->downloads.at(i.row()).id;
    return ids;
}

void DownloadsTab::playFile()
{
    const QModelIndex idx = m_table->currentIndex();
    if (!idx.isValid())
        return;
    const DownloadItem &it = m_ctx->downloads.at(idx.row());
    const QString path = it.state == DownloadItem::State::Finished ? it.targetPath() : it.url;
    QString err;
    if (!Programs::startPlayer(m_ctx->settings.playerCommand, path, &err))
        QMessageBox::warning(this, tr("Play"), err);
}

void DownloadsTab::openFolder()
{
    const QModelIndex idx = m_table->currentIndex();
    const QString dir = idx.isValid() ? m_ctx->downloads.at(idx.row()).targetDir : m_ctx->settings.downloadDir;
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void DownloadsTab::showContextMenu(const QPoint &pos)
{
    const QModelIndex idx = m_table->indexAt(pos);
    if (!idx.isValid())
        return;
    const DownloadItem it = m_ctx->downloads.at(idx.row());
    QMenu menu(this);
    menu.addAction(tr("Start"), this, [this] { for (int id : selectedIds()) m_ctx->downloads.start(id); });
    menu.addAction(tr("Stop"), this, [this] { for (int id : selectedIds()) m_ctx->downloads.stop(id); });
    menu.addAction(tr("Remove"), this, [this] { for (int id : selectedIds()) m_ctx->downloads.remove(id); });
    QAction *change = menu.addAction(tr("Change download …"), this, [this, it] {
        SaveFilmDialog::editDownload(m_ctx, it.id, this);
    });
    change->setEnabled(it.state != DownloadItem::State::Running && it.state != DownloadItem::State::Finished);
    menu.addSeparator();
    menu.addAction(tr("Play"), this, &DownloadsTab::playFile);
    menu.addAction(tr("Open folder"), this, &DownloadsTab::openFolder);
    menu.addAction(tr("Copy URL"), this, [it] { QApplication::clipboard()->setText(it.url); });
    if (!it.message.isEmpty())
        menu.addAction(tr("Show error message"), this, [this, it] {
            QMessageBox::information(this, tr("Download"), it.message);
        });
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void DownloadsTab::updateSummary()
{
    const DownloadManager &dm = m_ctx->downloads;
    QString s = tr("%1 downloads · %2 running · %3 waiting").arg(dm.count()).arg(dm.runningCount()).arg(dm.queuedCount());
    if (dm.totalSpeed() > 0)
        s += QStringLiteral(" · %1/s").arg(formatBytes(dm.totalSpeed()));
    m_summary->setText(s);
}
