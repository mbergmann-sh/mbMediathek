// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "appcontext.h"
#include "mainwindow.h"
#include "screenfit.h"
#include "themes.h"
#include "windowstate.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QCryptographicHash>
#include <QDir>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLocale>
#include <QSettings>
#include <QTimer>
#include <QTranslator>

#ifndef MBM_VERSION
#define MBM_VERSION "1.0.1"
#endif

// Installs the UI translation. Source strings are English; German comes from
// the embedded mbmediathek_de.qm. Qt's own dialogs use the qtbase catalogue.
static void installTranslations(QApplication &app, const QString &option)
{
    QString lang = option;
    if (lang.isEmpty())
        lang = QSettings().value(QStringLiteral("general/language")).toString();
    if (lang.isEmpty())
        lang = QLocale::system().name().section(QLatin1Char('_'), 0, 0);
    if (lang != QLatin1String("de")) {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        return;
    }
    QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));

    auto *appTr = new QTranslator(&app);
    if (appTr->load(QStringLiteral(":/i18n/mbmediathek_de.qm")))
        app.installTranslator(appTr);

    auto *qtTr = new QTranslator(&app);
    const QStringList dirs = {QLibraryInfo::path(QLibraryInfo::TranslationsPath),
                              QCoreApplication::applicationDirPath() + QStringLiteral("/translations"),
                              QCoreApplication::applicationDirPath() + QStringLiteral("/../share/mbmediathek/translations")};
    for (const QString &d : dirs) {
        if (qtTr->load(QStringLiteral("qtbase_de"), d)) {
            app.installTranslator(qtTr);
            break;
        }
    }
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("mbMediathek"));
    QApplication::setOrganizationName(QStringLiteral("mbMediathek"));
    QApplication::setApplicationVersion(QStringLiteral(MBM_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/mbmediathek.png")));
    QGuiApplication::setDesktopFileName(QStringLiteral("mbmediathek"));
    Themes::init();
    ScreenFit::install(app);
    WindowState::install(app);   // after ScreenFit: restore first, then fit to the screen

    // Peek at --lang before the parser runs so that --help is translated too.
    QString langOption;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args.at(i) == QLatin1String("--lang") && i + 1 < args.size())
            langOption = args.at(i + 1);
        else if (args.at(i).startsWith(QLatin1String("--lang=")))
            langOption = args.at(i).mid(7);
    }
    installTranslations(app, langOption);

    QCommandLineParser parser;
    parser.setApplicationDescription(QCoreApplication::translate("main", "Search, play and download from broadcaster media libraries"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("lang"), QCoreApplication::translate("main", "User interface language (de or en)."),
                      QStringLiteral("language")});
    parser.addOption({QStringLiteral("minimized"),
                      QCoreApplication::translate("main", "Start in the notification area, without a window.")});
    parser.process(app);

    // Two running programs would overwrite each other's lists. A second start (for example because
    // the window is hidden in the notification area) brings the first one to the front instead.
    const QString instance = QStringLiteral("mbMediathek-")
        + QString::fromLatin1(QCryptographicHash::hash(AppSettings::dataDir().toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
    {
        QLocalSocket first;
        first.connectToServer(instance);
        if (first.waitForConnected(500))
            return 0;
    }
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(instance); // left over after a crash
    server.listen(instance);

    AppContext ctx;
    MainWindow w(&ctx);
    QObject::connect(&server, &QLocalServer::newConnection, &w, [&server, &w] {
        while (QLocalSocket *s = server.nextPendingConnection())
            s->deleteLater();
        w.showWindow();
    });
    if (!parser.isSet(QStringLiteral("minimized")))
        w.show();
    else if (!w.hasTray())
        w.showMinimized();
    QTimer::singleShot(0, &w, &MainWindow::start);
    return app.exec();
}
