// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2025 Kenneth Chew <79120643+kthchew@users.noreply.github.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "ThemeManager.h"

#include <AppKit/AppKit.h>
#include <QWidget>

#include "SystemTheme.h"
#include "rainbow.h"

void ThemeManager::setTitlebarColorOnMac(WId windowId, const QColor& color) {
    NSView* content = reinterpret_cast<NSView*>(windowId);
    NSWindow* window = content.window;
    const auto* widget = QWidget::find(windowId);
    // Leave AppKit panels and untitled Qt windows alone (see #6441).
    if (!widget || !widget->isWindow() || (window.styleMask & NSWindowStyleMaskTitled) == 0) {
        return;
    }

    NSAppearance* appearance = nil;
    NSColor* background = NSColor.windowBackgroundColor;
    if (color.isValid()) {
        const bool preferLightText = Rainbow::contrastRatio(color, Qt::white) > Rainbow::contrastRatio(color, Qt::black);
        appearance = [NSAppearance appearanceNamed:preferLightText ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
        background = [NSColor colorWithRed:color.redF() green:color.greenF() blue:color.blueF() alpha:color.alphaF()];
    }

    window.titlebarAppearsTransparent = YES;
    window.backgroundColor = background;

    // Use the button's window because AppKit moves the titlebar to a separate window in full screen.
    NSButton* closeButton = [window standardWindowButton:NSWindowCloseButton];
    NSView* commonAncestor = [closeButton.window.contentView ancestorSharedWithView:closeButton];
    for (NSView* view = closeButton.superview; view.superview; view = view.superview) {
        if (view.superview == commonAncestor) {
            view.appearance = appearance;
            break;
        }
    }
}

void ThemeManager::setTitlebarColorOfAllWindowsOnMac(ITheme& theme, const QColor& color) {
    const QString themeId = theme.id();
    const bool isSystemStyleName = themeId == "system" || themeId.compare("macos", Qt::CaseInsensitive) == 0;
    const bool followsSystem = isSystemStyleName && dynamic_cast<const SystemTheme*>(&theme);
    // An unspecified color lets AppKit resolve the system background as the appearance changes.
    const QColor titlebarColor = followsSystem ? QColor() : color;

    stopSettingNewWindowColorsOnMac();
    for (NSWindow* window in NSApp.windows) {
        setTitlebarColorOnMac(reinterpret_cast<WId>(window.contentView), titlebarColor);
    }

    // We want to change the titlebar color of newly opened windows as well.
    // There's no notification for when a new window is opened, but we can set the color when a window switches
    // from occluded to visible, which also fires on open.
    NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
    m_windowTitlebarObserver = [center addObserverForName:NSWindowDidChangeOcclusionStateNotification
                                                   object:nil
                                                    queue:[NSOperationQueue mainQueue]
                                               usingBlock:^(NSNotification* notification) {
                                                 NSWindow* window = notification.object;
                                                 setTitlebarColorOnMac(reinterpret_cast<WId>(window.contentView), titlebarColor);
                                               }];
}

void ThemeManager::stopSettingNewWindowColorsOnMac() {
    if (m_windowTitlebarObserver) {
        NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
        [center removeObserver:m_windowTitlebarObserver];
        m_windowTitlebarObserver = nil;
    }
}
