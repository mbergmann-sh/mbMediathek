// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "listtabs.h"
#include "savefilmdialog.h"
#include "sendericons.h"

#include "abodialog.h"
#include "appcontext.h"
#include "hitcounter.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QTableWidget *makeTable(const QStringList &headers)
{
    auto *t = new QTableWidget(0, int(headers.size()));
    t->setIconSize(SenderIcons::badgeSize());
    t->setHorizontalHeaderLabels(headers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->verticalHeader()->hide();
    t->horizontalHeader()->setStretchLastSection(true);
    t->setSortingEnabled(false);
    return t;
}

QTableWidgetItem *item(const QString &text, const QVariant &data = QVariant())
{
    auto *i = new QTableWidgetItem(text);
    if (data.isValid())
        i->setData(Qt::UserRole, data);
    return i;
}

// Shows how many films a rule matches; a rule without any is probably outdated or misspelled.
void showHits(QTableWidgetItem *it, int hits)
{
    it->setText(hits < 0 ? QString() : QLocale().toString(hits));
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (hits == 0)
        it->setForeground(QColor(0xf4, 0x47, 0x47));
}

QPushButton *button(QWidget *owner, const QString &text, std::function<void()> fn)
{
    auto *b = new QPushButton(text);
    QObject::connect(b, &QPushButton::clicked, owner, fn);
    return b;
}

} // namespace

// ---------------------------------------------------------------- Abos ----

AbosTab::AbosTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
    m_table = makeTable({tr("Active"), tr("Name"), tr("Films"), tr("Channel"), tr("Topic"),
                         tr("Title"), tr("Topic/title"), tr("Anywhere"),
                         tr("Duration"), tr("Target"), tr("Last download")});
    m_table->setObjectName(QStringLiteral("abosTable2"));
    const int cw[] = {50, 180, 70, 150, 170, 120, 120, 120, 90, 130, 100};
    for (int i = 0; i < 11; ++i)
        m_table->setColumnWidth(i, cw[i]);

    auto *bar = new QHBoxLayout;
    bar->addWidget(button(this, tr("New subscription …"), [this] {
        AboDialog dlg(m_ctx, Abo(), this);
        if (dlg.exec() == QDialog::Accepted)
            m_ctx->abos.add(dlg.abo());
    }));
    bar->addWidget(button(this, tr("Edit …"), [this] { editCurrent(); }));
    bar->addWidget(button(this, tr("Delete"), [this] {
        const int r = currentRow();
        if (r < 0)
            return;
        if (QMessageBox::question(this, tr("Delete subscription"),
                                  tr("Delete subscription “%1”?").arg(m_ctx->abos.at(r).name)) == QMessageBox::Yes)
            m_ctx->abos.remove(r);
    }));
    bar->addWidget(button(this, tr("On/Off"), [this] {
        const int r = currentRow();
        if (r < 0)
            return;
        Abo a = m_ctx->abos.at(r);
        a.active = !a.active;
        m_ctx->abos.update(r, a);
    }));
    bar->addSpacing(16);
    bar->addWidget(button(this, tr("Search subscriptions now"), [this] {
        const int n = m_ctx->searchAbos();
        emit statusMessage(tr("%1 new subscription downloads created").arg(n));
    }));
    bar->addWidget(button(this, tr("Clear subscription history"), [this] {
        if (QMessageBox::question(this, tr("Subscription history"),
                                  tr("Delete the list of already downloaded subscription films (%1 entries)?")
                                      .arg(m_ctx->aboHistory.size())) == QMessageBox::Yes)
            m_ctx->aboHistory.clear();
    }));
    bar->addStretch();

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(bar);
    lay->addWidget(m_table);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this] { editCurrent(); });
    m_table->horizontalHeaderItem(2)->setToolTip(tr("Films in the current film list, 0 is shown in red"));
    m_counter = new HitCounter(this);
    connect(m_counter, &HitCounter::counted, this, [this](const QVector<int> &hits) {
        m_hits = hits;
        for (int i = 0; i < m_table->rowCount() && i < hits.size(); ++i)
            showHits(m_table->item(i, 2), hits.at(i));
    });
    connect(&ctx->abos, &AboList::changed, this, [this] {
        rebuild();
        countHits();
    });
    connect(&ctx->store, &FilmStore::aboutToChange, m_counter, &HitCounter::cancel);
    connect(&ctx->store, &FilmStore::changed, this, &AbosTab::countHits);
    rebuild();
}

