// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2026 Octol1ttle <l1ttleofficial@outlook.com>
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
 */

#include "AuthStep.h"

AccountTaskState AuthStep::stateFromError(const QNetworkReply::NetworkError error)
{
    Q_ASSERT(error != QNetworkReply::NoError);

    // treat proxy errors as network errors
    if ((error >= QNetworkReply::ConnectionRefusedError && error <= QNetworkReply::UnknownNetworkError) ||
        (error >= QNetworkReply::ProxyConnectionRefusedError && error <= QNetworkReply::UnknownProxyError)) {
        return AccountTaskState::FAILED_NETWORK_ERROR;
    }

    if (error >= QNetworkReply::InternalServerError && error <= QNetworkReply::UnknownServerError) {
        return AccountTaskState::FAILED_SERVER_ERROR;
    }

    // NOTE: 403s may be returned when the server rejects the request based on its IP address.
    // https://github.com/PrismLauncher/PrismLauncher/pull/6115
    // https://github.com/PrismLauncher/PrismLauncher/pull/6137
    if (error == QNetworkReply::ContentAccessDenied) {
        return AccountTaskState::FAILED_SERVER_ERROR;
    }

    return AccountTaskState::FAILED_ERROR;
}
