// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "filmview.h"

#include "appcontext.h"
#include "filmtablemodel.h"
#include "savefilmdialog.h"
#include "sendericons.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QTableView>
#include <QTextBrowser>

FilmView::FilmView(AppContext *ctx, FilmStore *store, const QString &name, QWidget *parent)
    : QSplitter(Qt::Vertical, parent), m_ctx(ctx), m_store(store)
{
    setObjectName(name + QStringLiteral("Splitter"));
    m_model = new FilmTableModel(ctx, store, this);

    m_table = new QTableView;
    // The number is increased whenever columns are added: old widths would not fit any more.
    m_table->setObjectName(name + QStringLiteral("Table2"));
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
    const int cw[] = {50, 150, 220, 380, 85, 70, 70, 80, 35, 35, 70, 120, 80};
    static_assert(sizeof(cw) / sizeof(cw[0]) == FilmTableModel::ColCount);
    for (int i = 0; i < FilmTableModel::ColCount; ++i)
        m_table->setColumnWidth(i, cw[i]);

    m_info = new QTextBrowser;
    m_info->setOpenExternalLinks(true);
    m_info->setMinimumHeight(60);
    addWidget(m_table);
    addWidget(m_info);
    setStretchFactor(0, 5);
    setStretchFactor(1, 1);

    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &FilmView::updateDescription);
    connect(m_table, &QTableView::doubleClicked, this, &FilmView::play);
    connect(m_table, &QTableView::customContextMenuRequested, this, &FilmView::showContextMenu);
    connect(m_table->horizontalHeader(), &QHeaderView::sortIndicatorChanged, this, [this] {
        if (m_table->currentIndex().isValid())
            m_table->scrollTo(m_table->currentIndex());
    }, Qt::QueuedConnection);

    connect(m_store, &FilmStore::aboutToChange, this, &FilmView::rememberSelection);
    auto refresh = [this] { m_model->refreshAll(); };
    connect(&ctx->seen, &History::changed, this, refresh);
    connect(&ctx->abos, &AboList::changed, this, refresh);
    auto bookmarks = [this] { m_model->setBookmarks(m_ctx->bookmarkedUrls()); };
    connect(&ctx->bookmarks, &Bookmarks::changed, this, bookmarks);
    bookmarks();
}

bool FilmView::isFilmList() const { return m_store == &m_ctx->store; }

int FilmView::currentFilm() const
{
    const QModelIndex idx = m_table->currentIndex();
    return idx.isValid() ? m_model->filmIndex(idx.row()) : -1;
}

QVector<int> FilmView::selectedIndexes() const
{
    QVector<int> out;
    for (const QModelIndex &i : m_table->selectionModel()->selectedRows())
        out.append(m_model->filmIndex(i.row()));
    if (out.isEmpty() && currentFilm() >= 0)
        out.append(currentFilm());
    return out;
}

QVector<Film> FilmView::selectedFilms() const
{
    QVector<Film> out;
    for (int i : selectedIndexes())
        out.append(m_store->at(i));
    return out;
}

void FilmView::rememberSelection()
{
    m_selectedUrls.clear();
    for (const Film &f : selectedFilms())
        m_selectedUrls << f.url;
    m_currentUrl = currentFilm() >= 0 ? m_store->at(currentFilm()).url.toString() : QString();
    m_model->setRows({}); // the film indexes are about to become invalid
}

void FilmView::setRows(const QVector<int> &rows)
{
    QVector<int> selected = selectedIndexes();
    int current = currentFilm();
    const bool restoring = !m_currentUrl.isEmpty();
    if (restoring) {
        for (const QString &url : std::as_const(m_selectedUrls))
            if (const int i = m_store->indexOfUrl(url); i >= 0)
                selected.append(i);
        current = m_store->indexOfUrl(m_currentUrl);
        m_selectedUrls.clear();
        m_currentUrl.clear();
    }
    m_model->setRows(rows);
    if (!selected.isEmpty()) {
        QHash<int, int> rowOf;
        for (int i : std::as_const(selected))
            rowOf.insert(i, -1);
        const QVector<int> &shown = m_model->rows();
        for (int r = 0; r < shown.size(); ++r)
            if (const auto it = rowOf.find(shown.at(r)); it != rowOf.end())
                it.value() = r;
        QItemSelection sel;
        for (int r : std::as_const(rowOf))
            if (r >= 0)
                sel.select(m_model->index(r, 0), m_model->index(r, FilmTableModel::ColCount - 1));
        if (const int row = rowOf.value(current, -1); row >= 0) {
            m_table->selectionModel()->setCurrentIndex(m_model->index(row, 0), QItemSelectionModel::NoUpdate);
            m_table->scrollTo(m_model->index(row, 0));
        }
        m_table->selectionModel()->select(sel, QItemSelectionModel::ClearAndSelect);
    }
    updateDescription();
}

