// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QString>

class MinecraftInstance;
class QWidget;

namespace MinecraftVersionMigration {

enum class Outcome {
    /// The user backed out, or the migration was undone. The instance is as it was.
    Unchanged,
    /// The user only wants the Minecraft version changed, the old way. Nothing has been done yet.
    VersionOnly,
    /// The version was changed and the loaders and resources were migrated.
    Migrated,
};

/** Asks the user how to move `instance` to the Minecraft version `newVersion` and, if requested,
 *  updates its mod loaders, mods, mod dependencies, resource packs, shader packs and data packs to match.
 *
 *  A temporary snapshot is taken first, so that any problem can be answered with "undo everything".
 */
Outcome run(QWidget* parent, MinecraftInstance* instance, const QString& newVersion);

}  // namespace MinecraftVersionMigration
