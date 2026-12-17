// SPDX-License-Identifier: GPL-3.0-only

#include "MinecraftVersionMigration.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QTimer>
#include <list>

#include "Application.h"
#include "FileSystem.h"
#include "Json.h"
#include "ResourceDownloadTask.h"
#include "Version.h"
#include "meta/VersionList.h"
#include "minecraft/InstanceSnapshot.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/mod/DataPackFolderModel.h"
#include "minecraft/mod/ModFolderModel.h"
#include "minecraft/mod/ResourcePackFolderModel.h"
#include "minecraft/mod/ShaderPackFolderModel.h"
#include "minecraft/mod/TexturePackFolderModel.h"
#include "minecraft/mod/tasks/GetModDependenciesTask.h"
#include "modplatform/EnsureMetadataTask.h"
#include "modplatform/flame/FlameCheckUpdate.h"
#include "modplatform/modrinth/ModrinthCheckUpdate.h"
#include "tasks/ConcurrentTask.h"
#include "tasks/SequentialTask.h"
#include "ui/dialogs/ProgressDialog.h"
#include "ui/dialogs/ScrollMessageBox.h"

namespace MinecraftVersionMigration {
namespace {

const QString MINECRAFT_UID = "net.minecraft";
const QString SNAPSHOT_DIR = ".version-migration-backup";

QString tr(const char* text)
{
    return QCoreApplication::translate("MinecraftVersionMigration", text);
}

/// Thrown to leave the migration when the user cancels or something fatal happens. An empty message means "cancelled".
struct Stop {
    QString message;
};

void runTask(QWidget* parent, Task* task, const QString& title)
{
    ProgressDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.showSkipButton();
    dialog.execWithTask(task);
}

/// Waits for the component resolution that is currently running, if any. Returns its error, or an empty string.
QString waitForProfile(QWidget* parent, PackProfile* profile)
{
    auto task = profile->getCurrentTask();
    if (!task) {
        return {};
    }
    QString error;
    auto connection = QObject::connect(task.get(), &Task::failed, task.get(), [&error](const QString& reason) { error = reason; });
    if (task->isRunning()) {
        ProgressDialog dialog(parent);
        dialog.setWindowTitle(tr("Resolving components..."));
        dialog.execWithTask(task.get());
    }
    QObject::disconnect(connection);
    return error;
}

void reloadModel(ResourceFolderModel* model)
{
    QEventLoop loop;
    QObject::connect(model, &ResourceFolderModel::updateFinished, &loop, &QEventLoop::quit);
    model->update();
    loop.exec(QEventLoop::ExcludeUserInputEvents);
}

struct Kind {
    ResourceFolderModel* model;
    QSet<ModLoaderType> loaders;
    bool isMods;
};

QList<Kind> resourceKinds(MinecraftInstance* instance)
{
    const auto loaders = instance->getPackProfile()->getModLoaders();
    QList<Kind> kinds{
        { instance->loaderModList(), loaders, true }, { instance->coreModList(), loaders, true }, { instance->nilModList(), loaders, true },
        { instance->resourcePackList(), {}, false },  { instance->texturePackList(), {}, false }, { instance->shaderPackList(), {}, false },
    };
    if (auto* dataPacks = instance->dataPackList()) {
        kinds.append({ dataPacks, { ModLoaderType::DataPack }, false });
    }
    return kinds;
}

QStringList snapshotPaths(MinecraftInstance* instance, const QList<Kind>& kinds)
{
    const QDir root(instance->instanceRoot());
    const QDir game(instance->gameRoot());
    QStringList absolute{ root.filePath("mmc-pack.json"), root.filePath("patches"), game.filePath("options.txt"),
                          game.filePath("optionsshaders.txt"), game.filePath("config/iris.properties") };
    for (const auto& kind : kinds) {
        absolute.append(kind.model->dir().absolutePath());
    }

    QStringList paths;
    for (const auto& path : absolute) {
        const auto relative = QDir::cleanPath(root.relativeFilePath(path));
        if (QDir::isAbsolutePath(relative) || relative.startsWith("..") || relative == ".") {
            throw Stop{ tr("\"%1\" is outside of the instance folder, so it can't be backed up safely.").arg(path) };
        }
        if (!paths.contains(relative)) {
            paths.append(relative);
        }
    }
    return paths;
}

/// Problems that the user has to look at before the new version is kept.
struct Problems {
    QStringList lines;
    /// files which have no version for the new Minecraft version
    QList<Resource::Ptr> incompatible;

