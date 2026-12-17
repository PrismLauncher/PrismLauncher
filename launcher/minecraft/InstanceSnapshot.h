// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QString>
#include <QStringList>
#include <optional>

#include "Result.h"

/** A temporary copy of some files and folders of an instance, which can be put back in place.
 *
 *  The manifest is written last: a snapshot directory without one was interrupted while copying,
 *  which means nothing in the instance had been modified yet.
 */
class InstanceSnapshot {
   public:
    /// Copies `paths` (relative to `root`, files or folders, they don't have to exist) into `backupDir`, which must not exist.
    static Result<InstanceSnapshot> create(const QString& root, const QString& backupDir, const QStringList& paths);

    /// Opens a complete snapshot left behind by a previous run.
    static std::optional<InstanceSnapshot> open(const QString& root, const QString& backupDir);

    /// Puts every path back as it was (deleting the ones that didn't exist). On failure the backup is left untouched.
    Result<> restore() const;

    bool discard() const;

    QString directory() const { return m_backupDir; }

    /// Replaces references to a renamed pack in the contents of options.txt / iris.properties / optionsshaders.txt
    static QString replacePackReference(QString contents, const QString& oldName, const QString& newName);

   private:
    InstanceSnapshot(QString root, QString backupDir, QStringList paths);

    QString m_root;
    QString m_backupDir;
    QStringList m_paths;
};
