// SPDX-License-Identifier: GPL-3.0-or-later
#include "settingsdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

QWidget *withBrowse(QLineEdit *edit, QWidget *parent, bool directory)
{
    auto *w = new QWidget;
    auto *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(edit);
    auto *b = new QPushButton(QStringLiteral("…"));
    QObject::connect(b, &QPushButton::clicked, parent, [edit, parent, directory] {
        const QString r = directory ? QFileDialog::getExistingDirectory(parent, QString(), edit->text())
                                    : QFileDialog::getOpenFileName(parent, QString(), edit->text());
        if (!r.isEmpty())
            edit->setText(r);
    });
    l->addWidget(b);
    return w;
}

QSpinBox *spin(int min, int max, int value, const QString &suffix = QString())
{
    auto *s = new QSpinBox;
    s->setRange(min, max);
    s->setValue(value);
    s->setSuffix(suffix);
    return s;
}

QCheckBox *check(const QString &text, bool on)
{
    auto *c = new QCheckBox(text);
    c->setChecked(on);
    return c;
}

} // namespace

SettingsDialog::SettingsDialog(const AppSettings &s, const QStringList &senders, QWidget *parent)
    : QDialog(parent), m_s(s)
{
    setWindowTitle(QStringLiteral("Einstellungen"));
    auto *tabs = new QTabWidget;

    // Film list
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_autoUpdate = check(QStringLiteral("Filmliste beim Start automatisch aktualisieren (älter als 3 Stunden)"), s.autoUpdateOnStart);
        m_url = new QLineEdit(s.filmListUrl);
        m_diffUrl = new QLineEdit(s.filmListDiffUrl);
        m_days = spin(0, 3650, s.loadOptions.days, QStringLiteral(" Tage"));
        m_days->setSpecialValueText(QStringLiteral("alle"));
        m_loadTrailer = check(QStringLiteral("Trailer/Teaser/Vorschau laden"), s.loadOptions.loadTrailer);
        m_loadAd = check(QStringLiteral("Hörfassungen/Audiodeskription laden"), s.loadOptions.loadAudioDescription);
        m_loadSign = check(QStringLiteral("Filme in Gebärdensprache laden"), s.loadOptions.loadSignLanguage);
        m_loadLive = check(QStringLiteral("Livestreams laden"), s.loadOptions.loadLivestreams);
        m_senders = new QListWidget;
        QStringList all = senders;
        for (const QString &ex : s.loadOptions.excludedSenders)
            if (!all.contains(ex))
                all << ex;
        for (const QString &name : std::as_const(all)) {
            auto *it = new QListWidgetItem(name, m_senders);
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
            it->setCheckState(s.loadOptions.excludedSenders.contains(name) ? Qt::Unchecked : Qt::Checked);
        }
        m_senders->setMaximumHeight(160);
        f->addRow(m_autoUpdate);
        f->addRow(QStringLiteral("Filmliste (komplett):"), m_url);
        f->addRow(QStringLiteral("Filmliste (Diff):"), m_diffUrl);
        f->addRow(QStringLiteral("Nur Filme der letzten:"), m_days);
        f->addRow(m_loadTrailer);
        f->addRow(m_loadAd);
        f->addRow(m_loadSign);
        f->addRow(m_loadLive);
        f->addRow(QStringLiteral("Sender laden:"), m_senders);
        f->addRow(new QLabel(QStringLiteral("<i>Änderungen an den Ladeoptionen wirken beim nächsten Laden der Filmliste.</i>")));
        tabs->addTab(w, QStringLiteral("Filmliste"));
    }

    // Programs
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_player = new QLineEdit(s.playerCommand);
        m_ffmpeg = new QLineEdit(s.ffmpegPath);
        m_ffmpegArgs = new QLineEdit(s.ffmpegArgs);
        m_resolution = new QComboBox;
        m_resolution->addItems({QStringLiteral("niedrig"), QStringLiteral("normal"), QStringLiteral("hoch (HD)")});
        m_resolution->setCurrentIndex(int(s.resolution));
        f->addRow(QStringLiteral("Abspielen mit:"), m_player);
        f->addRow(QStringLiteral("ffmpeg:"), withBrowse(m_ffmpeg, this, false));
        f->addRow(QStringLiteral("ffmpeg-Parameter:"), m_ffmpegArgs);
        f->addRow(QStringLiteral("Bevorzugte Qualität:"), m_resolution);
        auto *help = new QLabel(QStringLiteral(
            "Platzhalter: <b>%f</b> Film-URL, <b>**</b> Zieldatei, <b>%a</b> Zielordner, <b>%b</b> Dateiname, "
            "<b>%w</b> Website.<br>ffmpeg wird für HLS-Streams (.m3u8) verwendet, alle anderen Filme werden direkt geladen."));
        help->setWordWrap(true);
        f->addRow(help);
        tabs->addTab(w, QStringLiteral("Programme"));
    }

    // Downloads
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_dir = new QLineEdit(s.downloadDir);
        m_pattern = new QLineEdit(s.fileNamePattern);
        m_limitField = check(QStringLiteral("Länge der Felder begrenzen auf"), s.limitFieldLength);
        m_fieldLen = spin(5, 200, s.maxFieldLength, QStringLiteral(" Zeichen"));
        auto *lim = new QHBoxLayout;
        lim->addWidget(m_limitField);
        lim->addWidget(m_fieldLen);
        lim->addStretch();
        m_parallel = spin(1, 10, s.maxParallelDownloads);
        m_bandwidth = spin(0, 1000000, s.bandwidthLimitKBs, QStringLiteral(" kB/s"));
        m_bandwidth->setSpecialValueText(QStringLiteral("unbegrenzt"));
        m_subtitles = check(QStringLiteral("Untertitel mitladen (TTML wird zusätzlich in SRT umgewandelt)"), s.downloadSubtitles);
        m_infoFile = check(QStringLiteral("Infodatei (.txt) mit Beschreibung speichern"), s.writeInfoFile);
        m_aboSubfolder = check(QStringLiteral("Abo-Downloads in eigenen Unterordner speichern"), s.aboSubfolderPerAbo);
        f->addRow(QStringLiteral("Zielordner:"), withBrowse(m_dir, this, true));
        f->addRow(QStringLiteral("Dateiname:"), m_pattern);
        auto *help = new QLabel(QStringLiteral(
            "%t Thema, %T Titel, %s Sender, %N Originalname, %D Datum, %d Zeit, %H heute, %h jetzt, %1 Tag, %2 Monat, "
            "%3 Jahr, %4 Stunde, %5 Minute, %6 Sekunde, %q Qualität, %S Endung, %Z Hash, %z Hash.Endung, %i Zeitstempel"));
        help->setWordWrap(true);
        f->addRow(help);
        f->addRow(lim);
        f->addRow(QStringLiteral("Gleichzeitige Downloads:"), m_parallel);
        f->addRow(QStringLiteral("Bandbreite:"), m_bandwidth);
        f->addRow(m_subtitles);
        f->addRow(m_infoFile);
        f->addRow(m_aboSubfolder);
        tabs->addTab(w, QStringLiteral("Downloads"));
    }

    // Abos
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_searchAbos = check(QStringLiteral("Nach dem Laden der Filmliste automatisch nach Abos suchen"), s.searchAbosAfterLoad);
        m_autoStartAbos = check(QStringLiteral("Abo-Downloads sofort starten"), s.autoStartAboDownloads);
        f->addRow(m_searchAbos);
        f->addRow(m_autoStartAbos);
        tabs->addTab(w, QStringLiteral("Abos"));
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
        const AppSettings d;
        m_url->setText(d.filmListUrl);
        m_diffUrl->setText(d.filmListDiffUrl);
        m_player->setText(d.playerCommand);
        m_ffmpeg->setText(d.ffmpegPath);
        m_ffmpegArgs->setText(d.ffmpegArgs);
        m_pattern->setText(d.fileNamePattern);
    });
    auto *lay = new QVBoxLayout(this);
    lay->addWidget(tabs);
    lay->addWidget(buttons);
    resize(720, 560);
}

