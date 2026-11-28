// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "savefilmdialog.h"

#include "appcontext.h"
#include "filenamebuilder.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QStorageInfo>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

const char *kHistoryKey = "saveDialog/recentFolders";
const char *kStartKey = "saveDialog/startImmediately";
constexpr int kMaxHistory = 15;

bool hasResolution(const Film &f, Resolution r)
{
    switch (r) {
    case Resolution::High: return !f.urlHd.isEmpty();
    case Resolution::Low: return !f.urlLow.isEmpty();
    case Resolution::Normal: return !f.url.isEmpty();
    }
    return false;
}

QString existingAncestor(QString path)
{
    QFileInfo fi(path);
    while (!fi.exists()) {
        const QString parent = fi.absolutePath();
        if (parent == fi.absoluteFilePath())
            break;
        fi = QFileInfo(parent);
    }
    return fi.absoluteFilePath();
}

} // namespace

SaveFilmDialog::SaveFilmDialog(AppContext *ctx, const QVector<Film> &films, QWidget *parent)
    : QDialog(parent), m_ctx(ctx), m_films(films)
{
    setWindowTitle(films.size() == 1 ? tr("Save film") : tr("Save %n film(s)", nullptr, int(films.size())));
    const bool single = films.size() == 1;
    const Film &first = films.first();

    // --- header
    auto *header = new QLabel;
    header->setWordWrap(true);
    header->setTextFormat(Qt::RichText);
    if (single) {
        header->setText(QStringLiteral("<b>%1 · %2</b><br><span style=\"font-size:large\"><b>%3</b></span><br>%4 %5 · %6")
                            .arg(first.sender.toHtmlEscaped(), first.thema.toHtmlEscaped(), first.title.toHtmlEscaped(),
                                 first.dateString(), first.timeString(), first.durationString()));
    } else {
        QStringList names;
        for (int i = 0; i < films.size() && i < 5; ++i)
            names << (films.at(i).thema + QStringLiteral(" – ") + films.at(i).title).toHtmlEscaped();
        if (films.size() > 5)
            names << QStringLiteral("…");
        header->setText(tr("<b>%n film(s)</b>", nullptr, int(films.size())) + QStringLiteral("<br>") + names.join(QStringLiteral("<br>")));
    }

    // --- quality
    auto *qualityBox = m_qualityBox = new QGroupBox(tr("Quality"));
    auto *qg = new QGridLayout(qualityBox);
    m_quality = new QButtonGroup(this);
    const struct { Resolution r; const char *label; } res[] = {
        {Resolution::High, QT_TR_NOOP("Highest quality (HD)")},
        {Resolution::Normal, QT_TR_NOOP("High quality")},
        {Resolution::Low, QT_TR_NOOP("Low quality")}};
    int row = 0;
    for (const auto &r : res) {
        const int i = int(r.r);
        m_res[i] = new QRadioButton(tr(r.label));
        m_sizeLabel[i] = new QLabel;
        m_sizeLabel[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        bool available = false;
        for (const Film &f : films)
            available = available || hasResolution(f, r.r);
        m_res[i]->setEnabled(available);
        if (!available)
            m_sizeLabel[i]->setText(tr("not available"));
        m_quality->addButton(m_res[i], i);
        qg->addWidget(m_res[i], row, 0);
        qg->addWidget(m_sizeLabel[i], row, 1);
        ++row;
    }
    qg->setColumnStretch(0, 1);
    Resolution want = ctx->settings.resolution;
    if (!m_res[int(want)]->isEnabled())
        want = Resolution::Normal;
    m_res[int(want)]->setChecked(true);

    // --- target
    auto *targetBox = new QGroupBox(tr("Save to"));
    auto *tf = new QFormLayout(targetBox);
    m_folder = new QComboBox;
    m_folder->setEditable(true);
    m_folder->setInsertPolicy(QComboBox::NoInsert);
    m_folder->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_folder->setMinimumContentsLength(40);
    fillFolders();
    m_browse = new QToolButton;
    m_browse->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
    m_browse->setToolTip(tr("Choose folder …"));
    m_clear = new QToolButton;
    m_clear->setIcon(style()->standardIcon(QStyle::SP_DialogResetButton));
    m_clear->setToolTip(tr("Clear the list of used folders"));
    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(m_browse);
    folderRow->addWidget(m_clear);
    tf->addRow(tr("Folder:"), folderRow);
    if (single) {
        m_fileName = new QLineEdit;
        tf->addRow(tr("File name:"), m_fileName);
    } else {
        tf->addRow(tr("File names:"), new QLabel(tr("from the pattern in the settings (%1)").arg(ctx->settings.fileNamePattern)));
    }
    m_space = new QLabel;
    m_exists = new QLabel;
    m_exists->setStyleSheet(QStringLiteral("color:#e5a00d"));
    m_exists->setWordWrap(true);
    m_exists->hide();
    tf->addRow(tr("Free space:"), m_space);
    tf->addRow(m_exists);

    // --- options
    auto *optBox = new QGroupBox(tr("Options"));
    auto *ov = new QVBoxLayout(optBox);
    bool anySubtitle = false;
    for (const Film &f : films)
        anySubtitle = anySubtitle || f.hasSubtitle();
    m_subtitle = new QCheckBox(anySubtitle ? tr("Save subtitles") : tr("Save subtitles (none available)"));
    m_subtitle->setEnabled(anySubtitle);
    m_subtitle->setChecked(anySubtitle && ctx->settings.downloadSubtitles);
    m_info = new QCheckBox(tr("Create info file (.txt) with the description"));
    m_info->setChecked(ctx->settings.writeInfoFile);
    m_start = new QCheckBox(tr("Start download immediately"));
    m_start->setChecked(QSettings().value(QLatin1String(kStartKey), true).toBool());
    ov->addWidget(m_subtitle);
    ov->addWidget(m_info);
    ov->addWidget(m_start);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &SaveFilmDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *lay = new QVBoxLayout(this);
    lay->addWidget(header);
    lay->addWidget(qualityBox);
    lay->addWidget(targetBox);
    lay->addWidget(optBox);
    lay->addStretch(1);
    lay->addWidget(buttons);

    connect(m_quality, &QButtonGroup::idToggled, this, [this](int, bool on) {
        if (on) {
            updateFileName();
            updateSpaceInfo();
        }
    });
    connect(m_folder, &QComboBox::currentTextChanged, this, &SaveFilmDialog::updateSpaceInfo);
    if (m_fileName)
        connect(m_fileName, &QLineEdit::textChanged, this, &SaveFilmDialog::updateSpaceInfo);
    connect(m_browse, &QToolButton::clicked, this, &SaveFilmDialog::chooseFolder);
    connect(m_clear, &QToolButton::clicked, this, &SaveFilmDialog::clearHistory);

    updateFileName();
    requestSizes();
    updateSpaceInfo();
    resize(640, sizeHint().height());
}

SaveFilmDialog::~SaveFilmDialog()
{
    for (QNetworkReply *r : std::as_const(m_replies)) {
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }
}

void SaveFilmDialog::fillFolders()
{
    const QString def = m_ctx->downloads.prepareFilm(m_films.first(), Resolution::Normal).targetDir;
    QStringList list{QDir::toNativeSeparators(def)};
    for (const QString &d : QSettings().value(QLatin1String(kHistoryKey)).toStringList())
        if (!list.contains(QDir::toNativeSeparators(d), Qt::CaseInsensitive))
            list << QDir::toNativeSeparators(d);
    m_folder->clear();
    m_folder->addItems(list);
    m_folder->setCurrentIndex(0);
}

Resolution SaveFilmDialog::resolution() const
{
    return Resolution(qMax(0, m_quality->checkedId()));
}

QString SaveFilmDialog::targetDir() const
{
    return QDir::fromNativeSeparators(m_folder->currentText().trimmed());
}

void SaveFilmDialog::updateFileName()
{
    if (!m_fileName)
        return;
    const QString name = m_ctx->downloads.fileNameFor(m_films.first(), resolution());
    // keep a name the user has typed; follow the quality otherwise
    if (m_fileName->text().isEmpty() || m_fileName->text() == m_autoName)
        m_fileName->setText(name);
    m_autoName = name;
}

QString SaveFilmDialog::formatSize(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeSIFormat);
}

