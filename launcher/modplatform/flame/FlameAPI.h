// SPDX-FileCopyrightText: 2023 flowln <flowlnlnln@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QList>
#include "minecraft/ModLoaderType.h"
#include "modplatform/ModIndex.h"
#include "modplatform/ResourceAPI.h"

class FlameAPI final : public ResourceAPI {
   public:
    static const FlameAPI& get()
    {
        static const FlameAPI s_instance;
        return s_instance;
    }

    static std::optional<ModPlatform::IndexedVersion> getLatestVersion(const QList<ModPlatform::IndexedVersion>& versions,
                                                                       const QSet<ModLoaderType>& instanceLoaders,
                                                                       const QSet<ModLoaderType>& fallback,
                                                                       bool checkLoaders,
                                                                       std::vector<ModPlatform::IndexedVersionType> releaseTypes = {});

    static std::pair<Task::Ptr, QByteArray*> matchFingerprints(const QList<uint>& fingerprints);

    // ToDo: move it
    static ModPlatform::ResourceType getResourceType(int classId);

   public:
    QList<ResourceAPI::SortingMethod> getSortingMethods() const override;

    bool supportsModLoader(ModLoaderType type) const override;

   public slots:
    Net::RPC::Spec<ModPlatform::IndexedPack> getProject(const QString& id) const override;
    Net::RPC::Spec<QList<ModPlatform::IndexedPack>> getProjects(const QStringList& addonIds) const override;
    std::optional<Net::RPC::Spec<bool>> getProjectExtra(ModPlatform::IndexedPack& pack) const override;
    Net::RPC::Spec<QList<ModPlatform::IndexedPack>> searchProjects(const SearchArgs& args) const override;
    Net::RPC::Spec<QList<ModPlatform::Category>> getCategories(ModPlatform::ResourceType type) const override;
    Net::RPC::Spec<QList<ModPlatform::IndexedVersion>> getVersions(const VersionSearchArgs& args) const override;
    Net::RPC::Spec<ModPlatform::IndexedVersion> getVersion(const QString& id, const QString& versionId) const override;
    Net::RPC::Spec<QList<ModPlatform::IndexedVersion>> getVersions(const QStringList& versionIds) const override;

    static Net::RPC::Spec<QString> getChangelog(const QString& id, const QString& fileId);
    static std::pair<NetJob::Ptr, QString*> getChangelogTask(const QString& id, const QString& fileId);

   private:
    static QUrl searchProjectsURL(const SearchArgs& args);
    static QUrl getVersionsURL(const VersionSearchArgs& args);
};
