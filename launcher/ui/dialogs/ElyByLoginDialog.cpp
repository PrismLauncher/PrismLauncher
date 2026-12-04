// SPDX-License-Identifier: GPL-3.0-only
#include "ElyByLoginDialog.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QRegularExpression>
#include <QUuid>

namespace {
QString label(const char* text)
{
    return QCoreApplication::translate("ElyByLoginDialog", text);
}

QNetworkReply* post(QNetworkAccessManager& network, const QUrl& url, const QJsonObject& body)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    return network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
}
}

MinecraftAccountPtr ElyByLoginDialog::newLocalPlayer(QWidget* parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(label("Sign in with Ely.by"));
    QFormLayout form(&dialog);
    QLabel description(label("Sign in directly to authserver.ely.by to use your Ely.by name for single-player. "
                             "SplashLauncher saves the profile on this device. Full offline play requires verified Java Edition access."));
    description.setWordWrap(true);
    form.addRow(&description);
    QLineEdit username, password, code;
    password.setEchoMode(QLineEdit::Password);
    code.setMaxLength(6);
    form.addRow(label("Ely.by email or username"), &username);
    form.addRow(label("Ely.by password"), &password);
    form.addRow(label("Authenticator code"), &code);
    form.setRowVisible(&code, false);
    QLabel status;
    status.setTextFormat(Qt::PlainText);
    status.setWordWrap(true);
    form.addRow(&status);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto* signIn = buttons.button(QDialogButtonBox::Ok);
    signIn->setText(label("Sign in"));
    form.addRow(&buttons);

    MinecraftAccountPtr player;
    const auto clientToken = QUuid::createUuid().toString(QUuid::Id128);
    QNetworkAccessManager network;
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const bool needsCode = form.isRowVisible(&code);
        if (username.text().trimmed().isEmpty() || password.text().isEmpty() || (needsCode && code.text().size() != 6)) {
            status.setText(label("Fill in all visible fields to sign in."));
            return;
        }
        signIn->setEnabled(false);
        username.setReadOnly(true);
        password.setReadOnly(true);
        code.setReadOnly(true);
        status.setText(label("Contacting Ely.by…"));
        QString secret = password.text();
        if (needsCode)
            secret += ":" + code.text();
        auto* reply = post(network, QUrl(QStringLiteral("https://authserver.ely.by/auth/authenticate")),
                           { { "username", username.text().trimmed() }, { "password", secret }, { "clientToken", clientToken } });
        QObject::connect(reply, &QNetworkReply::finished, &dialog, [&, reply] {
            const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto result = QJsonDocument::fromJson(reply->readAll()).object();
            reply->deleteLater();
            username.setReadOnly(false);
            password.setReadOnly(false);
            code.setReadOnly(false);
            signIn->setEnabled(true);
            if (http == 401 && result.value("errorMessage").toString() == "Account protected with two factor auth.") {
                form.setRowVisible(&code, true);
                status.setText(label("Enter the six-digit code from your authenticator."));
                code.setFocus();
                return;
            }
            if (http != 200 || reply->error() != QNetworkReply::NoError) {
                code.clear();
                status.setText(http == 401 || http == 403 ? label("Ely.by declined the sign-in. Check your details and try again.")
                                                          : label("Could not complete sign-in with Ely.by. Try again."));
                return;
            }
            const auto profile = result.value("selectedProfile").toObject();
            const auto name = profile.value("name").toString();
            const auto rawId = profile.value("id").toString();
            static const QRegularExpression compactUuid(QStringLiteral("^[0-9A-Fa-f]{32}$"));
            const auto id = compactUuid.match(rawId).hasMatch() ? QUuid::fromRfc4122(QByteArray::fromHex(rawId.toLatin1()))
                                                               : QUuid::fromString(rawId);
            const auto token = result.value("accessToken").toString();
            if (token.isEmpty() || result.value("clientToken").toString() != clientToken) {
                status.setText(label("Ely.by returned an incomplete sign-in response."));
                return;
            }
            // Only the verified profile is needed for single-player. Release this login session before closing.
            password.clear();
            code.clear();
            signIn->setEnabled(false);
            auto* logout = post(network, QUrl(QStringLiteral("https://authserver.ely.by/auth/invalidate")),
                                { { "clientToken", clientToken }, { "accessToken", token } });
            QObject::connect(logout, &QNetworkReply::finished, &dialog, [&, logout, id, name] {
                logout->deleteLater();
                if (id.isNull() || name.trimmed().isEmpty()) {
                    status.setText(label("Ely.by did not return a valid player profile."));
                    signIn->setEnabled(true);
                    return;
                }
                player = MinecraftAccount::createElyByLocalPlayer(name, id);
                player->login()->start();
                dialog.accept();
            });
        });
    });
    return dialog.exec() == QDialog::Accepted ? player : nullptr;
}
