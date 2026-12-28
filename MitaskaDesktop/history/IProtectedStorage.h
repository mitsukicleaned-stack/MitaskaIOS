#pragma once

#include <QByteArray>
#include <QString>

namespace Mitaska {

// Ключи scope/key не должны раскрывать текст переписки.
// accountKey, передаваемый модулю, должен быть стабильным псевдонимом аккаунта.
class IProtectedStorage {
public:
    virtual ~IProtectedStorage() = default;

    // Реализация шифрует данные перед записью и расшифровывает после чтения.
    virtual bool read(
        const QString &scope,
        const QString &key,
        QByteArray *plaintext,
        bool *exists,
        QString *errorMessage) = 0;

    virtual bool write(
        const QString &scope,
        const QString &key,
        const QByteArray &plaintext,
        QString *errorMessage) = 0;

    virtual bool remove(
        const QString &scope,
        const QString &key,
        QString *errorMessage) = 0;

    virtual bool clearScope(
        const QString &scope,
        QString *errorMessage) = 0;
};

// Дополнительный пароль локального архива реализуется защищённым хранилищем.
class IArchiveVault : public IProtectedStorage {
public:
    virtual bool unlock(
        const QString &scope,
        const QString &password,
        QString *errorMessage) = 0;

    virtual void lock(const QString &scope) = 0;

    [[nodiscard]] virtual bool isUnlocked(
        const QString &scope) const = 0;

    virtual bool changePassword(
        const QString &scope,
        const QString &currentPassword,
        const QString &newPassword,
        QString *errorMessage) = 0;
};

} // namespace Mitaska
