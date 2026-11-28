// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
//
// Remembers the position and size of the program's windows (taken over from the Vivia
// applications). An application-wide event filter restores a dialog's last geometry when it is
// first shown and saves it when it is hidden or closed, in QSettings group "windows/".
// Key: class name; plain QDialogs only with an objectName. Qt's own dialogs (file, message ...)
// are left alone. The main window saves its own geometry and toolbar state.
//
// In addition the state of named child views is remembered for every window, including the
// main window: column widths, order and sorting of tables (QHeaderView), splitter positions
// and the current page of tab widgets. Only children with an objectName take part.
#pragma once

class QApplication;
class QWidget;

namespace WindowState {
// Call after ScreenFit::install(): the filter installed last runs first, so the
// geometry is restored before the window is fitted to the screen.
void install(QApplication &app);
void save(QWidget *window);
bool restore(QWidget *window);
void saveViews(QWidget *window);
void restoreViews(QWidget *window);
}
