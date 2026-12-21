// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2022 Jamie Mansfield <jmansfield@cadixdev.org>
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (C) 2024 TheKodeToad <TheKodeToad@proton.me>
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

#include "JavaSettingsWidget.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <algorithm>
#include <vector>

#include "Application.h"
#include "BaseVersionList.h"
#include "BuildConfig.h"
#include "FileSystem.h"
#include "HardwareInfo.h"
#include "JavaCommon.h"
#include "Json.h"
#include "java/JavaInstallList.h"
#include "java/JavaUtils.h"
#include "meta/Index.h"
#include "meta/VersionList.h"
#include "minecraft/MinecraftInstance.h"
#include "settings/Setting.h"
#include "tasks/Task.h"
#include "ui/dialogs/CustomMessageBox.h"
#include "ui/dialogs/VersionSelectDialog.h"
#include "ui/java/InstallJavaDialog.h"

#include "ui_JavaSettingsWidget.h"

JavaSettingsWidget::JavaSettingsWidget(MinecraftInstance* instance, QWidget* parent)
    : QWidget(parent), m_instance(instance), m_ui(new Ui::JavaSettingsWidget)
{
    m_ui->setupUi(this);

    if (m_instance == nullptr) {
        m_ui->javaDownloadBtn->hide();
        if (BuildConfig.JAVA_DOWNLOADER_ENABLED) {
            connect(m_ui->autodetectJavaCheckBox, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState state) {
                m_ui->autodownloadJavaCheckBox->setEnabled(state);
                if (state != Qt::Checked) {
                    m_ui->autodownloadJavaCheckBox->setChecked(false);
                }
            });
            connect(m_ui->autodownloadJavaCheckBox, &QCheckBox::checkStateChanged, this, [this](bool state) {
                m_ui->autoupdateJavaCheckBox->setEnabled(state);
                if (!state) {
                    m_ui->autoupdateJavaCheckBox->setChecked(false);
                }
            });
        } else {
            m_ui->autodownloadJavaCheckBox->hide();
            m_ui->autoupdateJavaCheckBox->hide();
        }
        connect(m_ui->autodetectJavaCheckBox, &QCheckBox::checkStateChanged, this,
                [this](bool state) { m_ui->pinnedJavaGroupBox->setEnabled(state); });
    } else {
        m_ui->javaDownloadBtn->setVisible(BuildConfig.JAVA_DOWNLOADER_ENABLED);
        m_ui->skipWizardCheckBox->hide();
        m_ui->autodetectJavaCheckBox->hide();
        m_ui->autodownloadJavaCheckBox->hide();
        m_ui->autoupdateJavaCheckBox->hide();
        m_ui->pinnedJavaGroupBox->hide();

        m_ui->javaInstallationGroupBox->setCheckable(true);
        m_ui->memoryGroupBox->setCheckable(true);
        m_ui->javaArgumentsGroupBox->setCheckable(true);

        SettingsObject* settings = m_instance->settings();

        connect(settings->getSetting("OverrideJavaLocation").get(), &Setting::SettingChanged, m_ui->javaInstallationGroupBox,
                [this, settings] { m_ui->javaInstallationGroupBox->setChecked(settings->get("OverrideJavaLocation").toBool()); });
        connect(settings->getSetting("JavaPath").get(), &Setting::SettingChanged, m_ui->javaInstallationGroupBox,
                [this, settings] { m_ui->javaPathTextBox->setText(settings->get("JavaPath").toString()); });

        connect(m_ui->javaDownloadBtn, &QPushButton::clicked, this, [this] {
            auto* javaDialog = new Java::InstallDialog({}, m_instance, this);
            javaDialog->exec();
        });
        connect(m_ui->javaPathTextBox, &QLineEdit::textChanged, this, [this](const QString& newValue) {
            if (m_instance->settings()->get("JavaPath").toString() != newValue) {
                m_instance->settings()->set("AutomaticJava", false);
            }
        });
    }

    connect(m_ui->javaTestBtn, &QPushButton::clicked, this, &JavaSettingsWidget::onJavaTest);
    connect(m_ui->javaDetectBtn, &QPushButton::clicked, this, &JavaSettingsWidget::onJavaAutodetect);
    connect(m_ui->javaBrowseBtn, &QPushButton::clicked, this, &JavaSettingsWidget::onJavaBrowse);

    connect(m_ui->maxMemSpinBox, &QSpinBox::valueChanged, this, &JavaSettingsWidget::updateThresholds);
    connect(m_ui->minMemSpinBox, &QSpinBox::valueChanged, this, &JavaSettingsWidget::updateThresholds);

    loadSettings();
    updateThresholds();
}

