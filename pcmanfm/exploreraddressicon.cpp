// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "exploreraddressicon.h"
#include "explorericons.h"
#include <QObject>
#include <QToolButton>
#include <QVariant>

namespace PCManFM {
namespace ExplorerAddressIcon {

void apply(QToolButton* segment, const Fm::FilePath& current) {
    if(!segment || !current.isValid()) return;
    if(!segment->property("explorerAddressIcon").toBool()) {
        segment->setProperty("explorerAddressIcon", true);
        segment->setIcon(ExplorerIcons::icon(QStringLiteral("computer")));   // the engine follows the icon theme and the colour scheme by itself
        // Fm::PathButton re-applies PM_ToolBarIconSize (24) on a style change; NOT repeated on every refresh: a geometry change would close the
        // overflow popup.
        segment->setIconSize(QSize(16, 16));
    }
    if(current.isNative()) {
        if(!segment->property("explorerComputer").toBool()) {
            // Only the real local '/' is represented by the glyph. Don't invent a new location or substitute this icon on SMB.
            segment->setProperty("explorerComputer", true);
            segment->setToolTip(segment->text());
            segment->setAccessibleName(QObject::tr("Raiz do sistema de arquivos"));
            segment->setText(QString());
            segment->setToolButtonStyle(Qt::ToolButtonIconOnly);
        }
    }
    else {
        if(segment->toolButtonStyle() != Qt::ToolButtonTextBesideIcon) segment->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        // The PathBar names a root by its URI. For computer:/// that is the page the app now draws itself (and whose tab and search box
        // already say "Este Computador"): the crumb reads like the Windows one (monitor > Este Computador).
        if(QString::fromUtf8(current.uri().get()) == QLatin1String("computer:///")) {
            const QString name = QObject::tr("Este Computador");
            if(segment->text() != name) segment->setText(name);
        }
    }
}

}  // namespace ExplorerAddressIcon
}  // namespace PCManFM
