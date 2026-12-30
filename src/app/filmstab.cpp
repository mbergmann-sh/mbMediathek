// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmstab.h"
#include "sendericons.h"

#include "abodialog.h"
#include "appcontext.h"
#include "filmtablemodel.h"
#include "filmview.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

FilmsTab::FilmsTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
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
    m_hideDuplicates = cb(tr("No duplicates"));
    m_hideDuplicates->setToolTip(tr("Shows films that several channels offer only once"));
    m_hideGeo = cb(tr("No geo-blocked"));
    m_hideGeo->setToolTip(tr("Hides films that cannot be played in your country (see the settings)"));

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
    for (QCheckBox *c : {m_hideTrailer, m_hideAd, m_hideSign, m_onlyLive, m_hideLive, m_hideDuplicates, m_hideGeo})
        row3->addWidget(c);
    row3->addStretch();

    // --- saved filters ----------------------------------------------------
    m_saved = new QComboBox;
    m_saved->setMinimumContentsLength(18);
    m_saved->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_savedMenuButton = new QToolButton;
    m_savedMenuButton->setText(tr("Filter …"));
    m_savedMenuButton->setPopupMode(QToolButton::InstantPopup);
    auto *savedMenu = new QMenu(m_savedMenuButton);
    m_savedMenuButton->setMenu(savedMenu);
    connect(savedMenu, &QMenu::aboutToShow, this, [this, savedMenu] { fillSavedMenu(savedMenu); });
    row3->addWidget(m_saved);
    row3->addWidget(m_savedMenuButton);
    connect(m_saved, &QComboBox::activated, this, [this](int i) {
        if (i > 0 && i <= m_ctx->filters.size())
            setFilter(m_ctx->filters.items().at(i - 1).filter);
    });
    connect(&ctx->filters, &SavedFilters::changed, this, [this] { reloadSavedFilters(m_saved->currentText()); });
    // --- table + info -----------------------------------------------------
    m_view = new FilmView(ctx, &ctx->store, QStringLiteral("films"));
    connect(m_view, &FilmView::statusMessage, this, &FilmsTab::statusMessage);
    connect(m_view, &FilmView::aboutToShowMenu, this, &FilmsTab::extendMenu);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(grid);
    lay->addLayout(row2);
    lay->addLayout(row3);
    lay->addWidget(m_view, 1);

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
                         m_hideAd, m_hideSign, m_onlyLive, m_hideLive, m_hideDuplicates, m_hideGeo})
        connect(c, &QCheckBox::toggled, this, trigger);

    connect(&ctx->blacklist, &Blacklist::changed, this, trigger);
    connect(&ctx->store, &FilmStore::changed, this, &FilmsTab::reloadFilterLists);

    m_updatingLists = true;
    m_sender->addItem(tr("all"));
    m_updatingLists = false;
    reloadSavedFilters(QString());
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
    f.hideDuplicates = m_hideDuplicates->isChecked();
    f.hideGeoBlocked = m_hideGeo->isChecked();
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
    applyFilter();
}

void FilmsTab::applyFilter()
{
    m_debounce->stop();
    const FilmFilter f = currentFilter();
    const QSet<QString> bm = m_ctx->bookmarkedUrls();
    m_view->setRows(f.apply(m_ctx->store, m_ctx->filterContext(&bm)));
    saveFilterState();
    emit filterApplied(visibleCount());
}

int FilmsTab::visibleCount() const { return m_view->model()->rowCount(); }

void FilmsTab::setFilter(const FilmFilter &f)
{
    m_updatingLists = true;
    // A channel that is missing in the current list must not silently become "all".
    if (!f.sender.isEmpty() && m_sender->findText(f.sender) < 0)
        m_sender->addItem(SenderIcons::icon(f.sender), f.sender);
    m_sender->setCurrentIndex(f.sender.isEmpty() ? 0 : m_sender->findText(f.sender));
    m_thema->clear();
    m_thema->addItem(QString());
    m_thema->addItems(m_ctx->store.themen(f.sender));
    m_thema->setCurrentText(f.thema);
    m_search->setText(f.text);
    m_searchIn->setCurrentIndex(int(f.searchIn));
    m_minDur->setValue(f.minDurationMin);
    m_maxDur->setValue(f.maxDurationMin);
    m_days->setValue(f.days);
    m_onlyNew->setChecked(f.onlyNew);
    m_onlyHd->setChecked(f.onlyHd);
    m_onlySub->setChecked(f.onlySubtitles);
    m_onlyBookmarks->setChecked(f.onlyBookmarked);
    m_hideSeen->setChecked(f.hideSeen);
    m_hideAbos->setChecked(f.hideAbos);
    m_hideTrailer->setChecked(f.hideTrailer);
    m_hideAd->setChecked(f.hideAudioDescription);
    m_hideSign->setChecked(f.hideSignLanguage);
    m_onlyLive->setChecked(f.onlyLivestreams);
    m_hideLive->setChecked(f.hideLivestreams);
    m_hideDuplicates->setChecked(f.hideDuplicates);
    m_hideGeo->setChecked(f.hideGeoBlocked);
    m_updatingLists = false;
    applyFilter();
}

