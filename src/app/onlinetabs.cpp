// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "onlinetabs.h"

#include "appcontext.h"
#include "filmtablemodel.h"
#include "filmview.h"
#include "programs.h"
#include "sendericons.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

// ----------------------------------------------------------- Audiothek ----

AudiothekTab::AudiothekTab(AppContext *ctx, QWidget *parent)
    : QWidget(parent), m_ctx(ctx), m_audiothek(&ctx->nam, &m_store)
{
    m_sender = new QComboBox;
    m_sender->setMinimumContentsLength(12);
    m_sender->setIconSize(SenderIcons::badgeSize());
    m_thema = new QComboBox;
    m_thema->setEditable(true);
    m_thema->setInsertPolicy(QComboBox::NoInsert);
    m_thema->setMinimumContentsLength(24);
    m_thema->completer()->setCompletionMode(QCompleter::PopupCompletion);
    m_thema->completer()->setFilterMode(Qt::MatchContains);
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search programme, title and description …"));
    m_search->setClearButtonEnabled(true);
    m_days = new QSpinBox;
    m_days->setRange(0, 3650);
    m_days->setSuffix(tr(" days"));
    m_days->setSpecialValueText(tr("all"));
    m_days->setValue(QSettings().value(QStringLiteral("audiothek/days")).toInt());
    m_update = new QPushButton(tr("Update"));
    m_info = new QLabel;
    m_view = new FilmView(ctx, &m_store, QStringLiteral("audiothek"));
    for (int c : {FilmTableModel::ColHd, FilmTableModel::ColSub, FilmTableModel::ColGeo, FilmTableModel::ColAbo})
        m_view->table()->setColumnHidden(c, true);

    auto *bar = new QHBoxLayout;
    bar->addWidget(new QLabel(tr("Channel:")));
    bar->addWidget(m_sender);
    bar->addWidget(new QLabel(tr("Programme:")));
    bar->addWidget(m_thema, 2);
    bar->addWidget(m_search, 3);
    bar->addWidget(new QLabel(tr("Period:")));
    bar->addWidget(m_days);
    bar->addWidget(m_update);
    auto *lay = new QVBoxLayout(this);
    lay->addLayout(bar);
    lay->addWidget(m_info);
    lay->addWidget(m_view, 1);

    auto *debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(300);
    connect(debounce, &QTimer::timeout, this, &AudiothekTab::applyFilter);
    auto trigger = [this, debounce] {
        if (!m_updating)
            debounce->start();
    };
    connect(m_sender, &QComboBox::currentIndexChanged, this, [this, trigger] {
        if (m_updating)
            return;
        m_updating = true;
        m_thema->clear();
        m_thema->addItem(QString());
        m_thema->addItems(m_store.themen(m_sender->currentIndex() > 0 ? m_sender->currentText() : QString()));
        m_updating = false;
        trigger();
    });
    connect(m_thema, &QComboBox::currentTextChanged, this, trigger);
    connect(m_search, &QLineEdit::textChanged, this, trigger);
    connect(m_days, &QSpinBox::valueChanged, this, [trigger](int days) {
        QSettings().setValue(QStringLiteral("audiothek/days"), days);
        trigger();
    });
    connect(m_update, &QPushButton::clicked, &m_audiothek, &Audiothek::update);
    connect(m_view, &FilmView::statusMessage, this, &AudiothekTab::statusMessage);
    connect(&m_store, &FilmStore::changed, this, &AudiothekTab::reloadLists);
    connect(&m_audiothek, &Audiothek::progress, this, [this](const QString &text) {
        m_update->setEnabled(text.isEmpty());
        if (!text.isEmpty())
            m_info->setText(text);
    });
    connect(&m_audiothek, &Audiothek::finished, this, [this](bool ok, const QString &message) {
        if (ok)
            applyFilter();
        else
            m_info->setText(message);
        emit statusMessage(message);
    });
    reloadLists();
}

void AudiothekTab::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (!std::exchange(m_opened, true))
        m_audiothek.open(); // only those who use it have to download it
}

