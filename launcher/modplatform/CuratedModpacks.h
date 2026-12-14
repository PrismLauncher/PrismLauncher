// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Midnight Launcher - Minecraft Launcher
 *  Copyright (C) 2026 Midnight Launcher Contributors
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
#pragma once

#include <QString>
#include <QStringList>

/**
 * The only modpacks this launcher offers for installation.
 *
 * Add the Modrinth *project ID* (the short id such as "AANobbMI", not the slug) of each modpack
 * you want to offer. The ID is shown on the modpack's Modrinth page under "Technical information".
 *
 * While this list is empty the launcher offers no modpacks at all.
 */
namespace CuratedModpacks {

inline const QStringList& modrinthProjectIds()
{
    static const QStringList ids = {
        // "AANobbMI",
    };
    return ids;
}

inline bool isAllowedModrinthId(const QString& projectId)
{
    return modrinthProjectIds().contains(projectId);
}

}  // namespace CuratedModpacks
