// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#include "windowstate.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QHeaderView>
#include <QMainWindow>
#include <QSettings>
#include <QSplitter>
#include <QTabWidget>
#include <QTableView>
#include <QTreeView>
#include <QWidget>

namespace {

const char *kRestored = "mbmGeometryRestored";

bool isQtOwnDialog(const QWidget *w)
{
    for (const char *cls : {"QMessageBox", "QFileDialog", "QColorDialog", "QFontDialog", "QInputDialog",
                            "QProgressDialog", "QErrorMessage", "QAbstractPrintDialog", "QPageSetupDialog", "QWizard"})
        if (w->inherits(cls))
            return true;
    return false;
}

bool isManagedWindow(const QWidget *w)
{
    if (!w || !w->isWindow())
        return false;
    const Qt::WindowType t = w->windowType();
    if (t != Qt::Window && t != Qt::Dialog && t != Qt::Sheet && t != Qt::Tool)
        return false;
    return !isQtOwnDialog(w);
}

// Name of a window in the settings ("" = not remembered).
QString windowName(const QWidget *w)
{
    if (!isManagedWindow(w))
        return {};
    const QString custom = w->property("windowStateKey").toString();
    if (!custom.isEmpty())
        return custom;
    const QString cls = QString::fromLatin1(w->metaObject()->className());
    if (cls == QLatin1String("QDialog") || cls == QLatin1String("QWidget"))
        return w->objectName();   // plain dialogs only with their own name
    return cls;
}

QString geometryKey(const QWidget *w)
{
    if (qobject_cast<const QMainWindow *>(w))
        return {};   // the main window handles its geometry itself
    const QString name = windowName(w);
    return name.isEmpty() ? QString() : QStringLiteral("windows/") + name;
}

QString viewsGroup(const QWidget *w)
{
    const QString name = windowName(w);
    return name.isEmpty() ? QString() : QStringLiteral("views/") + name;
}

QHeaderView *headerOf(QWidget *view)
{
    if (auto *t = qobject_cast<QTableView *>(view))
        return t->horizontalHeader();
    if (auto *t = qobject_cast<QTreeView *>(view))
        return t->header();
    return nullptr;
}

class Filter : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (!o->isWidgetType())
            return false;
        auto *w = static_cast<QWidget *>(o);
        switch (e->type()) {
        case QEvent::Show:
            if (w->isWindow() && !w->property(kRestored).toBool() && isManagedWindow(w)) {
                w->setProperty(kRestored, true);
                WindowState::restore(w);
                WindowState::restoreViews(w);
            }
            break;
        case QEvent::Hide:
        case QEvent::Close:
            if (w->isWindow() && w->property(kRestored).toBool()) {
                WindowState::save(w);
                WindowState::saveViews(w);
            }
            break;
        default:
            break;
        }
        return false;
    }
};

} // namespace

namespace WindowState {

void install(QApplication &app)
{
    app.installEventFilter(new Filter(&app));
}

void save(QWidget *w)
{
    const QString key = geometryKey(w);
    if (key.isEmpty() || w->isFullScreen() || w->isMinimized())
        return;
    QSettings().setValue(key, w->saveGeometry());
}

bool restore(QWidget *w)
{
    const QString key = geometryKey(w);
    if (key.isEmpty())
        return false;
    const QByteArray g = QSettings().value(key).toByteArray();
    return !g.isEmpty() && w->restoreGeometry(g);
}

void saveViews(QWidget *w)
{
    const QString group = viewsGroup(w);
    if (group.isEmpty())
        return;
    QSettings s;
    s.beginGroup(group);
    for (QWidget *child : w->findChildren<QWidget *>()) {
        if (child->objectName().isEmpty() || child->window() != w)
            continue;
        if (QHeaderView *h = headerOf(child))
            s.setValue(child->objectName(), h->saveState());
        else if (auto *sp = qobject_cast<QSplitter *>(child))
            s.setValue(child->objectName(), sp->saveState());
        else if (auto *tabs = qobject_cast<QTabWidget *>(child))
            s.setValue(child->objectName(), tabs->currentIndex());
    }
    s.endGroup();
}

void restoreViews(QWidget *w)
{
    const QString group = viewsGroup(w);
    if (group.isEmpty())
        return;
    QSettings s;
    s.beginGroup(group);
    for (QWidget *child : w->findChildren<QWidget *>()) {
        if (child->objectName().isEmpty() || child->window() != w || !s.contains(child->objectName()))
            continue;
        const QVariant v = s.value(child->objectName());
        if (QHeaderView *h = headerOf(child)) {
            const int columns = h->count();
            h->restoreState(v.toByteArray());
            if (h->count() != columns)   // the program has gained/lost columns: keep the defaults
                h->reset();
        } else if (auto *sp = qobject_cast<QSplitter *>(child)) {
            sp->restoreState(v.toByteArray());
        } else if (auto *tabs = qobject_cast<QTabWidget *>(child)) {
            const int i = v.toInt();
            if (i >= 0 && i < tabs->count())
                tabs->setCurrentIndex(i);
        }
    }
    s.endGroup();
}

} // namespace WindowState
