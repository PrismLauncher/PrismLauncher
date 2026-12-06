// SPDX-License-Identifier: GPL-3.0-only
#include "Sandbox.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <vector>

#include "DesktopServices.h"

namespace Sandbox {

namespace {

// Lexical path plus its canonical target, so symlinked instance dirs work: {canonical, lexical-dest}.
std::vector<std::pair<QString, QString>> bindTargets(const QString& path)
{
    std::vector<std::pair<QString, QString>> out;
    const QString lexical = QDir::cleanPath(path);
    const QString canonical = QFileInfo(lexical).canonicalFilePath();
    if (canonical.isEmpty()) {
        out.push_back({ lexical, lexical });
        return out;
    }
    out.push_back({ canonical, canonical });
    if (canonical != lexical)
        out.push_back({ canonical, lexical });
    return out;
}

void addBinds(QStringList& args, const QString& flag, const QStringList& paths)
{
    for (const auto& path : paths) {
        for (const auto& [src, dest] : bindTargets(path)) {
            // -try: a missing optional path (e.g. no custom GLFW dir yet) must not abort the launch
            args << flag + "-try" << src << dest;
        }
    }
}

void addSocket(QStringList& args, const QString& path)
{
    if (!path.isEmpty() && QFileInfo::exists(path))
        args << "--bind" << path << path;
}

QString seatbeltQuote(const QString& path)
{
    QString escaped = path;
    escaped.replace('\\', "\\\\").replace('"', "\\\"");
    return "\"" + escaped + "\"";
}

bool isUnsafeRoot(const QString& path, const QString& home)
{
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty() || clean == "/" || (clean.size() <= 3 && clean.size() >= 2 && clean[1] == ':'))  // "/" or "C:" / "C:/"
        return true;
    if (home.isEmpty())
        return false;
    const QString h = QDir::cleanPath(home);
    const QString canonicalHome = QFileInfo(h).canonicalFilePath();
    for (const QString& candidate : { h, canonicalHome }) {
        // the path IS home, or contains it
        if (!candidate.isEmpty() && (candidate == clean || candidate.startsWith(clean + "/")))
            return true;
    }
    return false;
}

bool looksSecret(const QString& name)
{
    static const QRegularExpression re(
        "(TOKEN|SECRET|PASSWORD|PASSWD|CREDENTIAL|API_?KEY|PRIVATE_?KEY|^SSH_|^GPG_|^AWS_|^GITHUB_|^GITLAB_|^DBUS_SESSION)",
        QRegularExpression::CaseInsensitiveOption);
    return re.match(name).hasMatch();
}

}  // namespace

Policy sanitized(const Policy& p)
{
    Policy out = p;
    auto filter = [&](QStringList& list) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const QString& path) { return isUnsafeRoot(path, p.home); }), list.end());
    };
    filter(out.ro);
    filter(out.rw);
    return out;
}

QString javaHome(const QString& javaBinary, const QString& home)
{
    const QString real = QFileInfo(javaBinary).canonicalFilePath();
    if (real.isEmpty())
        return {};
    const QDir bin = QFileInfo(real).dir();
    if (bin.dirName() != "bin")
        return {};
    QDir parent = bin;
    if (!parent.cdUp())
        return {};
    return isUnsafeRoot(parent.path(), home) ? QString() : parent.path();
}

QStringList bwrapArgs(const Policy& unchecked)
{
    const Policy p = sanitized(unchecked);
    QStringList args{ "--die-with-parent", "--new-session", "--unshare-pid", "--unshare-ipc", "--unshare-uts" };
    for (const auto& name : p.envNames) {
        if (looksSecret(name))
            args << "--unsetenv" << name;
    }
    if (p.blockNetwork)
        args << "--unshare-net";

    args << "--ro-bind" << "/" << "/";
    // hide everything private; binds below are layered on top
    if (!p.home.isEmpty()) {
        args << "--tmpfs" << p.home;
        const QString realHome = QFileInfo(p.home).canonicalFilePath();  // HOME may be a symlink (/home -> /var/home)
        if (!realHome.isEmpty() && realHome != p.home)
            args << "--tmpfs" << realHome;
    }
    for (const auto& path : p.hide) {
        if (QFileInfo(path).isDir())
            args << "--tmpfs" << QFileInfo(path).canonicalFilePath();
    }
    if (!p.runtimeDir.isEmpty())
        args << "--tmpfs" << p.runtimeDir;  // keeps session bus, keyring, ssh-agent sockets out of reach
    args << "--tmpfs" << "/tmp";
    for (const char* mount : { "/mnt", "/media" }) {
        // bwrap can't create a mountpoint on the read-only root, so only mask what exists
        if (QFileInfo(mount).isDir())
            args << "--tmpfs" << mount;
    }
    // system sockets that are root-equivalent or talk to the desktop
    for (const char* dir : { "/run/dbus" }) {
        if (QFileInfo(dir).isDir())
            args << "--tmpfs" << dir;
    }
    for (const char* sock : { "/run/docker.sock", "/var/run/docker.sock", "/run/podman/podman.sock" }) {
        if (QFileInfo::exists(sock))
            args << "--ro-bind" << "/dev/null" << sock;
    }
    args << "--proc" << "/proc" << "--dev" << "/dev";
    for (const char* dev : { "/dev/dri", "/dev/nvidiactl", "/dev/nvidia0", "/dev/nvidia-uvm", "/dev/nvidia-modeset", "/dev/snd" })
        args << "--dev-bind-try" << dev << dev;

    addBinds(args, "--ro-bind", p.ro);
    addBinds(args, "--bind", p.rw);  // after ro so a writable path wins over an overlapping read-only one

    // display and audio
    args << "--bind-try" << "/tmp/.X11-unix" << "/tmp/.X11-unix";
    if (!p.xauthority.isEmpty())
        args << "--ro-bind-try" << p.xauthority << p.xauthority;
    if (!p.runtimeDir.isEmpty()) {
        if (!p.waylandDisplay.isEmpty())
            addSocket(args, QDir(p.runtimeDir).filePath(p.waylandDisplay));
        addSocket(args, QDir(p.runtimeDir).filePath("pulse/native"));
        addSocket(args, QDir(p.runtimeDir).filePath("pipewire-0"));
    }
    return args;
}

