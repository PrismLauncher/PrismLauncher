// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <minecraft/InstanceSnapshot.h>

namespace {
void writeFile(const QString& path, const QByteArray& contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}  // namespace

class InstanceSnapshotTest : public QObject {
    Q_OBJECT
   private slots:
    void restoresModifiedAddedAndDeletedFiles()
    {
        QTemporaryDir temp;
        const QString root = temp.path() + "/istanza però";
        const QString backup = root + "/.backup";
        writeFile(root + "/mmc-pack.json", "old version");
        writeFile(root + "/minecraft/mods/sodium-1.jar", "sodium 1");
        writeFile(root + "/minecraft/mods/.index/sodium.pw.toml", "sodium meta 1");
        writeFile(root + "/minecraft/mods/lithium.jar", "lithium");

        auto snapshot = InstanceSnapshot::create(root, backup, { "mmc-pack.json", "minecraft/mods", "minecraft/shaderpacks", "patches" });
        QVERIFY(snapshot.has_value());

        // what a migration does
        writeFile(root + "/mmc-pack.json", "new version");
        QVERIFY(QFile::remove(root + "/minecraft/mods/sodium-1.jar"));
        writeFile(root + "/minecraft/mods/sodium-2.jar", "sodium 2");
        writeFile(root + "/minecraft/mods/.index/sodium.pw.toml", "sodium meta 2");
        QVERIFY(QFile::rename(root + "/minecraft/mods/lithium.jar", root + "/minecraft/mods/lithium.jar.disabled"));
        writeFile(root + "/minecraft/shaderpacks/new.zip", "created by the migration");
        writeFile(root + "/unrelated.txt", "not part of the snapshot");

        QVERIFY(snapshot->restore().has_value());

        QCOMPARE(readFile(root + "/mmc-pack.json"), QByteArray("old version"));
        QCOMPARE(QDir(root + "/minecraft/mods").entryList(QDir::Files, QDir::Name), QStringList({ "lithium.jar", "sodium-1.jar" }));
        QCOMPARE(readFile(root + "/minecraft/mods/.index/sodium.pw.toml"), QByteArray("sodium meta 1"));
        QVERIFY(!QFileInfo::exists(root + "/minecraft/shaderpacks"));
        QVERIFY(!QFileInfo::exists(root + "/patches"));
        QCOMPARE(readFile(root + "/unrelated.txt"), QByteArray("not part of the snapshot"));

        QVERIFY(snapshot->discard());
        QVERIFY(!QFileInfo::exists(backup));
    }

    void reopensAfterACrash()
    {
        QTemporaryDir temp;
        const QString root = temp.path();
        writeFile(root + "/mmc-pack.json", "old");
        QVERIFY(InstanceSnapshot::create(root, root + "/.backup", { "mmc-pack.json" }).has_value());
        writeFile(root + "/mmc-pack.json", "half migrated");

        auto reopened = InstanceSnapshot::open(root, root + "/.backup");
        QVERIFY(reopened.has_value());
        QVERIFY(reopened->restore().has_value());
        QCOMPARE(readFile(root + "/mmc-pack.json"), QByteArray("old"));
    }

    void refusesToTouchAnythingIfTheBackupIsIncomplete()
    {
        QTemporaryDir temp;
        const QString root = temp.path();
        writeFile(root + "/a.txt", "a");
        writeFile(root + "/b.txt", "b");
        auto snapshot = InstanceSnapshot::create(root, root + "/.backup", { "a.txt", "b.txt" });
        QVERIFY(snapshot.has_value());
        writeFile(root + "/a.txt", "a2");
        QVERIFY(QFile::remove(root + "/.backup/1"));

        QVERIFY(!snapshot->restore().has_value());
        QCOMPARE(readFile(root + "/a.txt"), QByteArray("a2"));
        QCOMPARE(readFile(root + "/b.txt"), QByteArray("b"));
    }

    void refusesManifestsPointingOutside()
    {
        QTemporaryDir temp;
        for (const auto* path : { "../victim", "mods/../../victim", ".", "" }) {
            writeFile(temp.path() + "/.backup/manifest.json", QByteArray("[{\"existed\":false,\"path\":\"") + path + "\"}]");
            QVERIFY(!InstanceSnapshot::open(temp.path(), temp.path() + "/.backup").has_value());
        }
    }

    void neverOverwritesAnExistingBackup()
    {
        QTemporaryDir temp;
        writeFile(temp.path() + "/.backup/precious", "x");
        QVERIFY(!InstanceSnapshot::create(temp.path(), temp.path() + "/.backup", {}).has_value());
        QCOMPARE(readFile(temp.path() + "/.backup/precious"), QByteArray("x"));
    }

    void rewritesPackReferences()
    {
        const auto replace = [](const QString& contents) {
            return InstanceSnapshot::replacePackReference(contents, "Faithful (1).zip", "Faithful (2).zip");
        };
        QCOMPARE(replace("resourcePacks:[\"vanilla\",\"file/Faithful (1).zip\"]"),
                 QString("resourcePacks:[\"vanilla\",\"file/Faithful (2).zip\"]"));
        QCOMPARE(replace("a=1\r\nshaderPack=Faithful (1).zip\r\nb=2"), QString("a=1\r\nshaderPack=Faithful (2).zip\r\nb=2"));
        QCOMPARE(replace("shaderPack=Not Faithful (1).zip"), QString("shaderPack=Not Faithful (1).zip"));
        QCOMPARE(replace("resourcePacks:[\"file/Faithful (1).zip.bak\"]"), QString("resourcePacks:[\"file/Faithful (1).zip.bak\"]"));
    }
};

QTEST_GUILESS_MAIN(InstanceSnapshotTest)

#include "InstanceSnapshot_test.moc"
