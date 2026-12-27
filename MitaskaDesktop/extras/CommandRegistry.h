#pragma once

#include "CommandTypes.h"

#include <QHash>
#include <QSet>

namespace Mitaska {

class CommandRegistry final {
public:
    bool registerCommand(Command command, QString *errorMessage = nullptr);
    bool unregisterCommand(const QString &id);
    void clear();
    // Rebuild context-bound actions without resetting favourites or recents.
    void clearRegisteredCommands();

    [[nodiscard]] QList<CommandMatch> search(
        const QString &accountKey,
        const QString &text,
        int limit = 50) const;

    [[nodiscard]] QList<CommandMatch> recentCommands(
        const QString &accountKey,
        int limit = 10) const;

    bool execute(
        const QString &accountKey,
        const QString &id,
        QString *errorMessage = nullptr);

    void setFavorite(
        const QString &accountKey,
        const QString &id,
        bool favorite);

    [[nodiscard]] bool isFavorite(
        const QString &accountKey,
        const QString &id) const;

    [[nodiscard]] QStringList favorites(const QString &accountKey) const;
    [[nodiscard]] QStringList recents(const QString &accountKey) const;
    // Keep preferences for context-only commands while their current action is absent.
    [[nodiscard]] QStringList savedFavorites(const QString &accountKey) const;
    void restoreSavedPreferences(const QString &accountKey,const QStringList &favorites,
        const QStringList &recents);

    void replaceFavorites(
        const QString &accountKey,
        const QStringList &ids);

    void replaceRecents(
        const QString &accountKey,
        const QStringList &ids);

    [[nodiscard]] bool contains(const QString &id) const;
    [[nodiscard]] QString lastError() const;

private:
    [[nodiscard]] CommandMatch matchFor(
        const QString &accountKey,
        const QString &id,
        int score) const;

    [[nodiscard]] static std::optional<int> fuzzyScore(
        const Command &command,
        const QString &query);

    [[nodiscard]] static QString accountKey(const QString &account);

    QHash<QString, Command> m_commands;
    QHash<QString, QSet<QString>> m_favorites;
    QHash<QString, QStringList> m_recents;
    QString m_lastError;
};

} // namespace Mitaska