JavaSettingsWidget::~JavaSettingsWidget()
{
    delete m_ui;
}

void JavaSettingsWidget::setupPinnedJavaRows(const QVariantMap& javas)
{
    auto* layout = m_ui->pinnedJavaGridLayout;
    layout->setColumnStretch(1, 1);

    while (auto* item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    int row = 0;

    std::vector<int> pinnableMajors = { 8, 17, 21, 25 };
    for (const auto& key : javas.keys()) {
        auto major = key.toInt();
        if (major != 0 && !std::ranges::contains(pinnableMajors, major)) {
            pinnableMajors.push_back(major);
        }
    }
    std::ranges::sort(pinnableMajors);

    m_pinnedJavaEdits.clear();
    for (int major : pinnableMajors) {
        auto* label = new QLabel(tr("Java %1:").arg(major), m_ui->pinnedJavaGroupBox);
        auto* edit = new QLineEdit(m_ui->pinnedJavaGroupBox);
        edit->setToolTip(tr("Path to the Java %1 executable to use for instances that require it. "
                            "Leave empty to use the automatically detected one.")
                             .arg(major));
        edit->setText(javas.value(QString::number(major)).toString());
        label->setBuddy(edit);

        auto* browseBtn = new QPushButton(tr("Browse"), m_ui->pinnedJavaGroupBox);
        browseBtn->setToolTip(tr("Pick the Java %1 executable from the file system.").arg(major));
        connect(browseBtn, &QPushButton::clicked, this, [this, major] { onJavaBrowseMajor(major); });

        auto* detectBtn = new QPushButton(tr("Detect"), m_ui->pinnedJavaGroupBox);
        detectBtn->setToolTip(tr("Pick a detected Java %1 installation.").arg(major));
        connect(detectBtn, &QPushButton::clicked, this, [this, major] { onJavaDetectMajor(major); });

        layout->addWidget(label, row, 0);
        layout->addWidget(edit, row, 1);
        layout->addWidget(browseBtn, row, 2);
        layout->addWidget(detectBtn, row, 3);
        m_pinnedJavaEdits.insert(major, edit);
        row++;
    }
}

void JavaSettingsWidget::warnAboutUnresolvablePinnedPaths() const
{
    QStringList bad;
    for (auto [major, edit] : m_pinnedJavaEdits.asKeyValueRange()) {
        auto path = edit->text().trimmed();
        if (!path.isEmpty() && FS::ResolveExecutable(path).isNull()) {
            bad.append(tr("Java %1: %2").arg(major).arg(path));
        }
    }
    if (bad.isEmpty()) {
        return;
    }
    CustomMessageBox::selectable(m_ui->pinnedJavaGroupBox, tr("Pinned Java Installations"),
                                 tr("The following pinned Java paths could not be found on your system. They were saved anyway, "
                                    "but instances needing those versions will fall back to the usual detection.\n\n%1")
                                     .arg(bad.join('\n')),
                                 QMessageBox::Warning, QMessageBox::Ok, QMessageBox::Ok)
        ->exec();
}

void JavaSettingsWidget::loadSettings()
{
    SettingsObject* settings = nullptr;

    if (m_instance != nullptr) {
        settings = m_instance->settings();
    } else {
        settings = APPLICATION->settings();
    }

    // Java Settings
    m_ui->javaInstallationGroupBox->setChecked(settings->get("OverrideJavaLocation").toBool());
    m_ui->javaPathTextBox->setText(settings->get("JavaPath").toString());

    m_ui->skipCompatibilityCheckBox->setChecked(settings->get("IgnoreJavaCompatibility").toBool());

    m_ui->javaArgumentsGroupBox->setChecked(m_instance == nullptr || settings->get("OverrideJavaArgs").toBool());
    m_ui->jvmArgsTextBox->setPlainText(settings->get("JvmArgs").toString());

    if (m_instance == nullptr) {
        m_ui->skipWizardCheckBox->setChecked(settings->get("IgnoreJavaWizard").toBool());
        m_ui->autodetectJavaCheckBox->setChecked(settings->get("AutomaticJavaSwitch").toBool());
        m_ui->autodownloadJavaCheckBox->setEnabled(m_ui->autodetectJavaCheckBox->isChecked());
        m_ui->autodownloadJavaCheckBox->setChecked(settings->get("AutomaticJavaDownload").toBool());
        m_ui->autoupdateJavaCheckBox->setEnabled(m_ui->autodownloadJavaCheckBox->isChecked());
        m_ui->autoupdateJavaCheckBox->setChecked(settings->get("AutomaticJavaUpdate").toBool());

        auto versionList = APPLICATION->metadataIndex()->get("net.minecraft.java");
        auto updateRowsFromMetadata = [this, versionList] {
            auto pinned = Json::toMap(APPLICATION->settings()->get("PinnedJavaPaths").toString());
            for (auto [major, edit] : m_pinnedJavaEdits.asKeyValueRange()) {
                pinned.insert(QString::number(major), edit->text());
            }
            for (const auto& version : versionList->versions()) {
                const auto id = version->version();
                if (id.startsWith("java")) {
                    auto key = id.mid(4);
                    auto major = key.toInt();
                    if (major != 0 && !pinned.contains(key)) {
                        pinned.insert(key, "");
                    }
                }
            }
            setupPinnedJavaRows(pinned);
        };
        if (versionList->isLoaded()) {
            updateRowsFromMetadata();
        } else if (auto task = versionList->getLoadTask()) {
            connect(task.get(), &Task::succeeded, this, updateRowsFromMetadata);
            if (!task->isRunning()) {
                task->start();
            }
            const auto pinned = Json::toMap(settings->get("PinnedJavaPaths").toString());
            setupPinnedJavaRows(pinned);
        }

        m_ui->pinnedJavaGroupBox->setEnabled(settings->get("AutomaticJavaSwitch").toBool());
    }

    // Memory
    m_ui->memoryGroupBox->setChecked(m_instance == nullptr || settings->get("OverrideMemory").toBool());
    int min = settings->get("MinMemAlloc").toInt();
    int max = settings->get("MaxMemAlloc").toInt();
    if (min < max) {
        m_ui->minMemSpinBox->setValue(min);
        m_ui->maxMemSpinBox->setValue(max);
    } else {
        m_ui->minMemSpinBox->setValue(max);
        m_ui->maxMemSpinBox->setValue(min);
    }
    m_ui->lowMemWarningCheckBox->setChecked(settings->get("LowMemWarning").toBool());

    // Java arguments
    m_ui->javaArgumentsGroupBox->setChecked(m_instance == nullptr || settings->get("OverrideJavaArgs").toBool());
    m_ui->jvmArgsTextBox->setPlainText(settings->get("JvmArgs").toString());
}

void JavaSettingsWidget::saveSettings()
{
    SettingsObject* settings = nullptr;

    if (m_instance != nullptr) {
        settings = m_instance->settings();
    } else {
        settings = APPLICATION->settings();
    }

    // Java Install Settings
    bool javaInstall = m_instance == nullptr || m_ui->javaInstallationGroupBox->isChecked();

    if (m_instance != nullptr) {
        settings->set("OverrideJavaLocation", javaInstall);
    }

    if (javaInstall) {
        settings->set("JavaPath", m_ui->javaPathTextBox->text());
        settings->set("IgnoreJavaCompatibility", m_ui->skipCompatibilityCheckBox->isChecked());
    } else {
        settings->reset("JavaPath");
        settings->reset("IgnoreJavaCompatibility");
    }

    if (m_instance == nullptr) {
        settings->set("IgnoreJavaWizard", m_ui->skipWizardCheckBox->isChecked());
        settings->set("AutomaticJavaSwitch", m_ui->autodetectJavaCheckBox->isChecked());
        settings->set("AutomaticJavaDownload", m_ui->autodownloadJavaCheckBox->isChecked());
        settings->set("AutomaticJavaUpdate", m_ui->autoupdateJavaCheckBox->isChecked());

        QVariantMap pinned;
        for (auto [major, edit] : m_pinnedJavaEdits.asKeyValueRange()) {
            if (auto path = edit->text().trimmed(); !path.isEmpty()) {
                pinned.insert(QString::number(major), path);
            }
        }
        settings->set("PinnedJavaPaths", Json::fromMap(pinned));
        warnAboutUnresolvablePinnedPaths();
    }

    // Memory
    bool memory = m_instance == nullptr || m_ui->memoryGroupBox->isChecked();

    if (m_instance != nullptr) {
        settings->set("OverrideMemory", memory);
    }

    if (memory) {
        int min = m_ui->minMemSpinBox->value();
        int max = m_ui->maxMemSpinBox->value();
        if (min < max) {
            settings->set("MinMemAlloc", min);
            settings->set("MaxMemAlloc", max);
        } else {
            settings->set("MinMemAlloc", max);
            settings->set("MaxMemAlloc", min);
        }
        settings->set("LowMemWarning", m_ui->lowMemWarningCheckBox->isChecked());
    } else {
        settings->reset("MinMemAlloc");
        settings->reset("MaxMemAlloc");
        settings->reset("LowMemWarning");
    }

    // Java arguments
    bool javaArgs = m_instance == nullptr || m_ui->javaArgumentsGroupBox->isChecked();

    if (m_instance != nullptr) {
        settings->set("OverrideJavaArgs", javaArgs);
    }

    if (javaArgs) {
        settings->set("JvmArgs", m_ui->jvmArgsTextBox->toPlainText().replace("\n", " "));
    } else {
        settings->reset("JvmArgs");
    }
}

void JavaSettingsWidget::onJavaBrowse()
{
    QString rawPath = QFileDialog::getOpenFileName(this, tr("Find Java executable"));

    // do not allow current dir - it's dirty. Do not allow dirs that don't exist
    if (rawPath.isEmpty()) {
        return;
    }

    QString cookedPath = FS::NormalizePath(rawPath);
    QFileInfo javaInfo(cookedPath);
    if (!javaInfo.exists() || !javaInfo.isExecutable()) {
        return;
    }
    m_ui->javaPathTextBox->setText(cookedPath);
}

void JavaSettingsWidget::onJavaBrowseMajor(int major)
{
    auto* edit = m_pinnedJavaEdits.value(major);
    if (!edit) {
        return;
    }

    QString rawPath = QFileDialog::getOpenFileName(this, tr("Find Java %1 executable").arg(major), edit->text());
    if (rawPath.isEmpty()) {
        return;
    }

    QString cookedPath = FS::NormalizePath(rawPath);
    QFileInfo javaInfo(cookedPath);
    if (!javaInfo.exists() || !javaInfo.isExecutable()) {
        return;
    }
    edit->setText(cookedPath);
}

void JavaSettingsWidget::onJavaDetectMajor(int major)
{
    auto* edit = m_pinnedJavaEdits.value(major);
    if (!edit) {
        return;
    }
    if (JavaUtils::getJavaCheckPath().isEmpty()) {
        JavaCommon::javaCheckNotFound(this);
        return;
    }

    VersionSelectDialog versionDialog(APPLICATION->javalist(), tr("Select a Java %1 installation").arg(major), this, true);
    versionDialog.setResizeOn(2);
    versionDialog.setEmptyString(tr("No Java %1 installations were detected on this system.").arg(major));
    // every remaining entry is a Java %1 install, so nothing can mismatch the row
    versionDialog.setExactFilter(BaseVersionList::JavaMajorRole, QString::number(major));
    versionDialog.exec();

    if (versionDialog.result() != QDialog::Accepted || !versionDialog.selectedVersion()) {
        return;
    }
    auto java = std::dynamic_pointer_cast<JavaInstall>(versionDialog.selectedVersion());
    if (java) {
        edit->setText(java->path);
    }
}

void JavaSettingsWidget::onJavaTest()
{
    if (m_checker != nullptr) {
        return;
    }

    QString jvmArgs;

    if (m_instance == nullptr || m_ui->javaArgumentsGroupBox->isChecked()) {
        jvmArgs = m_ui->jvmArgsTextBox->toPlainText().replace("\n", " ");
    } else {
        jvmArgs = APPLICATION->settings()->get("JvmArgs").toString();
    }

    m_checker.reset(new JavaCommon::TestCheck(this, m_ui->javaPathTextBox->text(), jvmArgs, m_ui->minMemSpinBox->value(),
                                              m_ui->maxMemSpinBox->value()));
    connect(m_checker.get(), &JavaCommon::TestCheck::finished, this, [this] { m_checker.reset(); });
    m_checker->run();
}

void JavaSettingsWidget::onJavaAutodetect()
{
    if (JavaUtils::getJavaCheckPath().isEmpty()) {
        JavaCommon::javaCheckNotFound(this);
        return;
    }

    VersionSelectDialog versionDialog(APPLICATION->javalist(), tr("Select a Java version"), this, true);
    versionDialog.setResizeOn(2);
    versionDialog.exec();

    if (versionDialog.result() == QDialog::Accepted && versionDialog.selectedVersion()) {
        JavaInstallPtr java = std::dynamic_pointer_cast<JavaInstall>(versionDialog.selectedVersion());
        m_ui->javaPathTextBox->setText(java->path);

        if (!java->is_64bit && m_ui->maxMemSpinBox->value() > 2048) {
            CustomMessageBox::selectable(this, tr("Confirm Selection"),
                                         tr("You selected a 32-bit version of Java.\n"
                                            "This installation does not support more than 2048MiB of RAM.\n"
                                            "Please make sure that the maximum memory value is lower."),
                                         QMessageBox::Warning, QMessageBox::Ok, QMessageBox::Ok)
                ->exec();
        }
    }
}
void JavaSettingsWidget::updateThresholds()
{
    auto sysMiB = HardwareInfo::totalRamMiB();
    unsigned int maxMem = m_ui->maxMemSpinBox->value();
    unsigned int minMem = m_ui->minMemSpinBox->value();

    const QString warningColour(QStringLiteral("<span style='color:#f5c211'>%1</span>"));

    if (maxMem >= sysMiB) {
        m_ui->labelMaxMemNotice->setText(
            QString("<span style='color:red'>%1</span>").arg(tr("Your maximum memory allocation exceeds your system memory capacity.")));
        m_ui->labelMaxMemNotice->show();
    } else if (static_cast<uint64_t>(maxMem) * 10 > sysMiB * 9) {
        m_ui->labelMaxMemNotice->setText(warningColour.arg(tr("Your maximum memory allocation is close to your system memory capacity.")));
        m_ui->labelMaxMemNotice->show();
    } else if (maxMem < minMem) {
        m_ui->labelMaxMemNotice->setText(warningColour.arg(tr("Your maximum memory allocation is below the minimum memory allocation.")));
        m_ui->labelMaxMemNotice->show();
    } else {
        m_ui->labelMaxMemNotice->hide();
    }
}
