// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "LauncherPartLaunch.h"
#include "Sandbox.h"

#include <QDir>
#include <QFileInfo>
#include <tuple>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
#include <QRegularExpression>
#include <QStandardPaths>

#include "Application.h"
#include "FileSystem.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "net/HttpMetaCache.h"

#if defined(Q_OS_LINUX) && defined(ENABLE_GAMEMODE)
#include "gamemode_client.h"
#endif

LauncherPartLaunch::LauncherPartLaunch(LaunchTask* parent)
    : LaunchStep(parent)
    , m_process(parent->instance()->getJavaVersion().defaultsToUtf8() ? QStringConverter::Utf8 : QStringConverter::System)
{
    if (parent->instance()->settings()->get("CloseAfterLaunch").toBool()) {
        static const QRegularExpression s_settingUser(".*Setting user.+", QRegularExpression::CaseInsensitiveOption);
        std::shared_ptr<QMetaObject::Connection> connection{ new QMetaObject::Connection };
        *connection =
            connect(&m_process, &LoggedProcess::log, this, [connection](const QStringList& lines, [[maybe_unused]] MessageLevel level) {
                qDebug() << lines;
                if (lines.filter(s_settingUser).length() != 0) {
                    APPLICATION->closeAllWindows();
                    disconnect(*connection);
                }
            });
    }

    connect(&m_process, &LoggedProcess::log, this, &LauncherPartLaunch::logLines);
    connect(&m_process, &LoggedProcess::stateChanged, this, &LauncherPartLaunch::on_state);
}

namespace {
// ponytail: policy comes from known instance paths only; no user-defined extras in v1.
Sandbox::Policy sandboxPolicy(MinecraftInstance* instance, const QString& javaPath, const QStringList& launcherJars)
{
    Sandbox::Policy p;
    auto settings = instance->settings();
    p.blockNetwork = settings->get("SandboxBlockNetwork").toBool();

    // never instanceRoot: it holds instance.cfg (java args, wrapper command) which a mod must not rewrite
    p.rw = { instance->gameRoot(), instance->getNativePath(), instance->getLocalLibraryPath() };

    auto addRo = [&p](const QString& path) {
        if (!path.isEmpty())
            p.ro << path;
    };
    addRo(APPLICATION->metacache()->getBasePath("libraries"));
    addRo(APPLICATION->metacache()->getBasePath("assets"));
    for (const auto& jar : launcherJars)
        addRo(jar);
    for (const auto& entry : instance->getClassPath())
        addRo(entry);
    p.home = QDir::homePath();
    addRo(QFileInfo(javaPath).canonicalFilePath());
    addRo(Sandbox::javaHome(javaPath, p.home));  // runtime libs live next to bin/; refused if it would cover $HOME
    for (const auto& [use, path] : { std::pair{ "UseNativeGLFW", "CustomGLFWPath" }, std::pair{ "UseNativeOpenAL", "CustomOpenALPath" },
                                     std::pair{ "UseNativeSDL", "CustomSDLPath" } }) {
        if (settings->get(use).toBool())
            addRo(settings->get(path).toString());
    }

    p.runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
#ifdef Q_OS_UNIX
    if (p.runtimeDir.isEmpty())
        p.runtimeDir = QString("/run/user/%1").arg(getuid());  // never leave the session bus / keyring sockets visible
#endif
    p.hide = { APPLICATION->dataRoot() };  // accounts.json + other instances, wherever the data dir lives
    p.envNames = instance->createLaunchEnvironment().keys();
    p.waylandDisplay = qEnvironmentVariable("WAYLAND_DISPLAY");
    p.xauthority = qEnvironmentVariable("XAUTHORITY");
    return p;
}
}  // namespace

