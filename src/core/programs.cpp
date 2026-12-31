// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "programs.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace Programs {

QStringList expandArguments(const QString &commandLine, const Placeholders &p)
{
    QStringList args = QProcess::splitCommand(commandLine);
    // One pass, so that placeholders inside the inserted values (e.g. "%b" in a URL) stay as they are.
    for (QString &a : args) {
        QString out;
        out.reserve(a.size());
        for (int i = 0; i < a.size(); ++i) {
            const QChar c = a.at(i), n = i + 1 < a.size() ? a.at(i + 1) : QChar();
            const QString *value = nullptr;
            if (c == QLatin1Char('*') && n == QLatin1Char('*'))
                value = &p.targetPath;
            else if (c == QLatin1Char('%'))
                value = n == QLatin1Char('f') ? &p.url : n == QLatin1Char('a') ? &p.dir
                      : n == QLatin1Char('b') ? &p.fileName : n == QLatin1Char('w') ? &p.website : nullptr;
            if (value) {
                out += *value;
                ++i;
            } else {
                out += c;
            }
        }
        a = out;
    }
    return args;
}

QString findExecutable(const QString &name)
{
    if (QFileInfo(name).isAbsolute())
        return QFileInfo(name).isExecutable() ? name : QString();
    QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty())
        return found;
    const QStringList extra = {
        QStringLiteral("/usr/local/bin"), QStringLiteral("/opt/homebrew/bin"),
        QStringLiteral("/Applications/VLC.app/Contents/MacOS"),
        QStringLiteral("C:/Program Files/VideoLAN/VLC"), QStringLiteral("C:/Program Files (x86)/VideoLAN/VLC"),
    };
    return QStandardPaths::findExecutable(name, extra);
}

QStringList playerCommand(const QString &commandLine, const QString &urlOrPath)
{
    Placeholders p;
    // VLC for Windows opens an empty playlist if a path begins with "C:/" instead of "C:\".
    p.url = urlOrPath.contains(QLatin1String("://")) ? urlOrPath : QDir::toNativeSeparators(urlOrPath);
    QStringList args = expandArguments(commandLine, p);
    if (!args.isEmpty() && !commandLine.contains(QLatin1String("%f")))
        args.append(p.url);
    return args;
}

bool startPlayer(const QString &commandLine, const QString &url, QString *error)
{
    QStringList args = playerCommand(commandLine, url);
    if (args.isEmpty()) {
        if (error)
            *error = QCoreApplication::translate("Programs", "No player configured");
        return false;
    }
    QString program = args.takeFirst();
    const QString resolved = findExecutable(program);
    if (!resolved.isEmpty())
        program = resolved;
    if (!QProcess::startDetached(program, args)) {
        if (error)
            *error = QCoreApplication::translate("Programs", "Program “%1” could not be started").arg(program);
        return false;
    }
    return true;
}

} // namespace Programs
