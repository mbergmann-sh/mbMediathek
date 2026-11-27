// SPDX-License-Identifier: GPL-3.0-or-later
#include "abodialog.h"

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
    setWindowTitle(QStringLiteral("Abo bearbeiten"));
    m_active = new QCheckBox(QStringLiteral("Abo ist aktiv"));
    m_active->setChecked(abo.active);
    m_name = new QLineEdit(abo.name);
    m_sender = new QComboBox;
    m_sender->setEditable(true);
    m_sender->addItem(QString());
    m_sender->addItems(ctx->store.senders());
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
        e->setPlaceholderText(QStringLiteral("Begriffe mit Komma trennen, #: für reguläre Ausdrücke"));
    m_duration = new QSpinBox;
    m_duration->setRange(0, 600);
    m_duration->setSuffix(QStringLiteral(" min"));
    m_duration->setSpecialValueText(QStringLiteral("egal"));
    m_duration->setValue(abo.durationMin);
    m_durationMode = new QComboBox;
    m_durationMode->addItems({QStringLiteral("Mindestdauer"), QStringLiteral("Höchstdauer")});
    m_durationMode->setCurrentIndex(abo.durationIsMinimum ? 0 : 1);
    auto *dur = new QHBoxLayout;
    dur->addWidget(m_durationMode);
    dur->addWidget(m_duration);
    dur->addStretch();
    m_subDir = new QLineEdit(abo.subDir);
    m_subDir->setPlaceholderText(QStringLiteral("leer = Name des Abos"));
    auto *browse = new QPushButton(QStringLiteral("…"));
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Zielordner"), m_ctx->settings.downloadDir);
        if (!d.isEmpty())
            m_subDir->setText(d);
    });
    auto *sub = new QHBoxLayout;
    sub->addWidget(m_subDir);
    sub->addWidget(browse);
    m_noAutoStart = new QCheckBox(QStringLiteral("Downloads nicht automatisch starten"));
    m_noAutoStart->setChecked(abo.noAutoStart);
    m_preview = new QLabel;

    auto *form = new QFormLayout;
    form->addRow(m_active);
    form->addRow(QStringLiteral("Name:"), m_name);
    form->addRow(QStringLiteral("Sender:"), m_sender);
    form->addRow(QStringLiteral("Thema (exakt):"), m_thema);
    form->addRow(QStringLiteral("Titel enthält:"), m_title);
    form->addRow(QStringLiteral("Thema oder Titel enthält:"), m_themaTitle);
    form->addRow(QStringLiteral("Irgendwo (inkl. Beschreibung):"), m_irgendwo);
    form->addRow(QStringLiteral("Dauer:"), dur);
    form->addRow(QStringLiteral("Unterordner/Ziel:"), sub);
    form->addRow(m_noAutoStart);
    form->addRow(QStringLiteral("Treffer:"), m_preview);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        if (this->abo().isInvalid()) {
            QMessageBox::information(this, windowTitle(),
                                     QStringLiteral("Bitte mindestens Sender, Thema, Titel oder einen Suchbegriff angeben."));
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
        m_preview->setText(QStringLiteral("Mindestens ein Kriterium angeben"));
        return;
    }
    a.active = true;
    AboList tmp;
    tmp.add(a);
    int n = 0;
    for (const Film &f : m_ctx->store.films())
        if (tmp.match(f) >= 0)
            ++n;
    m_preview->setText(QStringLiteral("%1 Filme in der aktuellen Filmliste").arg(n));
}
