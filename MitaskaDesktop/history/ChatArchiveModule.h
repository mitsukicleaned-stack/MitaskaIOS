#pragma once

#include "ChatArchiveService.h"

#include <QJsonObject>

namespace Mitaska {

class ChatArchiveModule final : public QObject {
    Q_OBJECT

public:
    explicit ChatArchiveModule(
        IArchiveVault *vault,
        IChatArchiveHost *host,
        QObject *parent = nullptr);

    [[nodiscard]] static QString moduleId();
    [[nodiscard]] static int settingsVersion();

    bool start(
        const QString &accountKey,
        const QString &password,
        QString *errorMessage = nullptr);

    void stop(const QString &accountKey);

    [[nodiscard]] ChatArchiveService *service();
    [[nodiscard]] const ChatArchiveService *service() const;

    [[nodiscard]] QJsonObject exportSettings(
        const QString &accountKey) const;

    bool importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage = nullptr);

private:
    ChatArchiveService *m_service = nullptr;
};

} // namespace Mitaska