AppSettings SettingsDialog::result() const
{
    AppSettings s = m_s;
    s.autoUpdateOnStart = m_autoUpdate->isChecked();
    s.filmListUrl = m_url->text().trimmed();
    s.filmListDiffUrl = m_diffUrl->text().trimmed();
    s.loadOptions.days = m_days->value();
    s.loadOptions.loadTrailer = m_loadTrailer->isChecked();
    s.loadOptions.loadAudioDescription = m_loadAd->isChecked();
    s.loadOptions.loadSignLanguage = m_loadSign->isChecked();
    s.loadOptions.loadLivestreams = m_loadLive->isChecked();
    s.loadOptions.excludedSenders.clear();
    for (int i = 0; i < m_senders->count(); ++i)
        if (m_senders->item(i)->checkState() != Qt::Checked)
            s.loadOptions.excludedSenders.insert(m_senders->item(i)->text());
    s.playerCommand = m_player->text().trimmed();
    s.ffmpegPath = m_ffmpeg->text().trimmed();
    s.ffmpegArgs = m_ffmpegArgs->text().trimmed();
    s.resolution = Resolution(m_resolution->currentIndex());
    s.downloadDir = m_dir->text().trimmed();
    s.fileNamePattern = m_pattern->text().trimmed();
    s.limitFieldLength = m_limitField->isChecked();
    s.maxFieldLength = m_fieldLen->value();
    s.maxParallelDownloads = m_parallel->value();
    s.bandwidthLimitKBs = m_bandwidth->value();
    s.downloadSubtitles = m_subtitles->isChecked();
    s.writeInfoFile = m_infoFile->isChecked();
    s.aboSubfolderPerAbo = m_aboSubfolder->isChecked();
    s.searchAbosAfterLoad = m_searchAbos->isChecked();
    s.autoStartAboDownloads = m_autoStartAbos->isChecked();
    return s;
}