void FilmView::updateDescription()
{
    const int fi = currentFilm();
    QString html;
    if (fi >= 0) {
        const Film &f = m_store->at(fi);
        html = QStringLiteral("<b>%1 · %2</b><br><b style='font-size:large'>%3</b><br>")
                   .arg(f.sender.toHtmlEscaped(), f.thema.toHtmlEscaped(), f.title.toHtmlEscaped());
        QStringList facts;
        if (!f.dateString().isEmpty())
            facts << f.dateString() + QLatin1Char(' ') + f.timeString();
        if (f.durationSecs > 0)
            facts << tr("%1 min").arg(f.durationSecs / 60);
        if (f.episode > 0)
            facts << tr("Season %1, episode %2").arg(f.season).arg(f.episode);
        if (f.sizeMb > 0)
            facts << QStringLiteral("%1 MB").arg(f.sizeMb);
        if (!f.geo.isEmpty())
            facts << (f.isGeoBlocked(m_ctx->settings.country)
                          ? tr("Geo: %1 (not available in your country)") : tr("Geo: %1")).arg(f.geo);
        if (f.hasHd())
            facts << QStringLiteral("HD");
        if (f.hasSubtitle())
            facts << tr("Subtitles");
        html += facts.join(QStringLiteral(" · ")).toHtmlEscaped();
        html += QStringLiteral("<p>%1</p>").arg(f.descriptionText().toHtmlEscaped()
                                                    .replace(QLatin1Char('\n'), QStringLiteral("<br>")));
        if (!f.website.isEmpty())
            html += tr("<a href=\"%1\">Open website</a>").arg(f.website.toString().toHtmlEscaped());
    }
    if (html == m_html)
        return; // keep the scroll position
    m_html = html;
    m_info->setHtml(html);
}

void FilmView::playFilm(const Film &film, Resolution res)
{
    QString err;
    if (m_ctx->play(film, res, &err))
        emit statusMessage(tr("Playing: %1").arg(film.title));
    else
        QMessageBox::warning(this, tr("Play"), err + tr("\n\nThe player can be configured in the settings."));
}

void FilmView::play()
{
    if (currentFilm() >= 0)
        playFilm(m_store->at(currentFilm()), m_ctx->settings.resolution);
}

void FilmView::save(bool forceDialog)
{
    const QVector<Film> films = selectedFilms();
    if (films.isEmpty())
        return;
    const int n = SaveFilmDialog::saveFilms(m_ctx, films, this, forceDialog);
    if (n >= 0)
        emit statusMessage(n > 0 ? tr("%1 download(s) created").arg(n) : tr("Download already exists"));
}

void FilmView::bookmark()
{
    for (const Film &f : selectedFilms())
        m_ctx->bookmarks.toggle(f);
}

void FilmView::markSeen(bool seen)
{
    const QVector<Film> films = selectedFilms();
    if (seen) {
        QHash<QString, History::Entry> entries;
        for (const Film &f : films)
            entries.insert(f.url, {QDate::currentDate(), f.thema + QStringLiteral(" - ") + f.title});
        m_ctx->seen.addAll(entries);
    } else {
        for (const Film &f : films)
            m_ctx->seen.remove(f.url);
    }
}

void FilmView::showContextMenu(const QPoint &pos)
{
    const QModelIndex idx = m_table->indexAt(pos);
    if (!idx.isValid())
        return;
    const Film f = m_store->at(m_model->filmIndex(idx.row())); // a copy, see selectedFilms()
    QMenu menu(this);
    menu.addAction(tr("Play"), this, [this, f] { playFilm(f, m_ctx->settings.resolution); });
    const struct { const char *label; Resolution r; } res[] = {
        {QT_TR_NOOP("high quality (HD)"), Resolution::High}, {QT_TR_NOOP("normal quality"), Resolution::Normal},
        {QT_TR_NOOP("low quality"), Resolution::Low}};
    const bool choice = f.hasHd() || !f.urlLow.isEmpty();
    if (choice) {
        QMenu *playIn = menu.addMenu(tr("Play in …"));
        for (const auto &r : res)
            playIn->addAction(tr(r.label), this, [this, f, rr = r.r] { playFilm(f, rr); });
    }
    menu.addAction(tr("Save …"), this, [this] { save(true); });
    if (choice) {
        QMenu *saveIn = menu.addMenu(tr("Save directly in"));
        for (const auto &r : res)
            saveIn->addAction(tr(r.label), this, [this, f, rr = r.r] { m_ctx->download(f, rr); });
    }
    menu.addSeparator();
    if (isFilmList())
        menu.addAction(m_ctx->bookmarks.contains(f.url) ? tr("Remove from bookmarks") : tr("Bookmark film"),
                       this, &FilmView::bookmark);
    if (m_ctx->seen.contains(f.url))
        menu.addAction(tr("Mark as unwatched"), this, [this] { markSeen(false); });
    else
        menu.addAction(tr("Mark as watched"), this, [this] { markSeen(true); });
    emit aboutToShowMenu(&menu, f);
    menu.addSeparator();
    QMenu *copy = menu.addMenu(tr("Copy URL"));
    auto add = [this, copy](const QString &label, const QString &url) {
        copy->addAction(label, this, [url] { QApplication::clipboard()->setText(url); });
    };
    if (f.hasHd())
        add(tr("Film URL (HD)"), f.urlFor(Resolution::High));
    add(tr("Film URL (normal)"), f.url);
    if (!f.urlLow.isEmpty())
        add(tr("Film URL (low)"), f.urlFor(Resolution::Low));
    if (f.hasSubtitle())
        add(tr("Subtitle URL"), f.urlSubtitle);
    if (!f.website.isEmpty()) {
        add(tr("Website URL"), f.website);
        menu.addAction(tr("Open website"), this, [f] { QDesktopServices::openUrl(QUrl(f.website)); });
    }
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}
