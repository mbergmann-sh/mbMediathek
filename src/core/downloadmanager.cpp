// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "downloadmanager.h"

#include "filenamebuilder.h"
#include "history.h"
#include "jsonio.h"
#include "programs.h"
#include "subtitles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>
#include <utility>

struct DownloadManager::Job
{
    QPointer<QNetworkReply> reply;
    std::unique_ptr<QFile> file;
    QPointer<QProcess> process;
    QElapsedTimer clock;
    qint64 sampleBytes = 0;
    qint64 sampleMs = 0;
    qint64 offset = 0;        // resume offset
    double totalSecs = 0;
    bool userStopped = false;
    QString failure;          // set when we aborted the job ourselves
    bool failureRetry = false;
    qint64 lastProgressMs = 0;
    QByteArray lineBuf;
};

QString DownloadItem::targetPath() const
{
    return QDir(targetDir).filePath(fileName);
}

QString DownloadItem::ffmpegTempPath() const
{
    const QFileInfo fi(fileName);
    const QString suffix = fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    return QDir(targetDir).filePath(fi.completeBaseName() + QStringLiteral(".part") + suffix);
}

QString DownloadItem::stateText() const
{
    switch (state) {
    case State::Queued: return tr("Waiting");
    case State::Running: return tr("Running");
    case State::Finished: return tr("Finished");
    case State::Failed: return tr("Error");
    case State::Stopped: return bytesDone > 0 ? tr("Stopped") : tr("Not started");
    }
    return QString();
}

static bool isHls(const QString &url)
{
    const QString path = QUrl(url).path();
    return path.endsWith(QLatin1String(".m3u8"), Qt::CaseInsensitive);
}

DownloadManager::DownloadManager(QNetworkAccessManager *nam, const AppSettings *settings, History *aboHistory,
                                 QObject *parent)
    : QObject(parent), m_nam(nam), m_settings(settings), m_aboHistory(aboHistory)
{
    m_throttle = new QTimer(this);
    m_throttle->setInterval(100);
    connect(m_throttle, &QTimer::timeout, this, &DownloadManager::throttleTick);
    m_watchdog = new QTimer(this);
    m_watchdog->setInterval(5000);
    connect(m_watchdog, &QTimer::timeout, this, &DownloadManager::checkStalled);
}

DownloadManager::~DownloadManager()
{
    // Disconnect first: aborting would otherwise call finishJob(), which deletes the job.
    const QHash<int, Job *> jobs = std::exchange(m_jobs, {});
    for (auto it = jobs.cbegin(); it != jobs.cend(); ++it) {
        Job *job = it.value();
        if (job->reply) {
            job->reply->disconnect(this);
            job->reply->abort();
            job->reply->deleteLater();
        }
        if (job->process) {
            job->process->disconnect(this);
            job->process->kill();
            job->process->waitForFinished(2000);
            if (const DownloadItem *item = find(it.key()))
                QFile::remove(item->ffmpegTempPath());
        }
        delete job;
    }
    qDeleteAll(m_items);
}

void DownloadManager::setRetryPolicy(const QVector<int> &delaysMs, int stallMs)
{
    m_retryDelays = delaysMs;
    m_stallMs = stallMs;
    m_watchdog->setInterval(qBound(50, stallMs / 10, 5000));
}

void DownloadManager::abortJob(Job &job, const QString &message, bool retry)
{
    if (!job.failure.isEmpty() || job.userStopped)
        return;
    job.failure = message;
    job.failureRetry = retry;
    // Aborting emits finished() at once and deletes the job, so do it after the caller is done.
    if (job.reply)
        QMetaObject::invokeMethod(job.reply, &QNetworkReply::abort, Qt::QueuedConnection);
    if (job.process)
        job.process->kill();
}

void DownloadManager::checkStalled()
{
    if (m_jobs.isEmpty()) {
        m_watchdog->stop();
        return;
    }
    for (Job *job : std::as_const(m_jobs))
        if (job->clock.elapsed() - job->lastProgressMs > m_stallMs)
            abortJob(*job, tr("No data received any more"), true);
}