    void add(const QString& title, const QString& reason)
    {
        lines.append(QString("<b>%1</b><br>%2").arg(title.toHtmlEscaped(), reason.toHtmlEscaped()));
    }
};

void checkComponents(PackProfile* profile, Problems& problems)
{
    for (int i = 0; i < profile->rowCount(); i++) {
        auto component = profile->getComponent(static_cast<size_t>(i));
        if (!component->isEnabled()) {
            continue;
        }
        for (const auto& require : component->m_cachedRequires) {
            auto dependency = profile->getComponent(require.uid);
            if (!dependency) {
                problems.add(component->getName(), tr("Requires %1, which is not installed.").arg(require.uid));
            } else if (!require.equalsVersion.isEmpty() && require.equalsVersion != dependency->getVersion()) {
                problems.add(QString("%1 %2").arg(component->getName(), component->getVersion()),
                             tr("Requires %1 %2, but the instance would have %3. There may be no release for the new version yet.")
                                 .arg(dependency->getName(), require.equalsVersion, dependency->getVersion()));
            }
        }
    }
}

/// Forge-likes follow Minecraft through the component resolver. Fabric and Quilt don't depend on it directly, so they're bumped here.
void updateIndependentLoaders(QWidget* parent, PackProfile* profile, Problems& problems)
{
    bool changed = false;
    for (const auto* uid : { "net.fabricmc.fabric-loader", "org.quiltmc.quilt-loader" }) {
        auto component = profile->getComponent(QString(uid));
        if (!component || !component->isEnabled() || component->isCustom()) {
            continue;
        }
        auto list = component->getVersionList();
        if (!list) {
            continue;
        }
        list->waitToLoad();
        auto recommended = list->getRecommended();
        if (recommended && Version(component->getVersion()) < Version(recommended->descriptor())) {
            changed |= profile->setComponentVersion(uid, recommended->descriptor());
        }
    }
    if (changed) {
        profile->resolve(Net::Mode::Online);
        if (auto error = waitForProfile(parent, profile); !error.isEmpty()) {
            problems.add(tr("Mod loader"), error);
        }
    }
}

void ensureMetadata(QWidget* parent, const Kind& kind, QList<Resource*>& resources)
{
    using Provider = ModPlatform::ResourceProvider;
    for (auto provider : { Provider::MODRINTH, Provider::FLAME }) {
        QList<Resource*> unknown;
        for (auto* resource : resources) {
            if (!resource->metadata()) {
                unknown.append(resource);
            }
        }
        if (unknown.isEmpty()) {
            return;
        }
        auto task = makeShared<EnsureMetadataTask>(unknown, kind.model->indexDir(), provider);
        SequentialTask sequence(tr("Identifying files"));
        if (task->getHashingTask()) {
            sequence.addTask(task->getHashingTask());
        }
        sequence.addTask(task);
        runTask(parent, &sequence, tr("Identifying files..."));
        if (sequence.getState() == Task::State::AbortedByUser) {
            throw Stop{};
        }
    }
}

struct Plan {
    QList<ResourceDownloadTask::Ptr> downloads;
    /// resource pack and shader pack files which get a new name
    QList<std::pair<QString, QString>> renames;
    int updated = 0;
    int installed = 0;
};

void planKind(QWidget* parent, MinecraftInstance* instance, const Kind& kind, Plan& plan, Problems& problems)
{
    reloadModel(kind.model);

    QList<Resource::Ptr> owned;  // keeps the resources alive if the model reloads while a dialog is open
    QList<Resource*> resources;
    for (auto* resource : kind.model->allResources()) {
        // shader packs keep their metadata next to the packs themselves
        if (!resource->enabled() || resource->status() == ResourceStatus::NotInstalled || resource->type() == ResourceType::FOLDER ||
            resource->fileinfo().fileName().endsWith(".pw.toml")) {
            continue;
        }
        owned.append(kind.model->find(resource->internalId()));
        resources.append(resource);
    }
    if (resources.isEmpty() || (kind.isMods && kind.loaders.isEmpty())) {
        return;
    }

    ensureMetadata(parent, kind, resources);

    QList<Resource*> modrinth;
    QList<Resource*> flame;
    for (auto* resource : resources) {
        if (!resource->metadata()) {
            problems.add(resource->fileinfo().fileName(),
                         tr("Not found on Modrinth or CurseForge, so it can't be checked or updated automatically."));
        } else if (resource->lockUpdate()) {
            problems.add(resource->name(), tr("Updates are locked for this file, so it was left as it is."));
        } else if (resource->metadata()->provider == ModPlatform::ResourceProvider::FLAME) {
            flame.append(resource);
        } else {
            modrinth.append(resource);
        }
    }
    if (modrinth.isEmpty() && flame.isEmpty()) {
        return;
    }

    auto* profile = instance->getPackProfile();
    std::vector<Version> versions{ Version(profile->getComponentVersion(MINECRAFT_UID)) };
    auto releaseTypes = ModPlatform::IndexedVersionType::fromStringList(
        Json::toStringList(APPLICATION->settings()->get("ModUpdateReleaseTypes").toString()));

    QSet<Resource*> failed;
    QList<shared_qobject_ptr<CheckUpdateTask>> checks;
    if (!modrinth.isEmpty()) {
        checks.append(makeShared<ModrinthCheckUpdate>(modrinth, versions, kind.loaders, kind.model, releaseTypes));
    }
    if (!flame.isEmpty()) {
        checks.append(makeShared<FlameCheckUpdate>(flame, versions, kind.loaders, kind.model, releaseTypes));
    }
    SequentialTask sequence(tr("Looking for compatible versions"));
    for (auto& check : checks) {
        QObject::connect(check.get(), &CheckUpdateTask::checkFailed, check.get(),
                         [&problems, &failed, kind](Resource* resource, const QString& reason, const QUrl& url) {
                             failed.insert(resource);
                             problems.add(resource->name(), url.isEmpty() ? reason : reason + " " + url.toString());
                             problems.incompatible.append(kind.model->find(resource->internalId()));
                         });
        sequence.addTask(check);
    }
    runTask(parent, &sequence, tr("Looking for compatible versions..."));
    if (!sequence.wasSuccessful()) {
        if (sequence.getState() == Task::State::AbortedByUser) {
            throw Stop{};
        }
        throw Stop{ tr("Checking for compatible versions failed:\n%1").arg(sequence.failReason()) };
    }

    QSet<QString> answered;
    QList<std::shared_ptr<GetModDependenciesTask::PackDependency>> selected;
    for (auto& check : checks) {
        for (auto& update : check->getUpdates()) {
            const auto oldProject = update.download->getPack()->addonId.toString();
            for (auto* resource : resources) {
                if (resource->metadata() && resource->metadata()->projectId.toString() == oldProject &&
                    resource->fileinfo().fileName() != update.download->getFilename()) {
                    plan.renames.append({ resource->fileinfo().fileName(), update.download->getFilename() });
                }
            }
            plan.downloads.append(update.download);
            plan.updated++;
        }
        for (auto& version : check->getDependencies()) {
            answered.insert(version->pack->addonId.toString());
            selected.append(version);
        }
    }

    // a provider request can fail without reporting anything: don't mistake that for "compatible"
    for (auto* resource : modrinth + flame) {
        if (!failed.contains(resource) && !answered.contains(resource->metadata()->projectId.toString())) {
            problems.add(resource->name(), tr("The provider didn't answer, so compatibility with the new version is unknown."));
        }
    }

    for (const auto& mod : selected) {
        for (const auto& dependency : mod->version.dependencies) {
            if (dependency.type != ModPlatform::DependencyType::INCOMPATIBLE) {
                continue;
            }
            for (const auto& other : selected) {
                if (other->pack->provider == mod->pack->provider && other->pack->addonId == dependency.addonId) {
                    problems.add(mod->pack->name,
                                 tr("Its version for the new Minecraft is marked as incompatible with %1.").arg(other->pack->name));
                }
            }
        }
    }

    auto* modModel = kind.model == instance->loaderModList() ? instance->loaderModList() : nullptr;
    if (!modModel || APPLICATION->settings()->get("ModDependenciesDisabled").toBool()) {
        return;
    }
    auto dependencyTask = makeShared<GetModDependenciesTask>(instance, modModel, selected);
    runTask(parent, dependencyTask.get(), tr("Checking for dependencies..."));
    if (dependencyTask->getState() == Task::State::AbortedByUser) {
        throw Stop{};
    }
    if (!dependencyTask->wasSuccessful()) {
        problems.add(tr("Dependencies"), dependencyTask->failReason());
    }
    for (const auto& warning : dependencyTask->warnings()) {
        problems.add(tr("Dependencies"), warning);
    }
    auto extraInfo = dependencyTask->getExtraInfo();
    for (const auto& dependency : dependencyTask->getDependecies()) {
        const auto info = extraInfo.value(dependency->version.addonId.toString());
        if (info.maybeInstalled) {
            problems.add(dependency->pack->name, tr("Is required, but a similar file is already present, so it was not installed."));
            continue;
        }
        plan.downloads.append(makeShared<ResourceDownloadTask>(dependency->pack, dependency->version, modModel, true, "dependency",
                                                               info.requiredByIds.value(0)));
        plan.installed++;
    }
}

/// Returns false if the user wants everything undone.
bool confirmProblems(QWidget* parent, const Problems& problems, const QString& oldVersion, const QString& newVersion)
{
    if (problems.lines.isEmpty()) {
        return true;
    }
    ScrollMessageBox box(parent, tr("Some things need your attention"),
                         tr("Not everything can be moved from Minecraft %1 to %2 cleanly. Nothing is final yet: "
                            "you can continue anyway, or undo everything and stay on %1.")
                             .arg(oldVersion, newVersion),
                         problems.lines.join("<br><br>"),
                         problems.incompatible.isEmpty() ? QString() : tr("Disable the files that have no compatible version"));
    if (auto* checkBox = box.findChild<QCheckBox*>()) {
        checkBox->setChecked(!problems.incompatible.isEmpty());
    }
    auto* buttons = box.findChild<QDialogButtonBox*>();
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Continue anyway"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Undo everything"));
    if (box.exec() != QDialog::Accepted) {
        return false;
    }
    if (box.isOptionChecked()) {
        for (const auto& resource : problems.incompatible) {
            if (resource && !resource->enable(EnableAction::DISABLE)) {
                throw Stop{ tr("Couldn't disable \"%1\". Is the file in use?").arg(resource->fileinfo().fileName()) };
            }
        }
    }
    return true;
}

