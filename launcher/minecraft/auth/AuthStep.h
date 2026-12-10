#pragma once
#include <QList>
#include <QObject>

#include "QObjectPtr.h"
#include "minecraft/auth/AccountData.h"

/**
 * Enum for describing the state of the current task.
 * Used by the getStateMessage function to determine what the status message should be.
 */
enum class AccountTaskState {
    WORKING,
    SUCCEEDED,
    FAILED_UNUSABLE_TOKEN,  // client ID changed or we're missing refresh token
    FAILED_EXPIRED_TOKEN,
    FAILED_ERROR,
    // errors below allow launching offline
    FAILED_NETWORK_ERROR,
    FAILED_SERVER_ERROR
};

class AuthStep : public QObject {
    Q_OBJECT

   public:
    using Ptr = shared_qobject_ptr<AuthStep>;

    static AccountTaskState stateFromError(QNetworkReply::NetworkError error);

    explicit AuthStep(AccountData* data) : QObject(nullptr), m_data(data) {};
    virtual ~AuthStep() noexcept = default;

    virtual QString describe() = 0;

   public slots:
    virtual void perform() = 0;
    virtual void abort() {}

   signals:
    void finished(AccountTaskState resultingState, QString message);

   protected:
    AccountData* m_data;
};
