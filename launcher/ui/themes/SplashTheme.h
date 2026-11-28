// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>
#include "DarkTheme.h"

class SplashTheme final : public DarkTheme {
   public:
    QString id() override { return QStringLiteral("splash"); }
    QString name() override { return QObject::tr("Splash Midnight"); }
    QColor fadeColor() override { return QColor("#0a0d13"); }

    QPalette colorScheme() override
    {
        auto palette = DarkTheme::colorScheme();
        palette.setColor(QPalette::Window, QColor("#0a0d13"));
        palette.setColor(QPalette::Base, QColor("#05070a"));
        palette.setColor(QPalette::AlternateBase, QColor("#101827"));
        palette.setColor(QPalette::Button, QColor("#162b48"));
        palette.setColor(QPalette::ToolTipBase, QColor("#10223b"));
        palette.setColor(QPalette::Highlight, QColor("#214c80"));
        palette.setColor(QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::Link, QColor("#90bfff"));
        palette.setColor(QPalette::LinkVisited, QColor("#a7afe5"));
        palette.setColor(QPalette::Accent, QColor("#3568a4"));
        return fadeInactive(palette, fadeAmount(), fadeColor());
    }
};