/// Returns false if the user wants everything undone.
bool download(QWidget* parent, const Plan& plan)
{
    if (plan.downloads.isEmpty()) {
        return true;
    }
    ConcurrentTask tasks(tr("Downloading updates"), APPLICATION->settings()->get("NumberOfConcurrentDownloads").toInt());
    for (const auto& task : plan.downloads) {
        tasks.addTask(task);
    }
    runTask(parent, &tasks, tr("Downloading updates..."));
    if (tasks.wasSuccessful()) {
        return true;
    }

    QMessageBox box(QMessageBox::Warning, tr("The update is incomplete"),
                    tr("Not all of the new files could be downloaded. You can undo everything, or keep the instance half updated."),
                    QMessageBox::NoButton, parent);
    box.setDetailedText(tasks.failReason());
    auto* undo = box.addButton(tr("Undo everything"), QMessageBox::RejectRole);
    auto* keep = box.addButton(tr("Keep it as it is"), QMessageBox::AcceptRole);
    box.setDefaultButton(undo);
    box.setEscapeButton(undo);
    box.exec();
    return box.clickedButton() == keep;
}

void updatePackReferences(MinecraftInstance* instance, const Plan& plan, Problems& problems)
{
    for (const auto* name : { "options.txt", "optionsshaders.txt", "config/iris.properties" }) {
        QFile file(QDir(instance->gameRoot()).filePath(name));
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const auto original = QString::fromUtf8(file.readAll());
        file.close();
        auto contents = original;
        for (const auto& [oldName, newName] : plan.renames) {
            contents = InstanceSnapshot::replacePackReference(contents, oldName, newName);
        }
        if (contents == original) {
            continue;
        }
        QSaveFile output(file.fileName());
        const auto data = contents.toUtf8();
        if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size() || !output.commit()) {
            problems.add(name, tr("Couldn't be updated: you may have to select your resource packs or shader again in game."));
        }
    }
}

