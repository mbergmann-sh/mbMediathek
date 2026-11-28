// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmstab.h"
#include "savefilmdialog.h"
#include "sendericons.h"

#include "abodialog.h"
#include "appcontext.h"
#include "filmtablemodel.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

FilmsTab::FilmsTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
    m_model = new FilmTableModel(ctx, this);

    // --- filter bar -------------------------------------------------------
    m_sender = new QComboBox;
    m_sender->setMinimumContentsLength(12);
    m_sender->setIconSize(SenderIcons::badgeSize());
    m_thema = new QComboBox;
    m_thema->setEditable(true);
    m_thema->setInsertPolicy(QComboBox::NoInsert);
    m_thema->setMinimumContentsLength(24);
    m_thema->completer()->setCompletionMode(QCompleter::PopupCompletion);
    m_thema->completer()->setFilterMode(Qt::MatchContains);
    m_thema->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search … (comma = or, #: = regular expression)"));
    m_search->setClearButtonEnabled(true);
    m_searchIn = new QComboBox;
    m_searchIn->addItems({tr("Topic/title"), tr("Title"), tr("Topic"),
                          tr("Topic/title/description")});
    auto *reset = new QToolButton;
    reset->setText(tr("Reset filter"));
    connect(reset, &QToolButton::clicked, this, &FilmsTab::resetFilter);

    m_minDur = new QSpinBox;
    m_minDur->setRange(0, 600);
    m_minDur->setSuffix(tr(" min"));
    m_minDur->setSpecialValueText(QStringLiteral("–"));
    m_maxDur = new QSpinBox;
    m_maxDur->setRange(0, 600);
    m_maxDur->setSuffix(tr(" min"));
    m_maxDur->setSpecialValueText(QStringLiteral("∞"));
    m_days = new QSpinBox;
    m_days->setRange(0, 3650);
    m_days->setSuffix(tr(" days"));
    m_days->setSpecialValueText(tr("all"));

    auto cb = [](const QString &t) { return new QCheckBox(t); };
    m_onlyNew = cb(tr("New only"));
    m_onlyHd = cb(tr("HD only"));
    m_onlySub = cb(tr("With subtitles only"));
    m_onlyBookmarks = cb(tr("Bookmarked only"));
    m_hideSeen = cb(tr("Hide watched"));
    m_hideAbos = cb(tr("Hide subscriptions"));
    m_hideTrailer = cb(tr("No trailers/teasers"));
    m_hideAd = cb(tr("No audio description"));
    m_hideSign = cb(tr("No sign language"));
    m_onlyLive = cb(tr("Livestreams only"));
    m_hideLive = cb(tr("No livestreams"));

    auto *grid = new QGridLayout;
    grid->addWidget(new QLabel(tr("Channel:")), 0, 0);
    grid->addWidget(m_sender, 0, 1);
    grid->addWidget(new QLabel(tr("Topic:")), 0, 2);
    grid->addWidget(m_thema, 0, 3);
    grid->addWidget(m_search, 0, 4);
    grid->addWidget(m_searchIn, 0, 5);
    grid->addWidget(reset, 0, 6);
    grid->setColumnStretch(3, 2);
    grid->setColumnStretch(4, 3);

    auto *row2 = new QHBoxLayout;
    row2->addWidget(new QLabel(tr("Duration from")));
    row2->addWidget(m_minDur);
    row2->addWidget(new QLabel(tr("to")));
    row2->addWidget(m_maxDur);
    row2->addSpacing(12);
    row2->addWidget(new QLabel(tr("Period:")));
    row2->addWidget(m_days);
    row2->addSpacing(12);
    for (QCheckBox *c : {m_onlyNew, m_onlyHd, m_onlySub, m_onlyBookmarks, m_hideSeen, m_hideAbos})
        row2->addWidget(c);
    row2->addStretch();
    auto *row3 = new QHBoxLayout;
    for (QCheckBox *c : {m_hideTrailer, m_hideAd, m_hideSign, m_onlyLive, m_hideLive})
        row3->addWidget(c);
    row3->addStretch();

    // --- table + info -----------------------------------------------------
    m_table = new QTableView;
    m_table->setObjectName(QStringLiteral("filmsTable"));
    m_table->setModel(m_model);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(FilmTableModel::ColDate, Qt::DescendingOrder);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 6);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setWordWrap(false);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->setAlternatingRowColors(true);
    m_table->setIconSize(SenderIcons::badgeSize());
    const int cw[] = {50, 150, 220, 380, 85, 70, 70, 80, 35, 35, 70, 120};
    for (int i = 0; i < FilmTableModel::ColCount; ++i)
        m_table->setColumnWidth(i, cw[i]);

    m_info = new QTextBrowser;
    m_info->setOpenExternalLinks(true);
    m_info->setMinimumHeight(60);

    auto *split = new QSplitter(Qt::Vertical);
    split->setObjectName(QStringLiteral("filmsSplitter"));
    split->addWidget(m_table);
    split->addWidget(m_info);
    split->setStretchFactor(0, 5);
    split->setStretchFactor(1, 1);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(grid);
    lay->addLayout(row2);
    lay->addLayout(row3);
    lay->addWidget(split, 1);

    // --- wiring -----------------------------------------------------------
    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(300);
    connect(m_debounce, &QTimer::timeout, this, &FilmsTab::applyFilter);
    auto trigger = [this] {
        if (!m_updatingLists)
            m_debounce->start();
    };
    connect(m_sender, &QComboBox::currentIndexChanged, this, [this, trigger] {
        if (m_updatingLists)
            return;
        // Thema list depends on the sender.
        m_updatingLists = true;
        const QString sender = m_sender->currentIndex() > 0 ? m_sender->currentText() : QString();
        m_thema->clear();
        m_thema->addItem(QString());
        m_thema->addItems(m_ctx->store.themen(sender));
        m_updatingLists = false;
        trigger();
    });
    connect(m_thema, &QComboBox::currentTextChanged, this, trigger);
    connect(m_search, &QLineEdit::textChanged, this, trigger);
    connect(m_searchIn, &QComboBox::currentIndexChanged, this, trigger);
    for (QSpinBox *s : {m_minDur, m_maxDur, m_days})
        connect(s, &QSpinBox::valueChanged, this, trigger);
    for (QCheckBox *c : {m_onlyNew, m_onlyHd, m_onlySub, m_onlyBookmarks, m_hideSeen, m_hideAbos, m_hideTrailer,
                         m_hideAd, m_hideSign, m_onlyLive, m_hideLive})
        connect(c, &QCheckBox::toggled, this, trigger);

    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &FilmsTab::updateDescription);
    connect(m_table, &QTableView::doubleClicked, this, &FilmsTab::playSelected);
    connect(m_table, &QTableView::customContextMenuRequested, this, &FilmsTab::showContextMenu);

    auto refresh = [this] { m_model->refreshAll(); };
    connect(&ctx->seen, &History::changed, this, refresh);
    connect(&ctx->abos, &AboList::changed, this, refresh);
    connect(&ctx->bookmarks, &Bookmarks::changed, this, [this] { m_model->setBookmarks(m_ctx->bookmarkedUrls()); });
    connect(&ctx->blacklist, &Blacklist::changed, this, trigger);
    connect(&ctx->store, &FilmStore::changed, this, &FilmsTab::reloadFilterLists);

    restoreFilterState();
}