void FilmsTab::reloadSavedFilters(const QString &current)
{
    m_saved->clear();
    m_saved->addItem(tr("– Saved filters –"));
    for (const SavedFilters::Entry &e : m_ctx->filters.items())
        m_saved->addItem(e.name);
    m_saved->setCurrentIndex(m_ctx->filters.indexOf(current) + 1);
}

void FilmsTab::fillSavedMenu(QMenu *menu)
{
    menu->clear();
    const int index = m_saved->currentIndex() - 1;
    const QString name = index >= 0 ? m_saved->currentText() : QString();
    menu->addAction(tr("Save filter as …"), this, [this, name] {
        bool ok = false;
        const QString n = QInputDialog::getText(this, tr("Save filter"), tr("Name:"), QLineEdit::Normal, name, &ok)
                              .trimmed();
        if (!ok || n.isEmpty())
            return;
        if (m_ctx->filters.indexOf(n) >= 0
            && QMessageBox::question(this, tr("Save filter"), tr("Replace the filter “%1”?").arg(n)) != QMessageBox::Yes)
            return;
        m_ctx->filters.set(n, currentFilter());
        reloadSavedFilters(n);
    });
    if (index < 0)
        return;
    menu->addAction(tr("Save changes in “%1”").arg(name), this, [this, name] {
        m_ctx->filters.set(name, currentFilter());
        emit statusMessage(tr("Filter saved"));
    });
    menu->addAction(tr("Rename “%1” …").arg(name), this, [this, name] {
        bool ok = false;
        const QString n = QInputDialog::getText(this, tr("Rename filter"), tr("Name:"), QLineEdit::Normal, name, &ok)
                              .trimmed();
        if (!ok || n == name)
            return;
        if (m_ctx->filters.rename(m_ctx->filters.indexOf(name), n))
            reloadSavedFilters(n);
        else
            QMessageBox::information(this, tr("Rename filter"), tr("This name is empty or already in use."));
    });
    menu->addAction(tr("Delete “%1”").arg(name), this, [this, name] {
        if (QMessageBox::question(this, tr("Delete filter"), tr("Delete the filter “%1”?").arg(name)) == QMessageBox::Yes)
            m_ctx->filters.removeAt(m_ctx->filters.indexOf(name));
    });
}

void FilmsTab::createAboFromCurrent()
{
    const int fi = m_view->currentFilm();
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
    const int fi = m_view->currentFilm();
    if (fi < 0)
        return;
    const Film f = m_ctx->store.at(fi); // a copy: the list may be updated while the menu is open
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

void FilmsTab::extendMenu(QMenu *menu, const Film &f)
{
    menu->addSeparator();
    menu->addAction(tr("Create subscription from film …"), this, &FilmsTab::createAboFromCurrent);
    menu->addAction(tr("Create blacklist entry …"), this, &FilmsTab::createBlacklistFromCurrent);
    QMenu *filter = menu->addMenu(tr("Filter by"));
    filter->addAction(tr("Channel “%1”").arg(f.sender), this, [this, f] {
        m_sender->setCurrentText(f.sender);
    });
    filter->addAction(tr("Topic “%1”").arg(f.thema), this, [this, f] {
        m_sender->setCurrentText(f.sender);
        m_thema->setCurrentText(f.thema);
    });
}

void FilmsTab::resetFilter()
{
    m_saved->setCurrentIndex(0);
    setFilter(FilmFilter());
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
    s.setValue(QStringLiteral("hideDuplicates"), m_hideDuplicates->isChecked());
    s.setValue(QStringLiteral("hideGeo"), m_hideGeo->isChecked());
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
    m_hideDuplicates->setChecked(s.value(QStringLiteral("hideDuplicates")).toBool());
    m_hideGeo->setChecked(s.value(QStringLiteral("hideGeo")).toBool());
    m_savedSender = s.value(QStringLiteral("sender")).toString();
    m_selectionPending = true;
    m_savedThema = s.value(QStringLiteral("thema")).toString();
    s.endGroup();
    m_updatingLists = false;
}
