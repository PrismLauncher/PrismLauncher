// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QProcess>
#include <QString>
#include <QStringList>
#include <memory>
#include <utility>

// Per-instance sandbox for the game process. Builders here are pure (no APPLICATION access) so they can be unit tested.
namespace Sandbox {

struct Policy {
    QStringList rw;  // writable: gameRoot, natives, local libraries. Never the instance root (holds instance.cfg).
    QStringList ro;  // read-only: shared libraries/assets, launcher jars, java, custom native libs
    bool blockNetwork = false;

    // Linux session details; empty/missing entries are skipped.
    QString home;
    QString runtimeDir;  // $XDG_RUNTIME_DIR
    QString waylandDisplay;
    QString xauthority;

    QStringList hide;  // private dirs outside $HOME (launcher data dir with accounts.json); masked before the binds

    // Names of the environment variables the game would inherit; secret-looking ones are unset inside the sandbox.
    QStringList envNames;
};

// Drops ro/rw entries that would undo the isolation: "/", a drive root, the home dir or any ancestor of it.
Policy sanitized(const Policy& policy);
// Java home for a java binary (<home>/bin/java). Empty if the layout is not recognised or the result is unsafe.
QString javaHome(const QString& javaBinary, const QString& home);

using Command = std::pair<QString, QStringList>;  // std::pair so structured bindings/std::tie work on Qt5 too

// Linux (bubblewrap)
QStringList bwrapArgs(const Policy& policy);
Command wrapBwrap(const Policy& policy, const QString& program, const QStringList& args);

// macOS (sandbox-exec)
QString seatbeltProfile(const Policy& policy);
Command wrapSeatbelt(const Policy& policy, const QString& program, const QStringList& args);

// Wraps for the current platform. Windows does not wrap argv; see SandboxWin.cpp.
Command wrapCommand(const Policy& policy, const QString& program, const QStringList& args);

// False with a user-facing reason if the sandbox can't be used here (Flatpak, Snap, tool missing, userns disabled...).
bool isSupported(QString* reason = nullptr);

#ifdef Q_OS_WIN
// Windows AppContainer. Grants the per-instance container access to the policy paths, makes `process` start inside it,
// and revokes every grant again on destruction (ACL changes are on the user's real directories, so they must not leak).
// A fresh AppContainer profile is made per launch and deleted again with the grants. If Prism is killed mid-game the ACEs
// stay on the granted dirs (orphaned SID, harmless but untidy).
class WinSandbox {
   public:
    ~WinSandbox();
    WinSandbox(const WinSandbox&) = delete;
    WinSandbox& operator=(const WinSandbox&) = delete;

    // nullptr + *error on failure
    static std::unique_ptr<WinSandbox> create(const QString& instanceId, const Policy& policy, QString* error);
    // Must be called before process.start()
    void attach(QProcess& process);

   private:
    WinSandbox() = default;
    struct Impl;
    std::unique_ptr<Impl> d;
};
#endif

}  // namespace Sandbox