/// Puts the snapshot back and makes the launcher re-read everything. Returns false if the files could not be restored.
bool undo(QWidget* parent, MinecraftInstance* instance, const InstanceSnapshot& snapshot)
{
    auto* profile = instance->getPackProfile();
    waitForProfile(parent, profile);
    profile->saveNow();  // otherwise reload() would flush the new state on top of the restored one

    for (;;) {
        // failed downloads hold their temporary file open until they're deleted, which would block the restore on Windows
        // several passes: each task only schedules the deletion of its subtasks once it has been deleted itself
        for (int pass = 0; pass < 8; pass++) {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        auto result = snapshot.restore();
        if (result) {
            break;
        }
        auto response = QMessageBox::critical(parent, tr("Couldn't undo the changes"),
                                              tr("%1\n\nYour files are safe in:\n%2").arg(result.error(), snapshot.directory()),
                                              QMessageBox::Retry | QMessageBox::Close, QMessageBox::Retry);
        if (response != QMessageBox::Retry) {
            return false;
        }
    }
    snapshot.discard();

    if (auto result = profile->reload(Net::Mode::Online); !result) {
        QMessageBox::critical(parent, tr("Error"), result.error());
    }
    waitForProfile(parent, profile);
    for (const auto& kind : resourceKinds(instance)) {
        reloadModel(kind.model);
    }
    return true;
}

/// Deals with a snapshot left behind by a crash. Returns false if the user doesn't want to go on.
bool handleLeftover(QWidget* parent, MinecraftInstance* instance)
{
    const auto directory = FS::PathCombine(instance->instanceRoot(), SNAPSHOT_DIR);
    if (!QFileInfo::exists(directory)) {
        return true;
    }
    auto snapshot = InstanceSnapshot::open(instance->instanceRoot(), directory);
    if (!snapshot) {
        // interrupted while the copy was being made: the instance was never touched
        return FS::deletePath(directory);
    }

    QMessageBox box(QMessageBox::Warning, tr("Unfinished version change"),
                    tr("A previous Minecraft version change of this instance did not finish. "
                       "Do you want to restore the instance to how it was before it?"),
                    QMessageBox::NoButton, parent);
    auto* restore = box.addButton(tr("Restore"), QMessageBox::AcceptRole);
    auto* drop = box.addButton(tr("Keep current files, delete the backup"), QMessageBox::DestructiveRole);
    auto* cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(restore);
    box.setEscapeButton(cancel);
    box.exec();
    if (box.clickedButton() == restore) {
        undo(parent, instance, *snapshot);
    } else if (box.clickedButton() == drop) {
        snapshot->discard();
    }
    // the version list on screen may have changed: let the user start over
    return box.clickedButton() == drop;
}

}  // namespace