int DownloadManager::rowOf(int id) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items.at(i)->id == id)
            return i;
    return -1;
}

DownloadItem *DownloadManager::find(int id)
{
    const int r = rowOf(id);
    return r >= 0 ? m_items.at(r) : nullptr;
}

bool DownloadManager::containsUrl(const QString &url) const
{
    for (const DownloadItem *i : m_items)
        if (i->url == url)
            return true;
    return false;
}

int DownloadManager::addFilm(const Film &film, Resolution res, const QString &aboName, const QString &subDir,
                             bool start)
{
    return addItem(prepareFilm(film, res, aboName, subDir), start);
}

QString DownloadManager::fileNameFor(const Film &film, Resolution res) const
{
    const QString url = film.urlFor(res);
    const int maxLen = m_settings->limitFieldLength ? m_settings->maxFieldLength : 0;
    QString name = FileNameBuilder::build(m_settings->fileNamePattern, film, url, maxLen);
    const QString suffix = QFileInfo(name).suffix().toLower();
    if (isHls(url)) {
        if (suffix == QLatin1String("m3u8"))
            name.chop(5); // ".m3u8"
        const QString rest = QFileInfo(name).suffix().toLower();
        if (rest != QLatin1String("mp4") && rest != QLatin1String("mkv") && rest != QLatin1String("ts"))
            name += QStringLiteral(".mp4");
    } else if (suffix.isEmpty() || suffix == QLatin1String("---")) {
        name += film.has(Film::Audio) ? QStringLiteral(".mp3") : QStringLiteral(".mp4");
    }
    return name;
}

DownloadItem DownloadManager::prepareFilm(const Film &film, Resolution res, const QString &aboName,
                                          const QString &subDir) const
{
    DownloadItem item;
    item.sender = film.sender;
    item.thema = film.thema;
    item.title = film.title;
    item.url = film.urlFor(res);
    item.website = film.website;
    item.subtitleUrl = film.urlSubtitle;
    item.description = film.description;
    item.filmTimestamp = film.timestamp;
    item.durationSecs = film.durationSecs;
    item.aboName = aboName;
    item.type = isHls(item.url) ? DownloadItem::Type::Ffmpeg : DownloadItem::Type::Direct;
    item.fileName = fileNameFor(film, res);
    item.saveSubtitle = m_settings->downloadSubtitles;
    item.writeInfo = m_settings->writeInfoFile;

    QString dir = m_settings->downloadDir.isEmpty() ? AppSettings::defaultDownloadDir() : m_settings->downloadDir;
    if (!aboName.isEmpty() && m_settings->aboSubfolderPerAbo) {
        const QString sub = subDir.isEmpty() ? FileNameBuilder::sanitize(aboName) : subDir;
        dir = QFileInfo(sub).isAbsolute() ? sub : QDir(dir).filePath(sub);
    } else if (!subDir.isEmpty()) {
        dir = QFileInfo(subDir).isAbsolute() ? subDir : QDir(dir).filePath(subDir);
    }
    item.targetDir = dir;
    return item;
}

int DownloadManager::addItem(DownloadItem item, bool start)
{
    if (item.url.isEmpty() || containsUrl(item.url))
        return 0;
    // Make the file name unique among existing downloads and files on disk.
    const QFileInfo fi(item.fileName);
    const QString base = fi.completeBaseName();
    const QString suf = fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    auto taken = [this, &item](const QString &name) {
        const QString path = QDir(item.targetDir).filePath(name);
        if (QFileInfo::exists(path))
            return true;
        for (const DownloadItem *o : std::as_const(m_items))
            if (o->targetPath() == path)
                return true;
        return false;
    };
    for (int n = 1; taken(item.fileName) && n < 1000; ++n)
        item.fileName = QStringLiteral("%1_%2%3").arg(base).arg(n).arg(suf);

    item.id = m_nextId++;
    item.state = start ? DownloadItem::State::Queued : DownloadItem::State::Stopped;
    if (!item.added.isValid())
        item.added = QDateTime::currentDateTime();
    m_items.append(new DownloadItem(item));
    emit itemAdded(int(m_items.size()) - 1);
    if (start)
        schedule();
    return item.id;
}

