// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "programs.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace Programs {

QStringList expandArguments(const QString &commandLine, const Placeholders &p)
{
    QStringList args = QProcess::splitCommand(commandLine);
    for (QString &a : args) {
        a.replace(QLatin1String("**"), p.targetPath)
            .replace(QLatin1String("%f"), p.url)
            .replace(QLatin1String("%a"), p.dir)
            .replace(QLatin1String("%b"), p.fileName)
            .replace(QLatin1String("%w"), p.website);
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

bool startPlayer(const QString &commandLine, const QString &url, QString *error)
{
    Placeholders p;
    p.url = url;
    QStringList args = expandArguments(commandLine, p);
    if (args.isEmpty()) {
        if (error)
            *error = QCoreApplication::translate("Programs", "No player configured");
        return false;
    }
    if (!commandLine.contains(QLatin1String("%f")))
        args.append(url);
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