void SaveFilmDialog::requestSizes()
{
    // Size of the normal quality is in the film list; the others are asked from the server.
    for (int i = 0; i < 3; ++i) {
        const Resolution r = Resolution(i);
        if (!m_res[i]->isEnabled())
            continue;
        if (m_films.size() > 1) {
            if (r == Resolution::Normal) {
                qint64 sum = 0;
                for (const Film &f : std::as_const(m_films))
                    sum += qint64(f.sizeMb) * 1000 * 1000;
                if (sum > 0) {
                    m_size[i] = sum;
                    m_sizeLabel[i]->setText(tr("together about %1").arg(formatSize(sum)));
                }
            }
            continue;
        }
        const Film &f = m_films.first();
        const QString url = f.urlFor(r);
        if (url.contains(QLatin1String(".m3u8"), Qt::CaseInsensitive)) {
            m_sizeLabel[i]->setText(tr("stream (size unknown)"));
            continue;
        }
        if (r == Resolution::Normal && f.sizeMb > 0) {
            m_size[i] = qint64(f.sizeMb) * 1000 * 1000;
            m_sizeLabel[i]->setText(formatSize(m_size[i]));
        } else {
            m_sizeLabel[i]->setText(tr("determining size …"));
        }
        QNetworkRequest req{QUrl(url)};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(10000);
        QNetworkReply *reply = m_ctx->nam.head(req);
        m_replies << reply;
        connect(reply, &QNetworkReply::finished, this, [this, reply, i] {
            m_replies.removeAll(reply);
            reply->deleteLater();
            const qint64 len = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            if (reply->error() == QNetworkReply::NoError && len > 0) {
                m_size[i] = len;
                m_sizeLabel[i]->setText(formatSize(len));
            } else if (m_size[i] < 0) {
                m_sizeLabel[i]->setText(tr("size unknown"));
            }
            updateSpaceInfo();
        });
    }
}

