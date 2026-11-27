// SPDX-License-Identifier: GPL-3.0-or-later
#include "listtabs.h"

#include "abodialog.h"
#include "appcontext.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QTableWidget *makeTable(const QStringList &headers)
{
    auto *t = new QTableWidget(0, int(headers.size()));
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
    m_table = makeTable({QStringLiteral("Aktiv"), QStringLiteral("Name"), QStringLiteral("Sender"), QStringLiteral("Thema"),
                         QStringLiteral("Titel"), QStringLiteral("Thema/Titel"), QStringLiteral("Irgendwo"),
                         QStringLiteral("Dauer"), QStringLiteral("Ziel"), QStringLiteral("Letzter Download")});
    const int cw[] = {50, 180, 90, 180, 140, 140, 140, 90, 140, 100};
    for (int i = 0; i < 10; ++i)
        m_table->setColumnWidth(i, cw[i]);

    auto *bar = new QHBoxLayout;
    bar->addWidget(button(this, QStringLiteral("Neues Abo …"), [this] {
        AboDialog dlg(m_ctx, Abo(), this);
        if (dlg.exec() == QDialog::Accepted)
            m_ctx->abos.add(dlg.abo());
    }));
    bar->addWidget(button(this, QStringLiteral("Bearbeiten …"), [this] { editCurrent(); }));
    bar->addWidget(button(this, QStringLiteral("Löschen"), [this] {
        const int r = currentRow();
        if (r < 0)
            return;
        if (QMessageBox::question(this, QStringLiteral("Abo löschen"),
                                  QStringLiteral("Abo „%1“ löschen?").arg(m_ctx->abos.at(r).name)) == QMessageBox::Yes)
            m_ctx->abos.remove(r);
    }));
    bar->addWidget(button(this, QStringLiteral("Ein/Aus"), [this] {
        const int r = currentRow();
        if (r < 0)
            return;
        Abo a = m_ctx->abos.at(r);
        a.active = !a.active;
        m_ctx->abos.update(r, a);
    }));
    bar->addSpacing(16);
    bar->addWidget(button(this, QStringLiteral("Abos jetzt suchen"), [this] {
        const int n = m_ctx->searchAbos();
        emit statusMessage(QStringLiteral("%1 neue Abo-Downloads angelegt").arg(n));
    }));
    bar->addWidget(button(this, QStringLiteral("Abo-Historie leeren"), [this] {
        if (QMessageBox::question(this, QStringLiteral("Abo-Historie"),
                                  QStringLiteral("Die Liste der bereits geladenen Abo-Filme (%1 Einträge) löschen?")
                                      .arg(m_ctx->aboHistory.size())) == QMessageBox::Yes)
            m_ctx->aboHistory.clear();
    }));
    bar->addStretch();

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(bar);
    lay->addWidget(m_table);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this] { editCurrent(); });
    connect(&ctx->abos, &AboList::changed, this, &AbosTab::rebuild);
    rebuild();
}

int AbosTab::currentRow() const
{
    const int r = m_table->currentRow();
    return r >= 0 && r < m_ctx->abos.size() ? r : -1;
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
            dur = (a.durationIsMinimum ? QStringLiteral("≥ ") : QStringLiteral("≤ ")) + QString::number(a.durationMin) + QStringLiteral(" min");
        const QStringList cols = {a.active ? QStringLiteral("✔") : QString(), a.name, a.sender, a.thema, a.title,
                                  a.themaTitle, a.irgendwo, dur, a.subDir, a.lastDownload.toString(QStringLiteral("dd.MM.yyyy"))};
        for (int c = 0; c < cols.size(); ++c) {
            QTableWidgetItem *it = item(cols.at(c));
            if (!a.active)
                it->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
            m_table->setItem(i, c, it);
        }
    }
    if (cur >= 0 && cur < m_table->rowCount())
        m_table->selectRow(cur);
}

// ----------------------------------------------------------- Bookmarks ----