void AudiothekTab::reloadLists()
{
    m_updating = true;
    const QString sender = m_sender->currentIndex() > 0 ? m_sender->currentText() : QString();
    const QString thema = m_thema->currentText();
    m_sender->clear();
    m_sender->addItem(tr("all"));
    for (const QString &s : m_store.senders())
        m_sender->addItem(SenderIcons::icon(s), s);
    m_sender->setCurrentIndex(qMax(0, m_sender->findText(sender)));
    m_thema->clear();
    m_thema->addItem(QString());
    m_thema->addItems(m_store.themen(m_sender->currentIndex() > 0 ? sender : QString()));
    m_thema->setCurrentText(thema);
    m_updating = false;
    applyFilter();
}

void AudiothekTab::applyFilter()
{
    FilmFilter f;
    f.sender = m_sender->currentIndex() > 0 ? m_sender->currentText() : QString();
    f.thema = m_thema->currentText();
    f.text = m_search->text();
    f.searchIn = FilmFilter::SearchIn::Everything;
    f.days = m_days->value();
    // The blacklist is meant for films, so it is not passed on.
    FilmFilter::Context ctx;
    ctx.seen = &m_ctx->seen;
    m_view->setRows(f.apply(m_store, ctx));
    if (m_store.size() > 0) {
        QString text = tr("%1 of %2 entries").arg(QLocale().toString(m_view->model()->rowCount()),
                                                  QLocale().toString(m_store.size()));
        if (m_store.meta().isValid())
            text += QStringLiteral(" · ") + tr("as of %1").arg(m_store.meta().created.toLocalTime()
                                                                   .toString(QStringLiteral("dd.MM.yyyy, HH:mm")));
        m_info->setText(text);
    }
}

// --------------------------------------------------------- Livestreams ----

enum LiveColumn { LiveChannel, LiveTime, LiveProgress, LiveTitle, LiveColumns };

LiveTab::LiveTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx), m_live(&ctx->nam)
{
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search channel or programme …"));
    m_search->setClearButtonEnabled(true);
    auto *play = new QPushButton(SenderIcons::playIcon(), tr("Play"));
    auto *reload = new QPushButton(tr("Update"));
    m_info = new QLabel;
    m_table = new QTableWidget(0, LiveColumns);
    m_table->setObjectName(QStringLiteral("liveTable"));
    m_table->setHorizontalHeaderLabels({tr("Channel"), tr("Time"), tr("Progress"), tr("Now on air")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setIconSize(SenderIcons::badgeSize());
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    const int cw[] = {220, 120, 140, 500};
    for (int i = 0; i < LiveColumns; ++i)
        m_table->setColumnWidth(i, cw[i]);
    m_text = new QTextBrowser;
    m_text->setMinimumHeight(60);
    auto *split = new QSplitter(Qt::Vertical);
    split->setObjectName(QStringLiteral("liveSplitter"));
    split->addWidget(m_table);
    split->addWidget(m_text);
    split->setStretchFactor(0, 5);
    split->setStretchFactor(1, 1);

    auto *bar = new QHBoxLayout;
    bar->addWidget(play);
    bar->addWidget(m_search, 1);
    bar->addWidget(reload);
    auto *lay = new QVBoxLayout(this);
    lay->addLayout(bar);
    lay->addWidget(m_info);
    lay->addWidget(split, 1);
    m_info->hide();

    connect(play, &QPushButton::clicked, this, &LiveTab::play);
    connect(reload, &QPushButton::clicked, &m_live, &LiveTv::refresh);
    connect(m_search, &QLineEdit::textChanged, this, &LiveTab::applySearch);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &LiveTab::play);
    connect(m_table, &QTableWidget::currentCellChanged, this, &LiveTab::updateDescription);
    connect(m_table, &QTableWidget::customContextMenuRequested, this, &LiveTab::showContextMenu);
    connect(&m_live, &LiveTv::channelsLoaded, this, &LiveTab::rebuild);
    connect(&m_live, &LiveTv::channelChanged, this, [this](int i) {
        updateRow(i);
        applySearch();
    });
    connect(&m_live, &LiveTv::failed, this, [this](const QString &error) {
        m_info->setText(tr("The channels could not be loaded: %1").arg(error));
        m_info->show();
    });
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (!isVisible())
            return;
        m_live.refresh();
        for (int i = 0; i < m_table->rowCount(); ++i)
            updateRow(i);
    });
    timer->start(30 * 1000);
}

void LiveTab::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    m_live.refresh();
}

int LiveTab::currentChannel() const
{
    const int r = m_table->currentRow();
    return r < m_live.channels().size() ? r : -1;
}