void LauncherPartLaunch::executeTask()
{
    QString jarPath = APPLICATION->getJarPath("NewLaunch.jar");
    if (jarPath.isEmpty()) {
        const char* reason = QT_TR_NOOP("Launcher library could not be found. Please check your installation.");
        emit logLine(tr(reason), MessageLevel::Fatal);
        emitFailed(reason);
        return;
    }

    auto* instance = m_parent->instance();

    QString legacyJarPath;
    if (instance->getLauncher() == "legacy" || instance->shouldApplyOnlineFixes()) {
        legacyJarPath = APPLICATION->getJarPath("NewLaunchLegacy.jar");
        if (legacyJarPath.isEmpty()) {
            const char* reason = QT_TR_NOOP("Legacy launcher library could not be found. Please check your installation.");
            emit logLine(tr(reason), MessageLevel::Fatal);
            emitFailed(reason);
            return;
        }
    }

    m_launchScript = instance->createLaunchScript(m_session, m_targetToJoin);
    QStringList args = instance->javaArguments();
    QString allArgs = args.join(" ");
    emit logLine("Java arguments:\n  " + m_parent->censorPrivateInfo(allArgs) + "\n", MessageLevel::Launcher);

    auto javaPath = FS::ResolveExecutable(instance->settings()->get("JavaPath").toString());

    m_process.setProcessEnvironment(instance->createLaunchEnvironment());

    // make detachable - this will keep the process running even if the object is destroyed
    m_process.setDetachable(true);

    auto classPath = instance->getClassPath();
    classPath.prepend(jarPath);

    if (!legacyJarPath.isEmpty()) {
        classPath.prepend(legacyJarPath);
    }

    auto natPath = instance->getNativePath();
#ifdef Q_OS_WIN
    natPath = FS::getPathNameInLocal8bit(natPath);
#endif
    args << "-Djava.library.path=" + natPath;

    args << "-cp";
#ifdef Q_OS_WIN
    QStringList processed;
    for (auto& item : classPath) {
        processed << FS::getPathNameInLocal8bit(item);
    }
    args << processed.join(';');
#else
    args << classPath.join(':');
#endif
    args << "org.prismlauncher.EntryPoint";

    qDebug() << args.join(' ');

    QString program = javaPath;
    QStringList fullArgs = args;

    QString wrapperCommandStr = instance->getWrapperCommand().trimmed();
    if (!wrapperCommandStr.isEmpty()) {
        auto wrapperArgs = m_parent->substituteVariables(wrapperCommandStr);
        auto wrapperCommand = wrapperArgs.takeFirst();
        auto realWrapperCommand = QStandardPaths::findExecutable(wrapperCommand);
        if (realWrapperCommand.isEmpty()) {
            const char* reason = QT_TR_NOOP("The wrapper command \"%1\" couldn't be found.");
            emit logLine(tr(reason).arg(wrapperCommand), MessageLevel::Fatal);
            emitFailed(QString(reason).arg(wrapperCommand));
            return;
        }
        emit logLine("Wrapper command is:\n" + wrapperCommandStr + "\n\n", MessageLevel::Launcher);
        program = wrapperCommand;
        fullArgs = wrapperArgs + QStringList{ javaPath } + args;
    }

    if (instance->settings()->get("SandboxEnabled").toBool()) {
        QString why;
        if (!Sandbox::isSupported(&why)) {
            const char* reason = QT_TR_NOOP("The sandbox is enabled but can't be used: %1");
            emit logLine(tr(reason).arg(why), MessageLevel::Fatal);
            emitFailed(tr(reason).arg(why));
            return;
        }
        auto policy = sandboxPolicy(instance, javaPath, { jarPath, legacyJarPath });
#ifdef Q_OS_WIN
        // temp files (LWJGL natives, JIT caches) must land somewhere the container can write
        QDir(instance->gameRoot()).mkpath(".tmp");
        const QString tmpDir = QDir(instance->gameRoot()).filePath(".tmp");
        auto env = m_process.processEnvironment();
        env.insert("TEMP", tmpDir);
        env.insert("TMP", tmpDir);
        m_process.setProcessEnvironment(env);
        QString error;
        m_winSandbox = Sandbox::WinSandbox::create(instance->id(), policy, &error);
        if (!m_winSandbox) {
            const char* reason = QT_TR_NOOP("The sandbox could not be set up: %1");
            emit logLine(tr(reason).arg(error), MessageLevel::Fatal);
            emitFailed(QString(reason).arg(error));
            return;
        }
        m_winSandbox->attach(m_process);
#else
        std::tie(program, fullArgs) = Sandbox::wrapCommand(policy, program, fullArgs);
#endif
        emit logLine(policy.blockNetwork ? "Sandbox enabled (network blocked).\n\n" : "Sandbox enabled.\n\n", MessageLevel::Launcher);
    }
    m_process.start(program, fullArgs);

#if defined(Q_OS_LINUX) && defined(ENABLE_GAMEMODE)
    if (instance->settings()->get("EnableFeralGamemode").toBool() && APPLICATION->capabilities() & Application::SupportsGameMode) {
        auto pid = m_process.processId();
        if (pid != 0) {
            gamemode_request_start_for(static_cast<pid_t>(pid));
        }
    }
#endif
}