Outcome run(QWidget* parent, MinecraftInstance* instance, const QString& newVersion)
{
    if (instance->isRunning()) {
        QMessageBox::warning(parent, tr("Instance is running"), tr("Close the game before changing the Minecraft version."));
        return Outcome::Unchanged;
    }
    if (!handleLeftover(parent, instance)) {
        return Outcome::Unchanged;
    }

    auto* profile = instance->getPackProfile();
    waitForProfile(parent, profile);
    const auto oldVersion = profile->getComponentVersion(MINECRAFT_UID);
    if (oldVersion == newVersion) {
        return Outcome::VersionOnly;
    }

    QMessageBox question(QMessageBox::Question, tr("Change Minecraft version"),
                         tr("Change Minecraft from %1 to %2?").arg(oldVersion, newVersion), QMessageBox::NoButton, parent);
    question.setInformativeText(
        tr("Mod loaders, mods and their dependencies, resource packs, shader packs and data packs can be updated to match. "
           "If something can't be updated, you will be asked before it is kept and you will be able to undo everything.\n\n"
           "Worlds are not touched. Back them up yourself if you plan to open them in the new version."));
    auto* keepBackup = new QCheckBox(tr("Keep a backup of the current files even if everything goes well"));
    question.setCheckBox(keepBackup);
    auto* everything = question.addButton(tr("Change and update everything"), QMessageBox::AcceptRole);
    auto* versionOnly = question.addButton(tr("Change the Minecraft version only"), QMessageBox::ActionRole);
    auto* cancel = question.addButton(QMessageBox::Cancel);
    question.setDefaultButton(everything);
    question.setEscapeButton(cancel);
    question.exec();
    if (question.clickedButton() == versionOnly) {
        return Outcome::VersionOnly;
    }
    if (question.clickedButton() != everything) {
        return Outcome::Unchanged;
    }
    if (APPLICATION->settings()->get("ModMetadataDisabled").toBool()) {
        QMessageBox::critical(parent, tr("Error"),
                              tr("Mods can't be updated automatically while mod metadata is disabled in the settings."));
        return Outcome::Unchanged;
    }

    profile->saveNow();
    const auto root = instance->instanceRoot();
    std::optional<InstanceSnapshot> snapshot;
    try {
        auto kinds = resourceKinds(instance);
        auto created = InstanceSnapshot::create(root, FS::PathCombine(root, SNAPSHOT_DIR), snapshotPaths(instance, kinds));
        if (!created) {
            throw Stop{ created.error() };
        }
        snapshot = created.value();

        Problems problems;
        if (!profile->setComponentVersion(MINECRAFT_UID, newVersion, true)) {
            throw Stop{ tr("Couldn't change the Minecraft version.") };
        }
        if (auto error = waitForProfile(parent, profile); !error.isEmpty()) {
            problems.add(tr("Components"), error);
        }
        updateIndependentLoaders(parent, profile, problems);
        checkComponents(profile, problems);

        Plan plan;
        for (const auto& kind : kinds) {
            planKind(parent, instance, kind, plan, problems);
        }

        if (!confirmProblems(parent, problems, oldVersion, newVersion) || !download(parent, plan)) {
            throw Stop{};
        }

        Problems late;
        updatePackReferences(instance, plan, late);
        if (!late.lines.isEmpty()) {
            QMessageBox::warning(parent, tr("Warning"), late.lines.join("<br><br>"));
        }
        profile->saveNow();
        for (const auto& kind : kinds) {
            reloadModel(kind.model);
        }

        QString message = tr("The instance is now on Minecraft %1.\nFiles updated: %2\nDependencies installed: %3")
                              .arg(newVersion)
                              .arg(plan.updated)
                              .arg(plan.installed);
        if (keepBackup->isChecked()) {
            const auto kept =
                FS::PathCombine(root, "version-backups", oldVersion + "_" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
            if (FS::ensureFolderPathExists(FS::PathCombine(root, "version-backups")) && QDir().rename(snapshot->directory(), kept)) {
                message += "\n\n" + tr("Backup saved in:\n%1").arg(kept);
            } else {
                message += "\n\n" + tr("The backup couldn't be moved and was left in:\n%1").arg(snapshot->directory());
            }
        } else if (!snapshot->discard()) {
            message += "\n\n" + tr("The temporary backup couldn't be deleted:\n%1").arg(snapshot->directory());
        }
        QMessageBox::information(parent, tr("Version changed"), message);
        return Outcome::Migrated;
    } catch (const Stop& stop) {
        if (!stop.message.isEmpty()) {
            QMessageBox::critical(parent, tr("Version change stopped"), stop.message);
        }
        if (snapshot) {
            undo(parent, instance, *snapshot);
        }
        return Outcome::Unchanged;
    }
}

}  // namespace MinecraftVersionMigration