void LiveTab::rebuild()
{
    m_info->hide();
    const auto &channels = m_live.channels();
    m_table->setRowCount(int(channels.size()));
    for (int i = 0; i < channels.size(); ++i) {
        m_table->setItem(i, LiveChannel, new QTableWidgetItem(SenderIcons::icon(channels.at(i).name), channels.at(i).name));
        m_table->setItem(i, LiveTime, new QTableWidgetItem);
        m_table->setItem(i, LiveTitle, new QTableWidgetItem);
        auto *bar = new QProgressBar;
        bar->setTextVisible(false);
        bar->setMaximumHeight(12);
        bar->hide();
        auto *cell = new QWidget;
        auto *l = new QHBoxLayout(cell);
        l->setContentsMargins(6, 0, 6, 0);
        l->addWidget(bar);
        m_table->setCellWidget(i, LiveProgress, cell);
        updateRow(i);
    }
    applySearch();
}

void LiveTab::updateRow(int i)
{
    const LiveTv::Channel &c = m_live.channels().at(i);
    const QDateTime now = QDateTime::currentDateTime();
    const bool known = c.start.isValid() && c.end.isValid() && c.end > now;
    m_table->item(i, LiveTime)->setText(known ? c.start.toString(QStringLiteral("HH:mm")) + QStringLiteral(" – ")
                                                    + c.end.toString(QStringLiteral("HH:mm")) : QString());
    m_table->item(i, LiveTitle)->setText(c.subtitle.isEmpty() ? c.title : c.title + QStringLiteral(" – ") + c.subtitle);
    auto *bar = m_table->cellWidget(i, LiveProgress)->findChild<QProgressBar *>();
    bar->setVisible(known);
    if (known) {
        bar->setRange(0, int(qMax<qint64>(1, c.start.secsTo(c.end))));
        bar->setValue(int(qBound<qint64>(0, c.start.secsTo(now), qint64(bar->maximum()))));
    }
    if (i == m_table->currentRow())
        updateDescription();
}

void LiveTab::applySearch()
{
    const QString s = m_search->text().trimmed();
    for (int i = 0; i < m_table->rowCount(); ++i) {
        const LiveTv::Channel &c = m_live.channels().at(i);
        bool hit = false;
        for (const QString &t : {c.name, c.title, c.subtitle, c.description})
            hit = hit || t.contains(s, Qt::CaseInsensitive);
        m_table->setRowHidden(i, !hit);
    }
}