void LauncherPartLaunch::on_state(LoggedProcess::State state)
{
#ifdef Q_OS_WIN
    if (state == LoggedProcess::FailedToStart || state == LoggedProcess::Aborted || state == LoggedProcess::Crashed ||
        state == LoggedProcess::Finished)
        m_winSandbox.reset();
#endif
    switch (state) {
        case LoggedProcess::FailedToStart: {
            //: Error message displayed if instace can't start
            const char* reason = QT_TR_NOOP("Could not launch Minecraft: %1");
            emit logLine(tr(reason).arg(m_process.errorString()), MessageLevel::Fatal);
            emitFailed(QString(reason).arg(m_process.errorString()));
            return;
        }
        case LoggedProcess::Aborted:
        case LoggedProcess::Crashed: {
            m_parent->setPid(-1);
            m_parent->instance()->setMinecraftRunning(false);
            emitFailed("Game crashed.");
            return;
        }
        case LoggedProcess::Finished: {
            auto* instance = m_parent->instance();
            if (instance->settings()->get("CloseAfterLaunch").toBool()) {
                APPLICATION->showMainWindow();
            }

            m_parent->setPid(-1);
            m_parent->instance()->setMinecraftRunning(false);
            // if the exit code wasn't 0, report this as a crash
            auto exitCode = m_process.exitCode();
            if (exitCode != 0) {
                emitFailed("Game crashed.");
                return;
            }
            // FIXME: make this work again
            //  m_postlaunchprocess.processEnvironment().insert("INST_EXITCODE", QString(exitCode));
            //  run post-exit
            emitSucceeded();
            break;
        }
        case LoggedProcess::Running:
            emit logLine(QString("Minecraft process ID: %1\n\n").arg(m_process.processId()), MessageLevel::Launcher);
            m_parent->setPid(m_process.processId());
            // send the launch script to the launcher part
            m_process.write(m_launchScript.toUtf8());

            mayProceed = true;
            emit readyForLaunch();
            break;
        default:
            break;
    }
}

void LauncherPartLaunch::setWorkingDirectory(const QString& wd)
{
    m_process.setWorkingDirectory(wd);
}

void LauncherPartLaunch::proceed()
{
    if (mayProceed) {
        m_parent->instance()->setMinecraftRunning(true);
        QString launchString("launch\n");
        m_process.write(launchString.toUtf8());
        mayProceed = false;
    }
}

bool LauncherPartLaunch::abort()
{
    if (mayProceed) {
        mayProceed = false;
        QString launchString("abort\n");
        m_process.write(launchString.toUtf8());
    } else {
        auto state = m_process.state();
        if (state == LoggedProcess::Running || state == LoggedProcess::Starting) {
            m_process.kill();
        }
    }
    return true;
}