void DownloadManager::start(int id)
{
    DownloadItem *it = find(id);
    if (!it || it->state == DownloadItem::State::Running || it->state == DownloadItem::State::Finished)
        return;
    it->state = DownloadItem::State::Queued;
    it->message.clear();
    it->retries = 0;
    it->retryAt = 0;
    notify(id);
    schedule();
}

void DownloadManager::stop(int id)
{
    DownloadItem *it = find(id);
    if (!it)
        return;
    if (Job *job = m_jobs.value(id)) {
        job->userStopped = true;
        if (job->process)
            job->process->kill();
        else if (job->reply)
            job->reply->abort(); // calls finishJob() at once, which deletes the job
        return; // finishJob updates the state
    }
    if (it->state == DownloadItem::State::Queued) {
        it->state = DownloadItem::State::Stopped;
        it->message.clear();
        notify(id);
    }
}

bool DownloadManager::edit(int id, const QString &targetDir, const QString &fileName, bool saveSubtitle,
                           bool writeInfo)
{
    DownloadItem *it = find(id);
    if (!it || m_jobs.contains(id) || it->state == DownloadItem::State::Running
        || it->state == DownloadItem::State::Finished)
        return false;
    const QString oldPart = it->targetPath() + QStringLiteral(".part");
    it->targetDir = targetDir;
    it->fileName = fileName;
    it->saveSubtitle = saveSubtitle;
    it->writeInfo = writeInfo;
    const QString newPart = it->targetPath() + QStringLiteral(".part");
    if (oldPart != newPart && QFileInfo::exists(oldPart)) {
        QDir().mkpath(it->targetDir);
        QFile::remove(newPart);
        if (!QFile::rename(oldPart, newPart))
            it->bytesDone = 0; // could not move: start again from the beginning
    }
    notify(id);
    return true;
}

void DownloadManager::remove(int id)
{
    stop(id);
    const int row = rowOf(id);
    if (row < 0)
        return;
    if (m_jobs.contains(id)) {
        // Wait for the job to wind down before removing.
        QTimer::singleShot(200, this, [this, id] { remove(id); });
        return;
    }
    emit itemAboutToBeRemoved(row);
    delete m_items.takeAt(row);
    emit itemRemoved();
}

void DownloadManager::startAll()
{
    for (DownloadItem *it : std::as_const(m_items)) {
        if (it->state == DownloadItem::State::Stopped || it->state == DownloadItem::State::Failed) {
            it->state = DownloadItem::State::Queued;
            it->message.clear();
            it->retries = 0;
            it->retryAt = 0;
            notify(it->id);
        }
    }
    schedule();
}

void DownloadManager::stopAll()
{
    // Waiting ones first, otherwise they would start as soon as a running one has stopped.
    for (const auto state : {DownloadItem::State::Queued, DownloadItem::State::Running})
        for (DownloadItem *it : std::as_const(m_items))
            if (it->state == state)
                stop(it->id);
}

void DownloadManager::removeFinished()
{
    for (int i = int(m_items.size()) - 1; i >= 0; --i) {
        if (m_items.at(i)->state == DownloadItem::State::Finished) {
            emit itemAboutToBeRemoved(i);
            delete m_items.takeAt(i);
            emit itemRemoved();
        }
    }
}

int DownloadManager::runningCount() const { return int(m_jobs.size()); }

int DownloadManager::queuedCount() const
{
    int n = 0;
    for (const DownloadItem *it : m_items)
        if (it->state == DownloadItem::State::Queued)
            ++n;
    return n;
}

qint64 DownloadManager::totalSpeed() const
{
    qint64 s = 0;
    for (const DownloadItem *it : m_items)
        if (it->state == DownloadItem::State::Running)
            s += it->speed;
    return s;
}

void DownloadManager::notify(int id)
{
    const int row = rowOf(id);
    if (row >= 0)
        emit itemChanged(row);
}