void SaveFilmDialog::updateSpaceInfo()
{
    const QString dir = targetDir();
    if (dir.isEmpty()) {
        m_space->setText(tr("no folder chosen"));
        return;
    }
    QStorageInfo st(existingAncestor(dir));
    if (!st.isValid() || !st.isReady()) {
        m_space->setText(tr("unknown"));
        m_space->setStyleSheet(QString());
    } else {
        const qint64 free = st.bytesAvailable();
        const qint64 need = m_size[int(resolution())];
        QString text = formatSize(free);
        if (!st.displayName().isEmpty())
            text += QStringLiteral("  (%1)").arg(QDir::toNativeSeparators(st.rootPath()));
        if (need > 0 && need > free) {
            text += QStringLiteral(" – ") + tr("not enough space for %1!").arg(formatSize(need));
            m_space->setStyleSheet(QStringLiteral("color:#f14c4c; font-weight:bold"));
        } else {
            m_space->setStyleSheet(QString());
        }
        m_space->setText(text);
    }
    if (m_fileName) {
        const bool exists = QFileInfo::exists(QDir(dir).filePath(m_fileName->text().trimmed()));
        m_exists->setText(tr("A file with this name already exists. The download gets a new name (… (1))."));
        m_exists->setVisible(exists);
    }
}

void SaveFilmDialog::chooseFolder()
{
    const QString d = QFileDialog::getExistingDirectory(this, tr("Target folder"), existingAncestor(targetDir()));
    if (d.isEmpty())
        return;
    const QString native = QDir::toNativeSeparators(d);
    const int i = m_folder->findText(native, Qt::MatchFixedString);
    if (i >= 0)
        m_folder->setCurrentIndex(i);
    else {
        m_folder->insertItem(1, native);
        m_folder->setCurrentIndex(1);
    }
}

void SaveFilmDialog::clearHistory()
{
    QSettings().remove(QLatin1String(kHistoryKey));
    const QString current = m_folder->currentText();
    fillFolders();
    m_folder->setCurrentText(current);
}

