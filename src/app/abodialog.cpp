// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "abodialog.h"
#include "sendericons.h"

#include "appcontext.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

AboDialog::AboDialog(AppContext *ctx, const Abo &abo, QWidget *parent) : QDialog(parent), m_ctx(ctx), m_abo(abo)
{
    setWindowTitle(tr("Edit subscription"));
    m_active = new QCheckBox(tr("Subscription is active"));
    m_active->setChecked(abo.active);
    m_name = new QLineEdit(abo.name);
    m_sender = new QComboBox;
    m_sender->setEditable(true);
    m_sender->addItem(QString());
    m_sender->setIconSize(SenderIcons::badgeSize());
    for (const QString &name : ctx->store.senders())
        m_sender->addItem(SenderIcons::icon(name), name);
    m_sender->setCurrentText(abo.sender);
    m_thema = new QComboBox;
    m_thema->setEditable(true);
    m_thema->setInsertPolicy(QComboBox::NoInsert);
    auto fillThemen = [this] {
        const QString cur = m_thema->currentText();
        m_thema->clear();
        m_thema->addItem(QString());
        m_thema->addItems(m_ctx->store.themen(m_sender->currentText()));
        m_thema->setCurrentText(cur);
    };
    m_thema->setCurrentText(abo.thema);
    fillThemen();
    m_thema->setCurrentText(abo.thema);
    connect(m_sender, &QComboBox::currentTextChanged, this, fillThemen);
    m_title = new QLineEdit(abo.title);
    m_themaTitle = new QLineEdit(abo.themaTitle);
    m_irgendwo = new QLineEdit(abo.irgendwo);
    for (QLineEdit *e : {m_title, m_themaTitle, m_irgendwo})
        e->setPlaceholderText(tr("Separate terms with commas, #: for regular expressions"));
    m_duration = new QSpinBox;
    m_duration->setRange(0, 600);
    m_duration->setSuffix(tr(" min"));
    m_duration->setSpecialValueText(tr("any"));
    m_duration->setValue(abo.durationMin);
    m_durationMode = new QComboBox;
    m_durationMode->addItems({tr("Minimum duration"), tr("Maximum duration")});
    m_durationMode->setCurrentIndex(abo.durationIsMinimum ? 0 : 1);
    auto *dur = new QHBoxLayout;
    dur->addWidget(m_durationMode);
    dur->addWidget(m_duration);
    dur->addStretch();
    m_subDir = new QLineEdit(abo.subDir);
    m_subDir->setPlaceholderText(tr("empty = name of the subscription"));
    auto *browse = new QPushButton(QStringLiteral("…"));
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Target folder"), m_ctx->settings.downloadDir);
        if (!d.isEmpty())
            m_subDir->setText(d);
    });
    auto *sub = new QHBoxLayout;
    sub->addWidget(m_subDir);
    sub->addWidget(browse);
    m_noAutoStart = new QCheckBox(tr("Do not start downloads automatically"));
    m_noAutoStart->setChecked(abo.noAutoStart);
    m_preview = new QLabel;

    auto *form = new QFormLayout;
    form->addRow(m_active);
    form->addRow(tr("Name:"), m_name);
    form->addRow(tr("Channel:"), m_sender);
    form->addRow(tr("Topic (exact):"), m_thema);
    form->addRow(tr("Title contains:"), m_title);
    form->addRow(tr("Topic or title contains:"), m_themaTitle);
    form->addRow(tr("Anywhere (incl. description):"), m_irgendwo);
    form->addRow(tr("Duration:"), dur);
    form->addRow(tr("Subfolder/target:"), sub);
    form->addRow(m_noAutoStart);
    form->addRow(tr("Matches:"), m_preview);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        if (this->abo().isInvalid()) {
            QMessageBox::information(this, windowTitle(),
                                     tr("Please enter at least a channel, topic, title or search term."));
            return;
        }
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *lay = new QVBoxLayout(this);
    lay->addLayout(form);
    lay->addWidget(buttons);
    resize(560, sizeHint().height());

    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(400);
    connect(timer, &QTimer::timeout, this, &AboDialog::updatePreview);
    auto kick = [timer] { timer->start(); };
    connect(m_sender, &QComboBox::currentTextChanged, this, kick);
    connect(m_thema, &QComboBox::currentTextChanged, this, kick);
    for (QLineEdit *e : {m_title, m_themaTitle, m_irgendwo})
        connect(e, &QLineEdit::textChanged, this, kick);
    connect(m_duration, &QSpinBox::valueChanged, this, kick);
    connect(m_durationMode, &QComboBox::currentIndexChanged, this, kick);
    updatePreview();
}

Abo AboDialog::abo() const
{
    Abo a = m_abo;
    a.active = m_active->isChecked();
    a.name = m_name->text().trimmed();
    a.sender = m_sender->currentText().trimmed();
    a.thema = m_thema->currentText().trimmed();
    a.title = m_title->text();
    a.themaTitle = m_themaTitle->text();
    a.irgendwo = m_irgendwo->text();
    a.durationMin = m_duration->value();
    a.durationIsMinimum = m_durationMode->currentIndex() == 0;
    a.subDir = m_subDir->text().trimmed();
    a.noAutoStart = m_noAutoStart->isChecked();
    if (a.name.isEmpty())
        a.name = !a.thema.isEmpty() ? a.thema : (!a.title.isEmpty() ? a.title : a.irgendwo);
    return a;
}

void AboDialog::updatePreview()
{
    Abo a = abo();
    if (a.isInvalid()) {
        m_preview->setText(tr("Enter at least one criterion"));
        return;
    }
    a.active = true;
    AboList tmp;
    tmp.add(a);
    int n = 0;
    for (const Film &f : m_ctx->store.films())
        if (tmp.match(f) >= 0)
            ++n;
    m_preview->setText(tr("%1 films in the current film list").arg(n));
}