void DownloadManager::schedule()
{
    const int maxParallel = qMax(1, m_settings->maxParallelDownloads);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (DownloadItem *it : std::as_const(m_items)) {
        if (m_jobs.size() >= maxParallel)
            break;
        if (it->state == DownloadItem::State::Queued && it->retryAt <= now)
            launch(*it);
    }
}

void DownloadManager::launch(DownloadItem &item)
{
    if (!QDir().mkpath(item.targetDir)) {
        item.state = DownloadItem::State::Failed;
        item.message = tr("Cannot create target folder");
        notify(item.id);
        return;
    }
    auto *job = new Job;
    job->clock.start();
    m_jobs.insert(item.id, job);
    item.state = DownloadItem::State::Running;
    item.permille = -1;
    item.speed = 0;
    item.remainingSecs = -1;
    item.message.clear();
    m_watchdog->start();
    if (item.type == DownloadItem::Type::Ffmpeg)
        launchFfmpeg(item, *job);
    else
        launchDirect(item, *job);
    notify(item.id);
}

void DownloadManager::launchDirect(DownloadItem &item, Job &job)
{
    const int id = item.id;
    const QString part = item.targetPath() + QStringLiteral(".part");
    job.file = std::make_unique<QFile>(part);
    job.offset = QFileInfo(part).size();
    if (!job.file->open(job.offset > 0 ? QIODevice::Append : QIODevice::WriteOnly)) {
        QTimer::singleShot(0, this, [this, id, part] {
            finishJob(id, Outcome::Failed, tr("Cannot write %1").arg(part));
        });
        return;
    }
    QNetworkRequest req{QUrl(item.url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("mbMediathek/") + QCoreApplication::applicationVersion());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    if (job.offset > 0)
        req.setRawHeader("Range", "bytes=" + QByteArray::number(job.offset) + '-');
    item.bytesDone = job.offset;
    job.sampleBytes = job.offset;
    QNetworkReply *reply = m_nam->get(req);
    job.reply = reply;
    const bool limited = m_settings->bandwidthLimitKBs > 0;
    if (limited) {
        reply->setReadBufferSize(256 * 1024);
        if (!m_throttle->isActive())
            m_throttle->start();
    }

    connect(reply, &QNetworkReply::metaDataChanged, this, [this, id, reply] {
        Job *j = m_jobs.value(id);
        DownloadItem *it = find(id);
        if (!j || !it)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (j->offset > 0 && status == 200) {
            // Server ignored the range request: start over.
            j->file->resize(0);
            j->file->seek(0);
            j->offset = 0;
            j->sampleBytes = 0;
        }
        if (status != 200 && status != 206)
            return; // an error page, its length says nothing about the film
        const qint64 len = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        if (len > 0)
            it->bytesTotal = len + j->offset;
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, id] {
        if (m_settings->bandwidthLimitKBs > 0)
            return; // drained by throttleTick
        if (Job *j = m_jobs.value(id))
            readReply(*j, -1);
    });
    connect(reply, &QNetworkReply::finished, this, [this, id, reply] {
        Job *j = m_jobs.value(id);
        if (!j)
            return;
        readReply(*j, -1);
        const bool stopped = j->userStopped;
        const QNetworkReply::NetworkError err = reply->error();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString errText = reply->errorString();
        reply->deleteLater();
        if (!j->file->flush() && j->failure.isEmpty()) {
            j->failure = tr("Writing failed: %1").arg(j->file->errorString());
            j->failureRetry = false;
        }
        j->file->close();
        if (stopped) {
            finishJob(id, Outcome::Failed, tr("Stopped"));
            return;
        }
        DownloadItem *it = find(id);
        const QString part = j->file->fileName();
        const qint64 size = QFileInfo(part).size();
        if (!j->failure.isEmpty()) {
            finishJob(id, j->failureRetry ? Outcome::Retry : Outcome::Failed, j->failure);
            return;
        }
        if (status == 416) {
            // Nothing left to send: complete if the .part file has exactly the size of the film
            // ("Content-Range: bytes */<size>"), otherwise it is unusable.
            const QByteArray range = reply->rawHeader("Content-Range");
            if (range.mid(range.lastIndexOf('/') + 1).toLongLong() != size || size == 0) {
                QFile::remove(part);
                finishJob(id, Outcome::Retry, tr("Partial file did not match, starting again"));
                return;
            }
        } else if (err != QNetworkReply::NoError || (status != 200 && status != 206)) {
            // Client errors such as 404 are final, everything else may work later.
            const bool final = status >= 400 && status < 500 && status != 408 && status != 429;
            finishJob(id, final ? Outcome::Failed : Outcome::Retry, errText);
            return;
        } else if (it->bytesTotal > 0 && size < it->bytesTotal) {
            finishJob(id, Outcome::Retry, tr("Connection closed too early"));
            return;
        }
        const QString target = it->targetPath();
        QFile::remove(target);
        if (!QFile::rename(part, target)) {
            finishJob(id, Outcome::Failed, tr("Renaming failed"));
            return;
        }
        finishJob(id, Outcome::Ok, QString());
    });
}

void DownloadManager::readReply(Job &job, qint64 maxBytes)
{
    if (!job.reply || !job.reply->isOpen() || !job.file)
        return;
    const int id = m_jobs.key(&job, 0);
    DownloadItem *it = find(id);
    if (!it)
        return;
    QByteArray data = maxBytes < 0 ? job.reply->readAll() : job.reply->read(maxBytes);
    const int status = job.reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (data.isEmpty() || !job.failure.isEmpty() || (status != 200 && status != 206))
        return; // never write an error page into the film
    if (job.file->write(data) != data.size()) {
        // Typically a full disk. Keep the .part file, the download can be resumed later.
        abortJob(job, tr("Writing failed: %1").arg(job.file->errorString()), false);
        return;
    }
    it->bytesDone = job.file->size();
    const qint64 now = job.clock.elapsed();
    job.lastProgressMs = now;
    if (now - job.sampleMs >= 1000) {
        it->speed = (it->bytesDone - job.sampleBytes) * 1000 / qMax<qint64>(1, now - job.sampleMs);
        job.sampleMs = now;
        job.sampleBytes = it->bytesDone;
        if (it->bytesTotal > 0 && it->speed > 0)
            it->remainingSecs = int((it->bytesTotal - it->bytesDone) / it->speed);
        if (it->bytesTotal > 0)
            it->permille = int(qMin<qint64>(1000, it->bytesDone * 1000 / it->bytesTotal));
        notify(id);
    }
}

void DownloadManager::throttleTick()
{
    const qint64 limit = qint64(m_settings->bandwidthLimitKBs) * 1024;
    QVector<Job *> active;
    for (Job *j : std::as_const(m_jobs))
        if (j->reply)
            active.append(j);
    if (active.isEmpty()) {
        m_throttle->stop();
        return;
    }
    if (limit <= 0) {
        for (Job *j : active)
            readReply(*j, -1);
        return;
    }
    const qint64 share = qMax<qint64>(1024, limit / 10 / active.size());
    for (Job *j : active)
        readReply(*j, share);
}

void DownloadManager::launchFfmpeg(DownloadItem &item, Job &job)
{
    const int id = item.id;
    Programs::Placeholders p;
    p.url = item.url;
    p.targetPath = item.ffmpegTempPath();
    p.dir = item.targetDir;
    p.fileName = QFileInfo(p.targetPath).fileName();
    p.website = item.website;
    const QStringList args = Programs::expandArguments(m_settings->ffmpegArgs, p);
    QString program = Programs::findExecutable(m_settings->ffmpegPath);
    if (program.isEmpty())
        program = m_settings->ffmpegPath;
    job.totalSecs = item.durationSecs;

    auto *proc = new QProcess(this);
    job.process = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::readyRead, this, [this, id, proc] {
        Job *j = m_jobs.value(id);
        DownloadItem *it = find(id);
        if (!j || !it)
            return;
        j->lineBuf += proc->readAll();
        j->lastProgressMs = j->clock.elapsed();
        static const QRegularExpression durRe(QStringLiteral("Duration: (\\d+):(\\d+):(\\d+(?:\\.\\d+)?)"));
        static const QRegularExpression timeRe(QStringLiteral("time=(\\d+):(\\d+):(\\d+(?:\\.\\d+)?)"));
        static const QRegularExpression sizeRe(QStringLiteral("size=\\s*(\\d+)\\s*(k|K|Ki|M|Mi)?B"));
        int cut;
        while ((cut = qMax(j->lineBuf.lastIndexOf('\r'), j->lineBuf.lastIndexOf('\n'))) >= 0) {
            const QString chunk = QString::fromUtf8(j->lineBuf.left(cut));
            j->lineBuf.remove(0, cut + 1);
            QRegularExpressionMatch m = durRe.match(chunk);
            if (m.hasMatch())
                j->totalSecs = m.captured(1).toDouble() * 3600 + m.captured(2).toDouble() * 60 + m.captured(3).toDouble();
            QRegularExpressionMatchIterator ti = timeRe.globalMatch(chunk);
            double t = -1;
            while (ti.hasNext()) {
                const QRegularExpressionMatch tm = ti.next();
                t = tm.captured(1).toDouble() * 3600 + tm.captured(2).toDouble() * 60 + tm.captured(3).toDouble();
            }
            QRegularExpressionMatchIterator si = sizeRe.globalMatch(chunk);
            while (si.hasNext()) {
                const QRegularExpressionMatch sm = si.next();
                const QString unit = sm.captured(2);
                qint64 mul = 1;
                if (unit.startsWith(QLatin1Char('k')) || unit.startsWith(QLatin1Char('K'))) mul = 1024;
                else if (unit.startsWith(QLatin1Char('M'))) mul = 1024 * 1024;
                it->bytesDone = sm.captured(1).toLongLong() * mul;
            }
            if (t >= 0) {
                const qint64 now = j->clock.elapsed();
                if (j->totalSecs > 0) {
                    it->permille = int(qBound(0.0, t / j->totalSecs * 1000.0, 1000.0));
                    const double elapsed = now / 1000.0;
                    if (t > 0)
                        it->remainingSecs = int((j->totalSecs - t) * elapsed / t);
                }
                if (now - j->sampleMs >= 1000) {
                    it->speed = (it->bytesDone - j->sampleBytes) * 1000 / qMax<qint64>(1, now - j->sampleMs);
                    j->sampleMs = now;
                    j->sampleBytes = it->bytesDone;
                }
                notify(id);
            }
            if (chunk.contains(QLatin1String("Error"), Qt::CaseSensitive) || chunk.contains(QLatin1String("error")))
                it->message = chunk.trimmed().right(200);
        }
    });
    connect(proc, &QProcess::errorOccurred, this, [this, id, program, proc](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        proc->deleteLater();
        // On Windows this happens inside start(), when the download has not even been added completely.
        QTimer::singleShot(0, this, [this, id, program] {
            finishJob(id, Outcome::Failed, tr("“%1” could not be started (is ffmpeg installed?)").arg(program));
        });
    });
    connect(proc, &QProcess::finished, this, [this, id, proc](int code, QProcess::ExitStatus st) {
        Job *j = m_jobs.value(id);
        proc->deleteLater();
        if (!j)
            return;
        DownloadItem *it = find(id);
        const QString temp = it->ffmpegTempPath(), target = it->targetPath();
        if (st == QProcess::NormalExit && code == 0 && !j->userStopped && j->failure.isEmpty()) {
            if (QFileInfo::exists(temp)) {
                QFile::remove(target);
                if (!QFile::rename(temp, target)) {
                    finishJob(id, Outcome::Failed, tr("Renaming failed"));
                    return;
                }
            }
            if (QFileInfo::exists(target))
                finishJob(id, Outcome::Ok, QString());
            else
                finishJob(id, Outcome::Failed, tr("ffmpeg has not created a file"));
            return;
        }
        QFile::remove(temp); // ffmpeg cannot resume
        if (j->userStopped)
            finishJob(id, Outcome::Failed, tr("Stopped"));
        else if (!j->failure.isEmpty())
            finishJob(id, Outcome::Retry, j->failure);
        else
            finishJob(id, Outcome::Retry,
                      it->message.isEmpty() ? tr("ffmpeg exited with code %1").arg(code) : it->message);
    });
    proc->start(program, args);
}