void SaveFilmDialog::accept()
{
    const QString dir = targetDir();
    if (dir.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("Please choose a target folder."));
        return;
    }
    if (m_fileName && FileNameBuilder::sanitize(m_fileName->text().trimmed()).isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("Please enter a file name."));
        return;
    }
    if (!QDir().mkpath(dir)) {
        QMessageBox::warning(this, windowTitle(), tr("The folder %1 cannot be created.").arg(QDir::toNativeSeparators(dir)));
        return;
    }
    // remember the folder (most recent first) unless it is the default one
    QSettings s;
    QStringList hist = s.value(QLatin1String(kHistoryKey)).toStringList();
    const QString def = m_ctx->downloads.prepareFilm(m_films.first(), Resolution::Normal).targetDir;
    if (QDir::cleanPath(dir) != QDir::cleanPath(def)) {
        hist.removeAll(dir);
        hist.prepend(dir);
        while (hist.size() > kMaxHistory)
            hist.removeLast();
        s.setValue(QLatin1String(kHistoryKey), hist);
    }
    if (!m_edit)
        s.setValue(QLatin1String(kStartKey), m_start->isChecked());
    QDialog::accept();
}

QVector<DownloadItem> SaveFilmDialog::items() const
{
    QVector<DownloadItem> out;
    const QString dir = targetDir();
    for (const Film &f : m_films) {
        Resolution r = resolution();
        if (!hasResolution(f, r))
            r = Resolution::Normal;
        DownloadItem it = m_ctx->downloads.prepareFilm(f, r);
        it.targetDir = dir;
        if (m_fileName)
            it.fileName = FileNameBuilder::sanitize(m_fileName->text().trimmed());
        it.saveSubtitle = m_subtitle->isChecked() && f.hasSubtitle();
        it.writeInfo = m_info->isChecked();
        out << it;
    }
    return out;
}

bool SaveFilmDialog::startImmediately() const
{
    return m_start->isChecked();
}

int SaveFilmDialog::saveFilms(AppContext *ctx, const QVector<Film> &films, QWidget *parent, bool forceDialog)
{
    if (films.isEmpty())
        return 0;
    if (!forceDialog && !ctx->settings.showSaveDialog) {
        int n = 0;
        for (const Film &f : films)
            if (ctx->download(f, ctx->settings.resolution) > 0)
                ++n;
        return n;
    }
    SaveFilmDialog dlg(ctx, films, parent);
    if (dlg.exec() != QDialog::Accepted)
        return -1;
    int n = 0;
    for (const DownloadItem &it : dlg.items())
        if (ctx->downloads.addItem(it, dlg.startImmediately()) > 0)
            ++n;
    return n;
}

bool SaveFilmDialog::editDownload(AppContext *ctx, int id, QWidget *parent)
{
    const int row = ctx->downloads.rowOf(id);
    if (row < 0)
        return false;
    const DownloadItem item = ctx->downloads.at(row);
    if (item.state == DownloadItem::State::Running || item.state == DownloadItem::State::Finished) {
        QMessageBox::information(parent, tr("Change download"),
                                 tr("Running or finished downloads cannot be changed. Stop the download first."));
        return false;
    }
    Film f;
    f.sender = item.sender;
    f.thema = item.thema;
    f.title = item.title;
    f.url = item.url;
    f.website = item.website;
    f.urlSubtitle = item.subtitleUrl;
    f.timestamp = item.filmTimestamp;
    f.durationSecs = item.durationSecs;
    SaveFilmDialog dlg(ctx, {f}, parent);
    dlg.m_edit = true;
    dlg.setWindowTitle(tr("Change download"));
    dlg.m_qualityBox->hide();
    const QString native = QDir::toNativeSeparators(item.targetDir);
    if (dlg.m_folder->findText(native, Qt::MatchFixedString) < 0)
        dlg.m_folder->insertItem(0, native);
    dlg.m_folder->setCurrentIndex(dlg.m_folder->findText(native, Qt::MatchFixedString));
    dlg.m_autoName.clear();
    dlg.m_fileName->setText(item.fileName);
    dlg.m_subtitle->setChecked(item.saveSubtitle && !item.subtitleUrl.isEmpty());
    dlg.m_info->setChecked(item.writeInfo);
    dlg.m_start->hide();
    if (item.bytesTotal > 0)
        dlg.m_size[int(Resolution::Normal)] = item.bytesTotal;
    dlg.updateSpaceInfo();
    dlg.adjustSize();
    if (dlg.exec() != QDialog::Accepted)
        return false;
    const DownloadItem changed = dlg.items().first();
    return ctx->downloads.edit(id, changed.targetDir, changed.fileName, changed.saveSubtitle, changed.writeInfo);
}