FilmFilter FilmsTab::currentFilter() const
{
    FilmFilter f;
    f.sender = m_sender->currentIndex() > 0 ? m_sender->currentText() : QString();
    f.thema = m_thema->currentText();
    f.text = m_search->text();
    f.searchIn = FilmFilter::SearchIn(m_searchIn->currentIndex());
    f.minDurationMin = m_minDur->value();
    f.maxDurationMin = m_maxDur->value();
    f.days = m_days->value();
    f.onlyNew = m_onlyNew->isChecked();
    f.onlyHd = m_onlyHd->isChecked();
    f.onlySubtitles = m_onlySub->isChecked();
    f.onlyBookmarked = m_onlyBookmarks->isChecked();
    f.hideSeen = m_hideSeen->isChecked();
    f.hideAbos = m_hideAbos->isChecked();
    f.hideTrailer = m_hideTrailer->isChecked();
    f.hideAudioDescription = m_hideAd->isChecked();
    f.hideSignLanguage = m_hideSign->isChecked();
    f.onlyLivestreams = m_onlyLive->isChecked();
    f.hideLivestreams = m_hideLive->isChecked();
    return f;
}

void FilmsTab::reloadFilterLists()
{
    m_updatingLists = true;
    QString sender = m_sender->currentIndex() > 0 ? m_sender->currentText() : QString();
    QString thema = m_thema->currentText();
    if (m_selectionPending && m_ctx->store.size() > 0) {
        sender = m_savedSender;
        thema = m_savedThema;
        m_selectionPending = false;
    }
    m_sender->clear();
    m_sender->addItem(tr("all"));
    for (const QString &name : m_ctx->store.senders())
        m_sender->addItem(SenderIcons::icon(name), name);
    const int si = m_sender->findText(sender);
    m_sender->setCurrentIndex(si > 0 ? si : 0);
    m_thema->clear();
    m_thema->addItem(QString());
    m_thema->addItems(m_ctx->store.themen(m_sender->currentIndex() > 0 ? m_sender->currentText() : QString()));
    m_thema->setCurrentText(thema);
    m_updatingLists = false;
    m_model->setBookmarks(m_ctx->bookmarkedUrls());
    applyFilter();
}