int AbosTab::currentRow() const
{
    const int r = m_table->currentRow();
    return r >= 0 && r < m_ctx->abos.size() ? r : -1;
}

void AbosTab::countHits()
{
    if (m_ctx->store.size() == 0 || m_ctx->abos.size() == 0) {
        m_counter->cancel();
        return;
    }
    // Only cheap, implicitly shared copies go to the background thread.
    m_counter->count([abos = m_ctx->abos.abos(), films = m_ctx->store.films()](const std::atomic_bool *cancel) {
        return AboList::countMatches(abos, films, cancel);
    });
}

void AbosTab::editCurrent()
{
    const int r = currentRow();
    if (r < 0)
        return;
    AboDialog dlg(m_ctx, m_ctx->abos.at(r), this);
    if (dlg.exec() == QDialog::Accepted)
        m_ctx->abos.update(r, dlg.abo());
}

void AbosTab::rebuild()
{
    const int cur = m_table->currentRow();
    m_table->setRowCount(m_ctx->abos.size());
    for (int i = 0; i < m_ctx->abos.size(); ++i) {
        const Abo &a = m_ctx->abos.at(i);
        QString dur;
        if (a.durationMin > 0)
            dur = (a.durationIsMinimum ? QStringLiteral("≥ ") : QStringLiteral("≤ ")) + QString::number(a.durationMin) + tr(" min");
        const QStringList cols = {a.active ? QStringLiteral("✔") : QString(), a.name, QString(), a.sender, a.thema, a.title,
                                  a.themaTitle, a.irgendwo, dur, a.subDir, a.lastDownload.toString(QStringLiteral("dd.MM.yyyy"))};
        for (int c = 0; c < cols.size(); ++c) {
            QTableWidgetItem *it = item(cols.at(c));
            if (!a.active)
                it->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
            if (c == 3)
                it->setIcon(SenderIcons::icon(a.sender));
            if (c == 2 && m_hits.size() == m_ctx->abos.size())
                showHits(it, m_hits.at(i)); // until the new numbers are there
            m_table->setItem(i, c, it);
        }
    }
    if (cur >= 0 && cur < m_table->rowCount())
        m_table->selectRow(cur);
}

// ----------------------------------------------------------- Bookmarks ----

BookmarksTab::BookmarksTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
    m_table = makeTable({tr("Channel"), tr("Topic"), tr("Title"), tr("Date"),
                         tr("Duration"), tr("Bookmarked on"), tr("Available"),
                         tr("Note")});
    m_table->setObjectName(QStringLiteral("bookmarksTable"));
    const int cw[] = {150, 200, 320, 90, 70, 90, 80, 200};
    for (int i = 0; i < 8; ++i)
        m_table->setColumnWidth(i, cw[i]);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);

    auto *bar = new QHBoxLayout;
    bar->addWidget(button(this, tr("Play"), [this] { play(); }));
    bar->addWidget(button(this, tr("Save"), [this] { download(); }));
    bar->addWidget(button(this, tr("Note …"), [this] { editNote(); }));
    bar->addWidget(button(this, tr("Remove"), [this] {
        QList<int> rows;
        for (const QModelIndex &i : m_table->selectionModel()->selectedRows())
            rows << i.row();
        std::sort(rows.begin(), rows.end(), std::greater<int>());
        for (int r : std::as_const(rows))
            m_ctx->bookmarks.removeAt(r);
    }));
    bar->addWidget(button(this, tr("Remove unavailable"), [this] {
        for (int r = m_ctx->bookmarks.size() - 1; r >= 0; --r)
            if (filmFor(r) < 0)
                m_ctx->bookmarks.removeAt(r);
    }));
    bar->addStretch();
    auto *lay = new QVBoxLayout(this);
    lay->addLayout(bar);
    lay->addWidget(m_table);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this] { play(); });
    connect(&ctx->bookmarks, &Bookmarks::changed, this, &BookmarksTab::rebuild);
    connect(&ctx->store, &FilmStore::changed, this, &BookmarksTab::rebuild);
    rebuild();
}

int BookmarksTab::currentRow() const
{
    const int r = m_table->currentRow();
    return r >= 0 && r < m_ctx->bookmarks.size() ? r : -1;
}