BookmarksTab::BookmarksTab(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
    m_table = makeTable({QStringLiteral("Sender"), QStringLiteral("Thema"), QStringLiteral("Titel"), QStringLiteral("Datum"),
                         QStringLiteral("Dauer"), QStringLiteral("Gemerkt am"), QStringLiteral("Verfügbar"),
                         QStringLiteral("Notiz")});
    const int cw[] = {90, 200, 320, 90, 70, 90, 80, 200};
    for (int i = 0; i < 8; ++i)
        m_table->setColumnWidth(i, cw[i]);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);

    auto *bar = new QHBoxLayout;
    bar->addWidget(button(this, QStringLiteral("Abspielen"), [this] { play(); }));
    bar->addWidget(button(this, QStringLiteral("Speichern"), [this] { download(); }));
    bar->addWidget(button(this, QStringLiteral("Notiz …"), [this] { editNote(); }));
    bar->addWidget(button(this, QStringLiteral("Entfernen"), [this] {
        QList<int> rows;
        for (const QModelIndex &i : m_table->selectionModel()->selectedRows())
            rows << i.row();
        std::sort(rows.begin(), rows.end(), std::greater<int>());
        for (int r : rows)
            m_ctx->bookmarks.removeAt(r);
    }));
    bar->addWidget(button(this, QStringLiteral("Nicht mehr verfügbare entfernen"), [this] {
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
                                  b.durationSecs > 0 ? QStringLiteral("%1 min").arg(b.durationSecs / 60) : QString(),
                                  b.added.toString(QStringLiteral("dd.MM.yyyy")),
                                  available ? QStringLiteral("ja") : QStringLiteral("nein"), b.note};
        for (int c = 0; c < cols.size(); ++c) {
            QTableWidgetItem *it = item(cols.at(c));
            if (!available)
                it->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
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
        QMessageBox::warning(this, QStringLiteral("Abspielen"), err);
}

void BookmarksTab::download()
{
    int n = 0;
    for (const QModelIndex &i : m_table->selectionModel()->selectedRows()) {
        const int fi = filmFor(i.row());
        if (fi >= 0) {
            if (m_ctx->download(m_ctx->store.at(fi), m_ctx->settings.resolution) > 0)
                ++n;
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
            if (m_ctx->download(f, Resolution::Normal) > 0)
                ++n;
        }
    }
    emit statusMessage(QStringLiteral("%1 Download(s) angelegt").arg(n));
}

void BookmarksTab::editNote()
{
    const int r = currentRow();
    if (r < 0)
        return;
    bool ok = false;
    const QString note = QInputDialog::getText(this, QStringLiteral("Notiz"), QStringLiteral("Notiz zum Film:"),
                                               QLineEdit::Normal, m_ctx->bookmarks.items().at(r).note, &ok);
    if (ok)
        m_ctx->bookmarks.setNote(r, note);
}

// ----------------------------------------------------------- Blacklist ----

BlacklistDialog::BlacklistDialog(AppContext *ctx, QWidget *parent) : QDialog(parent), m_ctx(ctx)
{
    setWindowTitle(QStringLiteral("Blacklist"));
    m_table = makeTable({QStringLiteral("Aktiv"), QStringLiteral("Sender"), QStringLiteral("Thema"), QStringLiteral("Titel"),
                         QStringLiteral("Thema/Titel")});
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                             | QAbstractItemView::AnyKeyPressed);
    const int cw[] = {50, 110, 200, 200, 200};
    for (int i = 0; i < 5; ++i)
        m_table->setColumnWidth(i, cw[i]);
    for (const BlacklistRule &r : ctx->blacklist.rules())
        addRow(r);

    m_enabled = new QCheckBox(QStringLiteral("Blacklist verwenden"));
    m_enabled->setChecked(ctx->settings.blacklistEnabled);
    m_whitelist = new QCheckBox(QStringLiteral("Als Whitelist verwenden (nur passende Filme anzeigen)"));
    m_whitelist->setChecked(ctx->settings.blacklistIsWhitelist);
    m_forAbos = new QCheckBox(QStringLiteral("Auch für Abos verwenden"));
    m_forAbos->setChecked(ctx->settings.blacklistForAbos);
    m_hideFuture = new QCheckBox(QStringLiteral("Filme mit Datum in der Zukunft ausblenden"));
    m_hideFuture->setChecked(ctx->settings.hideFutureFilms);
    m_minDuration = new QSpinBox;
    m_minDuration->setRange(0, 600);
    m_minDuration->setSuffix(QStringLiteral(" min"));
    m_minDuration->setSpecialValueText(QStringLiteral("aus"));
    m_minDuration->setValue(ctx->settings.blacklistMinDurationMin);
    m_count = new QLabel;

    auto *bar = new QHBoxLayout;
    bar->addWidget(button(this, QStringLiteral("Neue Regel"), [this] {
        addRow(BlacklistRule());
        m_table->setCurrentCell(m_table->rowCount() - 1, 1);
        m_table->editItem(m_table->currentItem());
    }));
    bar->addWidget(button(this, QStringLiteral("Regel löschen"), [this] {
        if (m_table->currentRow() >= 0)
            m_table->removeRow(m_table->currentRow());
    }));
    bar->addStretch();
    bar->addWidget(m_count);

    auto *form = new QFormLayout;
    form->addRow(m_enabled);
    form->addRow(m_whitelist);
    form->addRow(m_forAbos);
    form->addRow(m_hideFuture);
    form->addRow(QStringLiteral("Filme kürzer als:"), m_minDuration);

    auto *help = new QLabel(QStringLiteral(
        "Sender und Thema müssen exakt passen (leer = alle). Titel und Thema/Titel: Begriffe mit Komma trennen, "
        "„#:“ leitet einen regulären Ausdruck ein. Doppelklick zum Bearbeiten."));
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
}

void BlacklistDialog::updateCount()
{
    m_count->setText(QStringLiteral("%1 Regeln").arg(m_table->rowCount()));
}

void BlacklistDialog::accept()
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
        if (!rule.isEmpty())
            rules.append(rule);
    }
    AppSettings &s = m_ctx->settings;
    s.blacklistEnabled = m_enabled->isChecked();
    s.blacklistIsWhitelist = m_whitelist->isChecked();
    s.blacklistForAbos = m_forAbos->isChecked();
    s.hideFutureFilms = m_hideFuture->isChecked();
    s.blacklistMinDurationMin = m_minDuration->value();
    s.save();
    m_ctx->blacklist.setRules(rules); // emits changed -> filter refresh
    QDialog::accept();
}
