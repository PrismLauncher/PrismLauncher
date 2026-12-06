#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <minecraft/launch/Sandbox.h>

using namespace Sandbox;

namespace {
int indexOfPair(const QStringList& args, const QString& flag, const QString& value)
{
    for (int i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == flag && args[i + 1] == value)
            return i;
    }
    return -1;
}
}  // namespace

class SandboxTest : public QObject {
    Q_OBJECT
   private slots:
    void bwrap_hidesHomeBeforeBinds()
    {
        Policy p;
        p.home = "/home/u";
        p.rw = { "/nonexistent/inst/minecraft" };
        p.ro = { "/nonexistent/libs" };

        auto args = bwrapArgs(p);

        int tmpfs = indexOfPair(args, "--tmpfs", "/home/u");
        int ro = indexOfPair(args, "--ro-bind-try", "/nonexistent/libs");
        int rw = indexOfPair(args, "--bind-try", "/nonexistent/inst/minecraft");
        QVERIFY(tmpfs >= 0);
        QVERIFY(ro > tmpfs);
        QVERIFY(rw > ro);  // rw last so it wins over any overlapping ro bind
    }

    void bwrap_networkOnlyWhenBlocked()
    {
        Policy p;
        QVERIFY(!bwrapArgs(p).contains("--unshare-net"));
        p.blockNetwork = true;
        QVERIFY(bwrapArgs(p).contains("--unshare-net"));
    }

    void bwrap_alwaysDiesWithParent() { QVERIFY(bwrapArgs(Policy{}).contains("--die-with-parent")); }

    void bwrap_symlinkedPathBindsBothForms()
    {
#ifndef Q_OS_UNIX
        QSKIP("symlinks need privileges on Windows");
#endif
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir(dir.path()).mkdir("real");
        QVERIFY(QFile::link(dir.filePath("real"), dir.filePath("link")));
        const QString real = QFileInfo(dir.filePath("real")).canonicalFilePath();
        const QString link = dir.filePath("link");

        Policy p;
        p.rw = { link };
        auto args = bwrapArgs(p);

        // real dir bound at its own path and at the symlink path
        QVERIFY(args.indexOf("--bind-try") >= 0);
        bool atReal = false, atLink = false;
        for (int i = 0; i + 2 < args.size(); ++i) {
            if (args[i] == "--bind-try" && args[i + 1] == real) {
                atReal |= args[i + 2] == real;
                atLink |= args[i + 2] == link;
            }
        }
        QVERIFY(atReal);
        QVERIFY(atLink);
    }

    void bwrap_socketsOnlyIfPresent()
    {
        QTemporaryDir run;
        QVERIFY(run.isValid());
        QFile f(run.filePath("wayland-0"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();

        Policy p;
        p.runtimeDir = run.path();
        p.waylandDisplay = "wayland-0";
        auto args = bwrapArgs(p);
        QVERIFY(indexOfPair(args, "--bind", run.filePath("wayland-0")) >= 0);
        QVERIFY(indexOfPair(args, "--tmpfs", run.path()) >= 0);  // rest of runtime dir is hidden

        p.waylandDisplay = "wayland-missing";
        QVERIFY(indexOfPair(bwrapArgs(p), "--bind", run.filePath("wayland-missing")) < 0);
    }

    void bwrap_wrapCommandAppendsProgramAfterSeparator()
    {
        Policy p;
        auto [program, args] = wrapBwrap(p, "/usr/bin/java", { "-Xmx1G", "Main" });
        QVERIFY(program.endsWith("bwrap"));
        QCOMPARE(args.mid(args.size() - 4), QStringList({ "--", "/usr/bin/java", "-Xmx1G", "Main" }));
    }

    void sanitize_dropsRootAndHomeAncestors()
    {
        Policy p;
        p.home = "/home/u";
        p.ro = { "/", "/home", "/home/u", "/home/u/.local/lib/java", "/usr/lib/jvm/x" };
        p.rw = { "/home/u/inst/minecraft", "C:/" };
        auto s = sanitized(p);
        QCOMPARE(s.ro, QStringList({ "/home/u/.local/lib/java", "/usr/lib/jvm/x" }));
        QCOMPARE(s.rw, QStringList({ "/home/u/inst/minecraft" }));
    }

    void javaHome_refusesHomeParent()
    {
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QDir(home.path()).mkpath("bin");
        QFile f(home.filePath("bin/java"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        // java at ~/bin/java: its "home" is ~, which must be refused
        QVERIFY(javaHome(home.filePath("bin/java"), home.path()).isEmpty());
        // same layout elsewhere is fine
        QTemporaryDir jdk;
        QVERIFY(jdk.isValid());
        QDir(jdk.path()).mkpath("bin");
        QFile g(jdk.filePath("bin/java"));
        QVERIFY(g.open(QIODevice::WriteOnly));
        g.close();
        QCOMPARE(javaHome(jdk.filePath("bin/java"), home.path()), QFileInfo(jdk.path()).canonicalFilePath());
    }

    void bwrap_hidesDataDirBeforeBinds()
    {
        QTemporaryDir data;
        QVERIFY(data.isValid());
        Policy p;
        p.hide = { data.path() };
        p.rw = { data.filePath("instances/a/minecraft") };
        auto args = bwrapArgs(p);
        int hide = indexOfPair(args, "--tmpfs", QFileInfo(data.path()).canonicalFilePath());
        int rw = indexOfPair(args, "--bind-try", data.filePath("instances/a/minecraft"));
        QVERIFY(hide >= 0);
        QVERIFY(rw > hide);  // the instance is bound back on top of the mask
    }

    void bwrap_unsetsSecretEnvOnly()
    {
        Policy p;
        p.envNames = { "SSH_AUTH_SOCK", "GITHUB_TOKEN", "PATH", "JAVA_HOME", "DISPLAY" };
        auto args = bwrapArgs(p);
        QVERIFY(args.contains("--new-session"));
        QVERIFY(indexOfPair(args, "--unsetenv", "SSH_AUTH_SOCK") >= 0);
        QVERIFY(indexOfPair(args, "--unsetenv", "GITHUB_TOKEN") >= 0);
        QVERIFY(indexOfPair(args, "--unsetenv", "PATH") < 0);
        QVERIFY(indexOfPair(args, "--unsetenv", "DISPLAY") < 0);
    }

    void seatbelt_networkDenyOnlyWhenBlocked()
    {
        Policy p;
        QVERIFY(!seatbeltProfile(p).contains("(deny network*)"));
        p.blockNetwork = true;
        QVERIFY(seatbeltProfile(p).contains("(deny network*)"));
    }

    void seatbelt_escapesPaths()
    {
        Policy p;
        p.rw = { "/Users/a \"b\"/inst" };
        QVERIFY(seatbeltProfile(p).contains("(subpath \"/Users/a \\\"b\\\"/inst\")"));
    }

    void seatbelt_writesDeniedThenAllowedForRw()
    {
        Policy p;
        p.rw = { "/Users/a/inst" };
        auto prof = seatbeltProfile(p);
        QVERIFY(prof.indexOf("(deny file-write*)") < prof.indexOf("(allow file-write* (subpath \"/Users/a/inst\"))"));
    }
};

QTEST_GUILESS_MAIN(SandboxTest)
#include "Sandbox_test.moc"