void DownloadManager::finishJob(int id, Outcome outcome, QString message)
{
    Job *job = m_jobs.take(id);
    if (!job)
        return;
    const bool stopped = job->userStopped;
    delete job;
    DownloadItem *it = find(id);
    if (it) {
        it->speed = 0;
        it->remainingSecs = -1;
        // Start counting again if the last try has brought us a good deal further.
        if (it->type == DownloadItem::Type::Direct && it->bytesDone > it->retryBytes + 1024 * 1024)
            it->retries = 0;
        it->retryBytes = it->bytesDone;
        if (outcome == Outcome::Retry && !stopped && it->retries < m_retryDelays.size()) {
            const int delay = m_retryDelays.at(it->retries++);
            it->state = DownloadItem::State::Queued;
            it->retryAt = QDateTime::currentMSecsSinceEpoch() + delay;
            it->message = tr("%1 – retry %2 of %3").arg(message).arg(it->retries).arg(m_retryDelays.size());
            QTimer::singleShot(delay + 1, this, &DownloadManager::schedule);
            notify(id);
            schedule();
            return;
        }
        const bool ok = outcome == Outcome::Ok;
        if (ok) {
            it->state = DownloadItem::State::Finished;
            it->permille = 1000;
            it->message.clear();
            postProcess(*it);
        } else {
            it->state = stopped ? DownloadItem::State::Stopped : DownloadItem::State::Failed;
            it->message = message;
        }
        notify(id);
        emit downloadFinished(id, ok);
    }
    schedule();
}