void FilmsTab::applyFilter()
{
    m_debounce->stop();
    const FilmFilter f = currentFilter();
    const QSet<QString> bm = m_ctx->bookmarkedUrls();
    QElapsedTimer t;
    t.start();
    const int current = currentFilm();
    m_model->setRows(f.apply(m_ctx->store, m_ctx->filterContext(&bm)));
    if (current >= 0) {
        const int row = m_model->rowOfFilm(current);
        if (row >= 0)
            m_table->selectRow(row);
    }
    saveFilterState();
    emit filterApplied(m_model->rowCount());
    updateDescription();
}

int FilmsTab::visibleCount() const { return m_model->rowCount(); }

int FilmsTab::currentFilm() const
{
    const QModelIndex idx = m_table->currentIndex();
    return idx.isValid() ? m_model->filmIndex(idx.row()) : -1;
}

QVector<int> FilmsTab::selectedFilms() const
{
    QVector<int> out;
    const QModelIndexList rows = m_table->selectionModel()->selectedRows();
    for (const QModelIndex &i : rows)
        out.append(m_model->filmIndex(i.row()));
    if (out.isEmpty() && currentFilm() >= 0)
        out.append(currentFilm());
    return out;
}

void FilmsTab::updateDescription()
{
    const int fi = currentFilm();
    if (fi < 0) {
        m_info->clear();
        return;
    }
    const Film &f = m_ctx->store.at(fi);
    QString html = QStringLiteral("<b>%1 · %2</b><br><b style='font-size:large'>%3</b><br>")
                       .arg(f.sender.toHtmlEscaped(), f.thema.toHtmlEscaped(), f.title.toHtmlEscaped());
    QStringList facts;
    if (!f.dateString().isEmpty())
        facts << f.dateString() + QLatin1Char(' ') + f.timeString();
    if (f.durationSecs > 0)
        facts << tr("%1 min").arg(f.durationSecs / 60);
    if (f.sizeMb > 0)
        facts << QStringLiteral("%1 MB").arg(f.sizeMb);
    if (!f.geo.isEmpty())
        facts << tr("Geo: %1").arg(f.geo);
    if (f.hasHd())
        facts << QStringLiteral("HD");
    if (f.hasSubtitle())
        facts << tr("Subtitles");
    html += facts.join(QStringLiteral(" · ")).toHtmlEscaped();
    html += QStringLiteral("<p>%1</p>").arg(f.descriptionText().toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")));
    if (!f.website.isEmpty())
        html += tr("<a href=\"%1\">Open website</a>").arg(f.website.toHtmlEscaped());
    m_info->setHtml(html);
}

void FilmsTab::playSelected()
{
    const int fi = currentFilm();
    if (fi < 0)
        return;
    QString err;
    if (!m_ctx->play(m_ctx->store.at(fi), m_ctx->settings.resolution, &err))
        QMessageBox::warning(this, tr("Play"),
                             err + tr("\n\nThe player can be configured in the settings."));
    else
        emit statusMessage(tr("Playing: %1").arg(m_ctx->store.at(fi).title));
}

void FilmsTab::downloadSelected()
{
    saveSelected(false);
}

void FilmsTab::saveSelected(bool forceDialog)
{
    QVector<Film> films;
    for (int fi : selectedFilms())
        films << m_ctx->store.at(fi);
    if (films.isEmpty())
        return;
    const int n = SaveFilmDialog::saveFilms(m_ctx, films, this, forceDialog);
    if (n < 0)
        return;
    emit statusMessage(n > 0 ? tr("%1 download(s) created").arg(n)
                             : tr("Download already exists"));
}

void FilmsTab::bookmarkSelected()
{
    for (int fi : selectedFilms())
        m_ctx->bookmarks.toggle(m_ctx->store.at(fi));
}

void FilmsTab::markSeen(bool seen)
{
    for (int fi : selectedFilms()) {
        const Film &f = m_ctx->store.at(fi);
        if (seen)
            m_ctx->seen.add(f.url, f.thema + QStringLiteral(" - ") + f.title);
        else
            m_ctx->seen.remove(f.url);
    }
}

void FilmsTab::createAboFromCurrent()
{
    const int fi = currentFilm();
    Abo a;
    if (fi >= 0) {
        const Film &f = m_ctx->store.at(fi);
        a.name = f.thema;
        a.sender = f.sender;
        a.thema = f.thema;
    }
    AboDialog dlg(m_ctx, a, this);
    if (dlg.exec() == QDialog::Accepted)
        m_ctx->abos.add(dlg.abo());
}

void FilmsTab::createBlacklistFromCurrent()
{
    const int fi = currentFilm();
    if (fi < 0)
        return;
    const Film &f = m_ctx->store.at(fi);
    QMenu menu;
    QAction *thema = menu.addAction(tr("Hide topic “%1” (%2)").arg(f.thema, f.sender));
    QAction *title = menu.addAction(tr("Hide title “%1”").arg(f.title.left(60)));
    QAction *sender = menu.addAction(tr("Hide channel “%1”").arg(f.sender));
    QAction *chosen = menu.exec(QCursor::pos());
    BlacklistRule r;
    if (chosen == thema) {
        r.sender = f.sender;
        r.thema = f.thema;
    } else if (chosen == title) {
        r.sender = f.sender;
        r.thema = f.thema;
        r.title = f.title;
    } else if (chosen == sender) {
        r.sender = f.sender;
    } else {
        return;
    }
    m_ctx->blacklist.add(r);
    emit statusMessage(tr("Blacklist entry created"));
}

void FilmsTab::showContextMenu(const QPoint &pos)
{
    const QModelIndex idx = m_table->indexAt(pos);
    if (!idx.isValid())
        return;
    const int fi = m_model->filmIndex(idx.row());
    const Film &f = m_ctx->store.at(fi);
    QMenu menu(this);
    menu.addAction(tr("Play"), this, &FilmsTab::playSelected);
    QMenu *playIn = menu.addMenu(tr("Play in …"));
    const struct { const char *label; Resolution r; } res[] = {
        {QT_TR_NOOP("high quality (HD)"), Resolution::High}, {QT_TR_NOOP("normal quality"), Resolution::Normal},
        {QT_TR_NOOP("low quality"), Resolution::Low}};
    for (const auto &r : res) {
        Resolution rr = r.r;
        playIn->addAction(tr(r.label), this, [this, fi, rr] {
            QString err;
            if (!m_ctx->play(m_ctx->store.at(fi), rr, &err))
                QMessageBox::warning(this, tr("Play"), err);
        });
    }
    menu.addAction(tr("Save …"), this, [this] { saveSelected(true); });
    QMenu *saveIn = menu.addMenu(tr("Save directly in"));
    for (const auto &r : res) {
        Resolution rr = r.r;
        saveIn->addAction(tr(r.label), this, [this, fi, rr] { m_ctx->download(m_ctx->store.at(fi), rr); });
    }
    menu.addSeparator();
    menu.addAction(m_ctx->bookmarks.contains(f.url) ? tr("Remove from bookmarks")
                                                    : tr("Bookmark film"),
                   this, &FilmsTab::bookmarkSelected);
    if (m_ctx->seen.contains(f.url))
        menu.addAction(tr("Mark as unwatched"), this, [this] { markSeen(false); });
    else
        menu.addAction(tr("Mark as watched"), this, [this] { markSeen(true); });
    menu.addSeparator();
    menu.addAction(tr("Create subscription from film …"), this, &FilmsTab::createAboFromCurrent);
    menu.addAction(tr("Create blacklist entry …"), this, &FilmsTab::createBlacklistFromCurrent);
    menu.addSeparator();
    QMenu *filter = menu.addMenu(tr("Filter by"));
    filter->addAction(tr("Channel “%1”").arg(f.sender), this, [this, f] {
        m_sender->setCurrentText(f.sender);
    });
    filter->addAction(tr("Topic “%1”").arg(f.thema), this, [this, f] {
        m_sender->setCurrentText(f.sender);
        m_thema->setCurrentText(f.thema);
    });
    QMenu *copy = menu.addMenu(tr("Copy URL"));
    copy->addAction(tr("Film URL (HD)"), this, [f] { QApplication::clipboard()->setText(f.urlFor(Resolution::High)); });
    copy->addAction(tr("Film URL (normal)"), this, [f] { QApplication::clipboard()->setText(f.url); });
    copy->addAction(tr("Film URL (low)"), this, [f] { QApplication::clipboard()->setText(f.urlFor(Resolution::Low)); });
    if (f.hasSubtitle())
        copy->addAction(tr("Subtitle URL"), this, [f] { QApplication::clipboard()->setText(f.urlSubtitle); });
    if (!f.website.isEmpty()) {
        copy->addAction(tr("Website URL"), this, [f] { QApplication::clipboard()->setText(f.website); });
        menu.addAction(tr("Open website"), this, [f] { QDesktopServices::openUrl(QUrl(f.website)); });
    }
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void FilmsTab::resetFilter()
{
    m_updatingLists = true;
    m_sender->setCurrentIndex(0);
    m_thema->clear();
    m_thema->addItem(QString());
    m_thema->addItems(m_ctx->store.themen(QString()));
    m_search->clear();
    m_searchIn->setCurrentIndex(0);
    m_minDur->setValue(0);
    m_maxDur->setValue(0);
    m_days->setValue(0);
    for (QCheckBox *c : {m_onlyNew, m_onlyHd, m_onlySub, m_onlyBookmarks, m_hideSeen, m_hideAbos, m_hideTrailer,
                         m_hideAd, m_hideSign, m_onlyLive, m_hideLive})
        c->setChecked(false);
    m_updatingLists = false;
    applyFilter();
}

void FilmsTab::focusSearch()
{
    m_search->setFocus();
    m_search->selectAll();
}

void FilmsTab::saveFilterState() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("filter"));
    s.setValue(QStringLiteral("searchIn"), m_searchIn->currentIndex());
    s.setValue(QStringLiteral("minDur"), m_minDur->value());
    s.setValue(QStringLiteral("maxDur"), m_maxDur->value());
    s.setValue(QStringLiteral("days"), m_days->value());
    s.setValue(QStringLiteral("onlyNew"), m_onlyNew->isChecked());
    s.setValue(QStringLiteral("onlyHd"), m_onlyHd->isChecked());
    s.setValue(QStringLiteral("onlySub"), m_onlySub->isChecked());
    s.setValue(QStringLiteral("hideSeen"), m_hideSeen->isChecked());
    s.setValue(QStringLiteral("hideAbos"), m_hideAbos->isChecked());
    s.setValue(QStringLiteral("hideTrailer"), m_hideTrailer->isChecked());
    s.setValue(QStringLiteral("hideAd"), m_hideAd->isChecked());
    s.setValue(QStringLiteral("hideSign"), m_hideSign->isChecked());
    s.setValue(QStringLiteral("hideLive"), m_hideLive->isChecked());
    s.setValue(QStringLiteral("sender"), m_sender->currentIndex() > 0 ? m_sender->currentText() : QString());
    s.setValue(QStringLiteral("thema"), m_thema->currentText());
    s.endGroup();
}