Command wrapBwrap(const Policy& p, const QString& program, const QStringList& args)
{
    QStringList full = bwrapArgs(p);
    full << "--" << program << args;
    // pin the absolute path so a PATH change between the support check and launch can't swap the binary
    const QString bwrap = QStandardPaths::findExecutable("bwrap");
    return { bwrap.isEmpty() ? QStringLiteral("bwrap") : bwrap, full };
}

QString seatbeltProfile(const Policy& unchecked)
{
    // canonicalize: seatbelt matches real paths, so a symlinked home would silently not be denied
    Policy p = sanitized(unchecked);
    auto canon = [](QStringList& list) {
        for (auto& path : list) {
            const QString c = QFileInfo(path).canonicalFilePath();
            if (!c.isEmpty())
                path = c;
        }
    };
    canon(p.ro);
    canon(p.rw);
    if (const QString c = QFileInfo(p.home).canonicalFilePath(); !c.isEmpty())
        p.home = c;

    // (allow default) + explicit denies: a deny-default profile for a Java GL app needs dozens of mach/IOKit rules.
    // Later rules win in seatbelt, so order matters.
    QString s = "(version 1)\n(allow default)\n";
    if (!p.home.isEmpty())
        s += "(deny file-read* (subpath " + seatbeltQuote(p.home) + "))\n";
    // launchers that run things outside the sandbox
    s += "(deny process-exec (literal \"/usr/bin/open\") (literal \"/usr/bin/osascript\") (literal \"/bin/launchctl\"))\n";
    s += "(deny file-write*)\n";
    s += "(allow file-write* (subpath \"/dev\") (subpath \"/private/var/folders\") (subpath \"/private/tmp\"))\n";
    for (const auto& path : p.ro)
        s += "(allow file-read* (subpath " + seatbeltQuote(path) + "))\n";
    for (const auto& path : p.rw) {
        s += "(allow file-read* (subpath " + seatbeltQuote(path) + "))\n";
        s += "(allow file-write* (subpath " + seatbeltQuote(path) + "))\n";
    }
    if (p.blockNetwork)
        s += "(deny network*)\n";
    return s;
}

Command wrapSeatbelt(const Policy& p, const QString& program, const QStringList& args)
{
    QStringList full{ "-p", seatbeltProfile(p), program };
    full << args;
    return { "/usr/bin/sandbox-exec", full };
}

Command wrapCommand(const Policy& policy, const QString& program, const QStringList& args)
{
#if defined(Q_OS_LINUX)
    return wrapBwrap(policy, program, args);
#elif defined(Q_OS_MACOS)
    return wrapSeatbelt(policy, program, args);
#else
    Q_UNUSED(policy)
    return { program, args };
#endif
}

bool isSupported(QString* reason)
{
    auto fail = [reason](const QString& why) {
        if (reason)
            *reason = why;
        return false;
    };
#if defined(Q_OS_LINUX)
    if (DesktopServices::isFlatpak())
        return fail(QCoreApplication::translate("Sandbox", "Prism is already sandboxed by Flatpak."));
    if (DesktopServices::isSnap())
        return fail(QCoreApplication::translate("Sandbox", "Not supported inside Snap."));
    if (QStandardPaths::findExecutable("bwrap").isEmpty())
        return fail(QCoreApplication::translate("Sandbox", "bubblewrap (bwrap) is not installed."));
    static const bool usable = [] {
        QProcess probe;
        probe.start("bwrap", { "--unshare-user", "--ro-bind", "/", "/", "true" });
        if (probe.waitForFinished(5000))
            return probe.exitCode() == 0;
        probe.kill();
        probe.waitForFinished(1000);
        return false;
    }();
    if (!usable)
        return fail(QCoreApplication::translate("Sandbox", "bubblewrap cannot run here (unprivileged user namespaces may be disabled)."));
    return true;
#elif defined(Q_OS_MACOS)
    if (!QFileInfo::exists("/usr/bin/sandbox-exec"))
        return fail(QCoreApplication::translate("Sandbox", "sandbox-exec was not found."));
    return true;
#elif defined(Q_OS_WIN)
    return true;
#else
    return fail(QCoreApplication::translate("Sandbox", "Sandboxing is not supported on this platform."));
#endif
}

}  // namespace Sandbox