void DownloadManager::postProcess(DownloadItem &item)
{
    if (!item.aboName.isEmpty() && m_aboHistory)
        m_aboHistory->add(item.url, item.thema + QStringLiteral(" - ") + item.title);
    if (item.writeInfo)
        writeInfoFile(item);
    if (item.saveSubtitle && !item.subtitleUrl.isEmpty())
        fetchSubtitle(item);
}

void DownloadManager::writeInfoFile(const DownloadItem &item)
{
    const QFileInfo fi(item.targetPath());
    QSaveFile f(QDir(item.targetDir).filePath(fi.completeBaseName() + QStringLiteral(".txt")));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QString t;
    const QDateTime dt = item.filmTimestamp ? QDateTime::fromSecsSinceEpoch(item.filmTimestamp) : QDateTime();
    t += tr("Channel:     %1\n").arg(item.sender);
    t += tr("Topic:       %1\n").arg(item.thema);
    t += tr("Title:       %1\n").arg(item.title);
    if (dt.isValid())
        t += tr("Date:        %1\nTime:        %2\n").arg(dt.toString(QStringLiteral("dd.MM.yyyy")),
                                                                    dt.toString(QStringLiteral("HH:mm:ss")));
    if (item.durationSecs > 0)
        t += tr("Duration:    %1 min\n").arg(item.durationSecs / 60);
    t += QStringLiteral("\nWebsite\n%1\n\nURL\n%2\n\n%3\n").arg(item.website, item.url, QString::fromUtf8(item.description));
    f.write(t.toUtf8());
    f.commit();
}