int BookmarksTab::filmFor(int row) const
{
    return m_ctx->store.indexOfUrl(m_ctx->bookmarks.items().at(row).url);
}

void BookmarksTab::rebuild()
{
    const auto &items = m_ctx->bookmarks.items();
    m_table->setRowCount(int(items.size()));
    for (int i = 0; i < items.size(); ++i) {
        const Bookmark &b = items.at(i);
        const bool available = m_ctx->store.size() == 0 || filmFor(i) >= 0;
        const QDateTime dt = b.timestamp ? QDateTime::fromSecsSinceEpoch(b.timestamp) : QDateTime();
        const QStringList cols = {b.sender, b.thema, b.title, dt.isValid() ? dt.toString(QStringLiteral("dd.MM.yyyy")) : QString(),
                                  b.durationSecs > 0 ? tr("%1 min").arg(b.durationSecs / 60) : QString(),
                                  b.added.toString(QStringLiteral("dd.MM.yyyy")),
                                  available ? tr("yes") : tr("no"), b.note};
        for (int c = 0; c < cols.size(); ++c) {
            QTableWidgetItem *it = item(cols.at(c));
            if (!available)
                it->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
            if (c == 0)
                it->setIcon(SenderIcons::icon(b.sender));
            m_table->setItem(i, c, it);
        }
    }
}

void BookmarksTab::play()
{
    const int r = currentRow();
    if (r < 0)
        return;
    const int fi = filmFor(r);
    QString err;
    bool ok;
    if (fi >= 0) {
        ok = m_ctx->play(m_ctx->store.at(fi), m_ctx->settings.resolution, &err);
    } else {
        Film f;
        f.url = m_ctx->bookmarks.items().at(r).url;
        ok = m_ctx->play(f, Resolution::Normal, &err);
    }
    if (!ok)
        QMessageBox::warning(this, tr("Play"), err);
}

void BookmarksTab::download()
{
    QVector<Film> films;
    for (const QModelIndex &i : m_table->selectionModel()->selectedRows()) {
        const int fi = filmFor(i.row());
        if (fi >= 0) {
            films << m_ctx->store.at(fi);
        } else {
            const Bookmark &b = m_ctx->bookmarks.items().at(i.row());
            Film f;
            f.sender = b.sender;
            f.thema = b.thema;
            f.title = b.title;
            f.url = b.url;
            f.website = b.website;
            f.timestamp = b.timestamp;
            f.durationSecs = b.durationSecs;
            films << f;
        }
    }
    const int n = SaveFilmDialog::saveFilms(m_ctx, films, this);
    if (n >= 0)
        emit statusMessage(tr("%1 download(s) created").arg(n));
}

void BookmarksTab::editNote()
{
    const int r = currentRow();
    if (r < 0)
        return;
    bool ok = false;
    const QString note = QInputDialog::getText(this, tr("Note"), tr("Note on the film:"),
                                               QLineEdit::Normal, m_ctx->bookmarks.items().at(r).note, &ok);
    if (ok && r < m_ctx->bookmarks.size())
        m_ctx->bookmarks.setNote(r, note);
}

// ----------------------------------------------------------- Blacklist ----

