#pragma once

#include "DeletedMessageArchive.h"

#include <QJsonObject>

namespace Mitaska {

class DeletedMessagesModule final : public QObject {
    Q_OBJECT

public:
    explicit DeletedMessagesModule(
        IProtectedStorage *storage,
        QObject *parent = nullptr);

    [[nodiscard]] static QString moduleId();
    [[nodiscard]] static int settingsVersion();

    bool start(const QString &accountKey, QString *errorMessage = nullptr);
    void stop(const QString &accountKey);

    [[nodiscard]] DeletedMessageArchive *archive();

    [[nodiscard]] QJsonObject exportSettings(
        const QString &accountKey) const;

    bool importSettings(
        const QString &accountKey,
        const QJsonObject &settings,
        QString *errorMessage = nullptr);

private:
    DeletedMessageArchive *m_archive = nullptr;
};

} // namespace Mitaska
