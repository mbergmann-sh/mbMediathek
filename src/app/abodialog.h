// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Michael Bergmann
#pragma once

#include "abo.h"

#include <QDialog>

class AppContext;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class AboDialog : public QDialog
{
    Q_OBJECT
public:
    AboDialog(AppContext *ctx, const Abo &abo, QWidget *parent = nullptr);
    Abo abo() const;

private:
    void updatePreview();

    AppContext *m_ctx;
    Abo m_abo;
    QCheckBox *m_active;
    QLineEdit *m_name;
    QComboBox *m_sender;
    QComboBox *m_thema;
    QLineEdit *m_title;
    QLineEdit *m_themaTitle;
    QLineEdit *m_irgendwo;
    QSpinBox *m_duration;
    QComboBox *m_durationMode;
    QLineEdit *m_subDir;
    QCheckBox *m_noAutoStart;
    QLabel *m_preview;
};
