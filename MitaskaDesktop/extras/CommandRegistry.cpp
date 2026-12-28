#include "CommandRegistry.h"

#include <algorithm>

namespace Mitaska {
namespace {

constexpr int kMaximumRecents = 30;

[[nodiscard]] QString normalized(QString value) {
    return value.trimmed().toCaseFolded();
}

} // namespace

bool CommandRegistry::registerCommand(
        Command command,
        QString *errorMessage) {
    const auto fail = [this, errorMessage](const QString &message) {
        m_lastError = message;
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    if (command.id.trimmed().isEmpty()
            || command.title.trimmed().isEmpty()
            || !command.action) {
        return fail(QStringLiteral("Команда должна содержать ID, название и действие."));
    }

    if (m_commands.contains(command.id)) {
        return fail(QStringLiteral("Команда с таким ID уже зарегистрирована."));
    }

    m_commands.insert(command.id, std::move(command));
    m_lastError.clear();

    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

bool CommandRegistry::unregisterCommand(const QString &id) {
    const bool removed = m_commands.remove(id) != 0;

    for (auto &favorites : m_favorites) {
        favorites.remove(id);
    }

    for (auto &recents : m_recents) {
        recents.removeAll(id);
    }

    return removed;
}

void CommandRegistry::clearRegisteredCommands() {
    m_commands.clear();
    m_lastError.clear();
}

void CommandRegistry::clear() {
    m_commands.clear();
    m_favorites.clear();
    m_recents.clear();
}

QList<CommandMatch> CommandRegistry::search(
        const QString &account,
        const QString &text,
        int limit) const {
    QList<CommandMatch> result;
    const QString query = normalized(text);

    for (auto it = m_commands.cbegin(); it != m_commands.cend(); ++it) {
        const auto score = query.isEmpty()
            ? std::optional<int>(0)
            : fuzzyScore(it.value(), query);

        if (!score) {
            continue;
        }

        result.push_back(matchFor(account, it.key(), *score));
    }

    const auto favorites = m_favorites.constFind(accountKey(account));
    const auto recents = m_recents.constFind(accountKey(account));
    const QStringList recentList = recents == m_recents.cend()
        ? QStringList()
        : recents.value();

    std::sort(result.begin(), result.end(),
        [&](const CommandMatch &left, const CommandMatch &right) {
            if (left.favorite != right.favorite) {
                return left.favorite;
            }

            if (query.isEmpty() && left.recent != right.recent) {
                return left.recent;
            }

            if (query.isEmpty() && left.recent && right.recent) {
                return recentList.indexOf(left.id)
                    < recentList.indexOf(right.id);
            }

            if (left.score != right.score) {
                return left.score > right.score;
            }

            return QString::localeAwareCompare(left.title, right.title) < 0;
        });

    if (limit > 0 && result.size() > limit) {
        result.erase(result.begin() + limit, result.end());
    }

    return result;
}

QList<CommandMatch> CommandRegistry::recentCommands(
        const QString &account,
        int limit) const {
    QList<CommandMatch> result;
    const auto ids = m_recents.value(accountKey(account));

    for (const auto &id : ids) {
        if (m_commands.contains(id)) {
            result.push_back(matchFor(account, id, 0));
        }
        if (limit > 0 && result.size() >= limit) {
            break;
        }
    }

    return result;
}

bool CommandRegistry::execute(
        const QString &account,
        const QString &id,
        QString *errorMessage) {
    const auto it = m_commands.constFind(id);
    if (it == m_commands.cend()) {
        m_lastError = QStringLiteral("Команда не найдена.");
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    if (it.value().availability && !it.value().availability()) {
        m_lastError = QStringLiteral("Команда сейчас недоступна.");
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    try {
        it.value().action();
    } catch (const std::exception &exception) {
        m_lastError = QStringLiteral("Ошибка команды: %1")
            .arg(QString::fromUtf8(exception.what()));
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    } catch (...) {
        m_lastError = QStringLiteral("Неизвестная ошибка выполнения команды.");
        if (errorMessage) {
            *errorMessage = m_lastError;
        }
        return false;
    }

    auto &recent = m_recents[accountKey(account)];
    recent.removeAll(id);
    recent.prepend(id);

    while (recent.size() > kMaximumRecents) {
        recent.removeLast();
    }

    m_lastError.clear();
    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

void CommandRegistry::setFavorite(
        const QString &account,
        const QString &id,
        bool favorite) {
    if (!m_commands.contains(id)) {
        return;
    }

    auto &items = m_favorites[accountKey(account)];
    if (favorite) {
        items.insert(id);
    } else {
        items.remove(id);
    }
}

bool CommandRegistry::isFavorite(
        const QString &account,
        const QString &id) const {
    return m_favorites.value(accountKey(account)).contains(id);
}

QStringList CommandRegistry::favorites(const QString &account) const {
    auto result = m_favorites.value(accountKey(account)).values();
    result.removeIf([this](const QString &id) {
        return !m_commands.contains(id);
    });
    std::sort(result.begin(), result.end());
    return result;
}

QStringList CommandRegistry::recents(const QString &account) const {
    return m_recents.value(accountKey(account));
}

QStringList CommandRegistry::savedFavorites(const QString &account) const {
    auto result=m_favorites.value(accountKey(account)).values();
    std::sort(result.begin(),result.end());
    return result;
}

void CommandRegistry::restoreSavedPreferences(const QString &account,const QStringList &favorites,
        const QStringList &recents) {
    // Context menus are registered after account state is loaded.
    QSet<QString> favoriteSet;
    for (const auto &id:favorites) {
        if (id.isEmpty() || id.size()>128) continue;
        favoriteSet.insert(id);
        if (favoriteSet.size()>=64) break;
    }
    QStringList recentList;
    for (const auto &id:recents) {
        if (id.isEmpty() || id.size()>128 || recentList.contains(id)) continue;
        recentList.append(id);
        if (recentList.size()>=kMaximumRecents) break;
    }
    m_favorites.insert(accountKey(account),favoriteSet);
    m_recents.insert(accountKey(account),recentList);
}

void CommandRegistry::replaceFavorites(
        const QString &account,
        const QStringList &ids) {
    QSet<QString> valid;
    for (const auto &id : ids) {
        if (m_commands.contains(id)) {
            valid.insert(id);
        }
    }
    m_favorites.insert(accountKey(account), valid);
}

void CommandRegistry::replaceRecents(
        const QString &account,
        const QStringList &ids) {
    QStringList valid;

    for (const auto &id : ids) {
        if (m_commands.contains(id) && !valid.contains(id)) {
            valid.push_back(id);
        }
        if (valid.size() == kMaximumRecents) {
            break;
        }
    }

    m_recents.insert(accountKey(account), valid);
}

bool CommandRegistry::contains(const QString &id) const {
    return m_commands.contains(id);
}

QString CommandRegistry::lastError() const {
    return m_lastError;
}

CommandMatch CommandRegistry::matchFor(
        const QString &account,
        const QString &id,
        int score) const {
    const auto &command = m_commands[id];
    const auto key = accountKey(account);

    return {
        .id = command.id,
        .title = command.title,
        .category = command.category,
        .description = command.description,
        .score = score,
        .available = !command.availability || command.availability(),
        .favorite = m_favorites.value(key).contains(id),
        .recent = m_recents.value(key).contains(id)
    };
}

std::optional<int> CommandRegistry::fuzzyScore(
        const Command &command,
        const QString &query) {
    const QString haystack = normalized(
        command.title + QChar(0x1f)
        + command.id + QChar(0x1f)
        + command.category + QChar(0x1f)
        + command.keywords.join(QChar(0x1f)));

    int queryIndex = 0;
    int previousMatch = -2;
    int score = 0;

    for (int index = 0; index < haystack.size(); ++index) {
        if (haystack.at(index) != query.at(queryIndex)) {
            continue;
        }

        score += 10;
        if (index == previousMatch + 1) {
            score += 12;
        }
        if (index == 0 || haystack.at(index - 1).isSpace()
                || haystack.at(index - 1) == QChar(0x1f)
                || haystack.at(index - 1) == u'_'
                || haystack.at(index - 1) == u'-') {
            score += 15;
        }

        score -= std::min(5, index / 80);
        previousMatch = index;
        ++queryIndex;

        if (queryIndex == query.size()) {
            return score - haystack.size() / 20;
        }
    }

    return std::nullopt;
}

QString CommandRegistry::accountKey(const QString &account) {
    return account.isEmpty()
        ? QStringLiteral("__global__")
        : account;
}

} // namespace Mitaska