void DownloadManager::fetchSubtitle(const DownloadItem &item)
{
    QNetworkRequest req{QUrl(item.subtitleUrl)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = m_nam->get(req);
    const QString base = QDir(item.targetDir).filePath(QFileInfo(item.fileName).completeBaseName());
    const QString url = item.subtitleUrl;
    connect(reply, &QNetworkReply::finished, this, [reply, base, url] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
            return;
        const QByteArray data = reply->readAll();
        const QString suffix = Subtitles::guessSuffix(url, data);
        QFile raw(base + QLatin1Char('.') + suffix);
        if (raw.open(QIODevice::WriteOnly)) {
            raw.write(data);
            raw.close();
        }
        if (suffix == QLatin1String("ttml")) {
            const QString srt = Subtitles::ttmlToSrt(data);
            if (!srt.isEmpty()) {
                QFile out(base + QStringLiteral(".srt"));
                if (out.open(QIODevice::WriteOnly | QIODevice::Text))
                    out.write(srt.toUtf8());
            }
        }
    });
}

bool DownloadManager::load(const QString &path)
{
    QJsonArray arr;
    if (!JsonIo::readArray(path, arr))
        return false;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        DownloadItem it;
        it.sender = o.value(QLatin1String("sender")).toString();
        it.thema = o.value(QLatin1String("thema")).toString();
        it.title = o.value(QLatin1String("title")).toString();
        it.url = o.value(QLatin1String("url")).toString();
        it.website = o.value(QLatin1String("website")).toString();
        it.subtitleUrl = o.value(QLatin1String("subtitleUrl")).toString();
        it.description = o.value(QLatin1String("description")).toString().toUtf8();
        it.filmTimestamp = qint64(o.value(QLatin1String("filmTimestamp")).toDouble());
        it.durationSecs = o.value(QLatin1String("duration")).toInt();
        it.targetDir = o.value(QLatin1String("targetDir")).toString();
        it.fileName = o.value(QLatin1String("fileName")).toString();
        it.aboName = o.value(QLatin1String("aboName")).toString();
        it.saveSubtitle = o.value(QLatin1String("subtitle")).toBool(m_settings->downloadSubtitles);
        it.writeInfo = o.value(QLatin1String("infoFile")).toBool(m_settings->writeInfoFile);
        it.type = o.value(QLatin1String("type")).toString() == QLatin1String("ffmpeg") ? DownloadItem::Type::Ffmpeg
                                                                                         : DownloadItem::Type::Direct;
        it.added = QDateTime::fromString(o.value(QLatin1String("added")).toString(), Qt::ISODate);
        const bool finished = o.value(QLatin1String("finished")).toBool();
        if (it.url.isEmpty() || containsUrl(it.url))
            continue;
        it.id = m_nextId++;
        it.state = finished ? DownloadItem::State::Finished : DownloadItem::State::Stopped;
        if (finished) {
            it.permille = 1000;
            it.bytesDone = QFileInfo(it.targetPath()).size();
        } else {
            it.bytesDone = QFileInfo(it.targetPath() + QStringLiteral(".part")).size();
        }
        m_items.append(new DownloadItem(it));
        emit itemAdded(int(m_items.size()) - 1);
    }
    return true;
}