BlacklistDialog::BlacklistDialog(AppContext *ctx, QWidget *parent) : QDialog(parent), m_ctx(ctx)
{
    setWindowTitle(tr("Blacklist"));
    m_table = makeTable({tr("Active"), tr("Channel"), tr("Topic"), tr("Title"),
                         tr("Topic/title"), tr("Films")});
    m_table->setObjectName(QStringLiteral("blacklistTable2"));
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                             | QAbstractItemView::AnyKeyPressed);
    const int cw[] = {50, 110, 180, 180, 180, 60};
    for (int i = 0; i < 6; ++i)
        m_table->setColumnWidth(i, cw[i]);
    for (const BlacklistRule &r : ctx->blacklist.rules())
        addRow(r);

    m_enabled = new QCheckBox(tr("Use blacklist"));
    m_enabled->setChecked(ctx->settings.blacklistEnabled);
    m_whitelist = new QCheckBox(tr("Use as whitelist (show matching films only)"));
    m_whitelist->setChecked(ctx->settings.blacklistIsWhitelist);
    m_forAbos = new QCheckBox(tr("Also apply to subscriptions"));
    m_forAbos->setChecked(ctx->settings.blacklistForAbos);
    m_hideFuture = new QCheckBox(tr("Hide films dated in the future"));
    m_hideFuture->setChecked(ctx->settings.hideFutureFilms);
    m_minDuration = new QSpinBox;
    m_minDuration->setRange(0, 600);
    m_minDuration->setSuffix(tr(" min"));
    m_minDuration->setSpecialValueText(tr("off"));
    m_minDuration->setValue(ctx->settings.blacklistMinDurationMin);
    m_count = new QLabel;

    auto *bar = new QHBoxLayout;
    bar->addWidget(button(this, tr("New rule"), [this] {
        addRow(BlacklistRule());
        m_table->setCurrentCell(m_table->rowCount() - 1, 1);
        m_table->editItem(m_table->currentItem());
    }));
    bar->addWidget(button(this, tr("Delete rule"), [this] {
        if (m_table->currentRow() >= 0) {
            m_table->removeRow(m_table->currentRow());
            updateCount();
        }
    }));
    bar->addStretch();
    bar->addWidget(m_count);

    auto *form = new QFormLayout;
    form->addRow(m_enabled);
    form->addRow(m_whitelist);
    form->addRow(m_forAbos);
    form->addRow(m_hideFuture);
    form->addRow(tr("Films shorter than:"), m_minDuration);

    auto *help = new QLabel(tr(
        "Channel and topic must match exactly (empty = all). Title and topic/title: separate terms with commas, "
        "“#:” starts a regular expression. Double-click to edit."));
    help->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &BlacklistDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *lay = new QVBoxLayout(this);
    lay->addWidget(help);
    lay->addLayout(bar);
    lay->addWidget(m_table);
    lay->addLayout(form);
    lay->addWidget(buttons);
    resize(820, 560);
    m_counter = new HitCounter(this);
    connect(m_counter, &HitCounter::counted, this, [this](const QVector<int> &hits) {
        const QSignalBlocker block(m_table);
        for (int i = 0; i < m_table->rowCount() && i < hits.size(); ++i)
            showHits(m_table->item(i, 5), hits.at(i));
        m_table->viewport()->update();
    });
    connect(m_table, &QTableWidget::itemChanged, this, &BlacklistDialog::updateCount);
    updateCount();
}

void BlacklistDialog::addRow(const BlacklistRule &r)
{
    const int row = m_table->rowCount();
    m_table->insertRow(row);
    auto *chk = new QTableWidgetItem;
    chk->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    chk->setCheckState(r.active ? Qt::Checked : Qt::Unchecked);
    m_table->setItem(row, 0, chk);
    m_table->setItem(row, 1, item(r.sender));
    m_table->setItem(row, 2, item(r.thema));
    m_table->setItem(row, 3, item(r.title));
    m_table->setItem(row, 4, item(r.themaTitle));
    auto *hits = new QTableWidgetItem;
    hits->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    m_table->setItem(row, 5, hits);
}

void BlacklistDialog::updateCount()
{
    m_count->setText(tr("%1 rules").arg(m_table->rowCount()));
    if (m_ctx->store.size() > 0)
        m_counter->count([rules = rules(true), films = m_ctx->store.films()](const std::atomic_bool *cancel) {
            return Blacklist::countMatches(rules, films, cancel);
        });
}

QVector<BlacklistRule> BlacklistDialog::rules(bool withEmpty) const
{
    QVector<BlacklistRule> rules;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        BlacklistRule rule;
        auto text = [this, r](int c) { return m_table->item(r, c) ? m_table->item(r, c)->text().trimmed() : QString(); };
        rule.active = m_table->item(r, 0) && m_table->item(r, 0)->checkState() == Qt::Checked;
        rule.sender = text(1);
        rule.thema = text(2);
        rule.title = text(3);
        rule.themaTitle = text(4);
        if (withEmpty || !rule.isEmpty())
            rules.append(rule);
    }
    return rules;
}

void BlacklistDialog::accept()
{
    AppSettings &s = m_ctx->settings;
    s.blacklistEnabled = m_enabled->isChecked();
    s.blacklistIsWhitelist = m_whitelist->isChecked();
    s.blacklistForAbos = m_forAbos->isChecked();
    s.hideFutureFilms = m_hideFuture->isChecked();
    s.blacklistMinDurationMin = m_minDuration->value();
    s.save();
    m_ctx->blacklist.setRules(rules(false)); // emits changed -> filter refresh
    QDialog::accept();
}