void LiveTab::updateDescription()
{
    const int i = currentChannel();
    if (i < 0) {
        m_text->clear();
        return;
    }
    const LiveTv::Channel &c = m_live.channels().at(i);
    QString html = QStringLiteral("<b>%1</b><br>").arg(c.name.toHtmlEscaped());
    if (c.title.isEmpty())
        html += tr("No programme information available").toHtmlEscaped();
    else
        html += QStringLiteral("<b style='font-size:large'>%1</b><br>%2<p>%3</p>")
                    .arg(c.title.toHtmlEscaped(), c.subtitle.toHtmlEscaped(),
                         c.description.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")));
    m_text->setHtml(html);
}

void LiveTab::play()
{
    const int i = currentChannel();
    if (i < 0)
        return;
    const LiveTv::Channel &c = m_live.channels().at(i);
    QString err;
    if (Programs::startPlayer(m_ctx->settings.playerCommand, c.url, &err))
        emit statusMessage(tr("Playing: %1").arg(c.name));
    else
        QMessageBox::warning(this, tr("Play"), err + tr("\n\nThe player can be configured in the settings."));
}

void LiveTab::showContextMenu(const QPoint &pos)
{
    const int i = m_table->rowAt(pos.y());
    if (i < 0)
        return;
    const QString url = m_live.channels().at(i).url;
    QMenu menu(this);
    menu.addAction(tr("Play"), this, &LiveTab::play);
    menu.addAction(tr("Copy URL"), this, [url] { QApplication::clipboard()->setText(url); });
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

// ------------------------------------------------------- Online search ----

static const char *const kProviderNames[] = {"ARD", "ZDF", "ARTE"};

OnlineTab::OnlineTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
    m_provider = new QComboBox;
    m_provider->addItem(tr("ARD, ZDF and ARTE"));
    for (const char *name : kProviderNames)
        m_provider->addItem(QLatin1String(name));
    m_provider->setCurrentIndex(QSettings().value(QStringLiteral("online/provider"), 0).toInt());
    connect(m_provider, &QComboBox::currentIndexChanged, this, [](int i) {
        QSettings().setValue(QStringLiteral("online/provider"), i);
    });
    m_text = new QLineEdit;
    m_text->setPlaceholderText(tr("Search term …"));
    m_text->setClearButtonEnabled(true);
    m_go = new QPushButton(tr("Search"));
    m_more = new QPushButton(tr("More results"));
    m_info = new QLabel(tr("Searches directly at the channels and also finds films that are not in the film list."));
    m_info->setWordWrap(true);
    m_view = new FilmView(ctx, &m_store, QStringLiteral("online"));
    m_view->table()->setColumnHidden(FilmTableModel::ColAbo, true);
    m_view->table()->setColumnHidden(FilmTableModel::ColGeo, true);
    m_view->table()->setColumnHidden(FilmTableModel::ColSize, true);
    m_view->table()->sortByColumn(FilmTableModel::ColNr, Qt::AscendingOrder); // in the order of the results

    auto *bar = new QHBoxLayout;
    bar->addWidget(m_provider);
    bar->addWidget(m_text, 1);
    bar->addWidget(m_go);
    bar->addWidget(m_more);
    auto *lay = new QVBoxLayout(this);
    lay->addLayout(bar);
    lay->addWidget(m_info);
    lay->addWidget(m_view, 1);

    m_refresh = new QTimer(this);
    m_refresh->setSingleShot(true);
    m_refresh->setInterval(250);
    connect(m_refresh, &QTimer::timeout, this, &OnlineTab::showFound);
    for (int i = 0; i < kProviders; ++i) {
        m_search[i] = new OnlineSearch(&ctx->nam, this);
        connect(m_search[i], &OnlineSearch::found, this, [this](const QVector<Film> &films) {
            for (const Film &f : films)
                m_found.push_back(f);
            if (!m_refresh->isActive())
                m_refresh->start();
        });
        connect(m_search[i], &OnlineSearch::finished, this, [this, i](const QString &error) {
            m_errors[i] = error;
            updateState();
        });
    }
    connect(m_go, &QPushButton::clicked, this, [this] {
        bool busy = false;
        for (const OnlineSearch *s : m_search)
            busy = busy || s->isBusy();
        busy ? cancel() : start();
    });
    connect(m_text, &QLineEdit::returnPressed, this, &OnlineTab::start);
    connect(m_more, &QPushButton::clicked, this, &OnlineTab::more);
    connect(m_view, &FilmView::statusMessage, this, &OnlineTab::statusMessage);
    updateState();
}

void OnlineTab::start()
{
    if (m_text->text().trimmed().isEmpty())
        return;
    cancel();
    m_searched = true;
    m_found.clear();
    showFound();
    const int only = m_provider->currentIndex() - 1;
    for (int i = 0; i < kProviders; ++i) {
        m_errors[i].clear();
        // An empty text only forgets the previous search.
        m_search[i]->search(OnlineSearch::Provider(i), only < 0 || only == i ? m_text->text() : QString());
    }
    updateState();
}

void OnlineTab::more()
{
    for (OnlineSearch *s : m_search)
        s->loadMore();
    updateState();
}

void OnlineTab::cancel()
{
    for (OnlineSearch *s : m_search)
        s->cancel();
    updateState();
}

void OnlineTab::showFound()
{
    m_store.replace(FilmVector(m_found), FilmListMeta());
    QVector<int> rows(m_store.size());
    for (int i = 0; i < rows.size(); ++i)
        rows[i] = i;
    m_view->setRows(rows);
    updateState();
}

void OnlineTab::updateState()
{
    bool busy = false, more = false;
    QStringList errors;
    for (int i = 0; i < kProviders; ++i) {
        busy = busy || m_search[i]->isBusy();
        more = more || m_search[i]->hasMore();
        if (!m_errors[i].isEmpty())
            errors << QStringLiteral("%1: %2").arg(QLatin1String(kProviderNames[i]), m_errors[i]);
    }
    m_go->setText(busy ? tr("Cancel") : tr("Search"));
    m_more->setEnabled(!busy && more);
    if (!m_searched)
        return;
    QString text = busy ? tr("Searching … %1 results so far").arg(m_found.size()) : tr("%1 results").arg(m_found.size());
    if (!errors.isEmpty())
        text += QStringLiteral(" · ") + tr("Not reachable: %1").arg(errors.join(QStringLiteral("; ")));
    m_info->setText(text);
}