bool DownloadManager::save(const QString &path) const
{
    QJsonArray arr;
    for (const DownloadItem *it : m_items) {
        arr.append(QJsonObject{
            {QStringLiteral("sender"), it->sender},
            {QStringLiteral("thema"), it->thema},
            {QStringLiteral("title"), it->title},
            {QStringLiteral("url"), it->url},
            {QStringLiteral("website"), it->website},
            {QStringLiteral("subtitleUrl"), it->subtitleUrl},
            {QStringLiteral("description"), QString::fromUtf8(it->description)},
            {QStringLiteral("filmTimestamp"), double(it->filmTimestamp)},
            {QStringLiteral("duration"), it->durationSecs},
            {QStringLiteral("targetDir"), it->targetDir},
            {QStringLiteral("fileName"), it->fileName},
            {QStringLiteral("aboName"), it->aboName},
            {QStringLiteral("subtitle"), it->saveSubtitle},
            {QStringLiteral("infoFile"), it->writeInfo},
            {QStringLiteral("type"), it->type == DownloadItem::Type::Ffmpeg ? QStringLiteral("ffmpeg") : QStringLiteral("direct")},
            {QStringLiteral("added"), it->added.toString(Qt::ISODate)},
            {QStringLiteral("finished"), it->state == DownloadItem::State::Finished},
        });
    }
    return JsonIo::writeArray(path, arr);
}
