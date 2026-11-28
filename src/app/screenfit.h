// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
//
// Fits windows to small screens (e.g. 1366 x 768), taken over from the Vivia applications.
// For all windows of the program (application-wide event filter, on show):
//  * if a dialog's content is higher or wider than the available screen area, it is moved into a
//    scroll area; the button box (OK/Cancel ...) stays outside and therefore always visible.
//  * every window is limited to the available screen area and moved so that it is fully visible
//    (also when a saved size comes from a larger screen).
// Qt's own dialogs (file, print, message dialogs) are left alone.
#pragma once

class QWidget;
class QApplication;

namespace ScreenFit {

void install(QApplication &app);   // once in main()
void fit(QWidget *window);         // fit one window now (the filter does this on show)

}
