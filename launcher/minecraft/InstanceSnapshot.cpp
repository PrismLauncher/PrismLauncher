// SPDX-License-Identifier: GPL-3.0-only

#include "InstanceSnapshot.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <filesystem>

#include "FileSystem.h"
#include "Json.h"
#include "StringUtils.h"

namespace fs = std::filesystem;

namespace {
const QString MANIFEST_NAME = "manifest.json";

Result<> copyPath(const QString& source, const QString& destination)
{
    std::error_code error;
    fs::copy(StringUtils::toStdString(source), StringUtils::toStdString(destination),
             fs::copy_options::recursive | fs::copy_options::overwrite_existing, error);
    if (error) {
        return std::unexpected(
            QObject::tr("Couldn't copy \"%1\" to \"%2\": %3").arg(source, destination, QString::fromStdString(error.message())));
    }
    return {};
}
}  // namespace

InstanceSnapshot::InstanceSnapshot(QString root, QString backupDir, QStringList paths)
    : m_root(std::move(root)), m_backupDir(std::move(backupDir)), m_paths(std::move(paths))
{}

Result<InstanceSnapshot> InstanceSnapshot::create(const QString& root, const QString& backupDir, const QStringList& paths)
{
    if (QFileInfo::exists(backupDir) || !QDir().mkpath(backupDir)) {
        return std::unexpected(QObject::tr("Couldn't create the backup folder \"%1\"").arg(backupDir));
    }

    QJsonArray entries;
    for (int i = 0; i < paths.size(); i++) {
        const auto source = FS::PathCombine(root, paths[i]);
        const bool existed = QFileInfo::exists(source);
        if (existed) {
            if (auto result = copyPath(source, FS::PathCombine(backupDir, QString::number(i))); !result) {
                FS::deletePath(backupDir);
                return std::unexpected(result.error());
            }
        }
        entries.append(QJsonObject{ { "path", paths[i] }, { "existed", existed } });
    }

    QSaveFile manifest(FS::PathCombine(backupDir, MANIFEST_NAME));
    const auto data = QJsonDocument(entries).toJson();
    if (!manifest.open(QIODevice::WriteOnly) || manifest.write(data) != data.size() || !manifest.commit()) {
        FS::deletePath(backupDir);
        return std::unexpected(QObject::tr("Couldn't write the backup manifest: %1").arg(manifest.errorString()));
    }
    return InstanceSnapshot(root, backupDir, paths);
}

std::optional<InstanceSnapshot> InstanceSnapshot::open(const QString& root, const QString& backupDir)
{
    QFile manifest(FS::PathCombine(backupDir, MANIFEST_NAME));
    if (!manifest.open(QIODevice::ReadOnly)) {
        return {};
    }
    const auto document = QJsonDocument::fromJson(manifest.readAll());
    if (!document.isArray()) {
        return {};
    }
    QStringList paths;
    for (const auto entry : document.array()) {
        const auto path = entry.toObject().value("path").toString();
        // the manifest drives deletions: never let it point outside of the instance
        if (path.isEmpty() || QDir::isAbsolutePath(path) || QDir::cleanPath(path).startsWith("..") || QDir::cleanPath(path) == ".") {
            return {};
        }
        paths.append(path);
    }
    return InstanceSnapshot(root, backupDir, paths);
}

Result<> InstanceSnapshot::restore() const
{
    QFile manifest(FS::PathCombine(m_backupDir, MANIFEST_NAME));
    if (!manifest.open(QIODevice::ReadOnly)) {
        return std::unexpected(QObject::tr("Couldn't read the backup manifest: %1").arg(manifest.errorString()));
    }
    const auto entries = QJsonDocument::fromJson(manifest.readAll()).array();
    manifest.close();
    if (entries.size() != m_paths.size()) {
        return std::unexpected(QObject::tr("The backup manifest is damaged"));
    }

    // check that the backup is whole before deleting anything
    for (int i = 0; i < m_paths.size(); i++) {
        if (entries[i].toObject().value("existed").toBool() && !QFileInfo::exists(FS::PathCombine(m_backupDir, QString::number(i)))) {
            return std::unexpected(QObject::tr("The backup of \"%1\" is missing").arg(m_paths[i]));
        }
    }

    for (int i = 0; i < m_paths.size(); i++) {
        const auto target = FS::PathCombine(m_root, m_paths[i]);
        const auto backup = FS::PathCombine(m_backupDir, QString::number(i));
        if (!entries[i].toObject().value("existed").toBool()) {
            if (QFileInfo::exists(target) && !FS::deletePath(target)) {
                return std::unexpected(QObject::tr("Couldn't delete \"%1\"").arg(target));
            }
            continue;
        }
        // folders are emptied rather than replaced, so that a symlinked folder stays a symlink
        const bool cleared = QFileInfo(backup).isDir() && QFileInfo(target).isDir() ? FS::deleteContents(target) : FS::deletePath(target);
        if (!cleared) {
            return std::unexpected(QObject::tr("Couldn't clear \"%1\". Is a file in use?").arg(target));
        }
        if (auto result = copyPath(backup, target); !result) {
            return result;
        }
    }
    return {};
}

bool InstanceSnapshot::discard() const
{
    return FS::deletePath(m_backupDir);
}

QString InstanceSnapshot::replacePackReference(QString contents, const QString& oldName, const QString& newName)
{
    // options.txt: resourcePacks:["vanilla","file/Pack 1.0.zip"]
    contents.replace("\"file/" + oldName + "\"", "\"file/" + newName + "\"");
    // iris.properties and optionsshaders.txt: shaderPack=Shader 1.0.zip
    const QRegularExpression shaderLine("^(shaderPack=)" + QRegularExpression::escape(oldName) + "(\\r?)$",
                                        QRegularExpression::MultilineOption);
    QString replacement = newName;
    replacement.replace('\\', "\\\\");
    contents.replace(shaderLine, "\\1" + replacement + "\\2");
    return contents;
}
