// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2023 Trial97 <alexandru.tripon97@gmail.com>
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
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#pragma once

#include <QButtonGroup>
#include <QList>
#include <QListWidgetItem>
#include <QTabWidget>
#include <algorithm>

#include "Version.h"

#include "VersionProxyModel.h"
#include "meta/VersionList.h"

#include "minecraft/MinecraftInstance.h"
#include "minecraft/ModLoaderType.h"
#include "modplatform/ModIndex.h"
#include "modplatform/ResourceAPI.h"

class MinecraftInstance;
class QVBoxLayout;

namespace Ui {
class ModFilterWidget;
}

class ModFilterWidget : public QTabWidget {
    Q_OBJECT
   public:
    struct Filter {
        std::vector<Version> versions;
        std::vector<ModPlatform::IndexedVersionType> releases;
        QSet<ModLoaderType> loaders;
        ModPlatform::SideType side;
        bool hideInstalled;
        QStringList categoryIds;
        bool openSource;
        std::vector<ModPlatform::DisclosureType> excludeDisclosureTypes;

        bool operator==(const Filter& other) const
        {
            return hideInstalled == other.hideInstalled && side == other.side && loaders == other.loaders && versions == other.versions &&
                   releases == other.releases && categoryIds == other.categoryIds && openSource == other.openSource &&
                   excludeDisclosureTypes == other.excludeDisclosureTypes;
        }
        bool operator!=(const Filter& other) const { return !(*this == other); }

        bool checkMcVersions(const QStringList& value)
        {
            for (const auto& mcVersion : versions) {
                if (value.contains(mcVersion.toString())) {
                    return true;
                }
            }

            return versions.empty();
        }

        bool checkModpackFilters(const ModPlatform::IndexedVersion& v)
        {
            return ((loaders.isEmpty() || v.loaders.isEmpty() ||
                     std::ranges::any_of(loaders, [&v](const ModLoaderType loader) { return v.loaders.contains(loader); })) &&  // loaders
                    (releases.empty() ||                                                                                        // releases
                     std::ranges::contains(releases, v.versionType)) &&
                    checkMcVersions({ v.mcVersion }));  // gameVersion}
        }
    };

    static ModFilterWidget* create(MinecraftInstance* instance, bool extended, const ResourceAPI* api);
    ~ModFilterWidget() override;

    auto getFilter() -> std::shared_ptr<Filter>;
    auto changed() const -> bool { return m_filterChanged; }

   signals:
    void filterChanged();

   public:
    void setLoaderVersionOnly(bool only);

   public slots:
    void setCategories(const QList<ModPlatform::Category>&);

   private:
    ModFilterWidget(MinecraftInstance* instance, bool extendedSupport, const ResourceAPI* api);

    void loadVersionList();
    void prepareBasicFilter();
    void selectInstanceVersion();

   private slots:
    void onVersionFilterChanged(int);
    void onVersionFilterTextChanged(const QString& version);
    void onSideFilterChanged();
    void onHideInstalledFilterChanged();
    void onShowAllVersionsChanged();
    void onOpenSourceFilterChanged();
    void onReleaseFilterChanged();
    void onDisclosureFilterChanged();

   private:
    Ui::ModFilterWidget* m_ui;

    MinecraftInstance* m_instance = nullptr;
    std::shared_ptr<Filter> m_filter;
    bool m_filterChanged = false;

    Meta::VersionList::Ptr m_versionList;
    Task::Ptr m_versionListLoadTask;
    VersionProxyModel* m_versionsProxy = nullptr;

    QList<ModPlatform::Category> m_categories;
    QVBoxLayout* m_categoryLayout = nullptr;
};
