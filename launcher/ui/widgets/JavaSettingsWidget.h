// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2022 Jamie Mansfield <jmansfield@cadixdev.org>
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

#pragma once

#include <QMap>
#include <QWidget>
#include "JavaCommon.h"

struct GlobalConfig;
class MinecraftInstance;
class QLineEdit;

namespace Ui {
class JavaSettingsWidget;
}

class JavaSettingsWidget : public QWidget {
    Q_OBJECT

   public:
    explicit JavaSettingsWidget(QWidget* parent = nullptr) : JavaSettingsWidget(nullptr, parent) {}
    explicit JavaSettingsWidget(MinecraftInstance* instance, QWidget* parent = nullptr);
    ~JavaSettingsWidget() override;

    void loadSettings();
    void saveSettings();

   private slots:
    void onJavaBrowse();
    void onJavaAutodetect();
    void onJavaTest();
    void onJavaBrowseMajor(int major);
    void onJavaDetectMajor(int major);
    void updateThresholds();

   private:
    void setupPinnedJavaRows(const QVariantMap& javas);
    void warnAboutUnresolvablePinnedPaths() const;

    template <typename T>
    void loadSettingsFrom(const T& conf, const GlobalConfig& global);
    template <typename T>
    void saveSettingsTo(T& conf) const;

    MinecraftInstance* m_instance;
    Ui::JavaSettingsWidget* m_ui;
    unique_qobject_ptr<JavaCommon::TestCheck> m_checker;
    QMap<int, QLineEdit*> m_pinnedJavaEdits;
};
