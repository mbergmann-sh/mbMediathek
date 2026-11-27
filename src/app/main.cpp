// SPDX-License-Identifier: GPL-3.0-or-later
#include "appcontext.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("mbMediathek"));
    QApplication::setOrganizationName(QStringLiteral("mbMediathek"));
    QApplication::setApplicationVersion(QStringLiteral("0.1"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Mediatheken durchsuchen, abspielen und herunterladen"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    AppContext ctx;
    MainWindow w(&ctx);
    w.show();
    QTimer::singleShot(0, &w, &MainWindow::start);
    return app.exec();
}
