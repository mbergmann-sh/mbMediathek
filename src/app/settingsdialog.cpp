// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "settingsdialog.h"
#include "themes.h"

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
    setWindowTitle(tr("Settings"));
    auto *tabs = new QTabWidget;
    tabs->setObjectName(QStringLiteral("settingsTabs"));

    // General
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_language = new QComboBox;
        m_language->addItem(tr("System language"), QString());
        m_language->addItem(QStringLiteral("Deutsch"), QStringLiteral("de"));
        m_language->addItem(QStringLiteral("English"), QStringLiteral("en"));
        m_language->setCurrentIndex(qMax(0, m_language->findData(s.language)));
        f->addRow(tr("Language:"), m_language);
        f->addRow(new QLabel(tr("<i>A change of language takes effect after restarting the program.</i>")));
        m_theme = new QComboBox;
        for (const QString &id : Themes::available())
            m_theme->addItem(Themes::displayName(id), id);
        m_theme->setCurrentIndex(qMax(0, m_theme->findData(Themes::current())));
        f->addRow(tr("Theme:"), m_theme);
        m_country = new QComboBox;
        m_country->addItem(tr("Germany"), QStringLiteral("DE"));
        m_country->addItem(tr("Austria"), QStringLiteral("AT"));
        m_country->addItem(tr("Switzerland"), QStringLiteral("CH"));
        m_country->addItem(tr("Other country in the EU"), QStringLiteral("EU"));
        m_country->addItem(tr("Rest of the world"), QStringLiteral("WELT"));
        m_country->setCurrentIndex(qMax(0, m_country->findData(s.country)));
        m_country->setToolTip(tr("Decides which films count as geo-blocked"));
        f->addRow(tr("I am in:"), m_country);
        m_tray = check(tr("Show an icon in the notification area (next to the clock)"), s.trayIcon);
        m_closeToTray = check(tr("Keep running there when the window is closed"), s.closeToTray);
        m_notifications = check(tr("Notify about finished downloads and new films of subscriptions"), s.notifications);
        for (QCheckBox *c : {m_closeToTray, m_notifications}) {
            c->setEnabled(s.trayIcon);
            connect(m_tray, &QCheckBox::toggled, c, &QWidget::setEnabled);
        }
        f->addRow(m_tray);
        f->addRow(m_closeToTray);
        f->addRow(m_notifications);
        tabs->addTab(w, tr("General"));
    }

    // Film list
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_autoUpdate = check(tr("Update film list automatically at startup (if older than 3 hours)"), s.autoUpdateOnStart);
        m_updateHours = spin(0, 72, s.autoUpdateHours, tr(" hours"));
        m_updateHours->setSpecialValueText(tr("off"));
        m_url = new QLineEdit(s.filmListUrl);
        m_diffUrl = new QLineEdit(s.filmListDiffUrl);
        m_days = spin(0, 3650, s.loadOptions.days, tr(" days"));
        m_days->setSpecialValueText(tr("all"));
        m_loadTrailer = check(tr("Load trailers/teasers/previews"), s.loadOptions.loadTrailer);
        m_loadAd = check(tr("Load audio description versions"), s.loadOptions.loadAudioDescription);
        m_loadSign = check(tr("Load sign language films"), s.loadOptions.loadSignLanguage);
        m_loadLive = check(tr("Load livestreams"), s.loadOptions.loadLivestreams);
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
        f->addRow(tr("Update while running, every:"), m_updateHours);
        f->addRow(tr("Film list (full):"), m_url);
        f->addRow(tr("Film list (diff):"), m_diffUrl);
        f->addRow(tr("Only films of the last:"), m_days);
        f->addRow(m_loadTrailer);
        f->addRow(m_loadAd);
        f->addRow(m_loadSign);
        f->addRow(m_loadLive);
        f->addRow(tr("Load channels:"), m_senders);
        f->addRow(new QLabel(tr("<i>Changes to the load options take effect the next time the film list is loaded.</i>")));
        tabs->addTab(w, tr("Film list"));
    }

    // Programs
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_player = new QLineEdit(s.playerCommand);
        m_ffmpeg = new QLineEdit(s.ffmpegPath);
        m_ffmpegArgs = new QLineEdit(s.ffmpegArgs);
        m_resolution = new QComboBox;
        m_resolution->addItems({tr("low"), tr("normal"), tr("high (HD)")});
        m_resolution->setCurrentIndex(int(s.resolution));
        f->addRow(tr("Play with:"), m_player);
        f->addRow(QStringLiteral("ffmpeg:"), withBrowse(m_ffmpeg, this, false));
        f->addRow(tr("ffmpeg arguments:"), m_ffmpegArgs);
        f->addRow(tr("Preferred quality:"), m_resolution);
        auto *help = new QLabel(tr(
            "Placeholders: <b>%f</b> film URL, <b>**</b> target file, <b>%a</b> target folder, <b>%b</b> file name, "
            "<b>%w</b> website.<br>ffmpeg is used for HLS streams (.m3u8); all other films are downloaded directly."));
        help->setWordWrap(true);
        f->addRow(help);
        tabs->addTab(w, tr("Programs"));
    }

    // Downloads
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_dir = new QLineEdit(s.downloadDir);
        m_pattern = new QLineEdit(s.fileNamePattern);
        m_limitField = check(tr("Limit field length to"), s.limitFieldLength);
        m_fieldLen = spin(5, 200, s.maxFieldLength, tr(" characters"));
        auto *lim = new QHBoxLayout;
        lim->addWidget(m_limitField);
        lim->addWidget(m_fieldLen);
        lim->addStretch();
        m_parallel = spin(1, 10, s.maxParallelDownloads);
        m_bandwidth = spin(0, 1000000, s.bandwidthLimitKBs, tr(" kB/s"));
        m_bandwidth->setSpecialValueText(tr("unlimited"));
        m_subtitles = check(tr("Download subtitles (TTML is additionally converted to SRT)"), s.downloadSubtitles);
        m_infoFile = check(tr("Save info file (.txt) with description"), s.writeInfoFile);
        m_showSaveDialog = check(tr("Show the \"Save film\" dialog (quality, folder, file name) before each download"),
                                 s.showSaveDialog);
        m_aboSubfolder = check(tr("Save subscription downloads in their own subfolder"), s.aboSubfolderPerAbo);
        f->addRow(tr("Target folder:"), withBrowse(m_dir, this, true));
        f->addRow(tr("File name:"), m_pattern);
        auto *help = new QLabel(tr(
            "%t topic, %T title, %s channel, %N original name, %D date, %d time, %H today, %h now, %1 day, %2 month, "
            "%3 year, %4 hour, %5 minute, %6 second, %q quality, %S suffix, %Z hash, %z hash.suffix, %i timestamp, %E season and episode (S01E05)"));
        help->setWordWrap(true);
        f->addRow(help);
        f->addRow(lim);
        f->addRow(tr("Parallel downloads:"), m_parallel);
        f->addRow(tr("Bandwidth:"), m_bandwidth);
        f->addRow(m_subtitles);
        f->addRow(m_infoFile);
        f->addRow(m_showSaveDialog);
        f->addRow(m_aboSubfolder);
        tabs->addTab(w, tr("Downloads"));
    }

    // Abos
    {
        auto *w = new QWidget;
        auto *f = new QFormLayout(w);
        m_searchAbos = check(tr("Search subscriptions automatically after loading the film list"), s.searchAbosAfterLoad);
        m_autoStartAbos = check(tr("Start subscription downloads immediately"), s.autoStartAboDownloads);
        f->addRow(m_searchAbos);
        f->addRow(m_autoStartAbos);
        tabs->addTab(w, tr("Subscriptions"));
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

QString SettingsDialog::theme() const
{
    return m_theme->currentData().toString();
}

AppSettings SettingsDialog::result() const
{
    AppSettings s = m_s;
    s.language = m_language->currentData().toString();
    s.autoUpdateOnStart = m_autoUpdate->isChecked();
    s.autoUpdateHours = m_updateHours->value();
    s.country = m_country->currentData().toString();
    s.trayIcon = m_tray->isChecked();
    s.closeToTray = m_closeToTray->isChecked();
    s.notifications = m_notifications->isChecked();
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
    s.showSaveDialog = m_showSaveDialog->isChecked();
    s.aboSubfolderPerAbo = m_aboSubfolder->isChecked();
    s.searchAbosAfterLoad = m_searchAbos->isChecked();
    s.autoStartAboDownloads = m_autoStartAbos->isChecked();
    return s;
}
