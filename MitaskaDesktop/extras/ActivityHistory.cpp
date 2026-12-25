#include "ActivityHistory.h"

#include <QUuid>

namespace Mitaska {
namespace {

constexpr int kMinimumRetentionHours = 1;
constexpr int kMaximumRetentionHours = 24 * 365;
constexpr int kMinimumEvents = 1;
constexpr int kMaximumEvents = 10000;

[[nodiscard]] QString accountPrefix(const QString &accountKey) {
    return accountKey + QChar(0x1f);
}

} // namespace

bool ActivityHistory::setChatSettings(
        const QString &accountKey,
        const QString &chatKey,
        const ChatActivitySettings &settings,
        QString *errorMessage) {
    const auto fail = [errorMessage](const QString &message) {
        if (errorMessage) {
            *errorMessage = message;
        }
        return false;
    };

    if (accountKey.isEmpty() || chatKey.isEmpty()) {
        return fail(QStringLiteral("Не указан аккаунт или чат."));
    }

    if (settings.retentionHours < kMinimumRetentionHours
            || settings.retentionHours > kMaximumRetentionHours) {
        return fail(QStringLiteral(
            "Срок хранения должен находиться в диапазоне от 1 часа до 365 дней."));
    }

    if (settings.maximumEvents < kMinimumEvents
            || settings.maximumEvents > kMaximumEvents) {
        return fail(QStringLiteral(
            "Количество событий должно находиться в диапазоне 1–10000."));
    }

    m_settings[accountKey].insert(chatKey, settings);
    trim(contextKey(accountKey, chatKey));

    if (errorMessage) {
        errorMessage->clear();
    }
    return true;
}

ChatActivitySettings ActivityHistory::chatSettings(
        const QString &accountKey,
        const QString &chatKey) const {
    return m_settings.value(accountKey).value(chatKey);
}

QHash<QString, ChatActivitySettings> ActivityHistory::accountSettings(
        const QString &accountKey) const {
    return m_settings.value(accountKey);
}

void ActivityHistory::replaceAccountSettings(
        const QString &accountKey,
        const QHash<QString, ChatActivitySettings> &settings) {
    m_settings.insert(accountKey, settings);

    for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
        trim(contextKey(accountKey, it.key()));
    }
}

bool ActivityHistory::append(const ActivityEvent &event) {
    if (event.accountKey.isEmpty()
            || event.chatKey.isEmpty()
            || event.userKey.isEmpty()
            || !event.startedAtUtc.isValid()
            || !event.endedAtUtc.isValid()
            || event.endedAtUtc < event.startedAtUtc) {
        return false;
    }

    if (!chatSettings(event.accountKey, event.chatKey).enabled) {
        return false;
    }

    ActivityEvent stored = event;
    if (stored.id.isEmpty()) {
        stored.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    stored.startedAtUtc = stored.startedAtUtc.toUTC();
    stored.endedAtUtc = stored.endedAtUtc.toUTC();
    stored.durationMilliseconds = qMax<qint64>(
        0,
        stored.startedAtUtc.msecsTo(stored.endedAtUtc));

    const auto key = contextKey(stored.accountKey, stored.chatKey);
    auto &events = m_events[stored.accountKey][stored.chatKey];

    for (const auto &existing : events) {
        if (existing.id == stored.id) {
            return false;
        }
    }

    events.push_back(std::move(stored));
    trim(key);
    return true;
}

bool ActivityHistory::markMessageReceived(
        const QString &accountKey,
        const QString &chatKey,
        const QString &userKey,
        const QDateTime &receivedAtUtc,
        qint64 correlationWindowMilliseconds) {
    if (!receivedAtUtc.isValid() || correlationWindowMilliseconds < 0) {
        return false;
    }

    const auto accountIt = m_events.find(accountKey);
    if (accountIt == m_events.end()) {
        return false;
    }

    const auto chatIt = accountIt.value().find(chatKey);
    if (chatIt == accountIt.value().end()) {
        return false;
    }

    auto &events = chatIt.value();
    const QDateTime receivedUtc = receivedAtUtc.toUTC();

    for (auto it = events.rbegin(); it != events.rend(); ++it) {
        if (it->userKey != userKey || it->messageReceived) {
            continue;
        }

        const qint64 age = it->endedAtUtc.msecsTo(receivedUtc);
        if (age < 0 || age > correlationWindowMilliseconds) {
            return false;
        }

        it->messageReceived = true;
        return true;
    }

    return false;
}

QList<ActivityEvent> ActivityHistory::events(
        const QString &accountKey,
        const QString &chatKey) const {
    return m_events.value(accountKey).value(chatKey);
}

void ActivityHistory::purgeExpired(const QDateTime &utcNow) {
    if (!utcNow.isValid()) {
        return;
    }

    const QDateTime now = utcNow.toUTC();

    for (auto accountIt = m_events.begin();
            accountIt != m_events.end();) {
        auto &chatMap = accountIt.value();

        for (auto chatIt = chatMap.begin(); chatIt != chatMap.end();) {
            const auto settings = m_settings.value(accountIt.key()).value(
                chatIt.key());
            const qint64 retentionMilliseconds =
                qint64(settings.retentionHours) * 60 * 60 * 1000;

            auto &events = chatIt.value();
            for (auto eventIt = events.begin(); eventIt != events.end();) {
                const qint64 age = eventIt->startedAtUtc.msecsTo(now);
                if (age >= retentionMilliseconds) {
                    eventIt = events.erase(eventIt);
                } else {
                    ++eventIt;
                }
            }

            if (events.isEmpty()) {
                chatIt = chatMap.erase(chatIt);
            } else {
                ++chatIt;
            }
        }

        if (chatMap.isEmpty()) {
            accountIt = m_events.erase(accountIt);
        } else {
            ++accountIt;
        }
    }
}

void ActivityHistory::clearChat(
        const QString &accountKey,
        const QString &chatKey) {
    const auto accountIt = m_events.find(accountKey);
    if (accountIt == m_events.end()) {
        return;
    }

    accountIt.value().remove(chatKey);
    if (accountIt.value().isEmpty()) {
        m_events.erase(accountIt);
    }
}

void ActivityHistory::clearAccount(const QString &accountKey) {
    m_events.remove(accountKey);
    m_settings.remove(accountKey);
}

void ActivityHistory::clearAll() {
    m_events.clear();
}

QString ActivityHistory::contextKey(
        const QString &accountKey,
        const QString &chatKey) {
    return accountKey + QChar(0x1f) + chatKey;
}

void ActivityHistory::trim(const QString &key) {
    const qsizetype separator = key.indexOf(QChar(0x1f));
    if (separator < 0) {
        return;
    }

    const QString account = key.left(separator);
    const QString chat = key.mid(separator + 1);
    const auto accountIt = m_events.find(account);

    if (accountIt == m_events.end()) {
        return;
    }

    const auto chatIt = accountIt.value().find(chat);
    if (chatIt == accountIt.value().end()) {
        return;
    }

    const int maximum = m_settings.value(account).value(chat).maximumEvents;
    auto &events = chatIt.value();

    while (events.size() > maximum) {
        events.removeFirst();
    }

    if (events.isEmpty()) {
        accountIt.value().erase(chatIt);
    }
}

} // namespace Mitaska
