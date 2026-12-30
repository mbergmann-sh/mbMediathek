// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "mvimport.h"

#include <QDialog>

class AppContext;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Takes over subscriptions, blacklist and histories of an installed MediathekView.
class ImportDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ImportDialog(AppContext *ctx, QWidget *parent = nullptr);
    void accept() override;

private:
    void readFolder();

    AppContext *m_ctx;
    MvImport m_import;
    QLineEdit *m_folder;
    QCheckBox *m_abos, *m_rules, *m_seen, *m_aboHistory;
    QLabel *m_status;
    QPushButton *m_ok;
};
