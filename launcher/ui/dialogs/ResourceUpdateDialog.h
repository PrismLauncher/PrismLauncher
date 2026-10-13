#pragma once

#include "ResourceDownloadTask.h"
#include "ReviewMessageBox.h"
#include "minecraft/ModLoaderType.h"
#include "minecraft/mod/ModFolderModel.h"
#include "modplatform/CheckUpdateTask.h"
#include "tasks/Task.h"

class QTextBrowser;
class Minecraft;
class Mod;
class ModrinthCheckUpdate;
class FlameCheckUpdate;
class ConcurrentTask;

class ResourceUpdateDialog final : public ReviewMessageBox {
    Q_OBJECT
   public:
    explicit ResourceUpdateDialog(QWidget* parent,
                                  MinecraftInstance* instance,
                                  ResourceFolderModel* resourceModel,
                                  QList<Resource*>& searchFor,
                                  bool includeDeps,
                                  QSet<ModLoaderType> loadersList = {},
                                  std::vector<ModPlatform::IndexedVersionType> releaseTypes = {});

    void checkCandidates();

    void appendResource(const CheckUpdateTask::Update& info, QStringList requiredBy = {});

    QList<ResourceDownloadTask::Ptr> getTasks() const;
    auto indexDir() const -> QDir { return m_resourceModel->indexDir(); }

    auto noUpdates() const -> bool { return m_noUpdates; };
    auto aborted() const -> bool { return m_aborted; };

   private:
    auto ensureMetadata() -> bool;

   private slots:
    void onMetadataEnsured(Resource* resource);
    void onMetadataFailed(Resource* resource,
                          bool tryOthers = false,
                          ModPlatform::ResourceProvider firstChoice = ModPlatform::ResourceProvider::MODRINTH);

   private:
    QWidget* m_parent;

    shared_qobject_ptr<ModrinthCheckUpdate> m_modrinthCheckTask;
    shared_qobject_ptr<FlameCheckUpdate> m_flameCheckTask;

    ResourceFolderModel* m_resourceModel;

    QList<Resource*>& m_candidates;
    QList<Resource*> m_modrinthToUpdate;
    QList<Resource*> m_flameToUpdate;

    ConcurrentTask::Ptr m_secondTryMetadata;
    QList<std::tuple<Resource*, QString>> m_failedMetadata;
    QList<std::tuple<Resource*, QString, QUrl>> m_failedCheckUpdate;

    QHash<QString, ResourceDownloadTask::Ptr> m_tasks;
    MinecraftInstance* m_instance;

    ConcurrentTask::Ptr m_dependencyChangelogJobs;
    QHash<QString, QTextBrowser*> m_changelogAreas;

    bool m_noUpdates = false;
    bool m_aborted = false;
    bool m_includeDeps = false;
    QSet<ModLoaderType> m_loadersList;
    std::vector<ModPlatform::IndexedVersionType> m_releaseTypes;
};
