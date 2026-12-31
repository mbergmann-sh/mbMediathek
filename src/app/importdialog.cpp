// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "importdialog.h"

#include "appcontext.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

ImportDialog::ImportDialog(AppContext *ctx, QWidget *parent) : QDialog(parent), m_ctx(ctx)
{
    setWindowTitle(tr("Import from MediathekView"));
    auto *intro = new QLabel(tr("Takes over your subscriptions, the blacklist and the histories from MediathekView. "
                                "Entries that already exist are skipped. MediathekView itself is not changed."));
    intro->setWordWrap(true);
    m_folder = new QLineEdit(QDir::toNativeSeparators(MvImport::defaultFolder()));
    auto *browse = new QPushButton(QStringLiteral("…"));
    connect(browse, &QPushButton::clicked, this, [this] {
        // The folder is hidden on Linux and macOS: also accept that it is typed in.
        const QString d = QFileDialog::getExistingDirectory(this, tr("Settings folder of MediathekView"),
                                                            m_folder->text());
        if (!d.isEmpty()) {
            m_folder->setText(QDir::toNativeSeparators(d));
            readFolder();
        }
    });
    connect(m_folder, &QLineEdit::editingFinished, this, &ImportDialog::readFolder);
    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Settings folder of MediathekView:")));
    row->addWidget(m_folder, 1);
    row->addWidget(browse);
    m_abos = new QCheckBox;
    m_rules = new QCheckBox;
    m_seen = new QCheckBox;
    m_aboHistory = new QCheckBox;
    m_status = new QLabel;
    m_status->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(tr("Import"));
    connect(buttons, &QDialogButtonBox::accepted, this, &ImportDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *lay = new QVBoxLayout(this);
    lay->addWidget(intro);
    lay->addLayout(row);
    for (QCheckBox *c : {m_abos, m_rules, m_seen, m_aboHistory}) {
        connect(c, &QCheckBox::toggled, this, [this] {
            m_ok->setEnabled(m_abos->isChecked() || m_rules->isChecked() || m_seen->isChecked()
                             || m_aboHistory->isChecked());
        });
        lay->addWidget(c);
    }
    lay->addWidget(m_status);
    lay->addStretch();
    lay->addWidget(buttons);
    readFolder();
    resize(640, lay->totalHeightForWidth(640));
}

void ImportDialog::readFolder()
{
    m_import = MvImport::read(m_folder->text().trimmed());
    auto show = [](QCheckBox *c, const QString &label, qsizetype n) {
        c->setText(QStringLiteral("%1 (%2)").arg(label).arg(n));
        c->setEnabled(n > 0);
        c->setChecked(n > 0);
    };
    show(m_abos, tr("Subscriptions"), m_import.abos.size());
    show(m_rules, tr("Blacklist entries"), m_import.rules.size());
    show(m_seen, tr("Watched films"), m_import.seen.size());
    show(m_aboHistory, tr("Already downloaded subscription films"), m_import.aboHistory.size());
    m_ok->setEnabled(!m_import.isEmpty());
    if (!m_import.errors.isEmpty())
        m_status->setText(tr("Could not be read: %1").arg(m_import.errors.join(QStringLiteral(", "))));
    else if (m_import.isEmpty())
        m_status->setText(tr("There are no settings of MediathekView in this folder."));
    else
        m_status->clear();
}

void ImportDialog::accept()
{
    if (!m_abos->isChecked())
        m_import.abos.clear();
    if (!m_rules->isChecked())
        m_import.rules.clear();
    if (!m_seen->isChecked())
        m_import.seen.clear();
    if (!m_aboHistory->isChecked())
        m_import.aboHistory.clear();
    const AppContext::ImportCount n = m_ctx->importData(m_import);
    QMessageBox::information(this, windowTitle(),
                             tr("Newly added:\n%1 subscriptions\n%2 blacklist entries\n%3 watched films\n"
                                "%4 downloaded subscription films")
                                 .arg(n.abos).arg(n.rules).arg(n.seen).arg(n.aboHistory));
    QDialog::accept();
}