void FilmsTab::restoreFilterState()
{
    m_updatingLists = true;
    QSettings s;
    s.beginGroup(QStringLiteral("filter"));
    m_searchIn->setCurrentIndex(s.value(QStringLiteral("searchIn"), 0).toInt());
    m_minDur->setValue(s.value(QStringLiteral("minDur"), 0).toInt());
    m_maxDur->setValue(s.value(QStringLiteral("maxDur"), 0).toInt());
    m_days->setValue(s.value(QStringLiteral("days"), 0).toInt());
    m_onlyNew->setChecked(s.value(QStringLiteral("onlyNew")).toBool());
    m_onlyHd->setChecked(s.value(QStringLiteral("onlyHd")).toBool());
    m_onlySub->setChecked(s.value(QStringLiteral("onlySub")).toBool());
    m_hideSeen->setChecked(s.value(QStringLiteral("hideSeen")).toBool());
    m_hideAbos->setChecked(s.value(QStringLiteral("hideAbos")).toBool());
    m_hideTrailer->setChecked(s.value(QStringLiteral("hideTrailer")).toBool());
    m_hideAd->setChecked(s.value(QStringLiteral("hideAd")).toBool());
    m_hideSign->setChecked(s.value(QStringLiteral("hideSign")).toBool());
    m_hideLive->setChecked(s.value(QStringLiteral("hideLive")).toBool());
    m_savedSender = s.value(QStringLiteral("sender")).toString();
    m_selectionPending = true;
    m_savedThema = s.value(QStringLiteral("thema")).toString();
    s.endGroup();
    m_updatingLists = false;
}
